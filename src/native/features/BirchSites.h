#pragma once
#include "BirchTypes.h"
#include "../Noise.h"
#include "../Surface.h"

namespace nativegen::features {
template <class Query> bool birchHabitat(Surface const &s, Query const &query) {
    return s.biome == 23 && !s.kind && !s.lake && !s.river && s.giant < .01 && s.stone < .01 &&
           s.barren < .01 && query.ecologyHeight(s) < 260 && s.cliffLow == -32768 &&
           query.ecologyWeight(s) > 0;
}

// Stable stand candidates belong to a single generation worker. Native
// reservations remain live in placement and are not cached at these anchors.
class BirchSites {
    uint32_t const seed;
    Cache<uint64_t, BirchStandSite> candidates{2048};

  public:
    explicit BirchSites(uint32_t terrainSeed) : seed(terrainSeed) {}
    template <class Query> BirchStandSite site(int gx, int gz, Query const &query) {
        return candidates.get(key2(gx, gz), [&] {
            BirchStandSite a;
            auto r = [&](int salt) { return hash01(gx, gz, seed ^ salt); };
            a.x = gx * 5 + int(r(5101) * 5);
            a.z = gz * 5 + int(r(5102) * 5);
            a.priority = r(5104);
            auto s = query.surface(a.x, a.z, false);
            if (!birchHabitat(s, query))
                return a;
            s = query.surface(a.x, a.z, true);
            if (s.rock || query.blocked(a.x, a.z, false))
                return a;
            if (!query.plantingGround(s, a.x, a.z))
                return a;
            double interior = query.interior(a.x, a.z);
            if (r(5103) > clamp(.95 + .15 * query.forestNoise(a.x / 73., a.z / 73.), .82, 1.) *
                              (.5 + .5 * interior) * query.ecologyWeight(s))
                return a;
            for (auto [dx, dz] : {std::pair{4, 0}, {-4, 0}, {0, 4}, {0, -4}})
                if (std::abs(query.baseHeight(a.x + dx, a.z + dz) - s.height) > 3)
                    return a;
            a.oak = r(5106) < .085 * interior * interior;
            a.ground = s.height;
            a.height = a.oak ? 28 + int(r(5105) * 9) : 15 + int(r(5105) * 11 * (.5 + .5 * interior));
            return a;
        });
    }
    template <class Query> bool accepted(int gx, int gz, BirchStandSite const &a, Query const &query) {
        if (!a.height)
            return false;
        for (int dz = -2; dz <= 2; dz++)
            for (int dx = -2; dx <= 2; dx++) {
                if (!dx && !dz)
                    continue;
                auto b = site(gx + dx, gz + dz, query);
                if (!b.height)
                    continue;
                if (std::hypot(a.x - b.x, a.z - b.z) < (a.oak || b.oak ? 5.5 : 4.) &&
                    (b.priority < a.priority ||
                     (b.priority == a.priority && std::pair{b.x, b.z} < std::pair{a.x, a.z})))
                    return false;
            }
        return true;
    }
    template <class Query> std::vector<BirchStandSite> neighbors(int x, int z, Query const &query) {
        std::vector<BirchStandSite> out;
        int gx = int(std::floor(x / 5.)), gz = int(std::floor(z / 5.));
        for (int dz = -2; dz <= 2; dz++)
            for (int dx = -2; dx <= 2; dx++) {
                auto b = site(gx + dx, gz + dz, query);
                if ((b.x != x || b.z != z) && accepted(gx + dx, gz + dz, b, query))
                    out.push_back(b);
            }
        return out;
    }
};
}
