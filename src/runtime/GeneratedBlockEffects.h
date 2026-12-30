#pragma once
#include "../SnowLayers.h"
#include "../native/ForestPalette.h"

namespace terrain_runtime {

// The encoded chunk describes terrain before structure reservations. Extra
// layers and block entities belong to the surviving primary
// block. Y here is relative to the bottom of the native volume.
template <class State, class ReadPrimary, class Visit>
void visitRetainedRun(int column, int firstY, int count, State expected, ReadPrimary const &read,
                      Visit visit) {
    int x = column % 16, z = column / 16;
    for (int y = firstY; y < firstY + count; ++y) {
        if (read(x, y, z) == expected)
            visit(y);
    }
}

template <class State, class Palette, class ReadPrimary, class Place>
void placeRetainedSnowPlants(std::span<terrain_snow::Plant const> plants, State coveredSnow,
                             Palette const &palette, ReadPrimary const &read, Place place) {
    for (auto plant : plants) {
        int x = plant.column % 16, z = plant.column / 16;
        if (read(x, plant.y, z) != coveredSnow)
            continue;
        bool tall = plant.block == 38 || plant.block == 40;
        if (tall && read(x, plant.y + 1, z) != palette[plant.block + 1])
            continue;
        place(plant);
    }
}

inline bool carriesGeneratedWater(int id) {
    return id == 49 || id == 50 || (id >= 56 && id <= 60) || id == nativegen::forest_palette::WetRoots;
}

} // namespace terrain_runtime
