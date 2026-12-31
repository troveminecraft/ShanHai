"""Offline inspection of 26.60 Overworld records. Only open disposable DB copies."""
from contextlib import contextmanager
import ctypes
import hashlib
import json
import math
import re
import struct

CHUNK = struct.Struct('<ii')
EMPTY_BIOMES = bytes.fromhex('0100000000') + b'\xff'*35
FINAL = b'\x02\x00\x00\x00'
# Exact key set seen in an empty saved 26.60 void column.
EMPTY_KEYS = {43, 44, 54, 63, 64, 65}


@contextmanager
def database(folder):
    from amulet.leveldb import LevelDB
    path = str(folder.resolve())
    drive = None
    if not path.isascii():
        # The native path converter needs an absolute ASCII path.
        kernel = ctypes.windll.kernel32
        mask = kernel.GetLogicalDrives()
        drive = next(chr(i)+':' for i in range(90, 67, -1) if not mask & (1 << (i-65)))
        if not kernel.DefineDosDeviceW(8, drive, str(folder.parent.resolve())):
            raise OSError('No ASCII scratch path')
        path = drive + '/' + folder.name
    try:
        db = LevelDB(path, False)
        try:
            yield db
        finally:
            db.close()
    finally:
        if drive:
            kernel.DefineDosDeviceW(14, drive, str(folder.parent.resolve()))


def fingerprint(db, exclude=()):
    digest = hashlib.sha256()
    for k, v in db.items():
        if k not in exclude:
            digest.update(struct.pack('<II', len(k), len(v)))
            digest.update(k)
            digest.update(v)
    return digest.hexdigest()


