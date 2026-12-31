"""Offline 26.60 world snapshots, whole-DB inspection and copy-only recovery."""
import argparse
import ctypes
import hashlib
import json
import os
try:
    import msvcrt
except ImportError:
    msvcrt = None
from pathlib import Path
import re
import shutil
import sys
import tempfile
import time
import uuid
import zipfile

HERE = Path(__file__).resolve().parent
MOD = HERE.parent
RUNTIME = MOD/'runtime'
STORE = MOD.parent.parent/'mountains-seas-saves'
sys.path[:0] = [str(HERE),str(RUNTIME/'ports/windows-client'),str(RUNTIME/'tools')]
if not (RUNTIME/'ports/windows-client/check_world.py').is_file():
    sys.path.insert(0, str(MOD/'ports/windows-client'))
from check_world import check
from level_dat import read_file, write_file
from save_database import database, fingerprint, scan, reset_copy
from void_candidates import generate

MARK = 'peakarma:save_gate_2660'
KEY = 'MinimumCompatibleClientVersion'
NORMAL = (9,(3,[1,26,60,0,0]))
LOCKED = (9,(3,[100,26,60,0,0]))


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def record(path, value):
    stage=path.with_suffix('.tmp-'+uuid.uuid4().hex)
    with stage.open('x', encoding='utf8') as f:
        json.dump(value,f,indent=2,ensure_ascii=False)
        f.flush()
        os.fsync(f.fileno())
    stage.replace(path)


def inventory(root):
    # No junctions or symlinks, including paths inside imported behavior packs.
    files={}
    for base,dirs,names in root.walk(on_error=fail):
        for name in dirs+names:
            p=base/name
            if p.is_symlink() or p.is_junction():
                raise ValueError('Linked world entry: '+str(p))
        for name in names:
            p=base/name
            if not p.is_file():
                raise ValueError('Non-file world entry')
            files[p.relative_to(root).as_posix()]=sha(p)
    return files


def fail(e):
    raise e


def pack(root, path, files):
    with zipfile.ZipFile(path,'x',zipfile.ZIP_DEFLATED,compresslevel=1) as z:
        for name in sorted(files):
            z.write(root/name,name)
    with path.open('rb+') as f:
        os.fsync(f.fileno())
    with zipfile.ZipFile(path) as z:
        if sorted(z.namelist())!=sorted(files):
            raise ValueError('World inventory changed')
        for name,expected in files.items():
            with z.open(name) as f:
                if hashlib.file_digest(f,'sha256').hexdigest()!=expected:
                    raise ValueError('Archive mismatch: '+name)


def unpack(archive, dest, *, skip_cache=False):
    with zipfile.ZipFile(archive) as z:
        for item in z.infolist():
            name=item.filename
            if skip_cache and name.startswith(('karma/cache/','karma/regional-cache/')):
                continue
            p=dest/name
            if (not name or ':' in name or '\\' in name or
                not p.resolve().is_relative_to(dest.resolve()) or
                any(part in ('','.','..') or part.rstrip(' .')!=part or os.path.isreserved(part)
                    for part in name.split('/'))):
                raise ValueError('Invalid backup entry')
            p.parent.mkdir(parents=True,exist_ok=True)
            with z.open(item) as src,p.open('xb') as dst:
                shutil.copyfileobj(src,dst)


def _plain_compat(value):
    if not (isinstance(value, tuple) and len(value) == 2 and value[0] == 9 and
            isinstance(value[1], tuple) and len(value[1]) == 2 and value[1][0] == 3 and
            isinstance(value[1][1], list) and len(value[1][1]) == 5 and
            all(type(x) is int for x in value[1][1])):
        return False
    major, minor, patch, rev, beta = value[1][1]
    return major == 1 and minor == 26 and 0 <= patch <= 60 and rev >= 0 and beta >= 0


