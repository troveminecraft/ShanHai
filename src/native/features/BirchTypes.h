#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace nativegen::features {
struct BirchCell {
    int x, y, z;
    uint16_t block;
};
struct BirchTree {
    int x = 0, z = 0, ground = 0, height = 0;
    std::vector<BirchCell> cells;
    std::array<float, 289> litter{};
};
struct BirchStandSite {
    int x = 0, z = 0, ground = 0, height = 0;
    bool oak = false;
    double priority = 0;
};
struct BirchOakCell {
    int x, y, z;
    uint16_t block;
};
struct BirchOak {
    BirchStandSite site;
    std::vector<BirchOakCell> cells;
    std::array<float, 529> litter{};
};
inline std::array<int, 3> birchRotate(int x, int y, int z, int yaw) {
    for (int i = 0; i < yaw; i++) {
        int v = x;
        x = z;
        z = -v;
    }
    return {x, y, z};
}
}
