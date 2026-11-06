#pragma once
#include "../rules/BranchingCherry.h"
#include "../rules/NaturalCherry.h"
#include "Field.h"
#include "OreCluster.h"
#include "JungleShapeCache.h"
#include "NativeReservations.h"
#include "../WorldBounds.h"
#include "../rules/HighMountainUnderground.h"
#include "../rules/GlacierCliffSkin.h"
#include "../SnowLayers.h"
#include "../recipe/GenerationProfile.h"
#include "ChunkGeneration.h"
#include "features/SurfaceFinish.h"
#include "features/NaturalCherryWriter.h"
#include "features/VanillaOreWriter.h"
#include "features/UndergroundPockets.h"
#include "features/SurfaceFlora.h"
#include "features/CaveWaterfalls.h"
#include "features/OreExposure.h"
#include "features/TreeGround.h"
#include "features/ForestMushrooms.h"
#include "features/CanopySites.h"
#include "features/JoinedCanopy.h"
#include "features/SpecialForestSites.h"
#include "features/SpecialForestModels.h"
#include "features/SpecialForestWriter.h"
#include "features/BroadleafSites.h"
#include "features/BroadleafGeometry.h"
#include "features/BroadleafWriter.h"
#include "features/BirchWriter.h"
#include "features/ConiferSites.h"
#include "features/ConiferWriter.h"
#include "features/JungleWriter.h"
#include "features/LavaFlows.h"
#include "features/StoneGrotto.h"
#include <optional>
#include "features/LegacyVegetation.h"
#include "features/LegacyStructures.h"
#include <chrono>
#include <unordered_set>
namespace nativegen {
struct CrownTier {double base,top,radius,dx,dz,phase;};
struct Limb {double angle,base,reach,rise;bool bare;};
struct Giant {
 int id=0,x=0,z=0,base=0,h=0,extent=0,footLo=0,footHi=0,shape=0,voxels=0;
 double radius=0,angle=0,lean=0,crownRadius=0,crownBase=0,aspect=1;
 std::vector<CrownTier> tiers;std::vector<Limb> limbs;std::vector<TreeRun> runs;
};
class Engine {
 friend struct ForestEcologyTest;
 friend struct CanopyForestRegression;
 friend struct NaturalLandformsRegression;
 friend struct LandscapeRedoTest;
 friend struct ElevationVariantsTest;
 friend struct IceSpireRegression;
 friend struct GlacierEcologyRegression;
 friend struct IceSnowRegression;
 friend struct UplandTerrainRegression;
 friend struct EngineBoundaryTest; // Offline regression exercises the production passes.
 NativeReservations nativeReservations;
 bool forestDesign=false,sealedFluidsEnabled=false,gradualIceEcotone=false;
 double iceVegetation(Surface const&s)const{return gradualIceEcotone?1-smooth(.06,.60,s.iceHabitat):1.;}
 bool forestTreeKept(int x,int z)const{return features::forestTreeKept(x,z,terrainSeed,forestDesign);}
 // One lottery at the feature anchor; never clip individual tree/shrub voxels.
 bool glacierPlantKept(Surface const&s,int x,int z)const{return features::glacierVegetationKept(s,x,z,terrainSeed);}
 bool nativeReserved(int x,int z)const{return nativeReservations.contains(x,z);}
 J const&C;terrain_recipe::GenerationProfile const profile;uint32_t terrainSeed;std::unique_ptr<Field> ownedField;Field& field;Perlin forestNoise,understoryNoise;
 bool legacyStructures=true;
 bool treeSubstrates=false,glacierEcologyEnabled=false,rootedTreeSoil=false;
 features::TreeGround treeGround;
 bool treeGroundAllowed(Surface const&s,int x,int z,bool reservations=true){
  return treeGround.allowed(s,x,z,reservations,{terrainSeed,gradualIceEcotone,treeSubstrates,rootedTreeSoil},
                            features::TreeGroundView{field,nativeReservations});
 }
 struct Site{int id,x,z;double radius;};std::unordered_map<uint64_t,std::vector<Site>> sites;
 Cache<int,std::shared_ptr<Giant>> giantCache{128};Cache<uint64_t,Structure> structureCache{512};
 static constexpr int Halo=28,Side=2*Halo+1;
 const int Height=field.generationHeight();
 std::vector<uint8_t> scratch=std::vector<uint8_t>(Side*Side*Height);
 std::array<int,Side*Side> ground{};
 double rand(int id,int k)const{return hash01(id,0,terrainSeed^(503+k));}
 Structure structure(int gx,int gz){if(!legacyStructures)return {};return structureCache.get(key2(gx,gz),[&]{Structure out;auto const&q=C.at("structure");if(hash01(gx,gz,terrainSeed^101)>=num(q,"chance"))return out;int x=roundJS((gx+.5+(hash01(gx,gz,terrainSeed^103)-.5)*.6)*num(q,"grid")),z=roundJS((gz+.5+(hash01(gx,gz,terrainSeed^107)-.5)*.6)*num(q,"grid"));if(x<=80||z<=80||x>=65456||z>=65456)return out;auto s=field.surface(x,z,false);if(hash01(gx,gz,terrainSeed^1511)<s.barren||s.desert>.15)return out;int type=-1;if(s.biome==11)type=1;else if(s.biome==13)type=2;else if(s.biome==5)type=3;else if(s.biome==10)type=5;else if(s.kind==3&&s.e>-.42&&s.e<-.02)type=4;else if((s.biome==8||s.biome==12||s.biome==7||s.biome==6)&&!s.kind&&s.e>.03&&s.e<.38)type=0;int span=type==0?40:12,lo=s.height,hi=s.height;for(auto [dx,dz]:{std::pair{-span,0},{span,0},{0,-span},{0,span}}){int h=field.base(x+dx,z+dz).height;lo=std::min(lo,h);hi=std::max(hi,h);}if(type>=0&&(type==4||hi-lo<=span*num(C.at("slope"),"structure")))out={x,z,type,s.e};return out;});}
 std::vector<Structure> structures(int x,int z,int size,int halo=96){std::vector<Structure>out;double grid=num(C.at("structure"),"grid");for(int gz=int(std::floor((z-halo)/grid));gz<=int(std::floor((z+size+halo)/grid));gz++)for(int gx=int(std::floor((x-halo)/grid));gx<=int(std::floor((x+size+halo)/grid));gx++){auto a=structure(gx,gz);if(a.type>=0)out.push_back(a);}return out;}
 bool blocked(int x,int z,bool reservations=true){if(reservations&&nativeReserved(x,z))return true;for(auto const&a:structures(x,z,0))if(std::abs(a.x-x)<80&&std::abs(a.z-z)<80)return true;return false;}
 #include "GiantForest.inc"
 #include "Understory.inc"
 #include "OceanFeatures.inc"
 #include "ForestEdges.inc"
 #include "ConiferEcology.inc"
 #include "PlainsEcology.inc"
 #include "MountainEcology.inc"
 #include "RiparianEcology.inc"
 using OakPoint=features::TreePoint;
 #include "BroadleafForest.inc"
 #include "BirchForest.inc"
 #include "BirchCompanions.inc"
 #include "JungleEcology.inc"
 #include "WetDryEcology.inc"
 #include "SpecialForests.inc"
 #include "CanopyForests.inc"
 #include "LargeBoulders.inc"
 #include "ForestMushrooms.inc"
 #include "DesertEcology.inc"
 #include "UndergroundEcology.inc"
 #include "SurfaceFlora.inc"
 #include "UndergroundPockets.inc"
 #include "SealedFluidCaves.inc"
 std::shared_ptr<features::StoneGrotto const> stoneGrottoPlan;
 bool stoneForestFalls=false;
 features::GrottoColumns const* grottoColumns() const {
  return stoneGrottoPlan ? stoneGrottoPlan->columns() : nullptr;
 }
 #include "SnowRifts.inc"
 #include "IceFractures.inc"
 #include "ClosedIceRifts.inc"
 #include "IceSpires.inc"
 std::vector<terrain_snow::Plant> snowPlants;
 KARMA_NOINLINE void variantSnowCover(int x0,int z0,std::vector<uint16_t>&raw,std::array<Surface,256>const&surfaces){
  features::variantSnowCover(x0,z0,Height,{field.elevationVariantsEnabled(),profile.surface.glacierEcology,profile.surface.snowPlantLayers},fractureNoise,raw,surfaces,snowPlants);
 }
 KARMA_NOINLINE void glacierCliffSkin(int x0,int z0,std::vector<uint16_t>&raw,std::array<Surface,256>const&surfaces){
  features::glacierCliffSkin(x0,z0,Height,profile.surface.glacierCliffSkin,raw,surfaces,[&](int x,int z){return field.surface(x,z);});
 }
 #include "SmallIceSpikes.inc"
 #include "IceFeatures.inc"
 std::optional<features::LavaFlows> lavaFlowPlan;
 #include "LandscapeDetails.inc"
 #include "FinalTerrainOres.inc"
 #include "VanillaOres.inc"
 std::vector<SmallTree> smallTrees(int x0,int z0,int size,std::vector<Structure>const&ss){std::vector<SmallTree>out;for(int z=int(std::floor((z0-16)/4.))*4;z<z0+size+16;z+=4)for(int x=int(std::floor((x0-16)/4.))*4;x<x0+size+16;x+=4){if(profile.terrain.largeStoneForest&&std::hypot(x-32768-num(C.at("stoneForest"),"centerX"),z-32768-num(C.at("stoneForest"),"centerZ"))<12)continue;auto s=field.surface(x,z,false);if(s.treeD==0||forest_capabilities::biome(s.biome)||s.kind||s.e<=.02||coniferHabitat(s)||broadleafHabitat(s)||birchHabitat(s)||jungleHabitat(s)||wetDryHabitat(s)||(s.treeK!=5&&!treeGroundAllowed(s,x,z)))continue;if(hash01(x,z,terrainSeed)>=float(s.treeD)*16*field.ecologyTreeWeight(s)*std::max(0.,.55+.9*forestNoise.fbm(x*9/65536.,z*9/65536.,2)))continue;bool skip=false;for(auto const&a:ss)if(std::abs(x-a.x)<45&&std::abs(z-a.z)<45){skip=true;break;}if(skip)continue;double slope=std::hypot(field.base(x+1,z).height-field.base(x-1,z).height,field.base(x,z+1).height-field.base(x,z-1).height)/2.;if(slope>num(C.at("slope"),"tree"))continue;for(auto const&a:giants(x,z,1))if(std::hypot(x-a->x,z-a->z)<=a->radius+5){skip=true;break;}if(skip)continue;double scale=float(.75+.55*hash01(x,z,terrainSeed^37));int t=s.treeK,h=std::max(2,roundJS(C.at("treeModels").at("trunkHeights")[t].get<double>()*scale));out.push_back({x,z,h,t,C.at("treeModels").at("canopyRadii")[t].get<double>()*scale,double(s.height)});}return out;}
public:
 explicit Engine(J const&data,std::vector<std::array<int,4>> reservations={},bool vegetationOnly=false,Field* sharedField=nullptr,Engine const* vegetationSource=nullptr,std::shared_ptr<JungleShapes> sharedJungles={},features::StoneGrottoCache* sharedGrottos=nullptr):nativeReservations(std::move(reservations)),C(data.at("config")),profile(data),terrainSeed(C.at("seed").get<uint32_t>()),ownedField(sharedField?nullptr:std::make_unique<Field>(data)),field(sharedField?*sharedField:*ownedField),forestNoise(seedHash(terrainSeed,41)),understoryNoise(seedHash(terrainSeed,809)){
  jungleShapes=sharedJungles?std::move(sharedJungles):std::make_shared<JungleShapes>();
  auto const& history=profile.historical;gradualIceEcotone=history.gradualIceEcotone;forestDesign=history.forestDesign;sealedFluidsEnabled=history.sealedFluids;
  if(!vegetationOnly && data.contains("lavaFlows"))
   lavaFlowPlan.emplace(data.at("lavaFlows"), terrainSeed, Height,
       [&](int x,int z){return field.surface(x,z,false);});
  legacyStructures=history.legacyStructures;
  rootedTreeSoil=history.rootedTreeSoil;vanillaOres=history.vanillaOres;finalTerrainOres=history.finalTerrainOres;
  landscapeDetails=history.landscapeDetails;
  if(!vegetationOnly&&landscapeDetails&&!field.streamed())for(auto const&v:field.inspectVolcanoes())detailVolcanoes.push_back({v.at("x"),v.at("z"),v.at("crater"),v.at("outer")});
  oreBoundaryAir=history.oreBoundaryAir;bedrockIceRifts=history.bedrockIceRifts;closedIceRifts=history.closedIceRifts;
  thinSnowRifts=history.thinSnowRifts;snowRifts=history.snowRifts;glacierEcologyEnabled=history.glacierEcology;
  continuousGlacierBodies=history.continuousGlacierBodies;smallIceEnabled=history.smallIce;slantedGlaciers=history.slantedGlaciers;
  refinedGlaciers=history.refinedGlaciers;fracturedGlaciers=history.fracturedGlaciers;
  treeSubstrates=profile.river.treeSubstrates;
  undergroundEcologyEnabled=profile.cave.undergroundEcology;
  caveBiomesEnabled=profile.cave.biomes;
  caveHabitatRefinement=profile.cave.habitatRefinement;
  if(!vegetationOnly){
   stoneForestFalls=profile.cave.stoneForestFalls;
   if(auto it=data.find("stoneForestGrotto");it!=data.end()){
    stoneGrottoPlan=sharedGrottos ? sharedGrottos->get(terrainSeed,Height)
        : std::make_shared<features::StoneGrotto const>(*it,terrainSeed,Height);
   }
  }
  oreProfilesEnabled=profile.cave.oreProfiles;
 // Optional platform adapter: reuse already planned giant anchors without
 // performing global layout work in every lightweight footprint engine.
 if(vegetationOnly){if(vegetationSource){sites=vegetationSource->sites;
  // Shared Fields are already restricted to serial use. Do not share mutable
  // caches across independent workers or mismatched recipes.
  if(&field==&vegetationSource->field&&C==vegetationSource->C)jungleShapes=vegetationSource->jungleShapes;
 }return;}
 auto const&q=C.at("giantForest");double reach=num(q,"outerRadius")+24,cx=32768+num(q,"centerX"),cz=32768+num(q,"centerZ"),grid=num(q,"grid");for(int i=0;i<num(q,"layoutAttempts");i++){double angle=rand(i,1)*6.283185307179586,d=std::sqrt(rand(i,2))*reach,r=num(q,"radiusMin")+rand(i,5)*(num(q,"radiusMax")-num(q,"radiusMin"));int x=int(std::floor(cx+std::cos(angle)*d)),z=int(std::floor(cz+std::sin(angle)*d)),gx=int(std::floor(x/grid)),gz=int(std::floor(z/grid));bool clear=true;for(int dz=-1;dz<=1&&clear;dz++)for(int dx=-1;dx<=1&&clear;dx++){auto it=sites.find(key2(gx+dx,gz+dz));if(it!=sites.end())for(auto const&b:it->second)if(std::hypot(x-b.x,z-b.z)<r+b.radius+num(q,"minGap")){clear=false;break;}}if(clear)sites[key2(gx,gz)].push_back({i,x,z,r});}
 }
 void setSealedFluidDiagnostics(bool enabled){sealedFluidsEnabled=enabled;}
 J inspectFeatureFlags()const{return J{{"forestDesign",forestDesign},{"legacyStructures",legacyStructures},{"vanillaOres",vanillaOres},{"finalTerrainOres",finalTerrainOres},{"glacierEcology",glacierEcologyEnabled},{"sealedFluids",sealedFluidsEnabled}};}
 J inspectSealedFluids(int min,int max){J rows=J::array();if(!sealedFluidsEnabled)return rows;
  for(int gz=int(std::floor((min+32768)/128.));gz<=int(std::floor((max+32768)/128.));++gz)for(int gx=int(std::floor((min+32768)/128.));gx<=int(std::floor((max+32768)/128.));++gx)for(bool lava:{false,true}){
   auto p=sealedFluidPlan(gx,gz,lava);if(p->columns.empty())continue;J columns=J::array();
   for(auto const&c:p->columns)columns.push_back({c.x-32768,c.z-32768,c.lo,c.hi});
   rows.push_back({{"centre",{p->x-32768,p->y,p->z-32768}},{"ground",p->ground},{"fluid",p->fluid},{"columns",columns}});
  }return rows;
 }
 std::array<double,5> forestMs{};
 double surfaceMs=0,columnMs=0,featureMs=0,undergroundMs=0;uint64_t columnNoise=0;
 J inspectForest(bool includeRuns=false,int limit=0,bool footprintsOnly=false) {
  J rows=J::array();std::vector<Site> ordered;for(auto const&[key,list]:sites)ordered.insert(ordered.end(),list.begin(),list.end());
  std::sort(ordered.begin(),ordered.end(),[](auto const&a,auto const&b){return a.id<b.id;});
  for(auto const&site:ordered)if(auto a=giant(site)){
   if(!footprintsOnly)model(*a);int bare=0;for(auto const&b:a->limbs)bare+=b.bare;
   J row={{"id",a->id},{"x",a->x-32768},{"z",a->z-32768},{"base",a->base},{"height",a->h},{"groundRange",a->footHi-a->footLo},{"radius",a->radius},{"crownRadius",a->crownRadius},{"crownBase",a->crownBase},{"shape",a->shape},{"tiers",a->tiers.size()},{"bareLimbs",bare},{"voxels",a->voxels},{"runCount",a->runs.size()}};
   if(includeRuns){row["runs"]=J::array();for(auto const&r:a->runs)row["runs"].push_back({r.x,r.z,r.lo,r.n,r.color});}
   rows.push_back(std::move(row));
   if(limit>0&&int(rows.size())>=limit)break;
  }
  return rows;
 }
 J inspectBroadleaves(int x,int z,int size){J a=J::array();for(auto const&t:broadleaves(x+32768,z+32768,size)){J spine=J::array();for(auto p:oakSpine(t))spine.push_back({p.x-32768,p.y,p.z-32768});a.push_back({{"kept",forestTreeKept(t.x,t.z)},{"x",t.x-32768},{"z",t.z-32768},{"height",t.h},{"ground",t.ground},{"species",t.species},{"spine",spine}});}return a;}
 J inspectConifers(int x,int z,int size){
  J rows=J::array();for(auto const&a:conifers(x+32768,z+32768,size))rows.push_back({{"kept",forestTreeKept(a.x,a.z)},{"x",a.x-32768},{"z",a.z-32768},{"height",a.h},{"ground",a.ground},{"radius",a.radius},{"shape",a.shape}});return rows;
 }
 J inspectBirches(int x,int z,int size){J rows=J::array();for(auto const&t:birches(x+32768,z+32768,size)){J cells=J::array();for(auto const&p:t->cells)cells.push_back({p.x-32768,p.y,p.z-32768,p.block});rows.push_back({{"x",t->x-32768},{"z",t->z-32768},{"height",t->height},{"ground",t->ground},{"cells",cells}});}return rows;}
 J inspectJungles(int x,int z,int size){J rows=J::array();for(auto const&t:jungles(x+32768,z+32768,size)){J cells=J::array();for(auto p:t->cells)cells.push_back({p.x-32768,p.y,p.z-32768,p.block});auto const&a=t->site;J stem=J::array();for(auto v:t->stem)stem.push_back({v[0]-32768,v[1],v[2]-32768,v[3]});rows.push_back({{"x",a.x-32768},{"z",a.z-32768},{"height",a.h},{"ground",a.ground},{"layer",a.layer},{"width",a.width},{"style",a.style},{"primaryBranches",t->primaryBranches},{"secondaryBranches",t->secondaryBranches},{"brokenBranches",t->brokenBranches},{"attachedVines",t->attachedVines},{"epiphytes",t->epiphytes},{"stem",stem},{"cells",cells}});}return rows;}
 J inspectSnowRift(int x,int z){auto r=riftAt(x,z);auto s=field.surface(x+32768,z+32768,false);return J{{"x",x},{"z",z},{"cut",r.cut},{"lip",r.lip},{"glacier",s.glacier},{"super",s.superGlacier},{"ground",s.height},{"interior",closedIceRifts?closedRiftInterior(x,z):0.},{"width",r.width},{"distance",std::isfinite(r.distance)?r.distance:-1.},{"end",r.end},{"protected",bool(s.kind||s.river||s.lake||s.fluvialType||s.water>=s.height)}};}
 J landscapeSites(int lo,int hi){return inspectLandscapeSites(lo,hi);}
 Field& terrain(){return field;}
 J inspectWetDry(int x,int z,int size){J rows=J::array();for(int gz=(z+32768)/16;gz<=(z+32768+size)/16;gz++)for(int gx=(x+32768)/16;gx<=(x+32768+size)/16;gx++){
  auto a=wetDrySite(gx,gz);auto s=field.surface(a.x,a.z);rows.push_back({{"x",a.x-32768},{"z",a.z-32768},{"height",a.h},{"ground",s.height},{"biome",s.biome},{"rock",s.rock},{"blocked",blocked(a.x,a.z)},{"material",field.material(s,a.x,s.height,a.z)},{"accepted",wetDryAccepted(gx,gz,a)}});
 }return rows;}
 J inspectStandEdge(int x,int z){auto s=field.surface(x+32768,z+32768,false);int f=forestFamily(s);return J{{"family",f},{"interior",f?forestInterior(x+32768,z+32768,f):0.}};}
 J inspectBirchOaks(int x,int z,int size){J rows=J::array();for(auto const&t:birchOaks(x+32768,z+32768,size)){J cells=J::array();for(auto const&p:t->cells)cells.push_back({p.x-32768,p.y,p.z-32768,p.block});auto const&a=t->site;rows.push_back({{"x",a.x-32768},{"z",a.z-32768},{"height",a.height},{"ground",a.ground},{"cells",cells}});}return rows;}
 // Native structure reservations need only the existing forest model and its
 // surface substrate. Do not repeat caves, ores, fluids or terrain serialization.
 template<class Put,class Structures,class Trees> void naturalFeatures(int x0,int z0,Put&& put,Structures const& ss,Trees const& ts){
 // Natural small features use their own world anchors and bounded point count.
 int grid=int(num(C.at("natural"),"grid"));for(int gz=int(std::floor((z0-8)/double(grid)));gz<=int(std::floor((z0+24)/double(grid)));gz++)for(int gx=int(std::floor((x0-8)/double(grid)));gx<=int(std::floor((x0+24)/double(grid)));gx++){
 auto r=[&](int k){return hash01(gx,gz,terrainSeed^k);};int x=int(std::floor((gx+.2+r(502)*.6)*grid)),z=int(std::floor((gz+.2+r(503)*.6)*grid));if(profile.terrain.largeStoneForest&&std::hypot(x-32768-num(C.at("stoneForest"),"centerX"),z-32768-num(C.at("stoneForest"),"centerZ"))<12)continue;auto s=field.surface(x,z,false);int h=s.height;if(s.mushroomZone||forest_capabilities::biome(s.biome)||s.badlands||s.iceHabitat>=.10||s.desert>.15||coniferHabitat(s)||broadleafHabitat(s)||birchHabitat(s)||jungleHabitat(s)||wetDryHabitat(s)||r(501)>num(C.at("natural"),"chance")+s.giant*.25||s.stone>.5||s.kind||h<=33||h>Height-72)continue;bool skip=false;for(auto const&a:giants(x,z,1))if(std::hypot(x-a->x,z-a->z)<a->radius+5){skip=true;break;}for(auto const&a:ss)if(std::abs(x-a.x)<48&&std::abs(z-a.z)<48)skip=true;for(auto const&t:ts)if(std::hypot(x-t.x,z-t.z)<7)skip=true;if(skip||nativeReserved(x,z))continue;int kind=r(504)<.4?0:r(504)<.75?1:2;if(kind&&r(1513)>std::pow(1-s.barren,3))continue;
 if(kind&&(s.biome==3||s.biome==4||s.biome==5||s.biome==11||s.biome==14||s.biome==15||s.biome==16))continue;
 if(!kind){double rx=1.3+r(505)*1.6,rz=1.1+r(506)*1.9,phase=r(509)*6.283185307;int lo=h,hi=h;
  for(int dz=-3;dz<=3;dz++)for(int dx=-3;dx<=3;dx++){if(dx*dx/(rx*rx)+dz*dz/(rz*rz)>1.4)continue;auto b=field.surface(x+dx,z+dz,false);if(b.water>b.height||b.lava>b.height){skip=true;break;}lo=std::min(lo,b.height);hi=std::max(hi,b.height);}
  if(skip||hi-lo>3)continue;
  for(int dz=-3;dz<=3;dz++)for(int dx=-3;dx<=3;dx++){
   double angle=std::atan2(double(dz),double(dx)),edge=1+.23*std::sin(3*angle+phase)+.12*std::cos(5*angle-phase),q=(dx*dx/(rx*rx)+dz*dz/(rz*rz))/(edge*edge);if(q>=1)continue;
   auto b=field.surface(x+dx,z+dz,false);int top=roundJS(h+.3+(1.1+r(510)*1.4)*std::sqrt(1-q)+.4*std::sin(dx*1.6+dz+phase));
   for(int y=b.height+1;y<=top;y++)put(x+dx,y,z+dz,2);
  }
 }else if(kind==1){if(!treeGroundAllowed(s,x,z))continue;if(std::abs(field.surface(x+2,z,false).height-field.surface(x-2,z,false).height)>2||std::abs(field.surface(x,z+2,false).height-field.surface(x,z-2,false).height)>2)continue;for(int dz=-2;dz<=2;dz++)for(int dx=-2;dx<=2;dx++)for(int dy=1;dy<=3;dy++)if(dx*dx+dz*dz+(dy-2)*(dy-2)*2<=4.5&&h+dy>field.surface(x+dx,z+dz,false).height)put(x+dx,h+dy,z+dz,11);put(x,h+1,z,10);
 }else{int axis=r(507)<.5?0:1,len=3+int(r(508)*4),lo=1000,hi=-1000;for(int i=0;i<len;i++){int g=field.surface(x+(axis==0?i:0),z+(axis==1?i:0),false).height;lo=std::min(lo,g);hi=std::max(hi,g);}if(hi-lo>1)continue;for(int i=0;i<len;i++)put(x+(axis==0?i:0),hi+1,z+(axis==1?i:0),axis==0?25:26);}
 }
 }
 std::vector<uint16_t> vegetationChunk(int cx,int cz,bool includeGiants=false){
  if(!(field.unbounded()?terrain_bounds::gameContainsChunk(cx,cz):terrain_bounds::containsChunk(cx,cz)))throw std::out_of_range("Native vegetation bounds");
  int x0=32768+cx*16,z0=32768+cz*16;std::array<Surface,256> surfaces;
  std::vector<uint16_t> raw(256*Height);
  for(int z=0;z<16;++z)for(int x=0;x<16;++x){auto s=field.surface(x0+x,z0+z);surfaces[z*16+x]=s;
   if(s.height>=-64&&s.height<=Height-65)raw[(z*16+x)*Height+s.height+64]=field.material(s,x0+x,s.height,z0+z);
  }
 features::LegacyChunkWriter put{x0,z0,Height,raw,surfaces};
 auto ss=structures(x0,z0,16);auto ts=smallTrees(x0,z0,16,ss);auto gs=giants(x0,z0,16);
 auto keepTree=[&](int x,int z){return forestTreeKept(x,z);};
 features::writeSmallTrees(ts,keepTree,put);
 if(includeGiants){
  features::prepareGiantModels(gs,keepTree,[&](Giant& tree){model(tree);});
  features::writeFootprintGiants(gs,keepTree,put);
 }
  naturalFeatures(x0,z0,put,ss,ts);largeBoulderFeatures(x0,z0,raw,surfaces);
  coniferEcology(x0,z0,raw,surfaces,ss,ts);broadleafForest(x0,z0,raw,surfaces);birchForest(x0,z0,raw,surfaces);
  jungleEcology(x0,z0,raw,surfaces);wetDryEcology(x0,z0,raw,surfaces);specialForests(x0,z0,raw,surfaces);cliffSideTrees(x0,z0,raw,surfaces);forestMushrooms(x0,z0,raw,surfaces);surfaceFlora(x0,z0,raw,surfaces,true);return raw;
 }
 void caveWaterfalls(int x0,int z0,std::vector<uint16_t>&raw){
  if(!forestDesign)return;
  auto candidates=field.caveFalls((x0-32768)/16,(z0-32768)/16);
  features::caveWaterfalls(x0,z0,Height,raw,candidates,[&](int x,int y,int z){
   auto s=field.surface(x,z);return field.material(s,x,y,z);
  });
 }
 std::vector<uint8_t> chunk(int cx,int cz){if(!(field.unbounded()?terrain_bounds::gameContainsChunk(cx,cz):terrain_bounds::containsChunk(cx,cz)))throw std::out_of_range("Native chunk bounds");surfaceMs=columnMs=featureMs=0;forestMs.fill(0);columnNoise=0;snowPlants.clear();closedRiftColumns.fill({});if(landscapeDetails&&field.streamed()){detailVolcanoes.clear();for(auto const&v:field.inspectLocalVolcanoes(cx*16,cz*16))detailVolcanoes.push_back({v.at("x"),v.at("z"),v.at("crater"),v.at("outer")});}auto clock=[](){return std::chrono::steady_clock::now();};auto chunkBegin=clock();pipeline::ChunkBuffer buffer(cx,cz,Height);pipeline::Sequence sequence;
  using Stage=pipeline::Stage;int x0=buffer.x0,z0=buffer.z0;auto&raw=buffer.blocks;auto const&surfaces=buffer.surfaces();
  sequence.run<Stage::Columns>([&]{buffer.sampleColumns(field,surfaceMs,columnMs,columnNoise);});
  sequence.run<Stage::GlacierLandform>([&]{
 // Build the glacier landform before plants. Cave decoration still runs at
 // its old post-underground stage, so cave habitats keep their existing order.
 if(glacierEcologyEnabled){bool icy=false;for(auto const&s:surfaces)icy|=s.glacier>.18;
  if(icy){refinedIceSpires(x0,z0,raw,surfaces);smallIceSpikes(x0,z0,raw,surfaces);}}
  });
 features::LegacyChunkWriter put{x0,z0,Height,raw,surfaces};
 auto ss=structures(x0,z0,16);auto ts=smallTrees(x0,z0,16,ss);auto gs=giants(x0,z0,16);
 auto keepTree=[&](int x,int z){return forestTreeKept(x,z);};
  sequence.run<Stage::LegacyFeatures>([&]{
   features::writeSmallTrees(ts,keepTree,put);
   features::writeLegacyStructures(x0,z0,terrainSeed,ss,features::LegacyStructureView{field,[&]{return num(C.at("structure"),"grid");}},put);
   features::prepareGiantModels(gs,keepTree,[&](Giant& tree){model(tree);});
   features::writeTerrainGiants(gs,keepTree,put);
  });
  sequence.run<Stage::NaturalFeatures>([&]{naturalFeatures(x0,z0,put,ss,ts);largeBoulderFeatures(x0,z0,raw,surfaces);});
  sequence.run<Stage::Plains>([&]{plainsEcology(x0,z0,raw,surfaces,ss);});
  sequence.run<Stage::Conifer>([&]{{auto t=clock();coniferEcology(x0,z0,raw,surfaces,ss,ts);forestMs[0]=std::chrono::duration<double,std::milli>(clock()-t).count();}});
  sequence.run<Stage::Broadleaf>([&]{{auto t=clock();broadleafForest(x0,z0,raw,surfaces);forestMs[1]=std::chrono::duration<double,std::milli>(clock()-t).count();}});
  sequence.run<Stage::Birch>([&]{{auto t=clock();birchForest(x0,z0,raw,surfaces);forestMs[2]=std::chrono::duration<double,std::milli>(clock()-t).count();}});
  sequence.run<Stage::Jungle>([&]{{auto t=clock();jungleEcology(x0,z0,raw,surfaces);forestMs[3]=std::chrono::duration<double,std::milli>(clock()-t).count();}});
  sequence.run<Stage::WetDry>([&]{wetDryEcology(x0,z0,raw,surfaces);});
  sequence.run<Stage::SpecialForests>([&]{if(field.forestEcologyEnabled()){auto t=clock();specialForests(x0,z0,raw,surfaces);forestMs[4]=std::chrono::duration<double,std::milli>(clock()-t).count();}});
  sequence.run<Stage::CliffTrees>([&]{cliffSideTrees(x0,z0,raw,surfaces);});
  sequence.run<Stage::Mushrooms>([&]{forestMushrooms(x0,z0,raw,surfaces);});
  sequence.run<Stage::Understory>([&]{understory(x0,z0,raw,surfaces,ss,gs);});
  sequence.run<Stage::Ocean>([&]{oceanFeatures(x0,z0,raw,surfaces);});
  sequence.run<Stage::SealedCaves>([&]{sealedFluidCaves(x0,z0,raw);});
  sequence.run<Stage::Pockets>([&]{smallUndergroundPockets(x0,z0,raw,surfaces);});
  sequence.run<Stage::Underground>([&]{auto undergroundBegin=clock();undergroundEcology(x0,z0,raw,surfaces);undergroundMs=std::chrono::duration<double,std::milli>(clock()-undergroundBegin).count();});
  sequence.run<Stage::Mountain>([&]{mountainEcology(x0,z0,raw,surfaces,ss);});
  sequence.run<Stage::RiparianDesert>([&]{riparianEcology(x0,z0,raw,surfaces,ss);desertEcology(x0,z0,raw,surfaces,ss);});
  sequence.run<Stage::CaveFalls>([&]{caveWaterfalls(x0,z0,raw);});
  sequence.run<Stage::Grotto>([&]{if(stoneGrottoPlan)stoneGrottoPlan->write(cx,cz,raw);});
  sequence.run<Stage::IceFeatures>([&]{iceFeatures(x0,z0,raw,surfaces);});
  sequence.run<Stage::RiftCuts>([&]{cutClosedRifts(raw);});
  sequence.run<Stage::Snow>([&]{snowCover(x0,z0,raw,surfaces);});
  sequence.run<Stage::Landscape>([&]{landscapePass(x0,z0,raw,surfaces);});
  sequence.run<Stage::Flora>([&]{surfaceFlora(x0,z0,raw,surfaces);});
  sequence.run<Stage::Lava>([&]{if(lavaFlowPlan)lavaFlowPlan->write(cx,cz,raw,surfaces);});
  sequence.run<Stage::VariantSnow>([&]{variantSnowCover(x0,z0,raw,surfaces);});
  sequence.run<Stage::FinalOres>([&]{if(finalTerrainOres){cleanupSnowSupports(raw,surfaces);if(oreProfilesEnabled&&undergroundEcologyEnabled){if(vanillaOres)vanillaOreProfiles(x0,z0,raw,surfaces);else oreProfiles(x0,z0,raw,surfaces,oreRockField,oreHabitat);}}});
  sequence.run<Stage::CliffIce>([&]{glacierCliffSkin(x0,z0,raw,surfaces);});
 featureMs=std::chrono::duration<double,std::milli>(clock()-chunkBegin).count()-surfaceMs-columnMs;
  std::vector<uint8_t>out;sequence.run<Stage::Encode>([&]{out=buffer.encode(snowPlants);});sequence.finish();return out;
 }
};
}
