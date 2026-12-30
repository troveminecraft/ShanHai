#pragma once
#include "MagmaBody.h"
#include <cstdint>
namespace nativegen {
struct Surface {
    // Receiving waterline and ice length below a frozen waterfall lip. These
    // describe the existing channel; water buried in unrelated caves is separate.
    int16_t waterfallToe = -32768;
    uint8_t waterfallIcicle = 0;
    int waterfallCutLow = -32768, waterfallCutHigh = -32768;
    bool waterfallRock = false;
    bool poolRim = false, closedBasin = false, lavaSeaContact = false;
    int basinWater = -32768, altitudeBand = 0, riftSize = 0, parentBiome = 0;
    double glacierVegetation = 1;
    double basinWeight = 0, riftWeight = 0, snowCover = 0, glacierSnow = 0;
    magma::Boundary volcanoMargins{};
    float volcanoDx = 0, volcanoDz = 0, volcanoBase = 0, volcanoLava = -32768, volcanoVent = 0,
          volcanoPhase = 0, volcanoGrain = 0, volcanoHeat = 0, volcanoMagmaTop = -32768;
    double upland = 0;
    double ecologyT = -1;
    int seaLevel = 31;
    bool mushroom = false, mushroomZone = false;
    int badlands = 0;
    bool badlandsDesert = false, redSandCoast = false;
    int16_t seaCutLow = -32768, seaCutHigh = -32768;
    float seaBank = 0, volcanicDeposit = 1;
    double glacier = 0, superGlacier = 0, iceHabitat = 0;
    int iceGround = -1;
    int iceThickness = 0;
    bool iceSnow = false;
    int cavePoolBed = 320, caveSealFloor = 320;
    int aridType = 0, aridTop = -1;
    double sandCover = 1, desert = 0, desertSand = 0, desertCrest = 0, desertPatch = 0, oasis = 0;
    int fluvialType = 0, fluvialTop = -1;
    double riverShore = 0, riverSlope = 0, riverSection = 0;
    int riverBedMaterial = -1;
    int riverBankWater = -32768;
    double riverBankEdge = INFINITY;
    bool riverDeposit = false, scarpWarped = false;
    int scarpCaveCeiling = 319;
    int riverCutLow = -32768, riverCutHigh = -32768, riverCutWater = -32768;
    double riverOuter = 0, scarp = 0;
    int preRiverHeight = 0, height = 0, water = -32768, cliffLow = -32768, cliffHigh = -32768, drip = 0,
        biome = 0, kind = 0, surf = 0, treeK = 1, rock = 0, lake = 0, aquifer = -1, lava = -32768;
    bool vent = false, lakeFrozen = false, volcanicMountainRock = false;
    double wetland = 0, wetlandMoisture = 0;
    int wetlandLevel = -32768;
    double mainRiver = 0, riverBar = 0, riverJunction = 0, riverBankCut = 0, river = 0, soilSand = 0,
           volcanicHot = 0, estuary = 0, volcanic = 0, barren = 0, ocean = 0, coast = 0, raw = 0, T = 0,
           H = 0, ridge = 0, e = 0, continuous = 0, mount = 0, plateau = 0, basin = 0, stone = 0, pillar = 0,
           giant = 0, treeD = 0, rockCap = 0;
    int climateBiome = -1; // Optional encoded climate identity; biome remains the ecological parent.
    float climateSnowThreshold = -1; // Shared snow-placement and native cold-climate boundary.
    bool openLowlandLake = false;
};
inline bool glacialWaterClimate(Surface const &s) {
    return !s.lake && !s.openLowlandLake && (s.glacier > .35 || (s.glacierSnow >= .65 && s.snowCover >= .65));
}
}
