#include "rules/OrderedVillage.h"
#include "rules/StructureFinish.h"
#include "rules/FrozenGround.h"
#include <iostream>

namespace {
using namespace worldgen_rules;
struct Surface {
    int biome=12, climateBiome=-1, height=144, water=-64, lake=0;
    double snowCover=0, river=0, volcanic=0, stone=0, iceHabitat=0;
};
void check(bool value, char const* message) {
    if (!value) throw std::runtime_error(message);
}
void templateClimate() {
    for (int parent : {5,6,7,8,10,11,12,13}) {
        Surface raw; raw.biome=parent; raw.snowCover=.70;
        check(structureClimateBiome(raw,true)==parent, "threshold or warm identity changed");
        raw.snowCover=.701;
        check(structureClimateBiome(raw,false)==parent && structureClimateBiome(raw,true)==5, "snow template identity");
    }
    Surface raw;raw.snowCover=1;
    for (auto [parent,climate] : {std::pair{60,63}, {8,64}}) {
        raw.biome=parent;raw.climateBiome=climate;
        check(structureClimateBiome(raw,true)==climate && structureClimateBiome(raw,false)==parent,
              "distinct climate family lost");
    }
    raw={};raw.snowCover=1;
    auto sample=[&](int,int){auto s=raw;s.biome=structureClimateBiome(s,true);return s;};
    auto village=villageTemplateBiome({3,-2},sample);
    check(village && *village==5 && villageStyle(*village)==0 && scatteredName(*village)=="igloo",
          "native village or scattered family uses warm stock");
    raw.iceHabitat=.5;
    check(!villageTemplateBiome({3,-2},sample) && !scatteredCenterAllowed(sample(0,0)),
          "structures on solid glacier body");
    raw.iceHabitat=0;raw.water=144;
    check(!villageTemplateBiome({3,-2},sample), "submerged village");
}
void siting() {
    auto candidates=[](int x,int z){return ChunkPosition{1000*x,1000*z};};
    auto valley=[](int x,int z){Surface s;if(std::abs(x)>75||std::abs(z)>75)s.river=1;return s;};
    check(!villageTownOwner({0,0},42,16,candidates,valley,false) &&
          villageTownOwner({0,0},42,16,candidates,valley,true), "unused outer river belt rejected dry lots");
    int flooded=0;
    auto border=[&](int x,int z){Surface s;
        if(z==-64 && (x==-64 || (flooded>1 && x==0) || (flooded>2 && x==64)))s.river=1;
        return s;
    };
    flooded=2;check(townLandscapeRelief({0,0},border)==0,"bounded border tolerance lost");
    flooded=3;check(townLandscapeRelief({0,0},border)<0,"mostly unsuitable border returned a town");
    auto steep=[](int x,int z){Surface s;if(x==32&&z==0)s.height+=11;return s;};
    check(townLandscapeRelief({0,0},steep)<0,"steep core accepted");
    auto stream=[](int x,int z){Surface s;if(x==0&&z==32)s.river=1;return s;};
    check(townLandscapeRelief({0,0},stream)<0,"stream through village core");
    auto isolatedWet=[](int x,int z){Surface s;s.biome=5;if(x==4&&z==3)s.river=1;return s;};
    check(!planScatteredLayout({{0,0,0},{9,8,9}},5,isolatedWet,true).accepted,
          "expanded slope bypassed complete water check");
    int relief=4;
    auto frozen=[&](int x,int){Surface s;s.biome=5;s.height+=x?relief:0;return s;};
    StructureBox box{{0,0,0},{8,8,8}};
    check(!planScatteredLayout(box,5,frozen,false).accepted && planScatteredLayout(box,5,frozen,true).accepted,
          "one-block slope allowance missing");
    relief=5;check(!planScatteredLayout(box,5,frozen,true).accepted,"unstable scattered floor accepted");
}
void snowAfterWrites() {
    for(int revision : {0,1}) {
        std::map<std::array<int,3>,std::string_view> cells;
        std::vector<std::string_view> supports={"minecraft:lava","minecraft:flowing_lava","minecraft:air",
            "minecraft:magma","minecraft:water","minecraft:flowing_water","minecraft:packed_ice","minecraft:grass_block"};
        for(int i=0;i<int(supports.size());++i){
            cells[{i,510,0}]=supports[i];cells[{i,511,0}]="minecraft:snow_layer";
            cells[{i,127,0}]=supports[i];cells[{i,128,0}]="minecraft:snow_layer";
        }
        auto name=[&](StructurePoint p){auto it=cells.find({p.x,p.y,p.z});
            return it==cells.end()?std::string_view("minecraft:stone"):it->second;};
        auto clear=[&](StructurePoint p){cells[{p.x,p.y,p.z}]="minecraft:air";};
        // Model a permissive native survival answer after a no-update structure write.
        for(int y : {128,511}) {
            auto n=clearUnsupportedStructurePlants({0,0},y,y,name,[](auto){return true;},clear,511,revision);
            check(n==(revision?6u:0u),"snow cleanup count or top height");
            for(int i=0;i<int(supports.size());++i) {
                bool expectSnow=!revision||i>=6;
                check((name({i,y,0})=="minecraft:snow_layer")==expectSnow,"hot or supported snow incorrect");
            }
        }
    }
    check(coveredStructurePlant("minecraft:short_grass") && !coveredStructurePlant("minecraft:water") &&
          !coveredStructurePlant("minecraft:stone"), "secondary cleanup would affect unrelated state");
}
}
int main(){
    try{templateClimate();siting();snowAfterWrites();std::cout<<"structure climate, bounded settlement siting and snow support passed\n";}
    catch(std::exception const&e){std::cerr<<e.what()<<'\n';return 1;}
}
