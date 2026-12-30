#pragma once
#include "../Noise.h"
#include "../Surface.h"
#include "../ForestPalette.h"
#include "../NativeReservations.h"

namespace nativegen::features {
inline bool canopyReplaceable(int b) {
    using namespace forest_palette;
    return b == 0 || leaves(b) || b == 146 || b == 147 || b == 148 || (b >= 36 && b <= 41) ||
           (b >= 62 && b <= 64) || b == 67 || b == 68 || (b >= 71 && b <= 74) || b == PaleCarpet ||
           b == Eyeblossom || b == HangingMoss || b == HangingMossTip;
}
// Only a chunk buffer, immutable sampled surfaces and value-only reservations
// cross this interface. No Field, Engine or native structure handle is exposed.
inline void canopyLimb(int x0, int z0, int height, NativeReservations const &reservations,
                       std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces, double ax,
                       double ay, double az, double bx, double by, double bz, double radius0, double radius1,
                       int block) {
    double vx = bx - ax, vy = by - ay, vz = bz - az, length2 = vx * vx + vy * vy + vz * vz,
           radius = std::max(radius0, radius1);
    int xlo = std::max(x0, int(std::floor(std::min(ax, bx) - radius))),
        xhi = std::min(x0 + 15, int(std::ceil(std::max(ax, bx) + radius)));
    int zlo = std::max(z0, int(std::floor(std::min(az, bz) - radius))),
        zhi = std::min(z0 + 15, int(std::ceil(std::max(az, bz) + radius)));
    for (int z = zlo; z <= zhi; ++z)
        for (int x = xlo; x <= xhi; ++x) {
            if (reservations.contains(x, z))
                continue;
            int i = (z - z0) * 16 + x - x0;
            int lo = std::max({surfaces[i].height + 1, surfaces[i].water + 1, surfaces[i].lava + 1,
                               int(std::floor(std::min(ay, by) - radius))});
            int hi = std::min(height - 65, int(std::ceil(std::max(ay, by) + radius)));
            auto col = raw.data() + i * height;
            for (int y = lo; y <= hi; ++y) {
                double t =
                    clamp(((x - ax) * vx + (y - ay) * vy + (z - az) * vz) / std::max(1., length2), 0., 1.);
                double dx = x - ax - t * vx, dy = y - ay - t * vy, dz = z - az - t * vz,
                       r = radius0 + (radius1 - radius0) * t;
                if (dx * dx + dy * dy + dz * dz <= r * r && canopyReplaceable(col[y + 64]))
                    col[y + 64] = uint16_t(block);
            }
        }
}
}
