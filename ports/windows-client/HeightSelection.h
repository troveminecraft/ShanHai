#pragma once
#include "WorldStartup.h"
#include "NewWorldFiles.h"

namespace client::startup {
// Native startup can save [] after consuming the in-memory new-world pack list.
// Only invoked after a successful native dimension check for this world.
inline bool persistHeightSelection(std::filesystem::path const &root) {
    namespace fs = std::filesystem;
    using J = nlohmann::json;
    using creation::readCreationJson;
    auto selection = root / "world_behavior_packs.json";
    auto pack = root / "behavior_packs" / creation::HeightPackFolder;
    if (!root.is_absolute() || fs::is_symlink(root) || fs::is_symlink(selection) ||
        fs::is_symlink(pack.parent_path()) || fs::is_symlink(pack) || !managedWorld(root))
        throw std::runtime_error("Unsafe height selection path");
    auto marker = readCreationJson(root/"karma-worldgen.json");
    auto meta = readCreationJson(root/"karma/terrain.json");
    if (marker.at("host")!="windows-client" || marker.at("buildMaxYExclusive")!=512 ||
        marker!=readCreationJson(root/"karma/active-world.json") ||
        marker.at("worldSeed")!=meta.at("worldSeed") || marker.at("sha256")!=meta.at("sha256"))
        throw std::runtime_error("Mismatched height profile");
    auto ref=meta.at("buildHeightPack");
    auto header=readCreationJson(pack/"manifest.json").at("header");
    if (ref.at("folder")!=creation::HeightPackFolder ||
        ref.at("uuid")!="734125c0-ae21-4c1f-86ab-9568a521ebc0" ||
        ref.at("uuid")!=header.at("uuid") || ref.at("version")!=header.at("version"))
        throw std::runtime_error("Height pack identity mismatch");
    requireHeightResource(readCreationJson(pack/"dimensions/overworld.json").dump(),-64,512);
    auto before=readCreationJson(selection);
    if (!before.is_array()) throw std::runtime_error("Malformed behavior pack list");
    bool found=false;
    for (auto const &item : before) {
        if (item.at("pack_id")!=ref.at("uuid")) continue;
        if (found || item.at("version")!=ref.at("version"))
            throw std::runtime_error("Conflicting height pack reference");
        found=true;
    }
    if (found) return false;
    auto after=before;
    after.push_back({{"pack_id",ref.at("uuid")},{"version",ref.at("version")}});
    auto staging=root/"karma-selection-staging";
    if (!fs::create_directory(staging)) throw std::runtime_error("Height selection staging busy");
    auto file=staging/"selection.json";
    try {
        std::ofstream output(file,std::ios::binary);
        output << after.dump(2);
        output.close();
        if (!output || readCreationJson(file)!=after || fs::is_symlink(selection) ||
            readCreationJson(selection)!=before)
            throw std::runtime_error("Height selection changed during write");
        fs::rename(file,selection);
    } catch (...) {
        std::error_code ec;
        fs::remove(file,ec);
        fs::remove(staging,ec);
        throw;
    }
    std::error_code ec;
    fs::remove(staging,ec);
    return true;
}
}
