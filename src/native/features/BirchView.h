#pragma once
#include "TreeGround.h"

namespace nativegen::features {
template <class Terrain> class BirchEcologyView {
    Terrain const &terrain;

  public:
    explicit BirchEcologyView(Terrain const &terrain) : terrain(terrain) {}
    double ecologyHeight(Surface const &s) const {
        return terrain.ecologyHeight(s);
    }
    double ecologyWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
    }
};

// These references exist only for one synchronous operation. Candidate/model
// caches own values, never the view or its callbacks.
template <class Terrain, class Noise, class Reservations, class Interior, class LegacyBlocked>
class BirchTerrainView {
    Terrain &terrain;
    TreeGround &ground;
    TreeGroundOptions soilOptions;
    Noise const &standNoise;
    Noise const &floorNoise;
    Reservations const &reservations;
    Interior const &forestInterior;
    LegacyBlocked const &legacyBlocked;

  public:
    BirchTerrainView(Terrain &terrain, TreeGround &ground, TreeGroundOptions soilOptions,
                     Noise const &standNoise, Noise const &floorNoise, Reservations const &reservations,
                     Interior const &interior, LegacyBlocked const &legacyBlocked)
        : terrain(terrain), ground(ground), soilOptions(soilOptions), standNoise(standNoise),
          floorNoise(floorNoise), reservations(reservations), forestInterior(interior),
          legacyBlocked(legacyBlocked) {}
    Surface surface(int x, int z, bool rock = false) const {
        return terrain.surface(x, z, rock);
    }
    int baseHeight(int x, int z) const {
        return terrain.base(x, z).height;
    }
    double ecologyHeight(Surface const &s) const {
        return terrain.ecologyHeight(s);
    }
    double ecologyWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
    }
    bool plantingGround(Surface const &s, int x, int z) const {
        return ground.allowed(s, x, z, false, soilOptions, TreeGroundView{terrain, reservations});
    }
    double interior(int x, int z) const {
        return forestInterior(x, z);
    }
    double forestNoise(double x, double z) const {
        return standNoise.at(x, z);
    }
    double understoryNoise(double x, double z) const {
        return floorNoise.at(x, z);
    }
    bool blocked(int x, int z, bool checkReservations) const {
        if (checkReservations && reservations.contains(x, z))
            return true;
        return legacyBlocked(x, z);
    }
};
}
