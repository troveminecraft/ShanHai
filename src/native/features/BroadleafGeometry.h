#pragma once
#include "BroadleafTypes.h"
#include "TreePoint.h"
#include "../Noise.h"

namespace nativegen::features {
// Pure value geometry shared by placement and existing inspection consumers.
inline std::vector<TreePoint> broadleafSpine(Broadleaf const &a, uint32_t terrainSeed) {
    std::vector<TreePoint> points;
    int top = a.h - std::max(3, a.h / 8);
    double bend = 2. + hash01(a.x, a.z, terrainSeed ^ 2471) * 3.;
    int style = int(hash01(a.x, a.z, terrainSeed ^ 2472) * 4);
    for (int y = 1; y <= top; y++) {
        double t = double(y - 1) / std::max(1, top - 1), forward = bend * t, side = 0;
        if (style == 0)
            forward = bend * std::sin(t * 3.141592653589793 * .8);
        if (style == 1) {
            forward = bend * t;
            side = bend * .65 * std::sin(t * 6.283185307) * t;
        }
        if (style == 2) {
            forward = bend * t * t;
            side = bend * .5 * std::sin(t * 3.141592653589793);
        }
        if (style == 3) {
            forward = bend * std::sin(t * 3.141592653589793);
            side = bend * .6 * t;
        }
        points.push_back({a.x + roundJS(std::cos(a.phase) * forward - std::sin(a.phase) * side), a.ground + y,
                          a.z + roundJS(std::sin(a.phase) * forward + std::cos(a.phase) * side)});
    }
    return points;
}
}
