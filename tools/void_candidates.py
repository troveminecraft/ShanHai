"""Recompute suspected overworld holes into a new external folder. Never open a live DB."""
from pathlib import Path
import json, struct, sys, subprocess, shutil, hashlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
for _candidate in (ROOT/'runtime/ports/windows-client', ROOT/'runtime/tools',
                   ROOT/'ports/windows-client', ROOT/'tools', HERE):
    if _candidate.is_dir() and str(_candidate) not in sys.path:
        sys.path.insert(0, str(_candidate))

def inspect(keys):
    chunks = {k[:8] for k in keys if len(k)==9 and k[8]==44}
    sections = {}
    for k in keys:
        if len(k)==10 and k[8]==47:
            sections.setdefault(k[:8],set()).add(struct.unpack('b',k[9:])[0])
    for c in sorted(chunks):
        ys = sections.get(c,set())
        if -4 in ys or c+b'6' not in keys:
            continue
        yield dict(chunk=struct.unpack('<ii',c), sections=sorted(ys),
                   blockEntityRecord=c+b'1' in keys, action='inspect-only')

def validate(data, palette=65536, biomes=256):
    if data[:4] not in (b'KW2\0',b'KW3\0'):
        raise ValueError('Invalid terrain output')
    from snow_layers import read
    if len(data)<260 or max(data[4:260])>=biomes:
        raise ValueError('Invalid biome palette')
    pos=260
    columns=[]
    for _ in range(256):
        count,=struct.unpack_from('<H',data,pos)
        pos+=2
        height=0
        column=[]
        for _ in range(count):
            length,block=struct.unpack_from('<HH',data,pos)
            if not 0<length<=576-height or block>=palette or (height==0 and block!=1):
                raise ValueError('Invalid run or missing bedrock')
            column.extend([block]*length)
            height+=length
            pos+=4
        if height!=576: raise ValueError('Incomplete column')
        columns.append(column)
    read(data,pos,576,columns,palette)
    return hashlib.sha256(data).hexdigest()

def generate(exe,world,rows,out):
    from check_world import check
    info=check(world)
    if info['generatedMaxYExclusive']!=512 or out.resolve().is_relative_to(world.resolve()):
        raise ValueError('Expected 512 world and external output')
    profile=json.loads((world/'karma/profile.json').read_bytes())
    if 'native/native-input.json' not in profile['runtimeFiles'] or profile['palette'][1]!='bedrock':
        raise ValueError('Missing native recipe checksum or unsupported palette')
    for row in rows:
        if any(abs(c)>1874999 for c in row['chunk']):
            raise ValueError('Chunk coordinate outside world limits')
    out.mkdir()
    shutil.copyfile(world/'karma/native/native-input.json',out/'native-input.json')
    for run in range(2):
        queries=[]
        for row in rows if not run else reversed(rows):
            x,z=row['chunk']
            queries.append(json.dumps(dict(cx=x,cz=z,output=f'{x}_{z}_{run}.bin')))
        if queries:
            subprocess.run([str(exe.resolve()),'native-input.json'],cwd=out,text=True,
                           input='\n'.join(queries)+'\n',check=True,timeout=600,stdout=subprocess.DEVNULL)
    for row in rows:
        x,z=row['chunk']
        a,b=[validate((out/f'{x}_{z}_{r}.bin').read_bytes(),len(profile['palette']),len(profile['biomeNames'])) for r in range(2)]
        if a!=b: raise ValueError('Non-deterministic terrain')
        row['terrainSha256']=a
    (out/'report.json').write_text(json.dumps(dict(seed=info['seed'],kernel=info['kernel'],rows=rows),indent=2))

if __name__=='__main__':
    exe,world,index,out=map(Path,sys.argv[1:])
    rows=list(inspect({bytes.fromhex(k) for k in index.read_text().splitlines()}))
    generate(exe,world,rows,out)
    print('Verified candidate terrain only:',len(rows))
