#pragma once
#include "../Noise.h"

namespace nativegen::hydrology {
// Coastal sampling owns only its two bounded memo tables. It cannot mutate
// terrain, prepare regions, or reach a Field's unrelated lakes/forest state.
class CoastalSampler {
    Cache<uint64_t, double> nodes{4096}, heights{8192};
    template <class Height> double node(int x, int z, int seaLevel, bool elevated, Height const &height) {
        return nodes.get(key2(x, z), [&] {
            double lo = INFINITY, hi = -INFINITY;
            for (auto [dx, dz] : {std::pair{-64, 0}, std::pair{64, 0}, std::pair{0, -64}, std::pair{0, 64}}) {
                int sx = x + dx / 16, sz = z + dz / 16;
                double h = heightNode(sx, sz, height);
                lo = std::min(lo, h);
                hi = std::max(hi, h);
            }
            return (1 - smooth(seaLevel - 6, seaLevel + 2, lo)) *
                   smooth(elevated ? 126 : 90, elevated ? 171 : 135, hi) * smooth(.45, 1.1, (hi - lo) / 128);
        });
    }

  public:
    template <class Height> double heightNode(int x, int z, Height const &height) {
        return heights.get(key2(x, z), [&] { return height(x * 16., z * 16.); });
    }
    template <class Height>
    double weight(double x, double z, double h, bool enabled, int seaLevel, bool elevated, bool continuous,
                  Height const &height) {
        if (!enabled || h < seaLevel - 6 || h > (continuous ? seaLevel + 65 : (elevated ? 141 : 105)))
            return 0;
        int ix = int(std::floor(x / 16)), iz = int(std::floor(z / 16));
        double u = smooth(0, 1, x / 16 - ix), v = smooth(0, 1, z / 16 - iz);
        double result = (1 - u) * (1 - v) * node(ix, iz, seaLevel, elevated, height) +
                        u * (1 - v) * node(ix + 1, iz, seaLevel, elevated, height) +
                        (1 - u) * v * node(ix, iz + 1, seaLevel, elevated, height) +
                        u * v * node(ix + 1, iz + 1, seaLevel, elevated, height);
        return continuous ? result * (1 - smooth(seaLevel + 21, seaLevel + 65, h)) : result;
    }
};
}
