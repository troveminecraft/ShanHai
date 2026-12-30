#pragma once

namespace forest_capabilities {
inline constexpr int Dark = 58, Pale = 59, Cherry = 60, Mangrove = 61, Dappled = 62;
inline constexpr int SnowyCherry = 63, GlacialHighPeaks = 64;
inline constexpr bool biome(int id) {
    return id >= Dark && id <= Dappled;
}
}
