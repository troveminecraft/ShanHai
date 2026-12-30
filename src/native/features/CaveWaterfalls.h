#pragma once
#include "../Surface.h"
#include <array>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <utility>

namespace nativegen::features {
// A cave nozzle can stand one block inside a cliff and still discharge onto
// its exterior. Query only its four faces, after deciding the site is frozen.
template <class Neighbour> bool opensOnFrozenCliff(Surface const &here, int y, Neighbour neighbour) {
    if (!glacialWaterClimate(here))
        return false;
    auto exposed = [y](Surface const &s) {
        return y >= s.height || (y >= s.waterfallCutLow && y <= s.waterfallCutHigh) ||
               (y >= s.cliffLow && y <= s.cliffHigh) || (y >= s.riverCutLow && y <= s.riverCutHigh) ||
               (y >= s.seaCutLow && y <= s.seaCutHigh);
    };
    if (exposed(here))
        return true;
    for (auto [dx, dz] : std::array<std::pair<int, int>, 4>{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}})
        if (exposed(neighbour(dx, dz)))
            return true;
    return false;
}

// Borrow one aligned 16x16 column-major buffer (384/576 entries per column,
// origin Y=-64) and candidates owned by this chunk. Candidate coordinates are
// signed game coordinates; materialAt receives internal X/Z (+32768) and Y.
// The host supplies read-only material queries; no neighbour chunk is loaded
// or written. Candidate order, supported source and sealed splash checks are
// the historical rules. Nothing supplied to this call is retained.
template <class MaterialAt>
void caveWaterfalls(int x0, int z0, int Height, std::span<uint16_t> raw,
                    std::span<std::array<int, 3> const> candidates, MaterialAt &&materialAt) {
    auto solid = [](int b) { return b == 2 || (b >= 94 && b <= 99) || b == 48; };
    for (auto p : candidates) {
        int X = p[0] + 32768, Z = p[2] + 32768, y = p[1], x = X - x0, z = Z - z0;
        auto col = raw.data() + (z * 16 + x) * Height;
        if (y < -45 || y > 200 || col[y + 64] != 0)
            continue;
        bool support = false;
        for (auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            int ax = x + dx, az = z + dz;
            if (ax >= 0 && ax < 16 && az >= 0 && az < 16)
                support |= solid(raw[(az * 16 + ax) * Height + y + 64]);
            else
                support |= solid(materialAt(X + dx, y, Z + dz));
        }
        if (!support)
            continue;
        int bottom = y;
        while (bottom > -51 && col[bottom - 1 + 64] == 0)
            --bottom;
        if (y - bottom < 8 || !solid(col[bottom - 1 + 64]))
            continue;
        col[y + 64] = 8;
        for (int h = bottom; h < y; ++h)
            col[h + 64] = 126;
        // Deposit a shallow splash pool only in a sealed existing rock floor.
        if (x > 1 && x < 14 && z > 1 && z < 14)
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx) {
                    auto c = raw.data() + ((z + dz) * 16 + x + dx) * Height;
                    if (c[bottom + 64] == 0 && solid(c[bottom - 1 + 64]) && solid(c[bottom - 2 + 64]))
                        c[bottom - 1 + 64] = 8;
                }
    }
}
}
