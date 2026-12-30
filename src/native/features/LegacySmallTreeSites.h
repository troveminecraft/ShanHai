#pragma once
#include "LegacySiteTypes.h"
#include "../../ForestCapabilities.h"
#include "../Noise.h"
#include <span>

namespace nativegen::features {

template <class Terrain, class Noise, class Habitat, class Ground, class Giants> struct LegacySmallTreeView {
    Terrain &terrain;
    Noise const &forestNoise;
    Habitat forestHabitat;
    Ground groundAllowed;
    Giants nearbyGiants;
};

template <class View>
std::vector<SmallTree> selectLegacySmallTrees(int x0, int z0, int size, std::span<Structure const> structures,
                                              uint32_t seed, J const &config, bool largeStoneForest,
                                              View const &view) {
    std::vector<SmallTree> result;
    int firstX = int(std::floor((x0 - 16) / 4.)) * 4;
    int firstZ = int(std::floor((z0 - 16) / 4.)) * 4;
    for (int z = firstZ; z < z0 + size + 16; z += 4) {
        for (int x = firstX; x < x0 + size + 16; x += 4) {
            if (largeStoneForest &&
                std::hypot(x - 32768 - config.at("stoneForest").at("centerX").get<double>(),
                           z - 32768 - config.at("stoneForest").at("centerZ").get<double>()) < 12)
                continue;
            auto surface = view.terrain.surface(x, z, false);
            if (surface.treeD == 0 || forest_capabilities::biome(surface.biome) || surface.kind ||
                surface.e <= .02 || view.forestHabitat(surface) ||
                (surface.treeK != 5 && !view.groundAllowed(surface, x, z)))
                continue;
            if (hash01(x, z, seed) >=
                float(surface.treeD) * 16 * view.terrain.ecologyTreeWeight(surface) *
                    std::max(0., .55 + .9 * view.forestNoise.fbm(x * 9 / 65536., z * 9 / 65536., 2)))
                continue;
            if (std::any_of(structures.begin(), structures.end(), [&](Structure const &site) {
                    return std::abs(x - site.x) < 45 && std::abs(z - site.z) < 45;
                }))
                continue;
            double slope =
                std::hypot(view.terrain.base(x + 1, z).height - view.terrain.base(x - 1, z).height,
                           view.terrain.base(x, z + 1).height - view.terrain.base(x, z - 1).height) /
                2.;
            if (slope > config.at("slope").at("tree").get<double>())
                continue;
            if (std::ranges::any_of(view.nearbyGiants(x, z, 1), [&](auto const &tree) {
                    return std::hypot(x - tree->x, z - tree->z) <= tree->radius + 5;
                }))
                continue;

            double scale = float(.75 + .55 * hash01(x, z, seed ^ 37));
            int type = surface.treeK;
            auto const &models = config.at("treeModels");
            int height = std::max(2, roundJS(models.at("trunkHeights")[type].get<double>() * scale));
            result.push_back({x, z, height, type, models.at("canopyRadii")[type].get<double>() * scale,
                              double(surface.height)});
        }
    }
    return result;
}
}
