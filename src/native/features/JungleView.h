#pragma once
#include "../Surface.h"

namespace nativegen::features {
template <class Terrain, class Noise> class JungleClimateView {
    Terrain const &terrain;
    Noise const &standNoise;
    Noise const &floorNoise;

  public:
    JungleClimateView(Terrain const &terrain, Noise const &standNoise, Noise const &floorNoise)
        : terrain(terrain), standNoise(standNoise), floorNoise(floorNoise) {}
    double ecologyHeight(Surface const &s) const {
        return terrain.ecologyHeight(s);
    }
    double ecologyWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
    }
    double forestNoise(double x, double z) const {
        return standNoise.at(x, z);
    }
    double understoryNoise(double x, double z) const {
        return floorNoise.at(x, z);
    }
};

// Synchronous narrow dependencies: no Engine pointer or borrowed view enters
// a world-shared immutable model. Only legacy structures use a callback.
template <class Terrain, class Noise, class Reservations, class Interior, class LegacyBlocked>
class JungleTerrainView {
    Terrain &terrain;
    Noise const &standNoise;
    Noise const &floorNoise;
    Reservations const &reservations;
    Interior const &forestInterior;
    LegacyBlocked const &legacyBlocked;

  public:
    JungleTerrainView(Terrain &terrain, Noise const &standNoise, Noise const &floorNoise,
                      Reservations const &reservations, Interior const &interior,
                      LegacyBlocked const &legacyBlocked)
        : terrain(terrain), standNoise(standNoise), floorNoise(floorNoise), reservations(reservations),
          forestInterior(interior), legacyBlocked(legacyBlocked) {}
    Surface surface(int x, int z, bool rock = true) const {
        return terrain.surface(x, z, rock);
    }
    int material(Surface const &s, int x, int y, int z) const {
        return terrain.material(s, x, y, z);
    }
    double ecologyHeight(Surface const &s) const {
        return terrain.ecologyHeight(s);
    }
    double ecologyWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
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
