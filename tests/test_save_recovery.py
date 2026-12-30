"""Integration test with a stopped, unmodified 26.60 world fixture and Bedrock DB driver."""
import argparse
from pathlib import Path
import json
import sys
import shutil
import tempfile
import unittest
from unittest.mock import patch


def run(args):
    sys.path[:0]=[str(Path(__file__).resolve().parents[1]/'tools'),str(args.libs)]
    import save_world as s
    from save_database import CHUNK, EMPTY_KEYS
    s.RUNTIME=args.runtime.resolve()
    original=s.inventory(args.world)
    with tempfile.TemporaryDirectory(dir=args.work) as tmp:
        work=Path(tmp)
        world=work/'复制后的世界'
        shutil.copytree(args.world,world)
        # A cache is not needed for simulation. Preserve a sentinel and all world data.
        (world/'level.roundtrip').write_bytes(b'player-data')
        base=s.snapshot(world,work/'store')
        info=json.loads((base/'report.json').read_bytes())
        assert not info.get('error'), info.get('error')
        assert info['overworld'] and info['seed']==s.check(world)['seed']
        if info['seed']=='2652837122311847189' and info['overworld']==949:
            assert len(info['candidates'])==19 and all(
                row['action']=='blocked' for row in info['candidates'])
        print('Original snapshot',info['overworld'],len(info['candidates']),flush=True)
        exact=work/'rollback.mcworld'
        s.restore(base,exact)
        assert s.sha(exact)==info['sha256']
        blocked=work/'blocked.mcworld'
        fail=unittest.TestCase().assertRaises
        with fail(ValueError):
            s.restore(base,exact)
        with fail(ValueError):
            s.restore(base,blocked,{(-157,-60)})
        assert not blocked.exists()
        before=set(base.parent.iterdir())
        with patch.object(s,'pack',side_effect=OSError('power loss')), fail(OSError):
            s.snapshot(world,work/'store','auto')
        assert before==set(base.parent.iterdir()) and s.sha(base/'backup.mcworld')==info['sha256']
        with patch.object(s,'inventory',side_effect=[original,{}]), fail(RuntimeError):
            s.snapshot(world,work/'store','auto')
        assert set(base.parent.iterdir())==before
        print('Rollback, protected selection, interrupted and concurrent write checks passed',flush=True)
        # Create one empty column and multiple deliberately unsafe variants.
        from save_database import EMPTY_BIOMES, FINAL
        with s.database(world/'db') as db:
            values={43:bytes(512)+EMPTY_BIOMES,44:b'*',54:FINAL,63:bytes(8),64:b'\x00\x0b',65:b'\0'}
            assert set(values)==EMPTY_KEYS
            for x in range(40,50):
                prefix=CHUNK.pack(x,40)
                assert prefix+b',' not in db
                for kind,value in values.items():
                    db.put(prefix+bytes([kind]),value)
            db.put(CHUNK.pack(41,40)+b'1',b'container')
            db.put(b'digp'+CHUNK.pack(42,40),b'actor-id')
            db.put(CHUNK.pack(43,40)+b'/\x05',b'partial')
            db.put(CHUNK.pack(44,40)+b'3',b'ticks')
            db.put(CHUNK.pack(45,40)+b'?',b'?')
            db.put(CHUNK.pack(46,40)+b'Xunknown',b'opaque')
            db.put(CHUNK.pack(47,40)+b'6',b'\0')
            db.put(CHUNK.pack(48,40)+b'+',b'not a void column')
            db.put(CHUNK.pack(49,40)+b'/\xfc',b'\x09\x01\xfc\x00minecraft:air')
            expected=s.fingerprint(db,{CHUNK.pack(40,40)+bytes([k]) for k in values})
        updated=s.inventory(world)
        backup=s.snapshot(world,work/'store')
        report=json.loads((backup/'report.json').read_bytes())
        assert not report.get('error'), report.get('error')
        actions={tuple(r['chunk']):r['action'] for r in report['candidates']}
        assert actions[40,40]=='review' and all(actions[x,40]=='blocked' for x in range(41,50))
        with fail(ValueError):
            s.restore(backup,blocked,{(40,40),(41,40)})
        assert not blocked.exists()
        repaired=work/'recovered.mcworld'
        s.restore(backup,repaired,{(40,40)})
        copy=work/'import'
        s.unpack(repaired,copy)
        assert s.check(copy)['profileSha256']==info['profileSha256']
        assert s.gate_status(copy)['level.dat']=='protected' and s.gate_status(copy)['sidecar']
        assert (copy/'level.roundtrip').read_bytes()==b'player-data'
        with s.database(copy/'db') as db:
            assert s.fingerprint(db)==expected
        assert s.inventory(world)==updated
        with (backup/'backup.mcworld').open('ab') as f:
            f.write(b'corrupted')
        with fail(ValueError):
            s.restore(backup,blocked)
        assert not blocked.exists()
        print('Explicit recovery, unchanged other records, protected copy and tamper rejection passed')
        for index in range(6):
            d=work/'store'/('auto-20261228-12000%d-0123456789'%index)
            d.mkdir()
            (d/'backup.mcworld').write_bytes(b'world')
            s.record(d/'report.json',dict(mode='auto',packageVerified=True,
                     candidates=[{}] if index%2 else [],sha256=s.sha(d/'backup.mcworld')))
        for suspect in (True,False):
            s.rotate(work/'store',suspect)
        assert len(list((work/'store').glob('auto-*')))==4
        assert s.sha(base/'backup.mcworld')==info['sha256']
    assert s.inventory(args.world)==original
    print('Rotation and original integrity passed')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    for name in ('world','work','runtime','libs'):
        parser.add_argument('--'+name,type=Path,required=True)
    run(parser.parse_args())
