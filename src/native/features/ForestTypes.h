#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace nativegen::features {
struct ForestCell {
    int x, y, z;
    uint16_t block;
    uint8_t phase;
};
struct ForestTree {
    int x = 0, z = 0, ground = 0, height = 0, biome = 0, width = 1, stemBottom = 0, leafColor = 0,
        fallenLength = 0, fallenAxis = 0;
    std::array<int, 4> feet{};
    std::array<std::array<int, 3>, 4> rootFeet{};
    double angle = 0, crown = 0;
    bool heart = false, exceptional = false;
};
struct ForestModel {
    ForestTree tree;
    std::vector<ForestCell> cells;
};
}
