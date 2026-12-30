#pragma once
#include "../Noise.h"
#include "../../rules/HighMountainUnderground.h"
#include <span>

namespace nativegen::features {

struct StrataColumn {
    int x, z;
    double broad, fold, habitat, edge, mountain;
};

// Coordinates use game Y. The first entry of blocks is Y=-64. Only stone
// can become a stratum: caves, fluids, ores and bedrock pass through intact.
inline void writeUndergroundStrata(std::span<uint16_t> blocks, int firstY, int lastY, uint32_t seed,
                                   bool caveBiomes, StrataColumn const &c) {
    int deep = int(std::floor(-3 + 9 * c.broad + 3 * c.fold));
    int band = int(std::floor(-30 + 14 * c.broad + 7 * c.fold));
    int thickness = 5 + int(4 * (c.fold + .5));
    int lowTop = std::min(lastY, 120);
    if (caveBiomes) {
        double tuffWeight = smooth(-.20, -.04, c.broad);
        double graniteWeight = smooth(.17, .29, c.broad);
        double andesiteWeight = 1 - smooth(-.28, -.16, c.broad);
        double dioriteWeight = 1 - smooth(-.36, -.24, c.habitat);
        double graniteEnd = 43 + 12 * c.fold;
        double andesiteEnd = 61 + 16 * c.fold;
        // Every lower band has a finite top. The grain contribution to shift
        // is in [-1,1), so the skipped interval contains only existing rock.
        // Include an extra block at the bound to preserve rounding at edges.
        double highest = std::max({double(deep), double(band + thickness + 3), graniteEnd, andesiteEnd, 77.});
        lowTop = std::min(lowTop, int(std::ceil(highest + c.edge * 5 + 1)) + 1);
        for (int y = firstY; y <= lowTop; ++y) {
            auto &block = blocks[y + 64];
            if (block != 2)
                continue;
            double grain = hash01(c.x, c.z, seedHash(seed, 4601 + uint32_t(y) * 17));
            double shift = c.edge * 5 + (grain - .5) * 2;
            if (y < deep + shift)
                block = 95;
            double pick = clamp(.5 + c.edge * .7 + (grain - .5) * .35, 0., 1.);
            double tuff = (1 - smooth(thickness - 2, thickness + 3, std::abs(y - band - shift))) * tuffWeight;
            if (pick < tuff) {
                block = 96;
                continue;
            }
            double level = y - shift;
            double aboveDeep = smooth(deep, deep + 7, level);
            double granite = graniteWeight * aboveDeep * (1 - smooth(34 + 12 * c.fold, graniteEnd, level));
            double andesite = andesiteWeight * aboveDeep * (1 - smooth(52 + 16 * c.fold, andesiteEnd, level));
            double diorite = dioriteWeight * smooth(deep + 4, deep + 12, level) * (1 - smooth(68, 77, level));
            if (pick < granite)
                block = 97;
            else if (pick < andesite)
                block = 98;
            else if (pick < diorite)
                block = 99;
        }
    } else {
        for (int y = firstY; y <= lowTop; ++y) {
            auto &block = blocks[y + 64];
            if (block != 2)
                continue;
            if (y < deep)
                block = 95;
            if (std::abs(y - band) < thickness && c.broad > -.12)
                block = 96;
            else if (y > deep + 3 && c.broad > .23 && y < 38 + int(12 * c.fold))
                block = 97;
            else if (y > deep + 3 && c.broad < -.22 && y < 56 + int(16 * c.fold))
                block = 98;
            else if (y > deep + 8 && c.habitat < -.30 && y < 72)
                block = 99;
        }
    }
    for (int y = 121; y <= lastY; ++y) {
        auto &block = blocks[y + 64];
        if (block == 2) {
            double grain = hash01(c.x, c.z, seedHash(seed, 4701 + uint32_t(y) * 17));
            block = high_mountain_underground::upperRock(y, c.broad, c.fold, c.habitat, grain, c.mountain);
        }
    }
}

} // namespace nativegen::features
