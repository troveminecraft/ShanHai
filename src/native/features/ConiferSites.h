#pragma once
#include "ConiferTypes.h"
#include "TreeGround.h"

namespace nativegen::features {
template <class Terrain> bool coniferHabitat(Surface const &s, Terrain const &terrain) {
    double temperature = terrain.ecologyTemperature(s), height = terrain.ecologyHeight(s);
    bool climate = s.biome == 6 ||
                   ((s.biome == 9 || s.biome == 14) && temperature >= .22 && temperature < .42 && s.H > .35);
    return climate && s.giant < .02 && s.stone < .01 && s.barren < .01 && !s.kind && !s.lake &&
           s.cliffLow == -32768 && s.height > 38 && height < 240 && terrain.ecologyTreeWeight(s) > 0;
}
template <class ForestNoise, class UnderstoryNoise>
double coniferPatch(int x, int z, ForestNoise const &forestNoise, UnderstoryNoise const &understoryNoise) {
    return clamp(.5 + .8 * forestNoise.at(x / 91., z / 91.) + .25 * understoryNoise.at(x / 29., z / 29.), 0,
                 1);
}

// Seed and recipe are fixed for this worker. Rejections and accepted sites
// share the historical 2048-entry FIFO; no placement decision is cached here.
class ConiferSites {
    uint32_t const seed;
    Cache<uint64_t, Conifer> candidates{2048};

  public:
    explicit ConiferSites(uint32_t terrainSeed) : seed(terrainSeed) {}
    template <class Query> Conifer candidate(int gx, int gz, Query const &query) {
        return candidates.get(key2(gx, gz), [&] {
            Conifer a;
            auto r = [&](int salt) { return hash01(gx, gz, seed ^ salt); };
            a.x = gx * 8 + 1 + int(r(1901) * 6);
            a.z = gz * 8 + 1 + int(r(1902) * 6);
            a.priority = r(1903);
            auto s = query.surface(a.x, a.z);
            if (!query.habitat(s) || r(1904) > .10 + .85 * query.patch(a.x, a.z) ||
                query.structureBlocked(a.x, a.z))
                return a;
            double interior = query.interior(a.x, a.z);
            if (r(1904) > (.10 + .85 * query.patch(a.x, a.z)) * (.5 + .5 * interior) *
                              query.iceVegetation(s) * query.ecologyWeight(s))
                return a;
            if (!query.plantingGround(s, a.x, a.z))
                return a;
            int lo = s.height, hi = s.height;
            for (int dz = -2; dz <= 2; dz++)
                for (int dx = -2; dx <= 2; dx++) {
                    auto b = query.surface(a.x + dx, a.z + dz);
                    if (b.water > b.height || b.lava > b.height || b.cliffLow != -32768 || b.stone > .01 ||
                        b.barren > .01 || !query.plantingGround(b, a.x + dx, a.z + dz))
                        return a;
                    lo = std::min(lo, b.height);
                    hi = std::max(hi, b.height);
                }
            if (!query.giantClear(a.x, a.z))
                return a;
            if (hi - lo > 5)
                return a;
            a.ground = s.height;
            a.h = 11 + int(r(1905) * 12 * (.55 + .45 * interior));
            a.radius = 2.4 + r(1906) * 1.8;
            a.phase = r(1907) * 6.283185307179586;
            a.shape = int(r(1908) * 3);
            return a;
        });
    }
    template <class Query> std::vector<Conifer> local(int x0, int z0, int size, Query const &query) {
        std::vector<Conifer> out;
        for (int gz = int(std::floor((z0 - 12) / 8.)); gz <= int(std::floor((z0 + size + 12) / 8.)); gz++)
            for (int gx = int(std::floor((x0 - 12) / 8.)); gx <= int(std::floor((x0 + size + 12) / 8.));
                 gx++) {
                auto a = candidate(gx, gz, query);
                if (!a.h)
                    continue;
                bool reject = false;
                for (int dz = -1; dz <= 1 && !reject; dz++)
                    for (int dx = -1; dx <= 1; dx++) {
                        if (!dx && !dz)
                            continue;
                        auto b = candidate(gx + dx, gz + dz, query);
                        if (b.h && std::hypot(a.x - b.x, a.z - b.z) < 5.5 &&
                            (b.priority < a.priority ||
                             (b.priority == a.priority && std::pair{b.x, b.z} < std::pair{a.x, a.z}))) {
                            reject = true;
                            break;
                        }
                    }
                if (!reject)
                    out.push_back(a);
            }
        return out;
    }
};

// Borrow terrain, existing soil decisions and narrow callbacks only for the
// duration of one synchronous request. Nothing retains the caller's Engine.
template <class Terrain, class ForestNoise, class UnderstoryNoise, class StructureBlocked, class Interior,
          class GiantClear>
class ConiferTerrainView {
    Terrain &terrain;
    TreeGround &ground;
    TreeGroundOptions options;
    ForestNoise const &forestNoise;
    UnderstoryNoise const &understoryNoise;
    StructureBlocked const &blocked;
    Interior const &standInterior;
    GiantClear const &clear;
    struct Unreserved {
        bool contains(int, int) const {
            return false;
        }
    };

  public:
    ConiferTerrainView(Terrain &terrain, TreeGround &ground, TreeGroundOptions options,
                       ForestNoise const &forestNoise, UnderstoryNoise const &understoryNoise,
                       StructureBlocked const &blocked, Interior const &interior, GiantClear const &clear)
        : terrain(terrain), ground(ground), options(options), forestNoise(forestNoise),
          understoryNoise(understoryNoise), blocked(blocked), standInterior(interior), clear(clear) {}
    Surface surface(int x, int z) const {
        return terrain.surface(x, z, false);
    }
    bool habitat(Surface const &s) const {
        return coniferHabitat(s, terrain);
    }
    double patch(int x, int z) const {
        return coniferPatch(x, z, forestNoise, understoryNoise);
    }
    bool structureBlocked(int x, int z) const {
        return blocked(x, z);
    }
    double interior(int x, int z) const {
        return standInterior(x, z);
    }
    double iceVegetation(Surface const &s) const {
        return options.gradualIceEcotone ? 1 - smooth(.06, .60, s.iceHabitat) : 1.;
    }
    double ecologyWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
    }
    bool plantingGround(Surface const &s, int x, int z) const {
        Unreserved reserved;
        return ground.allowed(s, x, z, false, options, TreeGroundView{terrain, reserved});
    }
    int material(Surface const &s, int x, int y, int z) const {
        return terrain.material(s, x, y, z);
    }
    bool giantClear(int x, int z) const {
        return clear(x, z);
    }
};
}
