"""Build a disposable 26.60 compatibility probe, never edit the source world."""
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from level_dat import read_file, write_file

KEY = 'MinimumCompatibleClientVersion'
MARKER = 'peakarma:save_gate_2660'
NORMAL = (9, (3, [1, 26, 60, 0, 0]))
GATED = (9, (3, [100, 26, 60, 0, 0]))
NAME = '山海 26.60 保护测试副本'

def switch(tags, lock):
    if tags.get('Generator') != (3,2) or 'TheVoid' not in tags.get('FlatWorldLayers',(8,''))[1]:
        raise ValueError('Not a void world')
    if lock:
        if tags.get(KEY) != NORMAL or MARKER in tags:
            raise ValueError('Unrecognized minimum version')
        tags[MARKER] = (3,1)
        tags[KEY] = GATED
    else:
        if tags.get(KEY) != GATED or tags.get(MARKER) != (3,1):
            raise ValueError('Unrecognized gate')
        del tags[MARKER]
        tags[KEY] = NORMAL

def probe(root, output):
    import json
    seed = int(json.loads((root/'karma-worldgen.json').read_bytes())['worldSeed'])
    if output.resolve().is_relative_to(root.resolve()):
        raise ValueError('Select an external output')
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        files = ['level.dat','level.dat_old']
        for file in files:
            src = root/file
            v,n,t = read_file(src)
            assert t['RandomSeed'] == (4,seed)
            switch(t,True)
            target = Path(tmp)/file
            write_file(target,v,n,t)
            a,b,decoded = read_file(target)
            switch(decoded,False)
            write_file(target,a,b,decoded)
            assert target.read_bytes()==src.read_bytes()
            t['LevelName'] = (8,NAME)
            write_file(target,v,n,t)
            assert read_file(target)[2][KEY]==GATED
        with zipfile.ZipFile(output,'x',zipfile.ZIP_DEFLATED) as z:
            for f in root.rglob('*'):
                rel=f.relative_to(root).as_posix()
                if f.is_file() and rel not in files+['levelname.txt','karma/save-gate-2660']:
                    z.write(f,rel)
            for file in files:
                z.write(Path(tmp)/file,file)
            z.writestr('levelname.txt',NAME)
            z.writestr('karma/save-gate-2660',MARKER)
    with zipfile.ZipFile(output) as z:
        assert z.testzip() is None
        for f in (root/'db').iterdir():
            assert z.read('db/'+f.name)==f.read_bytes()
    print('Both headers reversible, database identical')

if __name__=='__main__':
    probe(Path(sys.argv[1]),Path(sys.argv[2]))
