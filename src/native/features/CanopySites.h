#pragma once
#include "ForestHabitat.h"
#include "TreeGround.h"
#include <tuple>

namespace nativegen {
struct CanopyForestRegression;
}
namespace nativegen::features {

struct CanopyTree {
    int x = 0, z = 0, ground = 0, height = 0, radius = 0, biome = 0, door = 0, holeHeight = 0;
    double phase = 0;
    bool hollow = false, lamp = false, heart = false;
    double doorAngle = 0;
};

struct CanopyOptions {
    bool enabled, natural;
    int height;
};

// The worker owns both caches. Reservations are deliberately checked by local()
// after candidate lookup, so a cached tree cannot retain a placement decision.
class CanopySites {
    uint32_t const seed;
    Cache<uint64_t, CanopyTree> trees{2048};
    Cache<uint64_t, int> groundNodes{4096};
    friend struct CanopySitesRegression;
    friend struct nativegen::CanopyForestRegression;

  public:
    static constexpr int Grid = 32, Reach = 29;
    explicit CanopySites(uint32_t terrainSeed) : seed(terrainSeed) {}

    template <class BaseHeight> double roof(int x, int z, BaseHeight &&baseHeight) {
        int gx = int(std::floor(x / 32.)), gz = int(std::floor(z / 32.));
        auto node = [&](int X, int Z) {
            return groundNodes.get(key2(X, Z), [&] { return baseHeight(X * 32, Z * 32); });
        };
        double u = smooth(0, 1, x / 32. - gx), v = smooth(0, 1, z / 32. - gz);
        return (node(gx, gz) * (1 - u) + node(gx + 1, gz) * u) * (1 - v) +
               (node(gx, gz + 1) * (1 - u) + node(gx + 1, gz + 1) * u) * v + 45. +
               2. * std::sin(x / 73. + z / 111.);
    }

    template <class Query> CanopyTree tree(int gx, int gz, CanopyOptions options, Query const &query) {
        return trees.get(key2(gx, gz), [&] {
            CanopyTree a;
            if (!options.enabled)
                return a;
            auto r = [&](int salt) { return hash01(gx, gz, seed ^ (89200 + salt)); };
            a.x = gx * Grid + 10 + int(r(1) * 12);
            a.z = gz * Grid + 10 + int(r(2) * 12);
            if (options.natural) {
                auto point = [&](int X, int Z) {
                    return std::pair{X * Grid + int(hash01(X, Z, seed ^ 89201) * 32),
                                     Z * Grid + int(hash01(X, Z, seed ^ 89202) * 32)};
                };
                auto [x, z] = point(gx, gz);
                a.x = x;
                a.z = z;
                for (int Z = gz - 1; Z <= gz + 1; ++Z)
                    for (int X = gx - 1; X <= gx + 1; ++X) {
                        if (X == gx && Z == gz)
                            continue;
                        auto [nx, nz] = point(X, Z);
                        if ((nx - x) * (nx - x) + (nz - z) * (nz - z) < 20 * 20 &&
                            std::tuple{hash01(X, Z, seed ^ 89211), X, Z} < std::tuple{r(11), gx, gz})
                            return CanopyTree{};
                    }
            }
            auto surface = query.surface(a.x, a.z);
            if ((surface.biome != forest_capabilities::Dark && surface.biome != forest_capabilities::Pale) ||
                !forestLandHabitat(surface) || !query.plantingGround(surface, a.x, a.z) ||
                !query.plantKept(surface, a.x, a.z) || query.structureBlocked(a.x, a.z) ||
                r(3) > query.ecologyWeight(surface))
                return CanopyTree{};
            a.radius = 5 + int(r(4) * 3);
            a.ground = surface.height;
            a.biome = surface.biome;
            a.height =
                roundJS(roof(a.x, a.z, [&](int x, int z) { return query.baseHeight(x, z); })) - a.ground;
            if (a.height < 40 || a.height > 50 || a.ground + a.height > options.height - 67)
                return CanopyTree{};
            int low = surface.height, high = surface.height;
            for (auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                auto neighbour = query.surface(a.x + dx * (a.radius + 2), a.z + dz * (a.radius + 2));
                if (!forestLandHabitat(neighbour) || neighbour.biome != a.biome)
                    return CanopyTree{};
                low = std::min(low, neighbour.height);
                high = std::max(high, neighbour.height);
            }
            if (high - low > 9)
                return CanopyTree{};
            a.phase = r(5) * 6.283185307;
            a.door = int(r(6) * 4);
            a.holeHeight = 9 + int(r(7) * 4);
            a.doorAngle = r(6) * 6.283185307;
            a.hollow = r(8) < .35;
            a.lamp = a.hollow && r(9) < .66;
            a.heart = a.hollow && a.biome == forest_capabilities::Pale && r(10) < .11;
            return a;
        });
    }

    template <class Query, class Reservations>
    std::vector<CanopyTree> local(int x0, int z0, int size, CanopyOptions options, Query const &query,
                                  Reservations const &reservations) {
        std::vector<CanopyTree> result;
        if (!options.enabled)
            return result;
        for (int z = int(std::floor((z0 - Reach) / 32.)); z <= int(std::floor((z0 + size + Reach) / 32.));
             ++z)
            for (int x = int(std::floor((x0 - Reach) / 32.)); x <= int(std::floor((x0 + size + Reach) / 32.));
                 ++x) {
                auto candidate = tree(x, z, options, query);
                bool reserved =
                    reservations.intersects(candidate.x, candidate.z, int(std::ceil(candidate.radius * 1.5)));
                if (candidate.height && !reserved)
                    result.push_back(candidate);
            }
        return result;
    }
};

// A synchronous query borrows the Field and its existing soil cache directly.
// The caller supplies only the legacy-structure veto; native reservations are
// passed separately to local() and the writer.
template <class Terrain, class StructureBlocked> class CanopyTerrainView {
    Terrain &terrain;
    TreeGround &ground;
    TreeGroundOptions options;
    StructureBlocked const &blocked;
    struct Unreserved {
        bool contains(int, int) const {
            return false;
        }
    };

  public:
    CanopyTerrainView(Terrain &terrain, TreeGround &ground, TreeGroundOptions options,
                      StructureBlocked const &blocked)
        : terrain(terrain), ground(ground), options(options), blocked(blocked) {}
    Surface surface(int x, int z) const {
        return terrain.surface(x, z, false);
    }
    int baseHeight(int x, int z) const {
        return terrain.base(x, z).height;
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
    double ecologyWeight(Surface const &surface) const {
        return terrain.ecologyTreeWeight(surface);
    }
};
} // namespace nativegen::features