def gate_status(world):
    status={}
    for name in ('level.dat','level.dat_old'):
        p=world/name
        if not p.exists():
            status[name]='absent'
            continue
        try:
            tags=read_file(p)[2]
            status[name]='protected' if tags.get(KEY)==LOCKED and tags.get(MARK)==(3,1) else (
                'plain' if _plain_compat(tags.get(KEY)) and MARK not in tags else 'unknown')
        except Exception:
            status[name]='invalid'
    status['sidecar']=(world/'karma/save-gate-2660').is_file() and (
        world/'karma/save-gate-2660').read_bytes().strip()==MARK.encode()
    return status


def protect_copy(world,seed):
    sidecar=world/'karma/save-gate-2660'
    if sidecar.exists() and sidecar.read_bytes().strip()!=MARK.encode():
        raise ValueError('Unexpected gate marker')
    for name in ('level.dat','level.dat_old'):
        p=world/name
        if not p.exists() and name=='level.dat_old':
            continue
        v,n,t=read_file(p)
        if t['RandomSeed']!=(4,int(seed)) or t['Generator']!=(3,2) or 'TheVoid' not in t['FlatWorldLayers'][1]:
            raise ValueError('Mismatched level header')
        if t.get(KEY)==LOCKED and t.get(MARK)==(3,1):
            continue
        if not _plain_compat(t.get(KEY)) or MARK in t:
            raise ValueError('Unknown compatibility version')
        with tempfile.TemporaryDirectory(dir=world.parent) as tmp:
            test=Path(tmp)/'check.dat'
            write_file(test,v,n,t)
            if test.read_bytes()!=p.read_bytes():
                raise ValueError('Not a lossless NBT roundtrip')
        before=world/'karma'/(name+'.before-gate')
        if not before.exists():
            shutil.copyfile(p,before)
        t[KEY]=LOCKED
        t[MARK]=(3,1)
        write_file(p,v,n,t)
    sidecar.write_bytes(MARK.encode())
    state=gate_status(world)
    if state['level.dat']!='protected' or state['level.dat_old'] not in ('protected','absent'):
        raise ValueError('Cannot verify compatibility marker')


def verify_db(world, scratch):
    if not (world/'db/CURRENT').is_file():
        raise ValueError('Missing LevelDB manifest pointer')
    # LevelDB may rotate WAL files on open. Only pass it an expendable copy.
    target=scratch/'scan'
    shutil.copytree(world/'db',target)
    with database(target) as db:
        report=scan(db,world)
        report['dbHash']=fingerprint(db)
        if not report['overworld']:
            raise ValueError('No recognizable Overworld records')
    return report


def snapshot(world, store, mode='manual'):
    # One copy per world at a time. A Windows file lock releases even if the
    # worker is killed, without requiring stale-lock deletion.
    if not (world/'karma-worldgen.json').is_file() or store.resolve().is_relative_to(world.resolve()):
        raise ValueError('Expected mountains&seas world and external backup location')
    store.mkdir(parents=True,exist_ok=True)
    lock=hashlib.sha256(str(world.resolve()).casefold().encode()).hexdigest()[:16]
    with (store/(lock+'.lock')).open('a+b') as f:
        f.seek(0)
        msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
        return _snapshot(world,store,mode)


