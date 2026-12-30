#pragma once
#include "../ForestCapabilities.h"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace terrain_recipe {
using Json = nlohmann::json;

// This is a decoded view of an existing frozen recipe, not a new recipe format.
// Never serialize it into the world or use its layout as a cache identity.
// Keep the legacy parser's prefix, stoi and exception semantics: host admission
// separately decides which complete version strings are supported.
inline int kernelRevision(Json const &data) {
    auto version = data.value("version", std::string{});
    constexpr std::string_view prefix = "karma-terrain-2.";
    return version.starts_with(prefix) ? std::stoi(version.substr(prefix.size())) : 0;
}

enum class CherryShape { Legacy, Branching, Natural, RaisedCenter };
enum class CaveAlgorithm { Density, ConnectedPassages, FiniteKarst, CavernGroups };

struct ForestFeatures {
    forest_capabilities::Profile capability;
    bool enabled, dappled, basinMangroves, canopy, natural;
    CherryShape cherryShape;

    explicit ForestFeatures(Json const &data)
        : capability(forest_capabilities::recipe(data)), enabled(forest_capabilities::enabled(capability)),
          dappled(forest_capabilities::dappled(capability)),
          basinMangroves(enabled && data.at("config").value("forestEcologyRevision", 0) >= 2),
          canopy(enabled && data.at("config").value("forestEcologyRevision", 0) >= 3),
          natural(canopy && data.at("config").value("naturalForestRevision", 0) >= 1),
          cherryShape(readCherry(data.at("config").value("cherryRevision", 0))) {}

    bool branchingCherry() const {
        return cherryShape >= CherryShape::Branching;
    }
    bool naturalCherry() const {
        return cherryShape >= CherryShape::Natural;
    }
    bool raisedCherryCenter() const {
        return cherryShape >= CherryShape::RaisedCenter;
    }
    // Habitat reservation additionally requires the canopy profile. Ordinary
    // cherry models historically read cherryRevision independently of it.
    bool reservesCherryCore() const {
        return canopy && branchingCherry();
    }

  private:
    static CherryShape readCherry(int revision) {
        if (revision >= 4)
            return CherryShape::RaisedCenter;
        if (revision >= 3)
            return CherryShape::Natural;
        if (revision >= 2)
            return CherryShape::Branching;
        return CherryShape::Legacy;
    }
};

struct TerrainFeatures {
    int seaLevel, generatedMaxYExclusive, mountainPeakY;
    bool elevatedLandscape, elevationVariants, landformRefresh, broadBasins;
    bool continuousCoast, containedWaterways, voxelRiverConnections, connectedLakeBeds, headwardWaterways;
    bool raisedSnowline, raisedEcology, weatheredMountains, cliffTrees, regionalPlateaus;
    bool completedBiomes, regionalBadlands, raisedBadlands, coherentBadlands;
    bool gentleVolcano, irregularMagma, continuousMagma, volcanicGeology;
    bool clusteredPools, stoneRimPools, wetlands, largeStoneForest;

    explicit TerrainFeatures(Json const &c)
        : seaLevel(c.value("seaLevel", 31)), generatedMaxYExclusive(c.value("generatedMaxYExclusive", 320)),
          mountainPeakY(c.value("mountainPeakY", 0)), elevatedLandscape(c.value("landscapeRevision", 0) >= 2),
          elevationVariants(c.value("elevationRevision", 0) >= 1),
          landformRefresh(c.value("elevationRevision", 0) >= 2),
          broadBasins(c.value("basinRevision", 0) >= 3),
          continuousCoast(c.value("coastalContinuity", 0) >= 1),
          containedWaterways(c.value("waterContainment", 0) >= 1),
          voxelRiverConnections(c.value("waterContainment", 0) >= 2),
          connectedLakeBeds(c.value("lakeJunctionRevision", 0) >= 1),
          headwardWaterways(c.value("waterfallRevision", 0) >= 1),
          raisedSnowline(c.value("mountainSnowline", 0) >= 1),
          raisedEcology(c.value("mountainEcology", 0) >= 1),
          weatheredMountains(c.value("mountainErosion", 0) >= 1), cliffTrees(c.value("cliffTrees", 0) >= 1),
          regionalPlateaus(c.value("regionalPlateaus", 0) == 1 && generatedMaxYExclusive == 512 &&
                           mountainPeakY == 480),
          completedBiomes(c.value("completedBiomes", 0) == 1),
          regionalBadlands(c.value("badlandsRegions", 0) >= 1),
          raisedBadlands(c.value("badlandsRegions", 0) >= 2),
          coherentBadlands(c.value("badlandsRegions", 0) >= 3),
          gentleVolcano(c.value("volcanoRevision", 0) >= 5),
          irregularMagma(c.value("volcanoRevision", 0) >= 4),
          continuousMagma(c.value("volcanoRevision", 0) == 3),
          volcanicGeology(irregularMagma || continuousMagma || c.value("volcanoRevision", 0) == 2),
          clusteredPools(c.value("smallPoolsVersion", 0) >= 2),
          stoneRimPools(c.value("smallPoolsVersion", 0) >= 3), wetlands(c.value("wetlandsEnabled", true)),
          largeStoneForest(c.contains("stoneForest") ? c.at("stoneForest").value("largeEnabled", true)
                                                     : true) {}
};

