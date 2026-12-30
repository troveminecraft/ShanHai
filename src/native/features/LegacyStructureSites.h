#pragma once
#include "LegacySiteTypes.h"
#include "../Noise.h"
#include "../Surface.h"

namespace nativegen::features {

// The historical building grid is bounded even in a world with streaming
// terrain. Each generator owns its candidate cache, including rejected cells.
class LegacyStructureSites {
    J const &config;
    uint32_t seed;
    Cache<uint64_t, Structure> candidates{512};

    static int typeFor(Surface const &surface) {
        switch (surface.biome) {
        case 11:
            return 1;
        case 13:
            return 2;
        case 5:
            return 3;
        case 10:
            return 5;
        }
        if (surface.kind == 3 && surface.e > -.42 && surface.e < -.02)
            return 4;
        bool villageBiome =
            surface.biome == 8 || surface.biome == 12 || surface.biome == 7 || surface.biome == 6;
        return villageBiome && !surface.kind && surface.e > .03 && surface.e < .38 ? 0 : -1;
    }

    template <class Terrain> Structure select(int gx, int gz, Terrain &terrain) const {
        auto const &settings = config.at("structure");
        if (hash01(gx, gz, seed ^ 101) >= settings.at("chance").get<double>())
            return {};
        double grid = settings.at("grid").get<double>();
        int x = roundJS((gx + .5 + (hash01(gx, gz, seed ^ 103) - .5) * .6) * grid);
        int z = roundJS((gz + .5 + (hash01(gx, gz, seed ^ 107) - .5) * .6) * grid);
        if (x <= 80 || z <= 80 || x >= 65456 || z >= 65456)
            return {};
        auto surface = terrain.surface(x, z, false);
        if (hash01(gx, gz, seed ^ 1511) < surface.barren || surface.desert > .15)
            return {};

        int type = typeFor(surface);
        int span = type == 0 ? 40 : 12;
        int low = surface.height, high = surface.height;
        // Rejected biomes and water sites also populate these four terrain samples.
        for (auto [dx, dz] : {std::pair{-span, 0}, {span, 0}, {0, -span}, {0, span}}) {
            int height = terrain.base(x + dx, z + dz).height;
            low = std::min(low, height);
            high = std::max(high, height);
        }
        if (type >= 0 && (type == 4 || high - low <= span * config.at("slope").at("structure").get<double>()))
            return {x, z, type, surface.e};
        return {};
    }

    template <class Terrain, class Visit>
    void visitRegion(int x, int z, int size, int halo, bool enabled, Terrain &terrain, Visit visit) {
        // Region queries always read grid, even when legacy buildings are disabled.
        double grid = config.at("structure").at("grid").get<double>();
        if (!enabled)
            return;
        int xFirst = int(std::floor((x - halo) / grid));
        int xLast = int(std::floor((x + size + halo) / grid));
        int zFirst = int(std::floor((z - halo) / grid));
        int zLast = int(std::floor((z + size + halo) / grid));
        for (int gz = zFirst; gz <= zLast; ++gz) {
            for (int gx = xFirst; gx <= xLast; ++gx) {
                auto site = candidates.get(key2(gx, gz), [&] { return select(gx, gz, terrain); });
                if (site.type >= 0)
                    visit(site);
            }
        }
    }

  public:
    LegacyStructureSites(J const &settings, uint32_t terrainSeed) : config(settings), seed(terrainSeed) {}

    template <class Terrain>
    std::vector<Structure> local(int x, int z, int size, int halo, bool enabled, Terrain &terrain) {
        std::vector<Structure> result;
        visitRegion(x, z, size, halo, enabled, terrain,
                    [&](Structure const &site) { result.push_back(site); });
        return result;
    }

    template <class Terrain, class Reservations>
    bool blocked(int x, int z, bool checkReservations, bool enabled, Terrain &terrain,
                 Reservations const &reservations) {
        if (checkReservations && reservations.contains(x, z))
            return true;
        bool blockedBySite = false;
        // Visit the entire grid even after a match. Later cells can populate the
        // FIFO or throw on a terrain query. No result vector is needed here.
        visitRegion(x, z, 0, 96, enabled, terrain, [&](Structure const &site) {
            if (std::abs(site.x - x) < 80 && std::abs(site.z - z) < 80)
                blockedBySite = true;
        });
        return blockedBySite;
    }
};
}
