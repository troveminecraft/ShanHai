#include "runtime/GeneratedBlockEffects.h"
#include <algorithm>
#include <iostream>

namespace {
void check(bool ok, char const *failure) {
    if (!ok)
        throw std::runtime_error(failure);
}

// Use Bedrock's x/z/y volume order and the encoded chunk's z/x column
// number so swapping coordinates or using the generated height as a stride
// fails, including a 384-high recipe in a taller native dimension.
void checkEffects(int generated, int nativeHeight) {
    constexpr int covered = 600;
    std::vector<int> primary(256 * nativeHeight);
    std::array<int, 256> palette{};
    for (int i = 0; i < 256; ++i)
        palette[i] = i + 1000;
    auto read = [&](int x, int y, int z) -> int & { return primary.at((x * 16 + z) * nativeHeight + y); };
    std::vector<terrain_snow::Plant> plants{
        {49, 4, 36}, {20, uint16_t(generated - 1), 37}, {222, 142, 38}, {201, 178, 40}, {13, 73, 37}};
    for (auto p : plants) {
        read(p.column % 16, p.y, p.column / 16) = covered;
        if (p.block == 38 || p.block == 40)
            read(p.column % 16, p.y + 1, p.column / 16) = palette[p.block + 1];
    }
    // Two different filters removed the snow cell and the upper plant half.
    read(1, 4, 3) = palette[0];
    read(201 % 16, 179, 201 / 16) = palette[0];
    read(13, 73, 0) = palette[146]; // ordinary snow lacks the covered state
    std::vector<int> surviving;
    terrain_runtime::placeRetainedSnowPlants(plants, covered, palette, read,
                                             [&](auto p) { surviving.push_back(p.column); });
    check(surviving == std::vector<int>{20, 222},
          "snow plant restored after removal or lost from retained snow");

    for (int id : {nativegen::forest_palette::Heart, nativegen::forest_palette::WetRoots, 49, 50, 56, 60}) {
        int column = 141, first = generated - 4;
        for (int k = 0; k < 4; ++k)
            read(column % 16, first + k, column / 16) = palette[id];
        read(column % 16, first + 1, column / 16) = palette[0];
        read(column % 16, first + 3, column / 16) = palette[2];
        std::vector<int> cells;
        terrain_runtime::visitRetainedRun(column, first, 4, palette[id], read,
                                          [&](int y) { cells.push_back(y); });
        check(cells == std::vector<int>{first, first + 2},
              "secondary water or heart actor targeted the wrong block");
        check(terrain_runtime::carriesGeneratedWater(id) == (id != nativegen::forest_palette::Heart),
              "water carrier classification");
    }
    for (int id : {0, 2, 48, 51, 55, 61})
        check(!terrain_runtime::carriesGeneratedWater(id), "non-aquatic material gained water");
}
}
int main() {
    checkEffects(384, 384);
    checkEffects(384, 576);
    checkEffects(576, 576);
    std::cout
        << "Retained snow plants, wet roots and heart block-entity effects passed on three height layouts\n";
}
