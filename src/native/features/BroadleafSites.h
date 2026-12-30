#pragma once
#include "BroadleafTypes.h"
#include "TreeGround.h"

namespace nativegen::features {
template <class Terrain, class ConiferHabitat>
bool broadleafHabitat(Surface const &s, Terrain const &terrain, ConiferHabitat const &conifer) {
    return s.biome == 9 && !conifer(s) && s.giant < .01 && s.stone < .01 && s.barren < .01 && !s.kind &&
           !s.lake && !s.river && s.cliffLow == -32768 && terrain.ecologyHeight(s) < 235 &&
           terrain.ecologyTreeWeight(s) > 0;
}

// One fixed recipe and seed per worker. Both rejected and accepted descriptors
// remain in this bounded FIFO; placement checks are not stored in descriptors.
class BroadleafSites {
    uint32_t const seed;
    Cache<uint64_t, Broadleaf> candidates{2048};

  public:
    explicit BroadleafSites(uint32_t terrainSeed) : seed(terrainSeed) {}
    template <class Query> Broadleaf candidate(int gx, int gz, Query const &query) {
        return candidates.get(key2(gx, gz), [&] {
            Broadleaf a;
            auto r = [&](int k) { return hash01(gx, gz, seed ^ k); };
            a.x = gx * 7 + 1 + int(r(2401) * 5);
            a.z = gz * 7 + 1 + int(r(2402) * 5);
            a.priority = r(2403);
            double density = clamp(.82 + .55 * query.forestNoise(a.x / 87., a.z / 87.), .50, .98);
            // The seeded density rejection is independent of terrain. Apply it before
            // asking for a surface, which can synchronously prepare a new water region.
            if (r(2404) > density)
                return a;
            auto s = query.surface(a.x, a.z);
            if (!query.habitat(s))
                return a;
            if (query.structureBlocked(a.x, a.z))
                return a;
            double interior = query.interior(a.x, a.z);
            if (r(2404) > density * (.45 + .55 * interior) * query.ecologyWeight(s))
                return a;
            if (!query.plantingGround(s, a.x, a.z))
                return a;
            int lo = s.height, hi = s.height;
            for (int dz = -1; dz <= 1; dz++)
                for (int dx = -1; dx <= 1; dx++) {
                    auto b = query.surface(a.x + dx, a.z + dz);
                    if (b.water > b.height || b.lava > b.height || b.cliffLow != -32768 || b.stone > .01 ||
                        b.barren > .01 || !query.plantingGround(b, a.x + dx, a.z + dz))
                        return a;
                    lo = std::min(lo, b.height);
                    hi = std::max(hi, b.height);
                }
            if (hi - lo > 3)
                return a;
            if (!query.competitionClear(a.x, a.z))
                return a;
            a.species = 0;
            a.h = 12 + int(std::pow(r(2406), 1.55) * 29 * (.45 + .55 * interior));
            a.ground = s.height;
            a.radius = 3. + r(2407) * 1.7 + std::max(0, a.h - 20) * .075;
            a.phase = r(2408) * 6.283185307;
            return a;
        });
    }
    template <class Query> std::vector<Broadleaf> local(int x0, int z0, int size, Query const &query) {
        std::vector<Broadleaf> out;
        for (int gz = int(std::floor((z0 - 24) / 7.)); gz <= int(std::floor((z0 + size + 24) / 7.)); gz++)
            for (int gx = int(std::floor((x0 - 24) / 7.)); gx <= int(std::floor((x0 + size + 24) / 7.));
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
                        if (b.h && std::hypot(a.x - b.x, a.z - b.z) < 5 &&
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

// All references live only for a synchronous candidate/local request. The
// competition callback preserves the caller's small-tree/conifer/giant order.
template <class Terrain, class Noise, class ConiferHabitat, class StructureBlocked, class Interior,
          class Competition>
class BroadleafTerrainView {
    Terrain &terrain;
    TreeGround &ground;
    TreeGroundOptions options;
    Noise const &noise;
    ConiferHabitat const &conifer;
    StructureBlocked const &blocked;
    Interior const &standInterior;
    Competition const &clear;
    struct Unreserved {
        bool contains(int, int) const {
            return false;
        }
    };

  public:
    BroadleafTerrainView(Terrain &terrain, TreeGround &ground, TreeGroundOptions options, Noise const &noise,
                         ConiferHabitat const &conifer, StructureBlocked const &blocked,
                         Interior const &interior, Competition const &clear)
        : terrain(terrain), ground(ground), options(options), noise(noise), conifer(conifer),
          blocked(blocked), standInterior(interior), clear(clear) {}
    Surface surface(int x, int z) const {
        return terrain.surface(x, z, false);
    }
    bool habitat(Surface const &s) const {
        return broadleafHabitat(s, terrain, conifer);
    }
    double forestNoise(double x, double z) const {
        return noise.at(x, z);
    }
    bool structureBlocked(int x, int z) const {
        return blocked(x, z);
    }
    double interior(int x, int z) const {
        return standInterior(x, z);
    }
    double ecologyWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
    }
    bool plantingGround(Surface const &s, int x, int z) const {
        Unreserved reserved;
        return ground.allowed(s, x, z, false, options, TreeGroundView{terrain, reserved});
    }
    bool competitionClear(int x, int z) const {
        return clear(x, z);
    }
};
}
