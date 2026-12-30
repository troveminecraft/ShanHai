#pragma once
#include "TreeGround.h"

namespace nativegen::features {
template <class Terrain> class GiantSurfaceView {
    Terrain &terrain;

  public:
    explicit GiantSurfaceView(Terrain &field) : terrain(field) {}
    Surface surface(int x, int z, bool rock) const {
        return terrain.surface(x, z, rock);
    }
};

// This temporary view only borrows the terrain, shared planting-soil cache and
// live reservations. Legacy structures remain one synchronous narrow callback.
template <class Terrain, class Reservations, class LegacyBlocked> class GiantSiteView {
    Terrain &terrain;
    TreeGround &ground;
    TreeGroundOptions options;
    Reservations const &reservations;
    LegacyBlocked const &legacyBlocked;

  public:
    GiantSiteView(Terrain &field, TreeGround &plantingGround, TreeGroundOptions options,
                  Reservations const &reserved, LegacyBlocked const &blocked)
        : terrain(field), ground(plantingGround), options(options), reservations(reserved),
          legacyBlocked(blocked) {}
    Surface surface(int x, int z, bool rock) const {
        return terrain.surface(x, z, rock);
    }
    double giantWeight(int x, int z, Surface const &surface) const {
        return terrain.giantWeight(x, z, surface);
    }
    bool blocked(int x, int z) const {
        if (reservations.contains(x, z))
            return true;
        return legacyBlocked(x, z);
    }
    bool plantingGround(Surface const &surface, int x, int z) const {
        return ground.allowed(surface, x, z, true, options, TreeGroundView{terrain, reservations});
    }
};

template <class Terrain, class Noise> class GiantUnderstoryView {
    Terrain &terrain;
    Noise const &noise;

  public:
    GiantUnderstoryView(Terrain &field, Noise const &floorNoise) : terrain(field), noise(floorNoise) {}
    Surface surface(int x, int z, bool rock) const {
        return terrain.surface(x, z, rock);
    }
    double understoryNoise(double x, double z) const {
        return noise.at(x, z);
    }
};
}