def _snapshot(world, store, mode):
    if mode not in ('manual','auto','interrupted') or world.is_symlink() or world.is_junction():
        raise ValueError('Invalid mode or linked world')
    world=world.resolve(strict=True)
    store=store.resolve()
    if store.is_relative_to(world) or not (world/'karma-worldgen.json').is_file():
        raise ValueError('Expected mountains&seas world and external backup location')
    ident=hashlib.sha256(str(world).encode()).hexdigest()[:16]
    dest=store/ident
    if dest.is_junction() or dest.is_symlink():
        raise ValueError('Linked backup directory')
    dest.mkdir(parents=True,exist_ok=True)
    label=time.strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:10]
    final=dest/(mode+'-'+label)
    with tempfile.TemporaryDirectory(dir=dest,prefix='.work-') as tmp:
        work=Path(tmp)
        stage=work/'out'
        stage.mkdir()
        files=inventory(world)
        size=sum((world/name).stat().st_size for name in files)
        if shutil.disk_usage(dest).free < size*3 + 256*1024**2:
            raise OSError('Not enough free disk space for verified backup')
        archive=stage/'backup.mcworld'
        pack(world,archive,files)
        if files!=inventory(world):
            raise RuntimeError('World changed while backing up. Exit Minecraft and retry.')
        # Validation and DB reads below cannot modify the published backup.
        copy=work/'copy'
        # The archive already passed a byte-for-byte check. Only extract
        # files the verifier actually reads, not thousands of cached tiles.
        unpack(archive,copy, skip_cache=True)
        report=dict(source=str(world),mode=mode,sha256=sha(archive),gate=gate_status(copy))
        try:
            report.update(check(copy))
            report['world']=str(world)
            report.update(verify_db(copy,work))
        except Exception as e:
            report['error']=str(e)
        record(stage/'report.json',report)
        if 'error' in report:
            final=dest/('quarantine-'+label)
        stage.rename(final)
    if mode=='auto' and 'error' not in report:
        rotate(dest, bool(report['candidates']))
    return final


def rotate(dest, suspect=False):
    # Quarantine, abnormal exits and manual snapshots never displace good saves.
    eligible=[]
    for d in sorted(dest.glob('auto-*'),reverse=True):
        if not re.fullmatch(r'auto-\d{8}-\d{6}-[a-f0-9]{10}',d.name) or d.is_symlink() or d.is_junction():
            continue
        if {p.name for p in d.iterdir()}!={'backup.mcworld','report.json'}:
            continue
        try:
            report=json.loads((d/'report.json').read_bytes())
            if (report['mode']=='auto' and 'error' not in report and report['packageVerified']
                    and isinstance(report['candidates'],list) and bool(report['candidates'])==suspect
                    and sha(d/'backup.mcworld')==report['sha256']):
                eligible.append(d)
        except (ValueError,KeyError,OSError,TypeError):
            continue
    if len(eligible)>2:
        for d in eligible[2:]:
            (d/'backup.mcworld').unlink()
            (d/'report.json').unlink()
            d.rmdir()


def restore(snapshot_dir, output, selection=None, *, protect=False):
    # Rollback is always exported as a new world, never over an existing one.
    src=snapshot_dir/'backup.mcworld'
    info=json.loads((snapshot_dir/'report.json').read_bytes())
    original=Path(info['source']).resolve()
    if output.resolve().is_relative_to(original) or output.resolve().is_relative_to(snapshot_dir.resolve()):
        raise ValueError('Use an external output location')
    if output.suffix!='.mcworld' or output.exists() or sha(src)!=info['sha256']:
        raise ValueError('Choose a new .mcworld output and a verified backup')
    if info.get('error'):
        raise ValueError('Quarantined snapshot. Use a previous verified backup.')
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        root=Path(tmp)
        world=root/'copy'
        unpack(src,world,skip_cache=selection is None and not protect)
        meta=check(world)
        if meta['profileSha256']!=info['profileSha256'] or meta['seed']!=info['seed']:
            raise ValueError('World identity mismatch')
        if protect:
            if selection is not None or meta['generatedMaxYExclusive']!=512:
                raise ValueError('Expected a Y511 world')
            protect_copy(world,meta['seed'])
            check(world)
            pack(world,root/'out',inventory(world))
        elif selection is None:
            # Exact rollback. No metadata rewrites, even for an older header.
            shutil.copyfile(src,root/'out')
        else:
            if not selection or len(selection)>128:
                raise ValueError('Select 1 to 128 chunk coordinates')
            if meta['kernel']!='karma-terrain-2.226.0-native-agent-a':
                raise ValueError('Unsupported terrain recipe')
            report=verify_db(world,root)
            rows=[r for r in report['candidates'] if tuple(r['chunk']) in selection and r['action']=='review']
            if len(rows)!=len(selection) or report['dbHash']!=info['dbHash']:
                raise ValueError('Protected or unrecognized selection. No changes.')
            exe=RUNTIME/'build/windows/x64/release/native-worldgen-check.exe'
            expected=json.loads((RUNTIME/'bundle.json').read_bytes())['files'][exe.relative_to(RUNTIME).as_posix()]
            if sha(exe)!=expected:
                raise ValueError('Terrain runtime checksum mismatch')
            generate(exe,world,rows,root/'terrain')
            # Reopen a fresh byte copy and revalidate before dropping only
            # the known empty records. The game generates terrain on demand.
            reset_copy(world/'db',world,selection,info['dbHash'])
            protect_copy(world,meta['seed'])
            check(world)
            pack(world,root/'out',inventory(world))
        if selection is None and not protect and sha(root/'out')!=info['sha256']:
            raise ValueError('Restore checksum mismatch')
        (root/'out').rename(output)


