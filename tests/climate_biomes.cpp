#include "BiomeSearch.h"
#include "ForestCapabilities.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>

namespace {
using namespace terrain_runtime;
using J = terrain_kernel::J;
using Surface = terrain_kernel::Surface;
void require(bool ok, char const *message) {
    if (!ok)
        throw std::runtime_error(message);
}
J read(char const *path) {
    J recipe;
    std::ifstream(path) >> recipe;
    return recipe;
}
auto surface(terrain_kernel::Field &field, int x, int z) {
    return field.surface(x + 32768, z + 32768, false);
}

J locate(J const &recipe, terrain_kernel::Field &field, std::shared_ptr<BiomeSearchState> const &cache,
         std::string const &name, int originX, int originZ, int expected) {
    int id = biome_catalog::find(name);
    require(id >= 0, "Cold biome missing from command catalog");
    auto const &entry = biome_catalog::entries().at(id);
    require(biome_catalog::available(entry, 65, true) && !biome_catalog::available(entry, 63, true),
            "Wrong catalog availability for a saved profile");
    require(!biome_catalog::matches(entry, surface(field, originX, originZ), true),
            "Search must begin outside its target");
    auto start = std::chrono::steady_clock::now();
    BiomeSearchJob job(recipe, originX, originZ, {id}, true, {}, true, cache);
    while (!job.done())
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto const &result = job.get();
    if (!result.error.empty())
        throw std::runtime_error(result.error);
    require(result.found.has_value(), "Search missed its nearby cold variant");
    auto hit = *result.found;
    auto sample = surface(field, hit[0], hit[2]);
    require(biome_catalog::matches(entry, sample, true) &&
                nativegen::encodedClimateBiome(sample, true) == expected,
            "Locate returned a different encoded biome");
    return {{"name", name},
            {"origin", {originX, originZ}},
            {"found", {hit[0], hit[1], hit[2]}},
            {"encoded", expected},
            {"samples", result.samples},
            {"seconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()}};
}
}
int main(int argc, char **argv) {
    try {
        if (argc != 4)
            return 2;
        auto previous = read(argv[1]), current = read(argv[2]);
        require(previous.at("seedManifest").at("terrainSeed") == "-1636679354202538064" &&
                    previous.at("seedManifest").at("terrainSeed") ==
                        current.at("seedManifest").at("terrainSeed"),
                "Fixture requires the reported signed world seed");
        require(previous.at("version") == "karma-terrain-2.225.0-native-agent-a" &&
                    current.at("capabilityProfile").get_ref<std::string const &>() ==
                        forest_capabilities::ModernClimate,
                "Wrong climate recipe pair");
        terrain_kernel::Field before(previous), after(current);
        auto oldLake = surface(before, 5570, -4401), newLake = surface(after, 5570, -4401);
        require(oldLake.lakeFrozen && oldLake.water == 134 && newLake.water == oldLake.water,
                "Real lake footprint changed");
        require(newLake.openLowlandLake && !newLake.lakeFrozen &&
                    nativegen::encodedClimateBiome(newLake, true) == 18,
                "Warm inland lake retained frozen climate");
        require(after.material(newLake, 5570 + 32768, newLake.water, -4401 + 32768) == 8,
                "Lake surface material must be water");
        auto oldCherry = surface(before, 2564, -4680), newCherry = surface(after, 2564, -4680);
        require(oldCherry.biome == forest_capabilities::Cherry &&
                    nativegen::encodedClimateBiome(oldCherry, true) == 60,
                "Historical snowy cherry fixture changed");
        require(newCherry.biome == forest_capabilities::Cherry &&
                    newCherry.snowCover >= newCherry.climateSnowThreshold &&
                    nativegen::encodedClimateBiome(newCherry, true) == 63,
                "Snow-covered cherry lost its cold host or trees");
        auto oldPeak = surface(before, 896, -4296), newPeak = surface(after, 896, -4296);
        require(oldPeak.height >= 470 && oldPeak.superGlacier == 0 && newPeak.height == oldPeak.height &&
                    newPeak.superGlacier > .5 && nativegen::encodedClimateBiome(newPeak, true) == 64,
                "Enclosed high peak lost its glacial identity");
        J report = {{"lake", {5570, newLake.water, -4401}},
                    {"cherry", {2564, newCherry.height, -4680}},
                    {"summit", {896, newPeak.height, -4296}}};
        auto cache = std::make_shared<BiomeSearchState>();
        report["searches"] =
            J::array({locate(current, after, cache, "peakarma:snowy_cherry_grove", 2325, -5927, 63),
                      locate(current, after, cache, "peakarma:glacial_high_peaks", 2325, -5927, 64)});
        std::ofstream file(argv[3]);
        file << report.dump(2);
        file.close();
        require(bool(file), "Climate check report could not be written");
        std::cout << "Reported-seed lake, cherry, high summit and both /locate search paths passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
