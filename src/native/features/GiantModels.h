#pragma once
#include "GiantTypes.h"
#include "../Noise.h"

namespace nativegen::features {
// Scratch belongs to one generation worker, not to mutable shared model values.
// Budget failures retain their historical emitted runs/voxel count; callers may
// observe that state and a later nonempty-runs hit returns without rebuilding.
class GiantModels {
    friend struct GiantForestBoundaryTest;
    uint32_t const terrainSeed;
    int const Height;
    static constexpr int Halo = GiantHalo, Side = GiantSide;
    std::vector<uint8_t> scratch;
    std::array<int, Side * Side> ground{};
    double rand(int id, int k) const {
        return hash01(id, 0, terrainSeed ^ (503 + k));
    }

  public:
    GiantModels(uint32_t seed, int height) : terrainSeed(seed), Height(height) {}
    GiantModels(GiantModels const &) = delete;
    GiantModels &operator=(GiantModels const &) = delete;
    template <class Query> void build(Giant &a, Query const &query) {
        if (!a.runs.empty())
            return;
        // Reuse this worker's storage; footprints and completed models need none.
        if (scratch.empty())
            scratch.resize(Side * Side * Height);
        std::fill(scratch.begin(), scratch.end(), 0);
        ground.fill(-32768);
        std::array<int, Side * Side> bottom, upper;
        bottom.fill(Height);
        upper.fill(-1);
        auto g = [&](int x, int z) {
            int i = (z + Halo) * Side + x + Halo;
            if (ground[i] == -32768)
                ground[i] = query.surface(a.x + x, a.z + z, false).height;
            return ground[i];
        };
        auto put = [&](double X, double Y, double Z, int color, bool root = false) {
            int x = roundJS(X), y = roundJS(Y), z = roundJS(Z);
            if (std::abs(x) >= Halo || std::abs(z) >= Halo)
                throw std::runtime_error("Giant geometry exceeds query halo");
            if (y < -60 || y > Height - 65)
                return;
            int h = g(x, z);
            if (root ? y < h - 2 : y <= h + (color == 14 ? 12 : 0))
                return;
            int col = (z + Halo) * Side + x + Halo;
            auto &v = scratch[col * Height + y + 64];
            if (color == 14 && v && v != 14)
                return;
            v = uint8_t(color);
            bottom[col] = std::min(bottom[col], y + 64);
            upper[col] = std::max(upper[col], y + 64);
        };
        auto ball = [&](double x, double y, double z, double r, int color, bool root = false) {
            int n = int(std::ceil(r));
            for (int dz = -n; dz <= n; dz++)
                for (int dx = -n; dx <= n; dx++)
                    for (int dy = -n; dy <= n; dy++)
                        if (dx * dx + dz * dz + dy * dy <= r * r + .4)
                            put(x + dx, y + dy, z + dz, color, root);
        };
        // Below the centre's ground level, extend each footprint column to its own
        // ground. This avoids both floating downhill bases and flattening hills.
        int foot = int(std::ceil(a.radius));
        for (int z = -foot; z <= foot; z++)
            for (int x = -foot; x <= foot; x++)
                if (x * x + z * z <= a.radius * a.radius + .5)
                    for (int y = g(x, z) - 2; y < a.base; y++)
                        put(x, y, z, 18, true);
        for (int y = 0; y <= a.h; y++) {
            double t = double(y) / a.h,
                   r = std::max(1., a.radius * (1 - .22 * std::min(t / .6, 1.)) *
                                        (t <= .6 ? 1 : 1 - .92 * std::pow((t - .6) / .4, 1.5)));
            double cx = std::cos(a.angle) * a.lean * t, cz = std::sin(a.angle) * a.lean * t;
            int n = int(std::ceil(r));
            for (int z = -n; z <= n; z++)
                for (int x = -n; x <= n; x++)
                    if (x * x + z * z <= r * r + .5)
                        put(cx + x, a.base + y, cz + z,
                            a.base + y <= g(roundJS(cx + x), roundJS(cz + z)) + 2 ? 18 : 17, true);
        }
        // Determine the dry reach before drawing. The last three blocks taper into
        // soil instead of leaving a full-width cut log at the water exclusion edge.
        for (int j = 0; j < 5; j++) {
            double angle = a.angle + j * 6.283185307179586 / 5, len = a.radius + 3 + rand(a.id, 450 + j) * 2;
            int end = int(std::ceil(len));
            for (int step = int(std::floor(a.radius)) + 1; step <= end; step++) {
                int x = roundJS(std::cos(angle) * step), z = roundJS(std::sin(angle) * step);
                bool wet = false;
                for (int dz = -2; dz <= 2 && !wet; dz++)
                    for (int dx = -2; dx <= 2; dx++) {
                        auto s = query.surface(a.x + x + dx, a.z + z + dz, false);
                        if (s.river > 0 && s.water > s.height) {
                            wet = true;
                            break;
                        }
                    }
                if (wet) {
                    end = step - 1;
                    break;
                }
            }
            for (int step = 0; step <= end * 2; step++) {
                double d = step * .5, x = std::cos(angle) * d, z = std::sin(angle) * d;
                double tip = smooth(0, 3., end - d), radius = (d < a.radius ? 1.7 : 1.05) * tip;
                double y = g(roundJS(x), roundJS(z)) + std::max(0., 3 - d * .35) * tip;
                ball(x, y, z, std::max(.4, radius), 18, true);
            }
        }
        // Ground contact is per column, including the edge of each rounded root.
        // Cap peripheral roots to one exposed block and fill down into the soil;
        // this prevents a ball centred on the high bank hovering over the next step.
        for (int col = 0; col < Side * Side; col++) {
            int x = col % Side - Halo, z = col / Side - Halo;
            if (x * x + z * z <= a.radius * a.radius + .5)
                continue;
            auto data = scratch.data() + col * Height;
            int high = -1, h = 0;
            for (int y = bottom[col]; y <= upper[col]; y++)
                if (data[y] == 18) {
                    high = y;
                    data[y] = 0;
                }
            if (high < 0)
                continue;
            h = g(x, z);
            high = std::min(high, h + 65);
            for (int y = h - 1; y <= high - 64; y++)
                put(x, y, z, 18, true);
        }
        for (auto const &t : a.tiers)
            for (int y = int(std::ceil(t.base)); y <= t.top; y++) {
                double u = (y - t.base) / (t.top - t.base),
                       r = t.radius * std::pow(1 - u, a.shape == 2 ? .72 : 1.05);
                double cx = std::cos(a.angle) * a.lean * y / a.h + t.dx,
                       cz = std::sin(a.angle) * a.lean * y / a.h + t.dz;
                int n = int(std::ceil(r * 1.25));
                for (int z = -n; z <= n; z++)
                    for (int x = -n; x <= n; x++) {
                        double ang = std::atan2(double(z), double(x));
                        double edge = r * (1 + .11 * std::sin((a.shape == 1 ? 5 : 3) * ang + t.phase) +
                                           .05 * std::sin(7 * ang + a.angle));
                        double rx = x * std::cos(a.angle) + z * std::sin(a.angle),
                               rz = -x * std::sin(a.angle) + z * std::cos(a.angle);
                        if (rx * rx / (a.aspect * a.aspect) + rz * rz * a.aspect * a.aspect <= edge * edge)
                            put(cx + x, a.base + y, cz + z, 14);
                    }
            }
        for (auto const &b : a.limbs) {
            double x0 = std::cos(a.angle) * a.lean * b.base / a.h,
                   z0 = std::sin(a.angle) * a.lean * b.base / a.h;
            int color = std::abs(std::cos(b.angle)) > .7 ? 15 : 16, steps = int(std::ceil(b.reach * 2));
            for (int i = 0; i <= steps; i++) {
                double t = double(i) / steps, x = x0 + std::cos(b.angle) * b.reach * t,
                       z = z0 + std::sin(b.angle) * b.reach * t,
                       y = a.base + b.base + b.rise * t - 1.6 * std::sin(t * 3.141592653589793);
                ball(x, y, z, 1.65 - t * .95, color);
                if (!b.bare && t > .42)
                    ball(x, y + .7, z, 2.8 - t * .7, 14);
            }
        }
        // Keep the living upper leader covered even when the crown bends sideways.
        // This sleeve applies only to the vertical leader, not the exposed low limbs.
        std::vector<std::array<int, 3>> leader;
        for (int col = 0; col < Side * Side; col++)
            for (int y = std::max(bottom[col], a.base + int(std::ceil(a.crownBase)) + 4 + 64);
                 y <= upper[col]; y++)
                if (scratch[col * Height + y] == 17)
                    leader.push_back({col % Side - Halo, y - 64, col / Side - Halo});
        for (auto p : leader)
            for (auto d : std::array<std::array<int, 3>, 6>{
                     {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}})
                put(p[0] + d[0], p[1] + d[1], p[2] + d[2], 14);
        double tipRadius = (a.shape == 0 ? 1.15 : a.shape == 1 ? 2.1 : 1.5) + rand(a.id, 459) * .65;
        ball(std::cos(a.angle) * a.lean, a.base + a.h, std::sin(a.angle) * a.lean, tipRadius, 14);
        // Scan only occupied vertical intervals. Never emit or truncate a tree at
        // the current chunk edge: the full model is clipped by Engine::chunk.
        for (int col = 0; col < Side * Side; col++)
            for (int y = bottom[col]; y <= upper[col];) {
                auto data = scratch.data() + col * Height;
                int end = y + 1;
                while (end <= upper[col] && data[end] == data[y])
                    end++;
                if (data[y]) {
                    a.voxels += end - y;
                    a.runs.push_back({int16_t(col % Side - Halo), int16_t(col / Side - Halo), int16_t(y - 64),
                                      int16_t(end - y), data[y]});
                }
                y = end;
            }
        if (a.voxels > 60000 || a.runs.size() > 9000)
            throw std::runtime_error("Native giant budget exceeded");
    }
};
}
