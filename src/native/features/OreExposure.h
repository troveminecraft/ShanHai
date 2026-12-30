#pragma once
#include "OreExposureTypes.h"
#include "StoneGrotto.h"
#include "../Noise.h"
#include "../Surface.h"
#include <span>

namespace nativegen::features {
// A synchronous read-only view of already loaded sparse grotto intervals and
// the landscape noise. It cannot load/generate a chunk, query a Field or retain
// an Engine. The source index and noise need only outlive this call.
template <class Noise> class OreExposureView {
    GrottoColumns const *grottos;
    Noise const &landscape;
    struct ColumnRuns {
        std::span<GrottoRun const> values;
        int column = 0;
    };
    ColumnRuns runs(int X, int Z) const {
        if (!grottos)
            return {};
        int cx = int(std::floor(X / 16.)), cz = int(std::floor(Z / 16.));
        auto it = grottos->find(key2(cx, cz));
        if (it == grottos->end())
            return {};
        return {it->second, (Z - cz * 16) * 16 + X - cx * 16};
    }

  public:
    OreExposureView(GrottoColumns const *g, Noise const &n) : grottos(g), landscape(n) {}
    bool grottoAir(int X, int y, int Z) const {
        auto list = runs(X, Z);
        for (auto const &r : list.values)
            if (r.column == list.column && r.block == 0 && y >= r.lo && y <= r.hi)
                return true;
        return false;
    }
    void appendGrotto(int X, int Z, OreHaloCarves &out) const {
        auto list = runs(X, Z);
        for (auto const &r : list.values)
            if (r.column == list.column)
                out.grotto.push_back({r.lo, r.hi, r.block});
    }
    double landscapeAt(double x, double z) const {
        return landscape.at(x, z);
    }
};

// Reconstruct only the conservative post-terrain air exclusions. The order of
// grotto, main rift, lateral alcove and detail tunnel checks is intentional.
template <class View>
bool oreCarveAir(Surface const &s, int X, int y, int Z, OreHaloCarves const &a, View const &view) {
    for (auto const &r : a.grotto)
        if (r.block == 0 && y >= r.lo && y <= r.hi)
            return true;
    auto const &p = a.rift;
    if (p.valid) {
        int floor = std::max(-59, p.floor), hi = p.top;
        if (p.distance > p.opening) {
            double side = clamp((p.distance - p.opening) / std::max(.001, p.undercut), 0., 1.);
            hi = std::min(p.top - 3, floor + int(std::floor((p.top - floor) * (1 - side))));
        }
        double outer = clamp((p.distance - p.opening - 2) / std::max(.001, p.undercut), 0., 1.);
        int liningTop = std::min(p.top, floor + int(std::floor((p.top - floor) * (1 - outer))));
        if (liningTop > floor && y > floor && y <= hi)
            return true;
        if (s.superGlacier > .5 && p.distance > p.opening && p.distance < p.opening + p.undercut + 1.7) {
            double broad = view.landscapeAt(X / 61., Z / 61.),
                   fine = view.landscapeAt(X / 13. + 17, Z / 13. - 11);
            int mid = p.top - 12 - int(4 * fine), span = 2 + int(2 * smooth(.20, .55, broad));
            if (broad > .20 && y >= std::max(p.floor + 4, mid - span) && y <= std::min(p.top - 5, mid + span))
                return true;
        }
    }
    for (auto const &d : a.details) {
        double dx = X - d.x, dz = Z - d.z, u = dx * std::cos(d.angle) + dz * std::sin(d.angle),
               v = -dx * std::sin(d.angle) + dz * std::cos(d.angle) - 1.2 * std::sin(u / 7.);
        if (u < 0 || u > 24 || std::abs(v) > 2.8)
            continue;
        int span = int(std::floor(2.8 * std::sqrt(std::max(0., 1 - v * v / 7.84)))), mid = d.y + int(u * .9);
        if (y >= mid - span && y <= mid + span)
            return true;
    }
    return false;
}

// One owner per generating Engine/recipe, with the historical 1,024-column
// FIFO capacity. Views and the inline cold-path builder are never retained.
// Cache keys intentionally remain X/Z only: a recipe's surface and plans are
// immutable during generation, including when callers change query order.
class OreExposureCache {
    Cache<uint64_t, std::shared_ptr<OreHaloCarves const>> columns{1024};

  public:
    // Precondition: the caller already tested original terrain material for air.
    // Existing air must short-circuit before this conservative overlay query.
    template <class View, class BuildIce>
    bool afterMaterialAir(Surface const &s, int wx, int y, int wz, View const &view,
                          BuildIce const &buildIce) {
        int X = wx - 32768, Z = wz - 32768;
        // Ordinary columns must neither allocate descriptors nor visit ice planners.
        if (s.glacier <= .65)
            return view.grottoAir(X, y, Z);
        auto a = columns.get(key2(X, Z), [&]() -> std::shared_ptr<OreHaloCarves const> {
            auto out = std::make_shared<OreHaloCarves>();
            view.appendGrotto(X, Z, *out);
            buildIce(*out, X, Z);
            return out;
        });
        return oreCarveAir(s, X, y, Z, *a, view);
    }
};
}
