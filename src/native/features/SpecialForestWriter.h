#pragma once
#include "ForestTypes.h"
#include "ForestHabitat.h"
#include "../ForestPalette.h"
#include "../NativeReservations.h"
#include <span>

namespace nativegen::features {
// Write only this chunk. Native reservations remain live, including the
// neighbour column that supports a shelf mushroom across a chunk boundary.
template <class UnderstoryNoise>
void drawSpecialForests(int x0, int z0, int Height, uint32_t terrainSeed, bool dappledEnabled,
                        std::span<std::shared_ptr<ForestModel> const> models,
                        NativeReservations const &reservations, std::vector<uint16_t> &raw,
                        std::array<Surface, 256> const &surfaces, UnderstoryNoise const &understoryNoise) {
    using namespace forest_palette;
    auto replaceable = [](int b) {
        return b == 0 || b == 146 || b == 147 || b == 148 || (b >= 36 && b <= 41) || (b >= 62 && b <= 64) ||
               b == 67 || b == 68 || (b >= 71 && b <= 74) || b == PaleCarpet || b == Eyeblossom;
    };
    for (int phase = 0; phase < 3; ++phase)
        for (auto const &m : models)
            for (auto const &c : m->cells) {
                if (c.phase != phase)
                    continue;
                int x = c.x - x0, z = c.z - z0;
                if (x < 0 || x >= 16 || z < 0 || z >= 16 || reservations.contains(c.x, c.z))
                    continue;
                auto const &s = surfaces[z * 16 + x];
                if (c.block == Roots) {
                    if (c.y < s.height || c.y <= s.lava || c.y > Height - 65)
                        continue;
                    auto &v = raw[(z * 16 + x) * Height + c.y + 64];
                    if (c.y == s.height) {
                        if (v == 85 || v == 3 || v == 4 || v == 5 || v == 20 || v == 42)
                            v = MuddyRoots;
                    } else if (v == 8)
                        v = WetRoots;
                    else if (replaceable(v) || leaves(v))
                        v = Roots;
                    continue;
                }
                if (c.y <= std::max({s.height, s.water, s.lava}))
                    continue;
                auto col = raw.data() + (z * 16 + x) * Height;
                auto &v = col[c.y + 64];
                if (phase == 2 && c.y < Height - 65) {
                    int above = col[c.y + 65];
                    bool propagule = c.block >= Propagule0 && c.block <= Propagule4;
                    if (c.block >= Shelf0North && c.block <= Shelf1West) {
                        constexpr int dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};
                        int d = (c.block - Shelf0North) % 4;
                        int sx = c.x - dx[d], sz = c.z - dz[d], lx = sx - x0, lz = sz - z0;
                        bool supported = false;
                        if (reservations.contains(sx, sz))
                            continue;
                        if (lx >= 0 && lx < 16 && lz >= 0 && lz < 16) {
                            int b = raw[(lz * 16 + lx) * Height + c.y + 64];
                            supported = b >= PoplarLog && b <= PoplarWood;
                        } else
                            for (auto const &p : m->cells)
                                if (p.x == sx && p.y == c.y && p.z == sz && p.block >= PoplarLog &&
                                    p.block <= PoplarWood) {
                                    supported = true;
                                    break;
                                }
                        if (v == 0 && supported)
                            v = c.block;
                    } else if (v == 0 && (propagule ? above == MangroveLeaves
                                                    : above == PaleLeaves || above == HangingMoss))
                        v = c.block;
                } else if (replaceable(v) ||
                           (phase == 1 &&
                            (leaves(v) || v == PaleLog || v == DarkLog || v == PaleWood || v == DarkWood ||
                             v == CherryWood || v == CherryLog || v == MangroveLog || v == MangroveWood ||
                             (v >= PoplarLog && v <= PoplarWood))))
                    v = c.block;
            }
    for (int i = 0; i < 256; ++i) {
        auto const &s = surfaces[i];
        if (s.biome != forest_capabilities::Pale || s.snowCover > .7 || s.height >= Height - 66 ||
            s.water >= s.height)
            continue;
        int x = x0 + i % 16, z = z0 + i / 16;
        if (reservations.contains(x, z) || !glacierVegetationKept(s, x, z, terrainSeed))
            continue;
        auto col = raw.data() + i * Height;
        int y = s.height + 1;
        if (col[y + 64] != 0 || !(col[y + 63] == 4 || col[y + 63] == 3 || col[y + 63] == PaleMoss))
            continue;
        double q = hash01(x, z, terrainSeed ^ 88341);
        if (q < .012)
            col[y + 64] = Eyeblossom;
        else if (q < .24 && understoryNoise.at(x / 23., z / 23.) > -.1)
            col[y + 64] = PaleCarpet;
    }
    for (int i = 0; i < 256; ++i) {
        auto const &s = surfaces[i];
        if (s.biome != forest_capabilities::Cherry || s.snowCover > .65 || s.height >= Height - 66 ||
            s.water >= s.height)
            continue;
        int x = x0 + i % 16, z = z0 + i / 16;
        if (reservations.contains(x, z) || !glacierVegetationKept(s, x, z, terrainSeed))
            continue;
        auto col = raw.data() + i * Height;
        int y = s.height + 1;
        if (col[y + 64] != 0 || (col[y + 63] != 4 && col[y + 63] != 3 && col[y + 63] != 80))
            continue;
        double patch = understoryNoise.at(x / 21. + 41, z / 21. - 17), q = hash01(x, z, terrainSeed ^ 88413);
        if (q < .12 + .40 * smooth(-.2, .35, patch)) {
            int facing = int(hash01(x, z, terrainSeed ^ 88415) * 4);
            col[y + 64] = (q < .11 ? Petal3North : Petal0North) + facing;
        }
    }
    if (dappledEnabled)
        for (int i = 0; i < 256; ++i) {
            auto const &s = surfaces[i];
            if (s.biome != forest_capabilities::Dappled || s.snowCover > .65 || s.height >= Height - 66 ||
                s.water >= s.height)
                continue;
            int x = x0 + i % 16, z = z0 + i / 16;
            if (reservations.contains(x, z) || !glacierVegetationKept(s, x, z, terrainSeed))
                continue;
            auto col = raw.data() + i * Height;
            int y = s.height + 1;
            if (col[y + 64] != 0 || (col[y + 63] != 4 && col[y + 63] != 3 && col[y + 63] != 80))
                continue;
            double patch = understoryNoise.at(x / 29. - 71, z / 29. + 91),
                   q = hash01(x, z, terrainSeed ^ 88551);
            if (q < .025 && patch > .04)
                col[y + 64] = RedShrub;
            else if (q < .22 + .22 * smooth(-.2, .3, patch))
                col[y + 64] = 71 + int(hash01(x, z, terrainSeed ^ 88553) * 4);
        }
}
} // namespace nativegen::features
