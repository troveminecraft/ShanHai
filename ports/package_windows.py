"""Package the Windows client and its verified, self-contained seed runtime."""
import argparse,hashlib,json,re,zipfile,sys
from pathlib import Path
P=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(P/'tools'))
from check_release_text import check as check_release_text

GAME_BUILDS={'26.20':'1.26.20.04','26.51':'1.26.51.01'}
MOD_NAME=re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]*$')

def valid_mod_name(name):
    """LeviLauncher content-package names must also be valid mod names."""
    return isinstance(name,str) and MOD_NAME.fullmatch(name) is not None

def asset_name(version,game_line):
    return f'mountains-and-seas-{version}-Windows-MC{GAME_BUILDS[game_line]}.zip'

def package(runtime,output,binary=None):
    check_release_text(P/'ports/windows-client/README.md')
    bundle=json.loads((runtime/'bundle.json').read_bytes())
    for name,digest in bundle['files'].items():
        source=(runtime/name).resolve()
        if not source.is_relative_to(runtime.resolve()) or hashlib.sha256(source.read_bytes()).hexdigest()!=digest:
            raise ValueError('Invalid runtime file: '+name)
    if output.exists():raise ValueError('Use a new output path')
    output.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(output,'x',zipfile.ZIP_DEFLATED) as archive:
        manifest=json.loads((P/'ports/windows-client/manifest.json').read_bytes())
        name=manifest['name']
        if not valid_mod_name(name):
            raise ValueError(f'Invalid mod directory name: {name!r}')
        root=name+'/'
        for name in ('karma-worldgen-client.dll','manifest.json'):
            source=P/'ports/windows-client'/('build/windows/x64/release/'+name if name.endswith('.dll') else name)
            if name.endswith('.dll') and binary is not None: source=binary
            archive.write(source,root+name)
        for name in sorted(set(bundle['files'])|{'bundle.json'}):archive.write(runtime/name,root+'runtime/'+name)
        archive.write(P/'ports/windows-client/README.md',root+'README.md')
        for name in ['collect-diagnostics.py','collect-diagnostics.cmd']:archive.write(P/'ports/windows-client'/name,root+name)
        archive.write(P/'docs/LOADING_DIAGNOSTICS.md',root+'LOADING_DIAGNOSTICS.md')
        archive.write(P/'THIRD_PARTY_NOTICES.md',root+'THIRD_PARTY_NOTICES.md')
        archive.write(P/'LICENSE',root+'LICENSE')
    return dict(package=str(output),sha256=hashlib.sha256(output.read_bytes()).hexdigest(),runtimeIdentity=bundle['identity'])

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--runtime',type=Path,required=True)
    destination=p.add_mutually_exclusive_group(required=True)
    destination.add_argument('--output',type=Path)
    destination.add_argument('--output-dir',type=Path,help='Name the ZIP using its mod version, platform and exact Minecraft build')
    p.add_argument('--binary',type=Path);a=p.parse_args()
    if a.output_dir is not None:
        version=json.loads((P/'ports/windows-client/manifest.json').read_bytes())['version']
        line=json.loads((a.runtime/'game-target.json').read_bytes())['gameLine']
        a.output=a.output_dir/asset_name(version,line)
    print(json.dumps(package(a.runtime,a.output,a.binary),indent=2))
