"""Package the Windows client and its verified, self-contained seed runtime."""
import argparse,hashlib,json,re,zipfile,sys
from pathlib import Path
P=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(P/'tools'))
from check_release_text import check as check_release_text

GAME_BUILDS={'26.20':'1.26.20.04','26.51':'1.26.51.01','26.60':'1.26.60.05'}
MOD_NAME=re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]*$')

def valid_mod_name(name):
    """LeviLauncher content-package names must also be valid mod names."""
    return isinstance(name,str) and MOD_NAME.fullmatch(name) is not None

def asset_name(version,game_line):
    return f'mountains-and-seas-{version}-Windows-MC{GAME_BUILDS[game_line]}.zip'

# Only the isolated, offline worker imports this CPython 3.13 extension.
DRIVER_FILES={
    'amulet/leveldb/__init__.py':'b4a747e01646bb86749fcb4b837aed52e57924d702a477d4069ec6ee482a9748',
    'amulet/leveldb/_version.py':'6abc111b19b44f652b7447b2a13d8322cfe93dae7715ab541d0264e5a99632ce',
    'amulet/leveldb/_leveldb.cp313-win_amd64.pyd':'f7c7fd8fa19a3b8a348b37a34be6c7bc10f01ec617ed7c98a45a1e92383d4738',
    'amulet/leveldb/leveldb_mcpe.dll':'2bba104a2514832fe6f616e7075c07d26629b186667f20a39dde87207872e9b1',
    'amulet_leveldb-2.0.1a0.post250609161055.dist-info/licenses/LICENSE':
        '4f7720088a4cc3924632c8e705cd21abd3015e84514812c5e8989a28450f6846'
}

def package(runtime,output,binary=None,db_libs=None):
    save_tools=json.loads((runtime/'game-target.json').read_bytes())['gameLine']=='26.60'
    if save_tools:
        if not db_libs:
            raise ValueError('26.60 requires --db-libs with amulet-leveldb==2.0.1a0.post250609161055')
        for name,digest in DRIVER_FILES.items():
            if hashlib.sha256((db_libs/name).read_bytes()).hexdigest()!=digest:
                raise ValueError('Invalid save database runtime: '+name)
        for path in ('ports/windows-client/check_world.py','tools/level_dat.py'):
            if (P/path).read_bytes()!=(runtime/path).read_bytes():
                raise ValueError('Outdated world verifier: '+path)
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
        for name in ['collect-diagnostics.py','collect-diagnostics.cmd','check-save.cmd']:archive.write(P/'ports/windows-client'/name,root+name)
        archive.write(P/'docs/LOADING_DIAGNOSTICS.md',root+'LOADING_DIAGNOSTICS.md')
        archive.write(P/'THIRD_PARTY_NOTICES.md',root+'THIRD_PARTY_NOTICES.md')
        archive.write(P/'LICENSE',root+'LICENSE')
        if save_tools:
            archive.write(P/'ports/windows-client/save-tools.cmd',root+'save-tools.cmd')
            prefix=root+'save-tools/'
            for path in ('save_world.py','save_database.py','void_candidates.py'):
                archive.write(P/'tools'/path,prefix+path)
            archive.write(P/'ports/windows-client/LEVELDB-LICENSE.txt',prefix+'LEVELDB-LICENSE.txt')
            for path in DRIVER_FILES:
                archive.write(db_libs/path,prefix+('amulet/leveldb/LICENSE' if path.endswith('/LICENSE') else path))
    return dict(package=str(output),sha256=hashlib.sha256(output.read_bytes()).hexdigest(),runtimeIdentity=bundle['identity'])

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--runtime',type=Path,required=True)
    destination=p.add_mutually_exclusive_group(required=True)
    destination.add_argument('--output',type=Path)
    destination.add_argument('--output-dir',type=Path,help='Name the ZIP using its mod version, platform and exact Minecraft build')
    p.add_argument('--db-libs',type=Path)
    p.add_argument('--binary',type=Path);a=p.parse_args()
    if a.output_dir is not None:
        version=json.loads((P/'ports/windows-client/manifest.json').read_bytes())['version']
        line=json.loads((a.runtime/'game-target.json').read_bytes())['gameLine']
        a.output=a.output_dir/asset_name(version,line)
    print(json.dumps(package(a.runtime,a.output,a.binary,a.db_libs),indent=2))