def entity_areas(db, world):
    # Keep the native digp index and actual positions independent. A stale
    # entity index must never be the sole basis for declaring a chunk empty.
    protected = set()
    unknown = False
    for key, val in db.iterate(b'digp', b'digq'):
        if len(key) == 12 and val:
            protected.add(CHUNK.unpack(key[4:]))
    for start, end in [(b'actorprefix', b'actorprefiy'), (b'~local_player', b'~local_playes'),
                       (b'player_', b'player' + bytes([96]))]:
        for key, val in db.iterate(start, end):
            if not val:
                continue
            found = False
            for m in re.finditer(re.escape(b'\x09\x03\x00Pos\x05\x03\x00\x00\x00'), val):
                x, _, z = struct.unpack_from('<fff', val, m.end())
                protected.add((math.floor(x/16), math.floor(z/16)))
                found = True
            unknown |= not found
    for k,v in db.iterate(b'VILLAGE_Overworld_', b'VILLAGE_Overworld' + bytes([96])):
        if k.endswith(b'INFO'):
            coords = {}
            for label in ('X0','X1','Z0','Z1'):
                off = v.find(b'\x03\x02\x00'+label.encode())
                if off >= 0:
                    coords[label] = struct.unpack_from('<i',v,off+5)[0]//16
            if len(coords)!=4 or not (0<=coords['X1']-coords['X0']<=128 and 0<=coords['Z1']-coords['Z0']<=128):
                unknown=True
                continue
            for x in range(coords['X0'],coords['X1']+1):
                for z in range(coords['Z0'],coords['Z1']+1):
                    protected.add((x,z))
    def _load_durable_json(primary):
        for candidate in (primary, primary.with_name(primary.name + '.bak')):
            if not candidate.is_file():
                continue
            try:
                return json.loads(candidate.read_bytes()), True
            except (OSError, ValueError, TypeError):
                continue
        return None, False

    entities = world/'karma-native-entities.json'
    entity_artifacts = any(
        p.is_file() for p in (
            entities,
            entities.with_name(entities.name + '.bak'),
            entities.with_name(entities.name + '.tmp'),
            *world.glob(entities.name + '.corrupt-*'),
        )
    )
    if entity_artifacts:
        doc, ok = _load_durable_json(entities)
        if not ok or not isinstance(doc, dict):
            unknown = True
        else:
            for group in ('entries', 'structureEntries', 'deferredStructureJobs'):
                values = doc.get(group, {})
                if values is None:
                    continue
                if not isinstance(values, dict):
                    unknown = True
                    continue
                for key in values:
                    coords = re.findall(r'(-?\d+),(-?\d+)', key)
                    if not coords:
                        unknown = True
                    protected.update((int(x), int(z)) for x, z in coords)
    plans = world/'karma-structure-plans'
    if plans.is_dir():
        canonical_plans = set()
        for plan in plans.rglob('*'):
            if not plan.is_file():
                continue
            name = plan.name
            if name.endswith('.json'):
                canonical_plans.add(plan)
            elif name.endswith('.json.bak'):
                canonical_plans.add(plan.with_name(name[:-4]))
            elif '.json.' in name:
                base = name[:name.index('.json.') + 5]
                canonical_plans.add(plan.with_name(base))
            else:
                unknown = True
        for plan in sorted(canonical_plans):
            doc, ok = _load_durable_json(plan)
            bounds = doc.get('bounds') if ok and isinstance(doc, dict) else None
            if (not isinstance(bounds, list) or len(bounds) != 6 or
                    not all(type(v) is int for v in bounds)):
                unknown = True
                continue
            x0, _, z0, x1, _, z1 = bounds
            if not (0 <= x1 - x0 <= 2048 and 0 <= z1 - z0 <= 2048):
                unknown = True
                continue
            for x in range(x0//16 - 1, x1//16 + 2):
                for z in range(z0//16 - 1, z1//16 + 2):
                    protected.add((x, z))
    fossils = world/'karma-native-fossil-plans.jsonl'
    if fossils.is_file():
        for raw_line in fossils.read_bytes().splitlines(keepends=True):
            if not raw_line.strip():
                continue
            if not raw_line.endswith(b'\n'):
                unknown = True
                continue
            try:
                payload = json.loads(raw_line.decode('utf-8'))['payload']
                anchor = payload['anchor']
                if not (isinstance(anchor, list) and len(anchor) == 2 and all(type(v) is int for v in anchor)):
                    raise TypeError('Invalid anchor')
                protected.add((anchor[0], anchor[1]))
                for block in payload['blocks']:
                    if not (isinstance(block, list) and len(block) >= 3 and
                            type(block[0]) is int and type(block[2]) is int):
                        raise TypeError('Invalid block')
                    protected.add((block[0]//16, block[2]//16))
            except (UnicodeDecodeError, ValueError, KeyError, TypeError):
                unknown = True
    fragments = world/'karma/structures/fossil-fragments.jsonl'
    if fragments.is_file():
        for raw_line in fragments.read_bytes().splitlines(keepends=True):
            if not raw_line.strip():
                continue
            if not raw_line.endswith(b'\n'):
                unknown = True
                continue
            try:
                chunk = json.loads(raw_line.decode('utf-8'))['chunk']
                if not (isinstance(chunk, list) and len(chunk) == 2 and all(type(v) is int for v in chunk)):
                    raise TypeError('Invalid chunk')
                protected.add((chunk[0], chunk[1]))
            except (UnicodeDecodeError, ValueError, KeyError, TypeError):
                unknown = True
    return protected, unknown


def scan(db, world):
    protected, unknown = entity_areas(db,world)
    rows = []
    count = 0
    # The DB is sorted by key. Accumulate one chunk prefix at a time.
    from itertools import groupby
    for prefix, group in groupby(db, lambda k:k[:8]):
        if len(prefix)!=8:
            continue
        keys=set()
        sections=[]
        for k in group:
            if len(k)==9:
                keys.add(k[8])
            elif len(k)==10 and k[8]==47:
                sections.append(struct.unpack('b',k[9:])[0])
            elif len(k)>8:
                # Unknown suffixes (including other dimensions at this x,z)
                # cannot safely be interpreted as an empty Overworld column.
                keys.add(-1)
        if 44 not in keys and 118 not in keys:
            continue
        count+=1
        x,z = CHUNK.unpack(prefix)
        if -4 in sections:
            # Uniform air is unusual but never eligible for removal.
            base=db[prefix+b'/\xfc']
            if len(base)>4 and not (base[0]==9 and base[1]==1 and base[3]==0 and b'minecraft:air' in base):
                continue
        reasons=[]
        if sections: reasons.append('existing-sections')
        if keys!=EMPTY_KEYS: reasons.append('other-or-incomplete-records')
        if 49 in keys: reasons.append('block-entities')
        if 50 in keys or 51 in keys: reasons.append('entities-or-ticks')
        if unknown or (x,z) in protected: reasons.append('entity-player-or-structure')
        if 54 not in keys or db[prefix+b'6']!=FINAL: reasons.append('not-final')
        if 43 not in keys or db[prefix+b'+']!=bytes(512)+EMPTY_BIOMES: reasons.append('non-void-height-or-biomes')
        if 44 not in keys or db[prefix+b',']!=b'*': reasons.append('unknown-format')
        if 65 in keys and db[prefix+b'A']!=b'\0': reasons.append('actor-flags')
        if 63 in keys and len(db[prefix+b'?'])!=8: reasons.append('unknown-metadata')
        if 64 in keys and db[prefix+b'@']!=b'\x00\x0b': reasons.append('unknown-blending')
        rows.append(dict(chunk=[x,z], sections=sorted(sections), reasons=reasons,
                         action='blocked' if reasons else 'review'))
    return dict(overworld=count, candidates=rows, unresolvedActors=unknown)


def reset_copy(folder, world, requested, expected):
    # No caller may supply arbitrary keys. Re-derive the precise whitelist
    # inside the same scratch database and check both sides of the write.
    with database(folder) as db:
        report=scan(db,world)
        allowed={tuple(r['chunk']) for r in report['candidates'] if r['action']=='review'}
        if not requested or not requested<=allowed or fingerprint(db)!=expected:
            raise ValueError('Database changed or selection includes protected chunks')
        discard={CHUNK.pack(x,z)+bytes([kind]) for x,z in requested for kind in EMPTY_KEYS}
        before=fingerprint(db,discard)
        for key in sorted(discard):
            db.delete(key)
    with database(folder) as db:
        if any(k in db for k in discard) or fingerprint(db)!=before:
            raise ValueError('Unexpected key or value change in regenerated copy')
        return scan(db,world)