def watch(queue,pid):
    kernel=ctypes.windll.kernel32
    kernel.OpenProcess.restype=ctypes.c_void_p
    handle=kernel.OpenProcess(0x100000,False,pid)
    if not handle:
        raise OSError('Game process no longer available')
    try:
        if kernel.WaitForSingleObject(ctypes.c_void_p(handle),0xffffffff)!=0:
            raise OSError('Failed waiting for game exit')
    finally:
        kernel.CloseHandle(ctypes.c_void_p(handle))
    worlds={}
    skipped=[]
    for ticket in queue.iterdir():
        if ticket.suffix not in ('.active','.closed'):
            continue
        try:
            path=Path(ticket.read_text('utf8')).resolve(strict=True)
        except (ValueError, OSError) as e:
            skipped.append(dict(ticket=ticket.name,error=str(e)))
            continue
        if path.parent.name!='minecraftWorlds' or not path.is_relative_to(STORE.parent/'Minecraft Bedrock'/'Users'):
            skipped.append(dict(ticket=ticket.name,error='Outside the current instance'))
            continue
        worlds[path]=worlds.get(path,False) or ticket.suffix=='.active'
    result=skipped
    for world,interrupted in worlds.items():
        try:
            saved=snapshot(world,STORE,'interrupted' if interrupted else 'auto')
            info=json.loads((saved/'report.json').read_bytes())
            result.append(dict(path=str(saved),interrupted=interrupted,error=info.get('error'),
                               suspects=len(info.get('candidates',[]))))
        except Exception as exc:
            result.append(dict(world=str(world),error=str(exc)))
    record(queue/'result.json',result)


def main():
    parser=argparse.ArgumentParser()
    sub=parser.add_subparsers(dest='action',required=True)
    backup=sub.add_parser('backup')
    backup.add_argument('world',type=Path)
    for command in ('restore','recover','protect'):
        cmd=sub.add_parser(command)
        cmd.add_argument('snapshot',type=Path)
        cmd.add_argument('output',type=Path)
        if command=='recover':
            cmd.add_argument('coordinates',nargs='+',help='cx,cz (prefix negative values with -- separator)')
    worker=sub.add_parser('watch')
    worker.add_argument('queue',type=Path)
    worker.add_argument('pid',type=int)
    args=parser.parse_args()
    if args.action=='watch':
        try:
            watch(args.queue,args.pid)
        except Exception as e:
            record(args.queue/'failure.json',dict(error=str(e)))
            raise
    elif args.action=='backup':
        path=snapshot(args.world,STORE)
        print(path)
        result=json.loads((path/'report.json').read_bytes())
        if result.get('error'):
            raise ValueError(result['error'])
        print('Overworld:',result['overworld'],'Suspects:',len(result['candidates']))
    else:
        selection=None
        if args.action=='recover':
            selection={tuple(map(int,s.split(','))) for s in args.coordinates}
        restore(args.snapshot,args.output,selection,protect=args.action=='protect')
        print(args.output)


if __name__=='__main__':
    main()
