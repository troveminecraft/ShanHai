#include "PaletteContract.h"
#include "ChunkCodec.h"
#include <iostream>
int main() {
    using namespace terrain_runtime;
    try {
        validatePaletteContract(paletteContract());
        auto current = paletteContract();
        current["version"] = "karma-terrain-2.216.0-native-agent-a";
        current["palette"].erase(current["palette"].begin() + 179, current["palette"].end());
        current["biomeNames"].erase(current["biomeNames"].begin() + 58, current["biomeNames"].end());
        validatePaletteContract(current);
        auto reject = [](auto const &data) {
            try {
                validatePaletteContract(data);
            } catch (std::exception const &) {
                return;
            }
            throw std::runtime_error("Changed numeric terrain contract was accepted");
        };
        auto forestTable = [](std::string_view profile, size_t paletteSize, size_t biomeCount) {
            auto table = paletteContract();
            table["capabilityProfile"] = profile;
            auto &palette = table.at("palette");
            auto &biomes = table.at("biomeNames");
            palette.erase(palette.begin() + paletteSize, palette.end());
            biomes.erase(biomes.begin() + biomeCount, biomes.end());
            if (profile == forest_capabilities::CommonCanopy)
                for (size_t id = 223; id < 239; ++id)
                    palette[id] = "air";
            return table;
        };
        // Each saved profile pins its numeric IDs independently of later additions.
        auto modern = forestTable(forest_capabilities::Modern, 239, 63);
        validatePaletteContract(modern);
        auto forest = forestTable(forest_capabilities::Common, 223, 62);
        forest["version"] = current["version"];
        validatePaletteContract(forest);
        auto commonCanopy = forestTable(forest_capabilities::CommonCanopy, 251, 62);
        validatePaletteContract(commonCanopy);
        auto modernCanopy = forestTable(forest_capabilities::ModernCanopy, 251, 63);
        validatePaletteContract(modernCanopy);
        auto climate = forestTable(forest_capabilities::ModernClimate, 251, 65);
        validatePaletteContract(climate);
        auto mislabeledClimate = climate;
        mislabeledClimate["capabilityProfile"] = forest_capabilities::ModernCanopy;
        reject(mislabeledClimate);
        for (auto oldProfile : {forest_capabilities::Common, forest_capabilities::Modern}) {
            auto mislabeled = modernCanopy;
            mislabeled["capabilityProfile"] = oldProfile;
            reject(mislabeled);
        }
        for (size_t id = 223; id < 239; ++id) {
            auto unsupportedSlot = commonCanopy;
            unsupportedSlot["palette"][id] = modernCanopy.at("palette")[id];
            reject(unsupportedSlot);
        }
        // These two poplar log slots name the same block with different axes.
        std::swap(modern["palette"][224], modern["palette"][225]);
        reject(modern);
        forest_capabilities::requireHost(forest, false);
        forest["capabilityProfile"] = forest_capabilities::Modern;
        bool unsupported = false;
        try {
            forest_capabilities::requireHost(forest, false);
        } catch (...) {
            unsupported = true;
        }
        if (!unsupported)
            throw std::runtime_error("26.20 accepted 26.51-only forest capabilities");
        bool mismatch = false;
        try {
            validatePaletteContract(forest);
        } catch (...) {
            mismatch = true;
        }
        if (!mismatch)
            throw std::runtime_error("Modern forest accepted incomplete table");
        auto previous = paletteContract();
        previous["version"] = "karma-terrain-2.207.0-native-agent-a";
        previous["palette"].erase(previous["palette"].begin() + 178, previous["palette"].end());
        previous["biomeNames"].erase(previous["biomeNames"].begin() + 29, previous["biomeNames"].end());
        validatePaletteContract(previous);
        auto legacy = paletteContract();
        legacy["version"] = "karma-terrain-2.195.0-native-agent-a";
        legacy["palette"].erase(legacy["palette"].begin() + 168, legacy["palette"].end());
        legacy["biomeNames"].erase(legacy["biomeNames"].begin() + 25, legacy["biomeNames"].end());
        validatePaletteContract(legacy);
        legacy["version"] = "karma-terrain-2.196.0-native-agent-a";
        bool truncated = false;
        try {
            validatePaletteContract(legacy);
        } catch (...) {
            truncated = true;
        }
        if (!truncated)
            throw std::runtime_error("New world accepted legacy truncated palette");
        validateColumnRun(0, 384, 167, 168);
        validateColumnRun(383, 1, 0, 168);
        validateColumnRun(319, 65, 1, 168);
        for (auto run :
             {std::array{-1, 1, 0}, std::array{384, 1, 0}, std::array{383, 2, 0}, std::array{0, 384, 168}}) {
            bool rejected = false;
            try {
                validateColumnRun(run[0], run[1], run[2], 168);
            } catch (std::exception const &) {
                rejected = true;
            }
            if (!rejected)
                throw std::runtime_error("Invalid fill run accepted");
        }
        auto data = paletteContract();
        std::swap(data["palette"][8], data["palette"][9]);
        reject(data);
        data = paletteContract();
        data["palette"].erase(0);
        reject(data);
        data = paletteContract();
        std::swap(data["biomeNames"][0], data["biomeNames"][1]);
        reject(data);
        data = paletteContract();
        data["palette"][146] = "snow_layer";
        reject(data);
        // Exercise the real decoder's invalid runs, palette and biome checks.
        std::vector<uint8_t> bytes{75, 87, 50, 0};
        bytes.resize(260);
        for (int i = 0; i < 256; ++i)
            bytes.insert(bytes.end(), {1, 0, 128, 1, 167, 0});
        decodeChunk(bytes, 168, 25);
        for (int mode = 0; mode < 4; ++mode) {
            auto invalid = bytes;
            if (mode == 0)
                invalid[4] = 25;
            if (mode == 1)
                invalid[264] = 168;
            if (mode == 2)
                invalid[262] = 129;
            if (mode == 3)
                invalid.pop_back();
            bool rejected = false;
            try {
                decodeChunk(invalid, 168, 25);
            } catch (std::exception const &) {
                rejected = true;
            }
            if (!rejected)
                throw std::runtime_error("Invalid encoded column accepted");
        }
        std::cout << "palette names/states/order and malformed chunk contracts checked\n";
    } catch (std::exception const &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
