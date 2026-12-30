#pragma once
#include "../Noise.h"
#include "../Surface.h"
#include "../ForestPalette.h"
#include "../../SnowLayers.h"
#include "../../rules/GlacierCliffSkin.h"

namespace nativegen::features {
struct SnowOptions {
    bool elevated, glacierEcology, plantLayers;
    bool glacialWaterways = false;
};

// Surface samples are read-only. Only the owned chunk's block buffer and
// secondary plant layer may change; this pass cannot sample/generate neighbours.
inline void variantSnowCover(int x0, int z0, int height, SnowOptions options, Perlin const &noise,
                             std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                             std::vector<terrain_snow::Plant> &plants) {
    if (!options.elevated)
        return;
    for (int i = 0; i < 256; ++i) {
        auto const &s = surfaces[i];
        if (s.snowCover <= 0)
            continue;
        int x = x0 + i % 16, z = z0 + i / 16;
        double patch =
            s.climateSnowThreshold >= 0 ? s.climateSnowThreshold : .5 + .45 * noise.at(x / 33., z / 33.);
        if (s.snowCover < patch)
            continue;
        auto col = raw.data() + i * height;
        if (!s.openLowlandLake && s.water > s.height && s.water < height - 65 && col[s.water + 64] == 8) {
            // A thin fringe may dust the banks without growing a floating
            // cap above a liquid spill. Deep channel ice is laid by the field.
            if (options.glacialWaterways && !s.lake && (s.river > 0 || s.riverDeposit) && s.glacierSnow > 0 &&
                !glacialWaterClimate(s))
                continue;
            col[s.water + 64] = 9;
            if (options.glacierEcology && col[s.water + 65] == 86)
                col[s.water + 65] = 0;
            continue;
        }
        int ceiling = std::min(height - 66, std::max({s.height + 190, s.water, s.lava}));
        for (int y = ceiling; y >= s.height && y >= -60; --y) {
            int b = col[y + 64];
            if (b == 0)
                continue;
            if (b == 8 || b == 43 || b == 126 || b == 145)
                break;
            bool support = b == 2 || b == 3 || b == 4 || b == 5 || b == 6 || b == 7 || b == 9 || b == 11 ||
                           b == 13 || b == 15 || b == 17 || b == 66 || b == 80 || b == 20 || b == 23 ||
                           b == 33 || b == 42 || b == 48 || b == 85 || b == 143 || b == 144 || b == 168 ||
                           (b >= 149 && b <= 178) || forest_palette::leaves(b) ||
                           b == forest_palette::PaleMoss;
            if (support && col[y + 65] == 0)
                col[y + 65] = 146;
            else if (support && options.plantLayers && terrain_snow::plant(col[y + 65])) {
                int plant = col[y + 65];
                bool tall = plant == 38 || plant == 40;
                if (!tall || (y + 66 < height && col[y + 66] == plant + 1)) {
                    plants.push_back({uint8_t(i), uint16_t(y + 65), uint16_t(plant)});
                    col[y + 65] = 146;
                }
            }
            if (support)
                break;
        }
    }
}
inline void cleanupSnowSupports(int height, std::vector<uint16_t> &raw,
                                std::array<Surface, 256> const &surfaces) {
    for (int i = 0; i < 256; ++i) {
        if (surfaces[i].glacier < .30 && surfaces[i].snowCover <= 0)
            continue;
        auto col = raw.data() + i * height;
        for (int y = 1; y < height; ++y)
            if (col[y] >= 146 && col[y] <= 148) {
                int b = col[y - 1];
                if (b == 0 || b == 8 || b == 43 || b == 126 || b == 145)
                    col[y] = 0;
            }
    }
}
template <class Sample>
void glacierCliffSkin(int x0, int z0, int height, bool enabled, std::vector<uint16_t> &raw,
                      std::array<Surface, 256> const &surfaces, Sample sample) {
    if (!enabled)
        return;
    bool any = false;
    for (auto const &s : surfaces)
        any |= s.superGlacier > .5 && s.glacier > .5;
    if (!any)
        return;
    std::array<Surface, 64> halo;
    std::array<bool, 64> known{};
    auto neighbour = [&](int x, int z) {
        if (x >= 0 && x < 16 && z >= 0 && z < 16)
            return surfaces[z * 16 + x];
        int index = x < 0 ? z : x >= 16 ? 16 + z : z < 0 ? 32 + x : 48 + x;
        if (!known[index]) {
            halo[index] = sample(x0 + x, z0 + z);
            known[index] = true;
        }
        return halo[index];
    };
    coatGlacierCliffs(height, raw.data(), surfaces, neighbour);
}
}
