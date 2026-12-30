#include "../ports/windows-client/HeightSelection.h"
#include <cassert>
#include <iostream>
using J=nlohmann::json;
namespace fs=std::filesystem;
int main() {
    using client::startup::persistHeightSelection;
    auto root=fs::absolute("height-selection-fixture");
    if (!fs::create_directory(root)) return 2;
    auto put=[&](fs::path name,J const &j){
        fs::create_directories((root/name).parent_path());
        std::ofstream(root/name)<<j.dump();
    };
    J marker={{"host","windows-client"},{"worldSeed","1"},{"sha256","test"},{"buildMaxYExclusive",512}};
    put("karma-worldgen.json",marker);
    put("karma/active-world.json",marker);
    put("karma/native/native-input.json",J::object());
    auto uuid="734125c0-ae21-4c1f-86ab-9568a521ebc0";
    J pack={{"folder","shan-hai-build-height"},{"uuid",uuid},{"version",{0,1,16}}};
    marker["buildHeightPack"]=pack;
    put("karma/terrain.json",marker);
    put("behavior_packs/shan-hai-build-height/manifest.json",{{"header",pack}});
    put("behavior_packs/shan-hai-build-height/dimensions/overworld.json",J::parse(R"({"minecraft:dimension":{"description":{"identifier":"minecraft:overworld"},"components":{"minecraft:dimension_bounds":{"min":-64,"max":512},"minecraft:generation":{"generator_type":"void"}}}})"));
    auto file="world_behavior_packs.json";
    auto read=[&]{return client::creation::readCreationJson(root/file);};
    for (J list : {J::array(),J::parse(R"([{"pack_id":"a","version":[1,2,3]},{"pack_id":"b","version":[1,0,0]}])")}) {
        put(file,list);
        assert(persistHeightSelection(root));
        list.push_back({{"pack_id",uuid},{"version",{0,1,16}}});
        assert(read()==list && !persistHeightSelection(root));
        list.back()["version"]={0,0,1};
        put(file,list);
        try {persistHeightSelection(root);return 3;} catch(std::exception const&) {}
        assert(read()==list);
    }
    fs::remove_all(root);
    std::cout<<"Height selection recovery, add-on order, idempotence and conflict tests passed\n";
}
