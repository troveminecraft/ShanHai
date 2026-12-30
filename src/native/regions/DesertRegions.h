#pragma once
#include "../Noise.h"

namespace nativegen::regional {
struct DesertSite {
    bool valid;
    double x, z, rx, rz;
};

// Game coordinates. The older regional formats use this same grid and range.
class DesertRegions {
    static constexpr double Grid = 6144., Low = .40, Span = .20;
    static constexpr double RadiusX = 1900., RadiusZ = 1850.;
    Cache<uint64_t, DesertSite> sites{64};

    // Perlin::at blends four corner dot products; each lies in [-2,2].
    // Beyond 1.40 radii even its largest negative displacement (.055*2)
    // leaves distance above the outer edge at 1.25. The extra .04 leaves
    // room around the numerical boundary. A skipped owner contributes zero.
    static bool withinReach(double coordinate, int owner, double radius) noexcept {
        return coordinate >= (owner + Low) * Grid - 1.40 * radius &&
               coordinate <= (owner + Low + Span) * Grid + 1.40 * radius;
    }

  public:
    template <class CenterAllowed, class Inland>
    static J build(int gx, int gz, uint32_t seed, CenterAllowed &&centerAllowed, Inland &&inland) {
        double x = (gx + Low + Span * hash01(gx, gz, seed ^ 63201)) * Grid;
        double z = (gz + Low + Span * hash01(gx, gz, seed ^ 63203)) * Grid;
        bool valid =
            hash01(gx, gz, seed ^ 63205) < .45 && centerAllowed(roundJS(x) + 32768, roundJS(z) + 32768);
        for (int dz = -3; dz <= 3 && valid; ++dz)
            for (int dx = -3; dx <= 3 && valid; ++dx)
                valid = inland(roundJS(x + dx * 880) + 32768, roundJS(z + dz * 880) + 32768);
        return J{{"valid", valid}, {"x", x}, {"z", z}, {"rx", RadiusX}, {"rz", RadiusZ}};
    }

    template <class Resolve, class EdgeNoise>
    double weight(double x, double z, Resolve &&resolve, EdgeNoise &&noise) {
        int gx = int(std::floor(x / Grid)), gz = int(std::floor(z / Grid));
        double weight = 0, edge = 0;
        bool sampledEdge = false;
        for (int b = gz - 1; b <= gz + 1; ++b) {
            if (!withinReach(z, b, RadiusZ))
                continue;
            for (int a = gx - 1; a <= gx + 1; ++a) {
                if (!withinReach(x, a, RadiusX))
                    continue;
                auto site = sites.get(key2(a, b), [&] {
                    auto saved = resolve(a, b);
                    return DesertSite{saved->at("valid"), saved->at("x"), saved->at("z"), saved->at("rx"),
                                      saved->at("rz")};
                });
                if (!site.valid)
                    continue;
                if (!sampledEdge) {
                    edge = .055 * noise(x / 450., z / 450.);
                    sampledEdge = true;
                }
                double distance = std::hypot((x - site.x) / site.rx, (z - site.z) / site.rz) + edge;
                weight = std::max(weight, 1 - smooth(.72, 1.25, distance));
            }
        }
        return weight;
    }
};
} // namespace nativegen::regional
