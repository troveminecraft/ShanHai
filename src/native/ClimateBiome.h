#pragma once
#include "../ForestBiomeIds.h"
#include "Surface.h"

namespace nativegen {
inline int encodedClimateBiome(Surface const &s, bool elevationVariants) {
    if (s.climateBiome >= 0)
        return s.climateBiome;
    return elevationVariants && s.snowCover > .70 && s.biome < 29 ? s.biome + 29 : s.biome;
}
}