struct CaveFeatures {
    CaveAlgorithm algorithm;
    bool continuousSampling, boundedAquifers, deepLava, largeHalls;
    bool undergroundEcology, biomes, habitatRefinement, oreProfiles, stoneForestFalls;
    bool raisedHeight, uplandNetworks, highMountainUnderground, irregularMegaHalls;

    CaveFeatures(Json const &c, int revision, int generatedMaxYExclusive)
        : algorithm(readAlgorithm(c.value("algorithm", std::string{}))),
          continuousSampling(c.value("continuousSampling", 0) == 1),
          boundedAquifers(c.value("boundedAquifers", 0) == 1), deepLava(c.value("deepLava", 0) == 1),
          largeHalls(c.value("largeHalls", 0) == 1),
          undergroundEcology(c.value("undergroundEcology", 0) == 1), biomes(c.value("caveBiomes", 0) == 1),
          habitatRefinement(c.value("habitatRefinement", 0) == 1),
          oreProfiles(c.value("oreProfiles", 0) == 1), stoneForestFalls(c.value("stoneForestFalls", 0) == 1),
          raisedHeight(c.value("raisedCaveHeight", 0) == 1),
          uplandNetworks(c.value("uplandNetworks", 0) == 1),
          highMountainUnderground(generatedMaxYExclusive == 512 &&
                                  c.value("highMountainUnderground", 0) == 1),
          irregularMegaHalls(revision >= 176 || c.value("irregularMegaHalls", false)) {}

    bool finiteSystems() const {
        return algorithm == CaveAlgorithm::FiniteKarst;
    }
    bool groupedCaverns() const {
        return algorithm == CaveAlgorithm::CavernGroups;
    }
    bool connected() const {
        return algorithm != CaveAlgorithm::Density;
    }

  private:
    static CaveAlgorithm readAlgorithm(std::string_view name) {
        if (name == "finite-karst-v2")
            return CaveAlgorithm::FiniteKarst;
        if (name == "bounded-cavern-groups-v3")
            return CaveAlgorithm::CavernGroups;
        if (name == "connected-passages-v1")
            return CaveAlgorithm::ConnectedPassages;
        // Preserve the old density fallback, including unrecognized strings.
        return CaveAlgorithm::Density;
    }
};

struct RiverFeatures {
    bool present = false, fittedBanks = false, treeSubstrates = false;
    bool cutBanks = false, submergedCutBanks = false, naturalBendBanks = false, soilCutBanks = false;
    bool coherentBankProfiles = false, alluvialBanks = false, matchedBanks = false;
    bool localBeds = false, progressiveBeds = false, deepMainstemBeds = false;
    bool naturalBankSlope = false, gradedJunctionBeds = false;

    explicit RiverFeatures(Json const &data) {
        if (!data.contains("rivers"))
            return;
        present = true;
        auto const &rivers = data.at("rivers");
        fittedBanks = rivers.contains("mainstems");
        treeSubstrates = rivers.value("treeSubstrates", false);
        int bankRevision = rivers.value("cutBanks", 0);
        cutBanks = bankRevision >= 1;
        submergedCutBanks = bankRevision >= 2;
        naturalBendBanks = bankRevision >= 3;
        soilCutBanks = bankRevision >= 4;
        coherentBankProfiles = bankRevision >= 5;
        alluvialBanks = bankRevision >= 6;
        matchedBanks = bankRevision >= 7;
        localBeds = bankRevision >= 8;
        progressiveBeds = bankRevision >= 9;
        deepMainstemBeds = bankRevision >= 10;
        naturalBankSlope = rivers.value("naturalBankSlope", 0) >= 1;
        gradedJunctionBeds = rivers.value("sectionProfiles", 0) >= 1;
    }
};

