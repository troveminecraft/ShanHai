#pragma once
#include "../JungleShapeCache.h"
#include "../Noise.h"
#include "../Surface.h"

namespace nativegen::features {
struct JungleOptions {
    int height;
    bool landformRefresh;
};
inline constexpr uint16_t JungleWood = 75, JungleVine = 76, JungleMoss = 80, JungleMelon = 81,
                          JungleBamboo = 82;
inline constexpr int JungleHalo = 24, JungleSpan = JungleHalo * 2 + 1, JungleKeyStride = 56;
inline int jungleKind(uint16_t b) {
    return b == 14 ? 0 : b == JungleWood ? 1 : b == 15 ? 2 : b == JungleMoss ? 3 : b == 37 ? 4 : 5;
}
template <class Query> bool jungleHabitat(Surface const &s, Query const &query) {
    return s.biome == 13 && s.giant < .01 && s.stone < .01 && s.barren < .01 && !s.kind && !s.lake &&
           !s.river && s.cliffLow == -32768 && s.height > 33 && query.ecologyHeight(s) < 235 &&
           query.ecologyWeight(s) > 0;
}
template <class Query> double junglePatch(int x, int z, Query const &query) {
    return clamp(.58 + .65 * query.forestNoise(x / 83., z / 83.) +
                     .22 * query.understoryNoise(x / 29., z / 29.),
                 0., 1.);
}

// Per-worker stand candidates; live reservations belong to placement.
class JungleSites {
    uint32_t const seed;
    Cache<uint64_t, JungleSite> candidates{2048};

  public:
    explicit JungleSites(uint32_t terrainSeed) : seed(terrainSeed) {}
    template <class Query> JungleSite site(int gx, int gz, JungleOptions options, Query const &query) {
        return candidates.get(key2(gx, gz), [&] {
            JungleSite a;
            auto r = [&](int k) { return hash01(gx, gz, seed ^ k); };
            a.x = gx * 7 + int(r(12101) * 7);
            a.z = gz * 7 + int(r(12102) * 7);
            a.priority = r(12103);
            // Biome/height/water rejection needs no slope. Computing rock eligibility
            // first sampled four extra terrain columns for every non-jungle candidate.
            auto s = query.surface(a.x, a.z, false);
            if (!jungleHabitat(s, query))
                return a;
            s = query.surface(a.x, a.z, true);
            if (s.rock || query.blocked(a.x, a.z, false) ||
                r(12104) > .58 + .4 * junglePatch(a.x, a.z, query))
                return a;
            double interior = query.interior(a.x, a.z);
            if (r(12104) >
                (.58 + .4 * junglePatch(a.x, a.z, query)) * (.5 + .5 * interior) * query.ecologyWeight(s))
                return a;
            double pick = r(12105);
            a.layer = pick < .14 * interior * interior ? 2 : pick < .68 * interior ? 1 : 0;
            // Near an ecotone, smaller trees feather the canopy instead of a tall wall.
            a.width = a.layer ? 3 : 1;
            int lo = s.height, hi = s.height;
            for (int dz = -1; dz <= a.width; dz++)
                for (int dx = -1; dx <= a.width; dx++) {
                    auto b = query.surface(a.x + dx, a.z + dz, true);
                    int mat = query.material(b, a.x + dx, b.height, a.z + dz);
                    if (!jungleHabitat(b, query) || b.rock ||
                        (mat != 3 && mat != 4 && mat != 32 && mat != 33) || b.water >= b.height ||
                        b.lava >= b.height)
                        return a;
                    lo = std::min(lo, b.height);
                    hi = std::max(hi, b.height);
                }
            if (hi - lo > (a.width >= 2 ? 3 : 4))
                return a;
            a.ground = s.height;
            for (int dz = 0; dz < a.width; dz++)
                for (int dx = 0; dx < a.width; dx++)
                    a.ground = std::max(a.ground, query.surface(a.x + dx, a.z + dz, false).height);
            a.h = a.layer == 2   ? 46 + int(r(12106) * 13)
                  : a.layer == 1 ? 34 + int(r(12106) * 12)
                                 : 18 + int(r(12106) * 10);
            a.radius = a.layer == 2   ? 5.8 + r(12107) * 1.1
                       : a.layer == 1 ? 4.5 + r(12107) * 1.2
                                      : 2.9 + r(12107) * 1.0;
            if (!a.layer && r(12111) < .46) {
                a.h = 5 + int(r(12112) * 8);
                a.radius = 2.1 + r(12113) * 1.0;
            }
            if (options.landformRefresh)
                a.h += 20 + int(r(12114) * 11);
            // The expanded mountain habitat must still fit a whole emergent crown.
            if (a.ground + a.h > options.height - 65)
                return JungleSite{};
            a.phase = r(12108) * 6.283185307;
            double form = r(12110);
            a.style = !a.layer ? 4 : form < .42 ? 0 : form < .70 ? 1 : form < .93 ? 2 : 3;
            return a;
        });
    }
    template <class Query>
    bool accepted(int gx, int gz, JungleSite const &a, JungleOptions options, Query const &query) {
        if (!a.h)
            return false;
        for (int dz = -2; dz <= 2; dz++)
            for (int dx = -2; dx <= 2; dx++) {
                if (!dx && !dz)
                    continue;
                auto b = site(gx + dx, gz + dz, options, query);
                if (!b.h)
                    continue;
                if (std::hypot(a.x - b.x + (a.width - b.width) * .5, a.z - b.z + (a.width - b.width) * .5) <
                        (a.width >= 2 || b.width >= 2 ? 7. : 4.7) &&
                    (b.priority < a.priority ||
                     (b.priority == a.priority && std::pair{b.x, b.z} < std::pair{a.x, a.z})))
                    return false;
            }
        return true;
    }
};
}
