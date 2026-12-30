#pragma once
#include "../Noise.h"
#include "../Surface.h"
#include <span>

namespace nativegen::features {

struct LargeBoulder {
    int x = 0, z = 0, ground = 0;
    double rx = 0, rz = 0, height = 0, phase = 0;
};

class LargeBoulders {
    uint32_t seed;
    Cache<uint64_t, LargeBoulder> candidates{256};

    static bool habitat(Surface const &s) {
        return (s.biome == 5 || s.biome == 7 || s.biome == 8 || s.biome == 12 || s.biome == 14 ||
                s.biome == 20) &&
               s.water < s.height && s.lava < s.height && !s.kind && !s.lake && !s.river && s.stone < .01 &&
               s.volcanic < .01 && s.giant < .01 && s.glacier < .1 && s.superGlacier < .1 &&
               s.cliffLow == -32768;
    }

    template <class Source> LargeBoulder select(int gx, int gz, Source const &source) const {
        auto random = [&](int salt) { return hash01(gx, gz, seed ^ (89701 + salt)); };
        if (random(0) > .18)
            return {};
        LargeBoulder site;
        site.x = gx * 64 + 16 + int(random(1) * 32);
        site.z = gz * 64 + 16 + int(random(2) * 32);
        auto center = source.surface(site.x, site.z);
        if (!habitat(center) || source.reserved(site.x, site.z))
            return {};
        site.rx = 4.5 + 4 * random(3);
        site.rz = 4 + 4 * random(4);
        site.height = 3.5 + 4.5 * random(5);
        site.phase = random(6) * 6.283185307;
        int low = center.height, high = center.height;
        for (int dz = -10; dz <= 10; dz += 2) {
            for (int dx = -10; dx <= 10; dx += 2) {
                if (dx * dx / (site.rx * site.rx) + dz * dz / (site.rz * site.rz) > 1.4)
                    continue;
                auto local = source.surface(site.x + dx, site.z + dz);
                if (!habitat(local) || source.reserved(site.x + dx, site.z + dz))
                    return {};
                low = std::min(low, local.height);
                high = std::max(high, local.height);
            }
        }
        if (high - low > 4)
            return {};
        site.ground = low;
        return site;
    }

  public:
    explicit LargeBoulders(uint32_t terrainSeed) : seed(terrainSeed) {}

    template <class Source> LargeBoulder site(int gx, int gz, Source const &source) {
        // Both acceptance and rejection retain the reservations seen on the first survey.
        return candidates.get(key2(gx, gz), [&] { return select(gx, gz, source); });
    }

    template <class Source>
    void write(int x0, int z0, int height, bool enabled, std::span<uint16_t> blocks,
               std::array<Surface, 256> const &surfaces, Source const &source) {
        if (!enabled)
            return;
        int firstX = int(std::floor((x0 - 12) / 64.)), lastX = int(std::floor((x0 + 27) / 64.));
        int firstZ = int(std::floor((z0 - 12) / 64.)), lastZ = int(std::floor((z0 + 27) / 64.));
        for (int gz = firstZ; gz <= lastZ; ++gz) {
            for (int gx = firstX; gx <= lastX; ++gx) {
                auto boulder = site(gx, gz, source);
                if (!boulder.height)
                    continue;
                for (int i = 0; i < 256; ++i) {
                    int x = x0 + i % 16, z = z0 + i / 16;
                    if (source.reserved(x, z))
                        continue;
                    double dx = x - boulder.x, dz = z - boulder.z;
                    double angle = std::atan2(dz, dx);
                    double edge = 1 + .14 * std::sin(angle * 3 + boulder.phase) +
                                  .07 * std::cos(angle * 5 - boulder.phase);
                    double q = (dx * dx / (boulder.rx * boulder.rx) + dz * dz / (boulder.rz * boulder.rz)) /
                               (edge * edge);
                    if (q >= 1)
                        continue;
                    int top = int(std::floor(boulder.ground + boulder.height * std::pow(1 - q, .43) +
                                             .7 * std::sin(dx * .6 + dz * .3 + boulder.phase)));
                    for (int y = surfaces[i].height + 1; y <= std::min(top, height - 65); ++y) {
                        auto &block = blocks[i * height + y + 64];
                        if (block == 0 || block == 36 || block == 37 || block == 7 || block == 146)
                            block = hash01(x / 3, z / 3, seed ^ 89731) < .28 ? 20 : 2;
                    }
                }
            }
        }
    }
};
}
