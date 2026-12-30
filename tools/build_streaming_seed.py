"""Create an immutable regional recipe, without surveying the whole world."""
import argparse,json,subprocess,sys
from pathlib import Path
from copy import deepcopy
from seed_progress import ProgressReporter
from select_spawn import NativeQuery
from process_guard import run_checked
from forest_profile import TARGETS, enable as enable_forests
P=Path(__file__).resolve().parents[1]

def height_settings(data):
    data["config"].update(seaLevel=100,maxY=511,generatedMaxYExclusive=512,mountainPeakY=480,elevationRevision=2,landscapeRevision=3)
    data["config"]["stoneForest"]["valleyY"]=110

def finish_recipe(data,target_game=None):
    height_settings(data)
    data["config"]["badlandsRegions"]=3
    data["config"]["riverBankSurvey"]=1
    data["config"]["coastalContinuity"]=1
    data["config"]["mountainSnowline"]=1
    data["config"]["mountainEcology"]=1
    data["config"]["regionalPlateaus"]=1
    data["config"].update(landscapeRevision=3,volcanoRevision=5,surfaceMoss=2,villageSpacing=16,lakeBasinsVersion=1,orderedVillages=2)
    data["config"].update(naturalForestRevision=1,mountainErosion=1,cliffTrees=1)
    data["config"].update(glacierCliffSkin=1,snowPlantLayers=1)
    data["config"].update(basinRevision=3,cherryRevision=4,groundFeatureRevision=1,forestReservationRevision=1,lakeJunctionRevision=1)
    data["config"]["cave"].update(raisedCaveHeight=1,highMountainUnderground=1,uplandNetworks=1)
    data["config"]["smallPoolsVersion"]=3
    data["config"]["tallIceSpires"]=True
    data["config"]["glacierEcologyRevision"]=1
    data["config"].update(glacierAltitudeRevision=1,glacierHaloBlocks=512,uplandWaterways=1)
    data["config"].update(waterContainment=2,riverBranches=1,cliffRevision=5,waterfallSources=2,waterfallRevision=1,glacierBodyRevision=1)
    data["config"]["cliffs"].update(grid=256,chance=.24,minHeight=175,maxHeight=410,minSlope=.8,maxShift=160,front=256,halfLength=64)
    data['regionalGeneration']=dict(algorithm='regional-drainage-v3',coreBlocks=2048,haloBlocks=512,
                                    samplePitch=64,worldBounds=None,boundsMode='infinite',persistentPlans=True)
    data['rivers']=dict(algorithm='regional-drainage-v3',cutBanks=10,naturalBankSlope=1,sectionProfiles=1,
                        treeSubstrates=True,mainstems=[],segments=[],routes=[])
    data['seedManifest'].update(ready=True,riversReady=True,generationMode='regional-on-demand',
                                completeSeedBake=False)
    if target_game in ("26.51", "26.60"):
        data["config"]["structureLandscapeRevision"] = 1
    if target_game is not None:enable_forests(data,target_game)

def first_habitat(candidates, query):
    offsets=[(0,0),(-320,0),(320,0),(0,-320),(0,320),(-224,-224),(224,-224),(-224,224),(224,224)]
    def usable(r):
        return 108<=r['height']<=300 and not r['lake'] and not r['stone'] and not r['volcanic']
    for x,z in candidates:
        # Same order and seven-of-nine test. A rejected centre can never win.
        if not usable(query([[x+32768,z+32768]])[0]):
            continue
        others=query([[x+dx+32768,z+dz+32768] for dx,dz in offsets[1:]])
        if sum(map(usable,others))>=6:
            return [x,z]
    return None

def build(seed,output,status=None,native_tool=None,target_game="26.20"):
    if str(int(seed))!=seed or not -(1<<63)<=int(seed)<(1<<63):raise ValueError('Signed 64-bit seed required')
    output=Path(output);output.parent.mkdir(parents=True,exist_ok=True)
    progress=ProgressReporter(status);progress.stage(0,.65,'正在建立种子与区域生成规则')
    run_checked(['node',str(P/'tools/seed/build.mjs'),seed,str(P/'data/seed-template.json'),str(output)],timeout=120,stage="seed recipe")
    data=json.loads(output.read_bytes());height_settings(data);candidates=data['seedManifest'].pop('giantCandidates')
    # Only sparse seed landmarks are resolved here, preserving the existing
    # special-forest selection policy. No desert, lake or river survey runs.
    sample=deepcopy(data);sample['config']['regionalTerrain']['enabled']=False
    scratch=output.with_suffix('.landmark.json');scratch.write_text(json.dumps(sample,separators=(',',':')),'utf-8')
    progress.update('正在核验森林位置',.35)
    with NativeQuery(native_tool or P/'build/windows/x64/release/native-worldgen-check.exe',
                     scratch,total_timeout=300) as worker:
        chosen=first_habitat(candidates,worker)
    data['seedManifest']['forestHabitatFound']=chosen is not None
    chosen=chosen or candidates[0];data['config']['giantForest'].update(centerX=chosen[0],centerZ=chosen[1])
    finish_recipe(data,target_game)
    output.write_text(json.dumps(data,separators=(',',':')),'utf-8');scratch.unlink()
    progress.update('区域生成规则已准备',1.)
    return dict(seed=seed,generationMode='regional-on-demand',wholeWorldSamples=0)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--seed',required=True);p.add_argument('--output',required=True,type=Path);p.add_argument('--status',type=Path);p.add_argument('--target-game',choices=tuple(TARGETS),default='26.20');a=p.parse_args()
    print(json.dumps(build(a.seed,a.output,a.status,target_game=a.target_game)))
