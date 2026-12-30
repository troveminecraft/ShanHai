#pragma once
#include "../../ForestCapabilities.h"
#include "../Noise.h"
#include "../Surface.h"

namespace nativegen::features {
inline bool forestTreeKept(int x, int z, uint32_t seed, bool forestDesign) {
    return !forestDesign || hash01(x, z, seed ^ 51971) < .75;
}

inline bool forestLandHabitat(Surface const &surface) {
    return forest_capabilities::biome(surface.biome) && !surface.kind && !surface.lake && !surface.river &&
           surface.water < surface.height && surface.lava < surface.height && surface.stone < .01 &&
           surface.barren < .01 && surface.cliffLow == -32768;
}

inline bool glacierVegetationKept(Surface const &surface, int x, int z, uint32_t seed) {
    return surface.glacierVegetation >= 1 || hash01(x, z, seed ^ 73129) < surface.glacierVegetation;
}
}
