#pragma once
#include "ForestTypes.h"
#include "ForestHabitat.h"
#include "TreeGround.h"

namespace nativegen {
struct ForestEcologyTest;
}
namespace nativegen::features {
struct SpecialForestOptions {
    bool enabled, basinMangroves, canopy, branchingCherry, dappled;
    int height;
};

inline bool specialForestHabitat(Surface const &s, bool basinMangroves) {
    if (s.biome == forest_capabilities::Mangrove && basinMangroves)
        return s.closedBasin && s.basinWeight > .75 && s.water > s.height && s.water - s.height <= 6 &&
               s.basinWater == s.water && s.river == 0 && s.mainRiver < .20 && s.lava < s.height &&
               s.stone < .01 && s.barren < .01;
    if (s.biome == forest_capabilities::Mangrove)
        return !s.lake && s.river == 0 && s.mainRiver < .20 && s.water <= s.seaLevel &&
               s.height >= s.seaLevel - 4 && s.height <= s.seaLevel + 6 && s.lava < s.height &&
               s.stone < .01 && s.barren < .01;
    return features::forestLandHabitat(s);
}

// Two independent worker FIFOs retain rejected as well as accepted candidates.
// Native reservations remain live in the model selection and voxel writer.
class SpecialForestSites {
    uint32_t const seed;
    Cache<uint64_t, ForestTree> ordinaryTrees{2048};
    Cache<uint64_t, ForestTree> mangroveTrees{2048};
    friend struct nativegen::ForestEcologyTest;

  public:
    static constexpr int Grid = 12, Halo = 18, MangroveGrid = 8;
    explicit SpecialForestSites(uint32_t terrainSeed) : seed(terrainSeed) {}

