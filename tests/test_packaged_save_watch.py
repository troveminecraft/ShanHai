"""Run installed-layout backup and recovery in isolation, with a short-lived fake game."""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path
import zipfile
import time
import shutil


def run(package,world,work):
    # The driver remains loaded until Python exits. Unpack it only in the
    # child so Windows can release the DLL before the parent removes the fixture.
    with tempfile.TemporaryDirectory(dir=work) as d:
        subprocess.run([sys.executable,'-B','-X','utf8',__file__,'--child',
                        '--package',package,'--world',world,'--work',d],check=True,timeout=540)


def exercise(package,world,work):
    host=work/'1.26.60.05'
    with zipfile.ZipFile(package) as bundle:
        names=bundle.namelist()
        assert len(names)==len(set(names)) and bundle.testzip() is None
        assert all(n.startswith('mountains-seas/') for n in names)
        assert not any(n.endswith(('.pdb','.pyc','.obj','.log')) or '/tests/' in n for n in names)
        bundle.extractall(host/'mods')
    mod=host/'mods/mountains-seas'
    python=mod/'runtime/python/python.exe'
    script=mod/'save-tools/save_world.py'
    args=[python,'-I','-B','-X','utf8',script]
    store=host/'mountains-seas-saves'
    worlds=host/'Minecraft Bedrock/Users/1/games/com.mojang/minecraftWorlds'
    queue=store/'sessions/test'
    queue.mkdir(parents=True)
    first=worlds/'世界+1='
    second=worlds/'第二个世界'
    for i,target in enumerate((first,second)):
        shutil.copytree(world,target,ignore=shutil.ignore_patterns('regional-cache','cache'))
        ticket=queue/('1.closed' if i==0 else '2.active')
        ticket.write_text(target.as_posix(),encoding='utf8')
    sys.path.insert(0,str(script.parent))
    from save_database import database, CHUNK, EMPTY_BIOMES, FINAL
    with database(first/'db') as db:
        prefix=CHUNK.pack(-2,4)
        assert prefix+b',' not in db
        for kind,value in {43:bytes(512)+EMPTY_BIOMES,44:b'*',54:FINAL,63:bytes(8),64:b'\x00\x0b',65:b'\0'}.items():
            db.put(prefix+bytes([kind]),value)
    import save_world as s
    original=[s.inventory(p) for p in (first,second)]
    with subprocess.Popen([sys.executable,'-c','input()'],stdin=subprocess.PIPE) as game:
        worker=subprocess.Popen(args+['watch',queue,str(game.pid)],cwd=mod,
                                creationflags=subprocess.CREATE_NO_WINDOW)
        time.sleep(1.5)
        assert worker.poll() is None and not list(store.glob('*/*/backup.mcworld'))
        game.communicate(b'exit\n',timeout=10)
        assert worker.wait(timeout=180)==0
    result=json.loads((queue/'result.json').read_bytes())
    assert len(result)==2 and all(not r.get('error') for r in result),result
    assert {r['interrupted'] for r in result}=={False,True}
    dirs={r['interrupted']:Path(r['path']) for r in result}
    assert dirs[False].name.startswith('auto-') and dirs[True].name.startswith('interrupted-')
    print('Validated ZIP files:',len(names),'normal and interrupted exit',flush=True)
    rollback=host/'回滚.mcworld'
    subprocess.run(args+['restore',dirs[True],rollback],check=True,timeout=90)
    assert s.sha(rollback)==s.sha(dirs[True]/'backup.mcworld')
    protected=host/'保护.mcworld'
    subprocess.run(args+['protect',dirs[True],protected],check=True,timeout=90)
    s.unpack(protected,host/'import')
    assert s.gate_status(host/'import')['level.dat']=='protected'
    restored=host/'恢复.mcworld'
    subprocess.run(args+['recover',dirs[False],restored,'--','-2,4'],check=True,timeout=180)
    s.unpack(restored,host/'recovered')
    with database(host/'recovered/db') as db:
        assert prefix+b',' not in db
    assert s.gate_status(host/'recovered')['level.dat']=='protected'
    assert original==[s.inventory(p) for p in (first,second)]
    print('Packaged rollback, protection, recovery and UTF-8 paths passed',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    for name in ('package','world','work'):
        parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument("--child",action="store_true")
    args=parser.parse_args()
    (exercise if args.child else run)(args.package,args.world,args.work)
