#pragma once
#include "../../ForestCapabilities.h"
#include "../Noise.h"
#include "../Surface.h"
#include <span>

namespace nativegen::features {
struct ForestMushroom {
    int x, z, g, h, r;
    bool red;
};

// Emit the complete stem and cap in model order. A red lower cap has hollow
// sides. Chamfered corners expose both outward faces on adjacent cap blocks.
template <class Put> void emitForestMushroom(ForestMushroom const &site, Put const &put) {
    for (int y = 1; y < site.h; ++y)
        put(site.x, site.g + y, site.z, 167);
    int low = site.red ? site.h - 3 : site.h;
    for (int y = low; y <= site.h; ++y) {
        int radius = site.red ? (y == site.h ? 1 : 2) : 3;
        auto inside = [&](int x, int z) {
            return std::abs(x) <= radius && std::abs(z) <= radius &&
                   !((!site.red || y < site.h) && std::abs(x) == radius && std::abs(z) == radius);
        };
        for (int dz = -radius; dz <= radius; ++dz)
            for (int dx = -radius; dx <= radius; ++dx) {
                if ((!site.red || y < site.h) && std::abs(dx) == radius && std::abs(dz) == radius)
                    continue;
                if (site.red && y < site.h && std::abs(dx) < radius && std::abs(dz) < radius)
                    continue;
                int sideX = dx < 0 && !inside(dx - 1, dz) ? -1 : dx > 0 && !inside(dx + 1, dz) ? 1 : 0;
                int sideZ = dz < 0 && !inside(dx, dz - 1) ? -1 : dz > 0 && !inside(dx, dz + 1) ? 1 : 0;
                int state = 5 + sideX + sideZ * 3;
                put(site.x + dx, site.g + y, site.z + dz, (site.red ? 158 : 149) + state - 1);
            }
    }
}

// One seeded worker owns its candidates, including rejected footprints. The
// source and canopy query are borrowed only during the synchronous call.
class ForestMushrooms {
    uint32_t const seed;
    Cache<uint64_t, ForestMushroom> candidates{1024};

    template <class Source> static bool habitat(Surface const &s, Source const &source) {
        return (s.mushroom || s.biome == 9 || s.biome == 10 || s.biome == 23 ||
                s.biome == forest_capabilities::Dark) &&
               !source.coniferHabitat(s) && s.H >= .45 && !s.kind && !s.lake && !s.river && s.stone < .01 &&
               s.barren < .01 && s.iceHabitat < .01;
    }

  public:
    explicit ForestMushrooms(uint32_t terrainSeed) : seed(terrainSeed) {}

    template <class Source> ForestMushroom site(int gx, int gz, Source const &source) {
        return candidates.get(key2(gx, gz), [&] {
            auto random = [&](int k) { return hash01(gx, gz, seed ^ (52100 + k)); };
            ForestMushroom candidate{gx * 24 + 5 + int(random(1) * 14),
                                     gz * 24 + 5 + int(random(2) * 14),
                                     0,
                                     0,
                                     0,
                                     random(3) < .5};
            auto s = source.surface(candidate.x, candidate.z);
            if (!source.plantKept(s, candidate.x, candidate.z) || !habitat(s, source) ||
                random(4) > (s.mushroom                             ? .85
                             : s.biome == 10                        ? .20
                             : s.biome == forest_capabilities::Dark ? .28
                                                                    : .11) ||
                (!s.mushroom && !source.plantingGround(s, candidate.x, candidate.z)) ||
                source.structureBlocked(candidate.x, candidate.z))
                return candidate;

            candidate.r = candidate.red ? 2 : 3;
            int low = s.height, high = low;
            for (int dz = -candidate.r; dz <= candidate.r; ++dz)
                for (int dx = -candidate.r; dx <= candidate.r; ++dx) {
                    int x = candidate.x + dx, z = candidate.z + dz;
                    auto sample = source.surface(x, z);
                    if (!habitat(sample, source) ||
                        (!sample.mushroom && !source.plantingGround(sample, x, z)) || source.reserved(x, z))
                        return ForestMushroom{};
                    low = std::min(low, sample.height);
                    high = std::max(high, sample.height);
                }
            if (high - low > 1)
                return ForestMushroom{};
            candidate.g = s.height;
            candidate.h = (candidate.red ? 7 : 4) + int(random(5) * 4);
            return candidate;
        });
    }

    // raw contains the caller's 16x16 columns, starting at Y=-64. Surfaces use
    // valid generated heights. Cross-chunk candidates write only this volume.
    template <class Source, class CanopyCollision>
    void write(int x0, int z0, int height, bool enabled, std::span<uint16_t> raw,
               std::array<Surface, 256> const &surfaces, Source const &source,
               CanopyCollision const &collision) {
        if (!enabled)
            return;
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) {
                auto const &s = surfaces[z * 16 + x];
                if (!source.plantKept(s, x0 + x, z0 + z))
                    continue;
                if (!s.mushroom || source.reserved(x0 + x, z0 + z))
                    continue;
                int y = s.height + 1;
                if (y > height - 65)
                    continue;
                double q = hash01(x0 + x, z0 + z, seed ^ 72311);
                auto &block = raw[(z * 16 + x) * height + y + 64];
                if (block == 0 && q < .025)
                    block = q < .0125 ? 67 : 68;
            }

        auto put = [&](int X, int y, int Z, int id) {
            int x = X - x0, z = Z - z0;
            if (x < 0 || x >= 16 || z < 0 || z >= 16 || y > height - 65)
                return;
            auto const &s = surfaces[z * 16 + x];
            if (y <= std::max({s.height, s.water, s.lava}))
                return;
            auto &block = raw[(z * 16 + x) * height + y + 64];
            if (block == 0 || (block >= 36 && block <= 41) || (block >= 62 && block <= 64) || block == 67 ||
                block == 68 || (block >= 71 && block <= 74))
                block = uint16_t(id);
        };
        for (int gz = int(std::floor((z0 - 5) / 24.)); gz <= int(std::floor((z0 + 20) / 24.)); ++gz) {
            for (int gx = int(std::floor((x0 - 5) / 24.)); gx <= int(std::floor((x0 + 20) / 24.)); ++gx) {
                auto candidate = site(gx, gz, source);
                if (!candidate.h || source.reserved(candidate.x, candidate.z))
                    continue;
                if (collision(candidate))
                    continue;
                emitForestMushroom(candidate, put);
            }
        }
    }
};
}