    // Historical direct candidate queries are not gated by options.enabled.
    // Only the local selection/writer applies the forest-ecology switch.
    template <class Query>
    ForestTree candidate(int gx, int gz, bool denseMangrove, SpecialForestOptions options,
                         Query const &query) {
        return (denseMangrove ? mangroveTrees : ordinaryTrees).get(key2(gx, gz), [&] {
            ForestTree a;
            auto r = [&](int salt) { return hash01(gx, gz, seed ^ (88100 + salt)); };
            int grid = denseMangrove ? MangroveGrid : Grid;
            a.x = gx * grid + (denseMangrove ? 2 : 3) + int(r(1) * (denseMangrove ? 4 : 6));
            a.z = gz * grid + (denseMangrove ? 2 : 3) + int(r(2) * (denseMangrove ? 4 : 6));
            // This independent rejection precedes any neighbour terrain request.
            if (r(3) > (denseMangrove ? .90 : .78))
                return a;
            if (denseMangrove && !query.mangroveBasinAt(a.x, a.z))
                return a;
            auto s = query.surface(a.x, a.z, false);
            if (denseMangrove && s.biome != forest_capabilities::Mangrove)
                return a;
            if (s.biome == forest_capabilities::Mangrove) {
                if (options.basinMangroves != denseMangrove)
                    return a;
                if (!specialForestHabitat(s, options.basinMangroves) || !query.plantKept(s, a.x, a.z) ||
                    r(3) > (denseMangrove ? .90 : .60) * query.ecologyWeight(s) ||
                    query.structureBlocked(a.x, a.z))
                    return a;
                a.biome = s.biome;
                a.width = 1;
                a.ground = s.height;
                a.feet.fill(s.height);
                a.angle = r(7) * 6.283185307;
                int low = s.height, high = s.height;
                for (int k = 0; k < 4; ++k) {
                    double angle = a.angle + k * 1.570796327;
                    int x = a.x + roundJS(std::cos(angle) * 4), z = a.z + roundJS(std::sin(angle) * 4);
                    auto b = query.surface(x, z, true);
                    if (denseMangrove) {
                        if (b.biome != forest_capabilities::Mangrove ||
                            !specialForestHabitat(b, options.basinMangroves) || b.water != s.water || b.rock)
                            return ForestTree{};
                    } else if (b.height < s.seaLevel - 4 || b.height > s.seaLevel + 6 ||
                               b.water > s.seaLevel || b.river > 0 || b.mainRiver > .20 || b.desert > .05 ||
                               b.badlands || b.aridType || b.closedBasin || b.lake || b.stone > .01 ||
                               b.rock || b.lava >= b.height || b.barren > .01)
                        return ForestTree{};
                    int soil = query.material(b, x, b.height, z);
                    if (soil != 85 && soil != 3 && soil != 4 && soil != 5 && soil != 20 && soil != 42)
                        return ForestTree{};
                    a.rootFeet[k] = {x, b.height, z};
                    low = std::min(low, b.height);
                    high = std::max(high, b.height);
                }
                if (high - low > 4)
                    return ForestTree{};
                a.stemBottom = std::max((denseMangrove ? s.water + 2 : s.seaLevel + 3), high + 3);
                a.height = a.stemBottom - a.ground + 9 + int(r(5) * 8);
                a.crown = (denseMangrove ? 4.5 : 3.5) + r(6) * 1.5;
                return a;
            }
            if (!specialForestHabitat(s, options.basinMangroves) || !query.plantKept(s, a.x, a.z) ||
                !query.plantingGround(s, a.x, a.z) || r(3) > .78 * query.ecologyWeight(s) ||
                query.structureBlocked(a.x, a.z))
                return a;
            a.biome = s.biome;
            a.width =
                (a.biome == forest_capabilities::Cherry || a.biome == forest_capabilities::Dappled) ? 1 : 2;
            a.ground = s.height;
            if (options.canopy) {
                if (a.biome == forest_capabilities::Dark || a.biome == forest_capabilities::Pale)
                    return ForestTree{};
                if (a.biome == forest_capabilities::Cherry) {
                    auto grove = query.centralCherryGrove(a.x, a.z);
                    if (grove.valid && std::hypot(a.x - grove.x, a.z - grove.z) < grove.trunkRadius + 14)
                        return ForestTree{};
                }
            }
            int lo = s.height, hi = s.height;
            for (int z = 0; z < 2; ++z)
                for (int x = 0; x < 2; ++x) {
                    auto b = query.surface(a.x + x, a.z + z, false);
                    if (b.biome != a.biome || !query.plantingGround(b, a.x + x, a.z + z))
                        return ForestTree{};
                    a.feet[z * 2 + x] = b.height;
                    lo = std::min(lo, b.height);
                    hi = std::max(hi, b.height);
                }
            for (auto [dx, dz] : {std::pair{-3, 0}, {4, 0}, {0, -3}, {0, 4}}) {
                auto b = query.surface(a.x + dx, a.z + dz, false);
                if (!specialForestHabitat(b, options.basinMangroves) ||
                    !query.plantingGround(b, a.x + dx, a.z + dz))
                    return ForestTree{};
                lo = std::min(lo, b.height);
                hi = std::max(hi, b.height);
            }
            if (hi - lo > 5)
                return ForestTree{};
            a.ground = *std::max_element(a.feet.begin(), a.feet.end());
            a.exceptional = r(4) < .045 && hi - lo <= 2 && s.height < 270 && s.H > .62;
            a.height = (a.biome == forest_capabilities::Cherry ? 8 : 12) +
                       int(r(5) * (a.biome == forest_capabilities::Cherry ? 6 : 10)) +
                       (a.exceptional ? 8 : 0);
            if (a.biome == forest_capabilities::Cherry && options.branchingCherry)
                a.height += 7 + int(r(12) * 4);
            a.height = std::min(a.height, options.height - 68 - a.ground);
            if (a.height < (a.biome == forest_capabilities::Cherry ? 8 : 10))
                return ForestTree{};
            a.crown = 3.5 + r(6) * 1.7 + (a.exceptional ? 1.2 : 0);
            a.angle = r(7) * 6.283185307;
            a.heart = a.biome == forest_capabilities::Pale && r(8) < .10;
            if (a.biome == forest_capabilities::Dappled) {
                if (!options.dappled)
                    return ForestTree{};
                // Colour belongs to a coherent stand, rather than an independent tree roll.
                double stand = query.forestNoise(a.x / 185. + 37, a.z / 185. - 53);
                a.leafColor = stand < -.10 ? 0 : stand > .12 ? 2 : 1;
                a.height = 15 + int(r(5) * 11) + (a.exceptional ? 7 : 0);
                a.crown = 2.1 + r(6) * 1.1;
                if (r(9) < .08) {
                    int length = 6 + int(r(10) * 4), axis = r(11) < .5 ? 0 : 1;
                    bool supported = true;
                    for (int n = 0; n < length; ++n) {
                        int x = a.x + (axis == 0 ? n : 0), z = a.z + (axis == 1 ? n : 0);
                        auto b = query.surface(x, z, false);
                        if (b.biome != a.biome || b.height != a.feet[0] || !query.plantingGround(b, x, z)) {
                            supported = false;
                            break;
                        }
                    }
                    if (supported) {
                        a.fallenLength = length;
                        a.fallenAxis = axis;
                        a.ground = a.feet[0];
                        a.height = 2;
                    }
                }
            }
            return a;
        });
    }
};

struct ForestCherryExclusion {
    bool valid;
    int x, z, trunkRadius;
};

// Borrow these inputs only for the synchronous query. The legacy structure
// veto returns one bool; the planner never retains a caller or Engine pointer.
template <class Terrain, class Noise, class StructureBlocked> class SpecialForestTerrainView {
    Terrain &terrain;
    TreeGround &ground;
    TreeGroundOptions options;
    Noise const &standNoise;
    StructureBlocked const &blocked;
    struct Unreserved {
        bool contains(int, int) const {
            return false;
        }
    };

  public:
    SpecialForestTerrainView(Terrain &terrain, TreeGround &ground, TreeGroundOptions options,
                             Noise const &noise, StructureBlocked const &blocked)
        : terrain(terrain), ground(ground), options(options), standNoise(noise), blocked(blocked) {}
    Surface surface(int x, int z, bool rock = false) const {
        return terrain.surface(x, z, rock);
    }
    int material(Surface const &surface, int x, int y, int z) const {
        return terrain.material(surface, x, y, z);
    }
    bool mangroveBasinAt(int x, int z) const {
        return terrain.mangroveBasinAt(x, z);
    }
    bool mangroveBasinArea(int x, int z, int size) const {
        return terrain.mangroveBasinArea(x, z, size);
    }
    ForestCherryExclusion centralCherryGrove(int x, int z) const {
        auto grove = terrain.centralCherryGrove(x, z);
        return {grove.valid, grove.x, grove.z, grove.trunkRadius};
    }
    double ecologyWeight(Surface const &surface) const {
        return terrain.ecologyTreeWeight(surface);
    }
    bool plantingGround(Surface const &surface, int x, int z) const {
        Unreserved reservations;
        return ground.allowed(surface, x, z, false, options, TreeGroundView{terrain, reservations});
    }
    bool plantKept(Surface const &surface, int x, int z) const {
        return glacierVegetationKept(surface, x, z, options.terrainSeed);
    }
    bool structureBlocked(int x, int z) const {
        return blocked(x, z);
    }
    double forestNoise(double x, double z) const {
        return standNoise.at(x, z);
    }
};
} // namespace nativegen::features
