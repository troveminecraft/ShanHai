#pragma once
#include "WetDryTypes.h"
#include "TreeGround.h"

namespace nativegen::features {
template <class Terrain> bool wetDryHabitat(Surface const &s, Terrain const &terrain) {
    return (s.biome == 10 || s.biome == 12) && !s.kind && !s.lake && !s.river && s.giant < .01 &&
           s.stone < .01 && s.barren < .01 && s.cliffLow == -32768 && s.height >= 32 &&
           terrain.ecologyHeight(s) < 180 && terrain.ecologyTreeWeight(s) > 0;
}

// One fixed recipe/seed per worker. The original FIFO stores both accepted
// candidates and rejections; live placement reservations never enter it.
class WetDrySites {
    uint32_t const seed;
    Cache<uint64_t, WetDryTree> candidates{1024};

  public:
    explicit WetDrySites(uint32_t terrainSeed) : seed(terrainSeed) {}
    template <class Query> WetDryTree candidate(int gx, int gz, Query const &query) {
        return candidates.get(key2(gx, gz), [&] {
            WetDryTree a;
            auto r = [&](int salt) { return hash01(gx, gz, seed ^ salt); };
            a.x = gx * 16 + 2 + int(r(15101) * 12);
            a.z = gz * 16 + 2 + int(r(15102) * 12);
            a.priority = r(15103);
            auto s = query.surface(a.x, a.z, false);
            if (!query.habitat(s))
                return a;
            a.swamp = s.biome == 10;
            double patch = clamp(.5 + query.forestNoise(a.x / 93., a.z / 93.), 0., 1.);
            double interior = query.interior(a.x, a.z, a.swamp ? 5 : 6);
            double density = (a.swamp ? .52 + .24 * patch : .18 + .32 * patch) *
                             (.18 + .82 * smooth(.12, .85, interior)) * query.ecologyWeight(s);
            if (s.desert > 0)
                density *= 1 - smooth(.05, .4, s.desert) * (1 - smooth(.2, .7, s.oasis) * .8);
            if (r(15104) > density || query.blocked(a.x, a.z, false))
                return a;
            s = query.surface(a.x, a.z, true);
            if (s.rock || s.water >= s.height || s.lava >= s.height)
                return a;
            if (!query.plantingGround(s, a.x, a.z))
                return a;
            int material = query.material(s, a.x, s.height, a.z);
            if (material != 3 && material != 4 && material != 32 && material != 33 &&
                !(a.swamp && material == 5))
                return a;
            for (auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                auto b = query.surface(a.x + dx, a.z + dz, false);
                if (b.water >= b.height || b.lava >= b.height || std::abs(b.height - s.height) > 1)
                    return a;
            }
            a.g = s.height;
            a.h = a.swamp ? 7 + int(r(15105) * 6 * (.55 + .45 * interior))
                          : 9 + int(r(15105) * 8 * (.55 + .45 * interior));
            a.phase = r(15106) * 6.283185307;
            return a;
        });
    }
    template <class Query> bool accepted(int gx, int gz, WetDryTree const &a, Query const &query) {
        if (!a.h)
            return false;
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dz)
                    continue;
                auto b = candidate(gx + dx, gz + dz, query);
                if (b.h && std::hypot(a.x - b.x, a.z - b.z) < (a.swamp ? 10. : 14.) &&
                    (b.priority < a.priority ||
                     (b.priority == a.priority && std::pair{b.x, b.z} < std::pair{a.x, a.z})))
                    return false;
            }
        return true;
    }
};

// Synchronous borrowing view: no Engine ownership and no callback escapes.
template <class Terrain, class ForestNoise, class UnderstoryNoise, class Blocked, class Interior>
class WetDryTerrainView {
    Terrain &terrain;
    TreeGround &ground;
    TreeGroundOptions options;
    ForestNoise const &canopyNoise;
    UnderstoryNoise const &understory;
    Blocked const &veto;
    Interior const &standInterior;
    struct Unreserved {
        bool contains(int, int) const {
            return false;
        }
    };

  public:
    WetDryTerrainView(Terrain &terrain, TreeGround &ground, TreeGroundOptions options,
                      ForestNoise const &forestNoise, UnderstoryNoise const &understoryNoise,
                      Blocked const &blocked, Interior const &interior)
        : terrain(terrain), ground(ground), options(options), canopyNoise(forestNoise),
          understory(understoryNoise), veto(blocked), standInterior(interior) {}
    Surface surface(int x, int z, bool rock = false) const {
        return terrain.surface(x, z, rock);
    }
    bool habitat(Surface const &s) const {
        return wetDryHabitat(s, terrain);
    }
    double ecologyHeight(Surface const &s) const {
        return terrain.ecologyHeight(s);
    }
    double ecologyWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
    }
    int seaLevel() const {
        return terrain.seaLevel();
    }
    double forestNoise(double x, double z) const {
        return canopyNoise.at(x, z);
    }
    double understoryNoise(double x, double z) const {
        return understory.at(x, z);
    }
    double interior(int x, int z, int family) const {
        return standInterior(x, z, family);
    }
    bool blocked(int x, int z, bool reservations = true) const {
        return veto(x, z, reservations);
    }
    bool plantingGround(Surface const &s, int x, int z) const {
        Unreserved unreserved;
        return ground.allowed(s, x, z, false, options, TreeGroundView{terrain, unreserved});
    }
    int material(Surface const &s, int x, int y, int z) const {
        return terrain.material(s, x, y, z);
    }
};
}
