#pragma once
#include "Noise.h"
namespace nativegen {
// Immutable, owner-planned landform. The lip is the present headwall after
// retreat; the original ledge lies downstream at `retreat`.
struct WaterfallLandform {
    double x = 0, z = 0, nx = 0, nz = 0, upper = 0, lower = 0, radius = 0, retreat = 0, runout = 0;
};
struct WaterfallSection {
    int cutLow = -32768, cutHigh = -32768;
    double poolDepth = 0;
    bool rock = false;
    int icicleDepth = 0;
};

// All columns of a lip use the same seed and spacing. The cone cross-sections
// narrow downward, attaching the longest traces to just a few points on the roof.
inline int lipIcicleDepth(WaterfallLandform const &f, double u, double w, uint32_t seed) {
    if (std::abs(u + 1.) > 3.5)
        return 0;
    int x = roundJS(f.x), z = roundJS(f.z);
    int count = 3 + int(hash01(x, z, seed ^ 52901) > .5);
    double spacing = 1.65 * f.radius / count;
    int depth = 0;
    for (int k = 0; k < count; ++k) {
        auto pick = [&](uint32_t salt) { return hash01(x, z, seed ^ (salt + 17 * k)); };
        double side = (k - (count - 1) * .5 + (pick(52903) - .5) * .24) * spacing;
        double across = std::min(2.9, spacing * (.33 + .07 * pick(52905)));
        double length = std::min((f.upper - f.lower) * .32, 8 + 17 * pick(52907));
        double q = std::hypot((u + 1. + (pick(52909) - .5) * .7) / 1.85, (w - side) / across);
        if (q < 1)
            depth = std::max(depth, int(std::ceil(length * (1 - q))));
    }
    return depth;
}

inline WaterfallSection erodedWaterfallSection(WaterfallLandform const &f, double x, double z,
                                               uint32_t seed) {
    double dx = x - f.x, dz = z - f.z, u = dx * f.nx + dz * f.nz, w = -dx * f.nz + dz * f.nx;
    double side = 1 - smooth(.62 * f.radius, f.radius, std::abs(w));
    WaterfallSection out;
    double drop = f.upper - f.lower;
    // The same halo (radius + 16) indexes the waterfall even at oblique bearings.
    double setback = std::min(f.radius + 8., 6. + drop * .085) * side;
    if (side <= 0 || u < -setback || u > f.runout)
        return out;
    out.rock = true;
    if (u < 1.5) {
        // Invert an elliptical wall profile. At maximum upstream retreat the roof
        // and toe meet at a single height instead of ending in a tall vertical slot.
        double penetration = clamp(-u / setback, 0., 1.);
        double span = std::sqrt(std::max(0., 1. - penetration * penetration)) * side;
        double toe = f.lower + 2., roof = f.upper - 7., middle = toe + (roof - toe) * .47;
        out.cutLow = int(std::ceil(middle - (middle - toe) * span));
        out.cutHigh = int(std::floor(middle + (roof - middle) * span));
        if (out.cutHigh < out.cutLow)
            out.cutLow = out.cutHigh = -32768;
        out.icicleDepth = lipIcicleDepth(f, u, w, seed);
    }
    out.poolDepth = (1 - smooth(.1 * f.radius, 1.8 * f.radius, std::abs(u - 3.))) * side * (6. + .035 * drop);
    return out;
}
inline WaterfallSection waterfallSection(WaterfallLandform const &f, double x, double z) {
    double dx = x - f.x, dz = z - f.z, u = dx * f.nx + dz * f.nz, w = -dx * f.nz + dz * f.nx;
    double side = 1 - smooth(.62 * f.radius, f.radius, std::abs(w));
    WaterfallSection out;
    if (side <= 0 || u < -14 || u > f.runout)
        return out;
    out.rock = true;
    // A recessed lower wall leaves a 7-block resistant lip. This is a finite
    // open alcove under existing rock, never an added roof or a solid water tube.
    double undercut = 5. + std::min(7., f.radius * .5);
    if (u < 1.5 && u > -undercut) {
        double open = side * smooth(-undercut, 0., u);
        out.cutLow = int(std::ceil(f.lower + 3 + (1 - open) * 12));
        out.cutHigh = int(std::floor(f.upper - 7 - (1 - open) * std::min(24., (f.upper - f.lower) * .3)));
        if (out.cutHigh < out.cutLow)
            out.cutLow = out.cutHigh = -32768;
    }
    // The impact hollow fades into the downstream bed; only existing wet
    // columns are deepened by the caller, so no new uncontained water is added.
    double pool = 1 - smooth(.1 * f.radius, 1.8 * f.radius, std::abs(u - 3.));
    out.poolDepth = pool * side * (6. + .035 * (f.upper - f.lower));
    return out;
}
}
