#pragma once
#include "LegacySiteTypes.h"
#include "../../ForestCapabilities.h"
#include "../Noise.h"
#include "../Surface.h"
#include <span>

namespace nativegen::features {

template <class Terrain, class Reservations> struct NaturalTerrainView {
    Terrain &terrain;
    Reservations const &reservations;
    auto surface(int x, int z) const {
        return terrain.surface(x, z, false);
    }
    bool reserved(int x, int z) const {
        return reservations.contains(x, z);
    }
};

template <class ForestHabitat, class Ground, class Giants> struct NaturalFeatureEcology {
    ForestHabitat forestHabitat;
    Ground groundAllowed;
    Giants nearbyGiants;
};

namespace legacy_natural {
template <class Source, class Random, class Put>
void rock(int x, int z, int height, Source const &source, Random random, Put const &put) {
    double rx = 1.3 + random(505) * 1.6, rz = 1.1 + random(506) * 1.9;
    double phase = random(509) * 6.283185307;
    int low = height, high = height;
    bool wet = false;
    // A wet cell ends its row. The remaining rows still survey their terrain.
    for (int dz = -3; dz <= 3; ++dz) {
        for (int dx = -3; dx <= 3; ++dx) {
            if (dx * dx / (rx * rx) + dz * dz / (rz * rz) > 1.4)
                continue;
            auto surface = source.surface(x + dx, z + dz);
            if (surface.water > surface.height || surface.lava > surface.height) {
                wet = true;
                break;
            }
            low = std::min(low, surface.height);
            high = std::max(high, surface.height);
        }
    }
    if (wet || high - low > 3)
        return;
    for (int dz = -3; dz <= 3; ++dz) {
        for (int dx = -3; dx <= 3; ++dx) {
            double angle = std::atan2(double(dz), double(dx));
            double edge = 1 + .23 * std::sin(3 * angle + phase) + .12 * std::cos(5 * angle - phase);
            double q = (dx * dx / (rx * rx) + dz * dz / (rz * rz)) / (edge * edge);
            if (q >= 1)
                continue;
            auto surface = source.surface(x + dx, z + dz);
            int top = roundJS(height + .3 + (1.1 + random(510) * 1.4) * std::sqrt(1 - q) +
                              .4 * std::sin(dx * 1.6 + dz + phase));
            for (int y = surface.height + 1; y <= top; ++y)
                put(x + dx, y, z + dz, 2);
        }
    }
}

template <class Source, class Put>
void shrub(int x, int z, int height, Source const &source, Put const &put) {
    if (std::abs(source.surface(x + 2, z).height - source.surface(x - 2, z).height) > 2 ||
        std::abs(source.surface(x, z + 2).height - source.surface(x, z - 2).height) > 2)
        return;
    for (int dz = -2; dz <= 2; ++dz) {
        for (int dx = -2; dx <= 2; ++dx) {
            for (int dy = 1; dy <= 3; ++dy) {
                if (dx * dx + dz * dz + (dy - 2) * (dy - 2) * 2 <= 4.5 &&
                    height + dy > source.surface(x + dx, z + dz).height)
                    put(x + dx, height + dy, z + dz, 11);
            }
        }
    }
    put(x, height + 1, z, 10);
}

template <class Source, class Random, class Put>
void fallenLog(int x, int z, Source const &source, Random random, Put const &put) {
    bool alongX = random(507) < .5;
    int length = 3 + int(random(508) * 4), low = 1000, high = -1000;
    for (int i = 0; i < length; ++i) {
        int ground = source.surface(x + (alongX ? i : 0), z + (alongX ? 0 : i)).height;
        low = std::min(low, ground);
        high = std::max(high, ground);
    }
    if (high - low > 1)
        return;
    for (int i = 0; i < length; ++i)
        put(x + (alongX ? i : 0), high + 1, z + (alongX ? 0 : i), alongX ? 25 : 26);
}
} // namespace legacy_natural

template <class Source, class Ecology, class Put>
void writeLegacyNaturalFeatures(int x0, int z0, int height, uint32_t seed, J const &config,
                                bool largeStoneForest, std::span<Structure const> structures,
                                std::span<SmallTree const> trees, Source const &source,
                                Ecology const &ecology, Put const &put) {
    int grid = int(config.at("natural").at("grid").get<double>());
    int firstX = int(std::floor((x0 - 8) / double(grid))), lastX = int(std::floor((x0 + 24) / double(grid)));
    int firstZ = int(std::floor((z0 - 8) / double(grid))), lastZ = int(std::floor((z0 + 24) / double(grid)));
    for (int gz = firstZ; gz <= lastZ; ++gz) {
        for (int gx = firstX; gx <= lastX; ++gx) {
            auto random = [&](int salt) { return hash01(gx, gz, seed ^ salt); };
            int x = int(std::floor((gx + .2 + random(502) * .6) * grid));
            int z = int(std::floor((gz + .2 + random(503) * .6) * grid));
            if (largeStoneForest &&
                std::hypot(x - 32768 - config.at("stoneForest").at("centerX").get<double>(),
                           z - 32768 - config.at("stoneForest").at("centerZ").get<double>()) < 12)
                continue;
            auto surface = source.surface(x, z);
            if (surface.mushroomZone || forest_capabilities::biome(surface.biome) || surface.badlands ||
                surface.iceHabitat >= .10 || surface.desert > .15 || ecology.forestHabitat(surface) ||
                random(501) > config.at("natural").at("chance").get<double>() + surface.giant * .25 ||
                surface.stone > .5 || surface.kind || surface.height <= 33 || surface.height > height - 72)
                continue;
            bool occupied = std::ranges::any_of(ecology.nearbyGiants(x, z, 1), [&](auto const &giant) {
                return std::hypot(x - giant->x, z - giant->z) < giant->radius + 5;
            });
            for (auto const &site : structures)
                if (std::abs(x - site.x) < 48 && std::abs(z - site.z) < 48)
                    occupied = true;
            for (auto const &tree : trees)
                if (std::hypot(x - tree.x, z - tree.z) < 7)
                    occupied = true;
            if (occupied || source.reserved(x, z))
                continue;

            double choice = random(504);
            if (choice < .4) {
                legacy_natural::rock(x, z, surface.height, source, random, put);
                continue;
            }
            if (random(1513) > std::pow(1 - surface.barren, 3))
                continue;
            switch (surface.biome) {
            case 3:
            case 4:
            case 5:
            case 11:
            case 14:
            case 15:
            case 16:
                continue;
            }
            if (choice < .75) {
                if (ecology.groundAllowed(surface, x, z))
                    legacy_natural::shrub(x, z, surface.height, source, put);
            } else {
                legacy_natural::fallenLog(x, z, source, random, put);
            }
        }
    }
}
}
