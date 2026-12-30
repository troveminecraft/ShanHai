#pragma once
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <string>

namespace client::startup {
// A stripped marker on a saved TheVoid world must never silently select vanilla.
inline bool managedWorld(std::filesystem::path const &root) {
    namespace fs = std::filesystem;
    if (root.empty())
        return false;
    if (fs::exists(root / "karma-height-pending") || fs::exists(root / "karma-creation-pending"))
        throw std::runtime_error("Unfinished mountains&seas attachment. Restore a complete world backup.");
    if (fs::exists(root / "karma-worldgen.json")) {
        for (auto file : {"karma/active-world.json", "karma/terrain.json", "karma/native/native-input.json"})
            if (!fs::is_regular_file(root / file))
                throw std::runtime_error(std::string("Incomplete mountains&seas world. Missing ") + file);
        return true;
    }
    for (auto file : {"karma/active-world.json", "karma/native/native-input.json", "karma/terrain.json", "karma/save-gate-2660",
                      "behavior_packs/shan-hai-build-height/dimensions/overworld.json"})
        if (fs::exists(root / file))
            throw std::runtime_error("Missing karma-worldgen.json. Refusing to generate void chunks.");
    auto selection = root / "world_behavior_packs.json";
    if (fs::is_regular_file(selection)) {
        std::ifstream input(selection);
        auto list = nlohmann::json::parse(input, nullptr, false, true);
        if (list.is_array())
            for (auto const &entry : list)
                if (entry.is_object() && entry.contains("pack_id") &&
                    entry.at("pack_id") == "734125c0-ae21-4c1f-86ab-9568a521ebc0")
                    throw std::runtime_error("Height pack selected without mountains&seas world data.");
    }
    // Importers may discard all non-native files but leave the locked NBT.
    auto header=root/"level.dat";
    if (fs::is_regular_file(header)) {
        auto size=fs::file_size(header);
        if (size<=16*1024*1024) {
            std::ifstream input(header,std::ios::binary);
            std::string bytes(static_cast<size_t>(size), '\0');
            constexpr char tag[]="\x03\x17\x00" "peakarma:save_gate_2660" "\x01\x00\x00\x00";
            if (input.read(bytes.data(),bytes.size()) &&
                bytes.find(tag,0,sizeof(tag)-1)!=std::string::npos &&
                bytes.find("TheVoid")!=std::string::npos)
                throw std::runtime_error("Protected world missing terrain data. Restore the complete backup.");
        }
    }
    return false;
}
inline void requireSameSeed(std::string const &expected, std::string const &actual) {
    if (expected != actual)
        throw std::runtime_error("Native world seed differs from the validated creation settings");
}
// Check the resource selected by the native pack manager, not merely a file
// beside the world which may never have entered the server pack stack.
inline void requireHeightResource(std::string const &resource, int minY, int maxY) {
    auto definition = nlohmann::json::parse(resource).at("minecraft:dimension");
    auto const &components = definition.at("components");
    if (definition.at("description").at("identifier") != "minecraft:overworld" ||
        components.at("minecraft:dimension_bounds") != nlohmann::json{{"min", minY}, {"max", maxY}} ||
        components.at("minecraft:generation").at("generator_type") != "void")
        throw std::runtime_error("Selected overworld definition disagrees with saved world height");
}
}
