#pragma once
#include "LegacyVegetation.h"
#include <memory>
#include <vector>

namespace nativegen {
struct CrownTier {
    double base, top, radius, dx, dz, phase;
};
struct Limb {
    double angle, base, reach, rise;
    bool bare;
};
struct Giant {
    int id = 0, x = 0, z = 0, base = 0, h = 0, extent = 0, footLo = 0, footHi = 0, shape = 0, voxels = 0;
    double radius = 0, angle = 0, lean = 0, crownRadius = 0, crownBase = 0, aspect = 1;
    std::vector<CrownTier> tiers;
    std::vector<Limb> limbs;
    std::vector<TreeRun> runs;
};
}

namespace nativegen::features {
struct GiantSite {
    int id, x, z;
    double radius;
};
inline constexpr int GiantHalo = 28, GiantSide = 2 * GiantHalo + 1;
}
