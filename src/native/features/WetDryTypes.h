#pragma once
#include "../Noise.h"
#include "../Surface.h"

namespace nativegen::features {
inline constexpr uint16_t SwampMud = 85, SwampLily = 86, SwampReeds = 87, DryBush = 88, AcaciaWood = 89,
                          CocoaBase = 90;
struct WetDryTree {
    int x = 0, z = 0, g = 0, h = 0;
    bool swamp = false;
    double phase = 0, priority = 0;
};
}
