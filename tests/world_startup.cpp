#include "../ports/windows-client/WorldStartup.h"
#include <cassert>
#include <iostream>
using J = nlohmann::json;
int main() {
    namespace fs = std::filesystem;
    auto root = fs::absolute("world-startup-fixture");
    if (!fs::create_directory(root)) return 2;
    using client::startup::managedWorld;
    auto refuses = [&] {
        try { managedWorld(root); } catch (std::runtime_error const &) { return true; }
        return false;
    };
    assert(!managedWorld(root));
    auto selection = root / "world_behavior_packs.json";
    std::ofstream(selection) << R"([{"pack_id":"other"}])";
    assert(!managedWorld(root));
    std::ofstream(selection) << R"([{"pack_id":"734125c0-ae21-4c1f-86ab-9568a521ebc0"}])";
    assert(refuses());
    fs::remove(selection);
    for (auto file : {"karma-height-pending", "karma-creation-pending", "karma/active-world.json",
                      "karma/native/native-input.json", "karma/terrain.json", "karma/save-gate-2660",
                      "behavior_packs/shan-hai-build-height/dimensions/overworld.json"}) {
        auto path = root / file;
        fs::create_directories(path.parent_path());
        std::ofstream(path) << "{}";
        assert(refuses());
        fs::remove(path);
    }
    std::ofstream(root / "level.dat") << "TheVoid";
    assert(!managedWorld(root));
    constexpr char header[]="TheVoid\x03\x17\x00" "peakarma:save_gate_2660" "\x01\x00\x00\x00";
    std::ofstream(root / "level.dat",std::ios::binary).write(header,sizeof(header)-1);
    assert(refuses());
    fs::remove(root / "level.dat");
    std::ofstream(root / "karma-worldgen.json") << "{}";
    for (auto file : {"karma/active-world.json", "karma/terrain.json", "karma/native/native-input.json"}) {
        assert(refuses());
        std::ofstream(root / file) << "{}";
    }
    assert(managedWorld(root));
    fs::remove_all(root);
    J valid = {{"minecraft:dimension",
                {{"description", {{"identifier", "minecraft:overworld"}}},
                 {"components",
                  {{"minecraft:dimension_bounds", {{"min", -64}, {"max", 512}}},
                   {"minecraft:generation", {{"generator_type", "void"}}}}}}}};
    client::startup::requireHeightResource(valid.dump(), -64, 512);
    auto rejected = [&](std::string const &text) {
        try {
            client::startup::requireHeightResource(text, -64, 512);
            return false;
        } catch (std::exception const &) {
            return true;
        }
    };
    assert(rejected(""));
    assert(rejected("{}"));
    for (auto max : {320, 513}) {
        auto bad = valid;
        bad["minecraft:dimension"]["components"]["minecraft:dimension_bounds"]["max"] = max;
        assert(rejected(bad.dump()));
    }
    auto bad = valid;
    bad["minecraft:dimension"]["components"]["minecraft:generation"]["generator_type"] = "overworld";
    assert(rejected(bad.dump()));
    bad = valid;
    bad["minecraft:dimension"]["description"]["identifier"] = "minecraft:nether";
    assert(rejected(bad.dump()));
    for (auto seed : {"0", "-1", "2934997776556350534", "-9223372036854775808", "9223372036854775807"})
        client::startup::requireSameSeed(seed, seed);
    bool mismatch = false;
    try {
        client::startup::requireSameSeed("2934997776556350534", "0");
    } catch (std::runtime_error const &) {
        mismatch = true;
    }
    assert(mismatch);
    std::cout << "Native selected-height resource checks passed\n";
}