struct HistoricalFeatures {
    bool fracturedGlaciers, refinedGlaciers, slantedGlaciers, smallIce, continuousGlacierBodies;
    bool glacierEcology, glacierWetlands, snowRifts, thinSnowRifts, closedIceRifts, bedrockIceRifts;
    bool oreBoundaryAir, landscapeDetails, finalTerrainOres, vanillaOres, rootedTreeSoil;
    bool gradedSeaBeds, erodedSeaShores, integratedVolcano, legacyStructures;
    bool forestDesign, caveDesign, cavernLavaBand, cavernChasms, sealedFluids, gradualIceEcotone;
    bool blendedIceEdges, fieldGlacierEcology, continuousIceEdges;

    HistoricalFeatures(int revision, std::string_view completeVersion)
        : fracturedGlaciers(revision >= 162), refinedGlaciers(revision >= 163),
          slantedGlaciers(revision >= 164), smallIce(revision >= 165),
          continuousGlacierBodies(revision >= 166), glacierEcology(revision >= 167),
          glacierWetlands(revision >= 168), snowRifts(revision >= 171), thinSnowRifts(revision >= 172),
          closedIceRifts(revision >= 173), bedrockIceRifts(revision >= 174), oreBoundaryAir(revision >= 175),
          landscapeDetails(revision >= 176), finalTerrainOres(revision >= 177), vanillaOres(revision >= 178),
          rootedTreeSoil(revision >= 179), gradedSeaBeds(revision >= 180), erodedSeaShores(revision >= 181),
          integratedVolcano(revision >= 182), legacyStructures(revision < 183), forestDesign(revision >= 186),
          caveDesign(revision >= 186), cavernLavaBand(revision >= 189), cavernChasms(revision >= 193),
          sealedFluids(revision >= 190), gradualIceEcotone(revision >= 193), blendedIceEdges(revision >= 177),
          fieldGlacierEcology(glacierWetlands || completeVersion == "karma-terrain-2.167.0-native-agent-a"),
          continuousIceEdges(fieldGlacierEcology ||
                             completeVersion == "karma-terrain-2.166.0-native-agent-a") {}
};

struct SurfaceFeatures {
    bool groundFeatures, glacierCliffSkin, glacierBody, uplandGlaciers, glacierEcology;
    bool tallIceSpires, snowPlantLayers, surfaceMoss, snowUpdate;
    bool uplandWaterways, waterfallSources, wideWaterfallSources, riverBankSurvey, riverBranches;
    double glacierHaloBlocks;

    explicit SurfaceFeatures(Json const &c)
        : groundFeatures(c.value("groundFeatureRevision", 0) >= 1),
          glacierCliffSkin(c.value("glacierCliffSkin", 0) >= 1),
          glacierBody(c.value("glacierBodyRevision", 0) >= 1),
          uplandGlaciers(c.value("glacierAltitudeRevision", 0) >= 1),
          glacierEcology(c.value("glacierEcologyRevision", 0) >= 1),
          tallIceSpires(c.value("tallIceSpires", false)), snowPlantLayers(c.value("snowPlantLayers", 0) >= 1),
          surfaceMoss(c.value("surfaceMoss", 0) == 2),
          snowUpdate(c.contains("snowUpdate") && c.at("snowUpdate").value("enabled", false)),
          uplandWaterways(c.value("uplandWaterways", 0) >= 1),
          waterfallSources(c.value("waterfallSources", 0) >= 1),
          wideWaterfallSources(c.value("waterfallSources", 0) >= 2),
          riverBankSurvey(c.value("riverBankSurvey", 0) >= 1),
          riverBranches(c.value("riverBranches", 0) >= 1),
          glacierHaloBlocks(std::max(256., std::min(1024., c.value("glacierHaloBlocks", 1024.)))) {}
};

class GenerationProfile {
  public:
    int const revision;
    TerrainFeatures const terrain;
    ForestFeatures const forest;
    CaveFeatures const cave;
    RiverFeatures const river;
    HistoricalFeatures const historical;
    SurfaceFeatures const surface;

    explicit GenerationProfile(Json const &data)
        : revision(kernelRevision(data)), terrain(data.at("config")), forest(data),
          cave(data.at("config").at("cave"), revision, terrain.generatedMaxYExclusive), river(data),
          historical(revision, data.value("version", std::string{})), surface(data.at("config")) {}
};
} // namespace terrain_recipe
