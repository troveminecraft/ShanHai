#pragma once
#include "LegacyVegetation.h"
#include "../Noise.h"

namespace nativegen::features {
// Geometry reads only glacier cover, base height, and the old village grid.
// The host supplies the grid lazily because only village type zero uses it.
template <class Terrain, class Grid> struct LegacyStructureView {
    Terrain &terrain;
    Grid grid;
    double glacierAt(int x, int z) const {
        return terrain.surface(x, z, false).glacier;
    }
    int groundAt(int x, int z) const {
        return terrain.base(x, z).height;
    }
};

template <class Source, class Put>
void writeLegacyStructures(int x0, int z0, uint32_t seed, std::span<Structure const> structures,
                           Source const &source, Put const &put) {
    auto box = [&](double x, double z, int base, double gy, double sx, double sy, double sz, int color) {
        for (int zz = std::max(z0, int(std::ceil(z - sz / 2))); zz < z + sz / 2 && zz < z0 + 16; ++zz) {
            for (int xx = std::max(x0, int(std::ceil(x - sx / 2))); xx < x + sx / 2 && xx < x0 + 16; ++xx) {
                for (int yy = int(std::ceil(base + gy - sy / 2)); yy < base + gy + sy / 2; ++yy) {
                    put(xx, yy, zz, LegacyModelBlocks[color]);
                }
            }
        }
    };
    auto house = [&](int x, int z, int w, int d, int h, int c = 0, int roof = 1) {
        int base = source.groundAt(x, z);
        box(x, z, base, .5, w, 1, d, c);
        box(x - w / 2. + .5, z, base, h / 2., 1, h, d, c);
        box(x + w / 2. - .5, z, base, h / 2., 1, h, d, c);
        box(x, z + d / 2. - .5, base, h / 2., w, h, 1, c);
        box(x - (w + 2) / 4., z - d / 2. + .5, base, h / 2., (w - 2) / 2., h, 1, c);
        box(x + (w + 2) / 4., z - d / 2. + .5, base, h / 2., (w - 2) / 2., h, 1, c);
        box(x, z - d / 2. + .5, base, h - 1, w, 2, 1, c);
        box(x, z, base, h + .5, w + 2, 1, d + 2, roof);
    };
    for (auto const &site : structures) {
        if (source.glacierAt(site.x, site.z) > .15)
            continue;
        int x = site.x, z = site.z, ground = source.groundAt(x, z);
        if (site.type == 0) {
            int gx = int(std::floor(x / source.grid())), gz = int(std::floor(z / source.grid()));
            int count = 5 + int(hash01(gx, gz, seed ^ 131) * 4);
            for (int i = 0; i < count; ++i) {
                double angle = double(i) / count * 6.283185307179586;
                house(x + roundJS(std::cos(angle) * 24), z + roundJS(std::sin(angle) * 24), 9, 11, 6);
            }
        } else if (site.type == 1) {
            house(x, z, 23, 23, 9, 2, 3);
            box(x, z, ground, 11, 15, 3, 15, 3);
            box(x, z, ground, 14, 7, 3, 7, 2);
        } else if (site.type == 2) {
            house(x, z, 19, 21, 8, 4, 5);
            box(x, z, ground, 10, 13, 3, 15, 4);
        } else if (site.type == 3) {
            house(x, z, 9, 9, 4, 6, 6);
        } else if (site.type == 4) {
            house(x, z, 9, 25, 5, 7, 7);
            box(x, z, ground, 10, 1, 16, 1, 7);
        } else {
            house(x, z, 9, 11, 5, 7, 8);
        }
    }
}
}
