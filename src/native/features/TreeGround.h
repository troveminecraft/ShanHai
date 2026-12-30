#pragma once
#include "../ForestPalette.h"
#include "../Noise.h"
#include "../Surface.h"

namespace nativegen::features {
struct TreeGroundOptions {
    uint32_t terrainSeed;
    bool gradualIceEcotone;
    bool treeSubstrates;
    bool rootedTreeSoil;
};

// Anchor and footprint queries use the caller's internal X/Z directly. The
// terrain sampler can update its own memoization while resolving surface rock.
// Reservations and the supplied Surface remain read-only.
template <class Terrain, class Reservations> class TreeGroundView {
    Terrain &terrain;
    Reservations const &reservations;

  public:
    TreeGroundView(Terrain &terrainSource, Reservations const &reservedAreas)
        : terrain(terrainSource), reservations(reservedAreas) {}

    bool reserved(int x, int z) const {
        return reservations.contains(x, z);
    }
    void resolveRock(Surface &sample, int x, int z) const {
        terrain.surfaceRock(sample, x, z);
    }
    int material(Surface const &sample, int x, int y, int z) const {
        return terrain.material(sample, x, y, z);
    }
};

// Each generation worker owns its rooted-soil decisions. A fixed recipe has a
// single final surface at each X/Z. Only the rooted check enters the FIFO; a
// reservation or habitat veto must run again for every anchor and footprint.
class TreeGround {
    Cache<uint64_t, bool> rootedSoil{8192};

    static bool supportsRoots(int block) {
        return block == 3 || block == 4 || block == 32 || block == 33 || block == 80 || block == 85 ||
               block == forest_palette::PaleMoss;
    }

    template <class View>
    KARMA_NOINLINE bool finalPlantingSoil(Surface const &surface, int x, int z, View const &view) {
        return rootedSoil.get(key2(x, z), [&] {
            auto sampled = surface;
            if (surface.scarp > .05 || surface.coast > .45 || surface.stone >= .5 ||
                surface.cliffLow > -32768) {
                sampled.rock = 1;
            } else if (surface.rockCap == 0) {
                sampled.rock = 0;
            } else {
                view.resolveRock(sampled, x, z);
            }
            int block = view.material(sampled, x, sampled.height, z);
            return supportsRoots(block) ||
                   (block == 7 && supportsRoots(view.material(sampled, x, sampled.height - 1, z)));
        });
    }

  public:
    template <class View>
    bool allowed(Surface const &surface, int x, int z, bool checkReservations, TreeGroundOptions options,
                 View const &view) {
        if (checkReservations && view.reserved(x, z))
            return false;
        if (surface.fluvialType)
            return false;
        if (surface.iceHabitat > 0) {
            // Later ecotones apply their climate lottery once at the anchor.
            // Earlier recipes also thin individual footprint candidates here.
            if (options.gradualIceEcotone) {
                if (surface.iceHabitat >= .60)
                    return false;
            } else if (surface.iceHabitat >= .10 ||
                       hash01(x, z, options.terrainSeed ^ 51601) < smooth(.005, .10, surface.iceHabitat)) {
                return false;
            }
            if (surface.iceGround == 2 || surface.iceGround == 42 || surface.iceGround == 143)
                return false;
        }

        if (!options.treeSubstrates)
            return true;
        if (surface.river || surface.riverDeposit || surface.kind == 2 || surface.kind == 3 ||
            surface.water >= surface.height || surface.lava >= surface.height)
            return false;
        if (options.rootedTreeSoil)
            return finalPlantingSoil(surface, x, z, view);

        // Early substrate recipes sample the supplied surface directly.
        int block = view.material(surface, x, surface.height, z);
        return block != 5 && block != 6 && block != 42 && block != 8 && block != 9 && block != 43;
    }
};
}
