#pragma once
#include "LegacySiteTypes.h"
#include "../Surface.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace nativegen {
struct TreeRun {
    int16_t x, z, lo, n;
    uint8_t color;
};
}

namespace nativegen::features {
inline constexpr std::array<uint8_t, 19> LegacyModelBlocks{19, 20, 6,  21, 22, 20, 7,  24, 19, 2,
                                                           11, 25, 26, 10, 13, 34, 35, 12, 61};

// Borrows a single chunk and its final surface snapshot. Ordinary features and
// footprint giants round down, clip to this volume, and preserve its fluids.
class LegacyChunkWriter {
    int x0, z0, height;
    std::span<uint16_t> blocks;
    std::array<Surface, 256> const &surfaces;

  public:
    LegacyChunkWriter(int x, int z, int generatedHeight, std::span<uint16_t> raw,
                      std::array<Surface, 256> const &samples)
        : x0(x), z0(z), height(generatedHeight), blocks(raw), surfaces(samples) {}

    void operator()(double X, double Y, double Z, int id) const {
        int x = int(std::floor(X)) - x0, y = int(std::floor(Y)), z = int(std::floor(Z)) - z0;
        if (x < 0 || x >= 16 || z < 0 || z >= 16 || y < -64 || y > height - 65)
            return;
        auto const &surface = surfaces[z * 16 + x];
        if (y > surface.height && (y <= surface.water || y <= surface.lava))
            return;
        blocks[(z * 16 + x) * height + y + 64] = uint8_t(id);
    }

    // Full terrain receives vertically bounded runs from the complete model.
    // Its historical rule fills non-river columns in bulk and skips river water.
    void terrainGiantRun(int X, int Z, TreeRun const &run) const {
        int x = X - x0, z = Z - z0;
        if (x < 0 || x >= 16 || z < 0 || z >= 16)
            return;
        auto column = blocks.data() + (z * 16 + x) * height;
        auto const &surface = surfaces[z * 16 + x];
        if (surface.river == 0) {
            std::fill(column + run.lo + 64, column + run.lo + run.n + 64, LegacyModelBlocks[run.color]);
        } else {
            for (int y = run.lo; y < run.lo + run.n; ++y) {
                if (y <= surface.height || y > surface.water)
                    column[y + 64] = LegacyModelBlocks[run.color];
            }
        }
    }
};

template <class Keep, class Put>
void writeSmallTrees(std::span<SmallTree const> trees, Keep const &keep, Put const &put) {
    constexpr int logs[5]{12, 10, 14, 16, 10}, leaves[5]{13, 11, 15, 17, 11};
    for (auto const &tree : trees) {
        if (tree.type != 5 && !keep(tree.x, tree.z))
            continue;
        int x = tree.x, z = tree.z, h = tree.h, type = tree.type;
        double ground = tree.ground, radius = tree.radius;
        if (type == 5) {
            for (int y = 1; y <= h; ++y)
                put(x, ground + y, z, 18);
            continue;
        }
        put(x, ground, z, 3);
        double ry = type == 0 ? h * .65 : type == 3 ? 1.2 : radius * .8, cy = ground + h;
        for (int dz = -int(std::ceil(radius)); dz <= int(std::ceil(radius)); ++dz) {
            for (int dx = -int(std::ceil(radius)); dx <= int(std::ceil(radius)); ++dx) {
                for (int dy = -int(std::ceil(ry)); dy <= int(std::ceil(ry)); ++dy) {
                    double cr = type == 0 ? radius * (1 - (dy + ry) / (2 * ry)) + .3 : radius;
                    if ((dx * dx + dz * dz) / (cr * cr) + (type == 0 ? 0 : dy * dy / (ry * ry)) <= 1) {
                        put(x + dx, cy + dy, z + dz, leaves[type]);
                    }
                }
            }
        }
        for (int y = 1; y <= h; ++y)
            put(x, ground + y, z, logs[type]);
    }
}

template <class Giants, class Keep, class Model>
void prepareGiantModels(Giants const &giants, Keep const &keep, Model const &model) {
    for (auto const &giant : giants)
        if (keep(giant->x, giant->z))
            model(*giant);
}

// A structure footprint checks each anchor once per pass, then emits each
// matching run through the same clipped, fluid-aware writer as small trees.
template <class Giants, class Keep, class Put>
void writeFootprintGiants(Giants const &giants, Keep const &keep, Put const &put) {
    for (bool leaves : {true, false})
        for (auto const &giant : giants) {
            if (!keep(giant->x, giant->z))
                continue;
            for (auto const &run : giant->runs) {
                if ((run.color == 14) != leaves)
                    continue;
                for (int y = run.lo; y < run.lo + run.n; ++y) {
                    put(giant->x + run.x, y, giant->z + run.z, LegacyModelBlocks[run.color]);
                }
            }
        }
}

// Terrain uses a per-run anchor check before the color or chunk-edge checks.
template <class Giants, class Keep, class Writer>
void writeTerrainGiants(Giants const &giants, Keep const &keep, Writer const &writer) {
    for (bool leaves : {true, false})
        for (auto const &giant : giants)
            for (auto const &run : giant->runs) {
                if (!keep(giant->x, giant->z))
                    continue;
                if ((run.color == 14) != leaves)
                    continue;
                writer.terrainGiantRun(giant->x + run.x, giant->z + run.z, run);
            }
}
}
