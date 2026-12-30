#undef NDEBUG
#include "recipe/GenerationProfile.h"
#include <cassert>
#include <iostream>
#include <string>
#include <type_traits>
#include <utility>

using terrain_recipe::GenerationProfile;
using terrain_recipe::Json;

namespace {
Json legacy(std::string version = {}) {
    Json data{{"config", {{"cave", Json::object()}}}};
    if (!version.empty())
        data["version"] = std::move(version);
    return data;
}

template <class Fn> void rejected(Fn fn) {
    bool threw = false;
    try {
        fn();
    } catch (std::exception const &) {
        threw = true;
    }
    assert(threw);
}

void oldWorldDefaults() {
    auto data = legacy();
    auto original = data.dump();
    GenerationProfile p(data);
    assert(data.dump() == original);
    assert(p.revision == 0);
    assert(p.terrain.seaLevel == 31 && p.terrain.generatedMaxYExclusive == 320 &&
           p.terrain.mountainPeakY == 0);
    assert(!p.forest.enabled && !p.forest.canopy && !p.forest.reservesCherryCore());
    assert(p.forest.cherryShape == terrain_recipe::CherryShape::Legacy);
    assert(!p.terrain.containedWaterways && !p.terrain.connectedLakeBeds);
    assert(!p.terrain.completedBiomes && !p.terrain.elevationVariants && !p.terrain.regionalPlateaus);
    assert(p.terrain.wetlands && p.terrain.largeStoneForest);
    assert(p.surface.glacierHaloBlocks == 1024 && !p.surface.surfaceMoss);
    assert(p.cave.algorithm == terrain_recipe::CaveAlgorithm::Density && !p.cave.connected());
    assert(!p.river.present && !p.river.treeSubstrates && !p.river.progressiveBeds);
    assert(p.historical.legacyStructures && !p.historical.forestDesign && !p.historical.sealedFluids);
    // The decoded profile owns values, not references into mutable input JSON.
    data["config"]["seaLevel"] = 100;
    data["config"]["cherryRevision"] = 4;
    assert(p.terrain.seaLevel == 31 && p.forest.cherryShape == terrain_recipe::CherryShape::Legacy);
    static_assert(!std::is_assignable_v<decltype((p.terrain)), terrain_recipe::TerrainFeatures>);
    static_assert(!std::is_assignable_v<decltype((p.forest)), terrain_recipe::ForestFeatures>);
}

void historicalRecipes() {
    // Frozen milestone fixtures exercise both sides of the old compatibility
    // transitions and deliberately exclude unrelated config-driven opt-ins.
    struct Milestone {
        char const *version;
        bool fractured, refined, leaning, smallIce, glacierBody, glacierPlants;
        bool snowRifts, finalOres, nativeOres, rootedSoil, legacyStructures;
        bool designedForest, lavaBand, sealedFluids, gradualIce;
    };
    Milestone const rows[] = {{"karma-terrain-2.161.0-native-agent-a", false, false, false, false, false,
                               false, false, false, false, false, true, false, false, false, false},
                              {"karma-terrain-2.162.0-native-agent-a", true, false, false, false, false,
                               false, false, false, false, false, true, false, false, false, false},
                              {"karma-terrain-2.164.0-native-agent-a", true, true, true, false, false, false,
                               false, false, false, false, true, false, false, false, false},
                              {"karma-terrain-2.166.0-native-agent-a", true, true, true, true, true, false,
                               false, false, false, false, true, false, false, false, false},
                              {"karma-terrain-2.167.0-native-agent-a", true, true, true, true, true, true,
                               false, false, false, false, true, false, false, false, false},
                              {"karma-terrain-2.171.0-native-agent-a", true, true, true, true, true, true,
                               true, false, false, false, true, false, false, false, false},
                              {"karma-terrain-2.177.0-native-agent-a", true, true, true, true, true, true,
                               true, true, false, false, true, false, false, false, false},
                              {"karma-terrain-2.178.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, false, true, false, false, false, false},
                              {"karma-terrain-2.182.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, true, true, false, false, false, false},
                              {"karma-terrain-2.183.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, true, false, false, false, false, false},
                              {"karma-terrain-2.186.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, true, false, true, false, false, false},
                              {"karma-terrain-2.189.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, true, false, true, true, false, false},
                              {"karma-terrain-2.190.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, true, false, true, true, true, false},
                              {"karma-terrain-2.193.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, true, false, true, true, true, true},
                              {"karma-terrain-2.225.0-native-agent-a", true, true, true, true, true, true,
                               true, true, true, true, false, true, true, true, true}};
    for (auto const &row : rows) {
        GenerationProfile p(legacy(row.version));
        auto const &h = p.historical;
        assert(h.fracturedGlaciers == row.fractured && h.refinedGlaciers == row.refined);
        assert(h.slantedGlaciers == row.leaning && h.smallIce == row.smallIce);
        assert(h.continuousGlacierBodies == row.glacierBody && h.glacierEcology == row.glacierPlants);
        assert(h.snowRifts == row.snowRifts && h.finalTerrainOres == row.finalOres);
        assert(h.vanillaOres == row.nativeOres && h.rootedTreeSoil == row.rootedSoil);
        assert(h.legacyStructures == row.legacyStructures && h.forestDesign == row.designedForest);
        assert(h.caveDesign == row.designedForest && h.cavernLavaBand == row.lavaBand);
        assert(h.sealedFluids == row.sealedFluids && h.gradualIceEcotone == row.gradualIce);
        assert(h.cavernChasms == row.gradualIce);
        assert(!p.terrain.elevationVariants && !p.terrain.connectedLakeBeds && !p.forest.enabled);
    }
    // Field's original exact-name exceptions differ from Engine's numeric gate.
    GenerationProfile exact166(legacy("karma-terrain-2.166.0-native-agent-a"));
    GenerationProfile other166(legacy("karma-terrain-2.166.9-other"));
    assert(exact166.historical.continuousIceEdges && !other166.historical.continuousIceEdges);
    assert(other166.historical.continuousGlacierBodies);
    GenerationProfile exact167(legacy("karma-terrain-2.167.0-native-agent-a"));
    GenerationProfile other167(legacy("karma-terrain-2.167.9-other"));
    assert(exact167.historical.fieldGlacierEcology && !other167.historical.fieldGlacierEcology);
    assert(other167.historical.glacierEcology);
    assert(GenerationProfile(legacy("karma-terrain-2.168.9-other")).historical.fieldGlacierEcology);
    assert(GenerationProfile(legacy("another-kernel")).revision == 0);
    rejected([] { GenerationProfile p(legacy("karma-terrain-2.invalid")); });

    struct IceAndRock {
        char const *version;
        unsigned enabled;
    };
    IceAndRock const transitions[] = {
        {"karma-terrain-2.170.0-native-agent-a", 0},  {"karma-terrain-2.171.0-native-agent-a", 1},
        {"karma-terrain-2.172.0-native-agent-a", 3},  {"karma-terrain-2.173.0-native-agent-a", 7},
        {"karma-terrain-2.174.0-native-agent-a", 15}, {"karma-terrain-2.175.0-native-agent-a", 31},
        {"karma-terrain-2.176.0-native-agent-a", 63}, {"karma-terrain-2.177.0-native-agent-a", 127}};
    for (auto const &row : transitions) {
        GenerationProfile p(legacy(row.version));
        auto const &h = p.historical;
        unsigned enabled = unsigned(h.snowRifts) | unsigned(h.thinSnowRifts) << 1 |
                           unsigned(h.closedIceRifts) << 2 | unsigned(h.bedrockIceRifts) << 3 |
                           unsigned(h.oreBoundaryAir) << 4 | unsigned(h.landscapeDetails) << 5 |
                           unsigned(h.blendedIceEdges) << 6;
        assert(enabled == row.enabled);
    }
}

void explicitOptIns() {
    auto data = legacy("karma-terrain-2.175.0-native-agent-a");
    auto &c = data["config"];
    char const *exactOne[] = {"continuousSampling", "boundedAquifers",    "deepLava",
                              "largeHalls",         "undergroundEcology", "caveBiomes",
                              "habitatRefinement",  "oreProfiles",        "stoneForestFalls",
                              "raisedCaveHeight",   "uplandNetworks",     "highMountainUnderground"};
    c["generatedMaxYExclusive"] = 512;
    c["mountainPeakY"] = 480;
    c["regionalPlateaus"] = 1;
    c["completedBiomes"] = 1;
    c["surfaceMoss"] = 2;
    c["cave"]["irregularMegaHalls"] = true;
    for (auto key : exactOne)
        c["cave"][key] = 1;
    GenerationProfile enabled(data);
    assert(enabled.terrain.regionalPlateaus && enabled.terrain.completedBiomes &&
           enabled.surface.surfaceMoss);
    assert(enabled.cave.continuousSampling && enabled.cave.boundedAquifers && enabled.cave.deepLava &&
           enabled.cave.largeHalls);
    assert(enabled.cave.undergroundEcology && enabled.cave.biomes && enabled.cave.habitatRefinement &&
           enabled.cave.oreProfiles);
    assert(enabled.cave.stoneForestFalls && enabled.cave.raisedHeight && enabled.cave.uplandNetworks);
    assert(enabled.cave.highMountainUnderground && enabled.cave.irregularMegaHalls);
    // These are switches, not monotonically increasing revision numbers.
    for (auto key : exactOne)
        c["cave"][key] = 2;
    c["regionalPlateaus"] = 2;
    c["completedBiomes"] = 2;
    c["surfaceMoss"] = 3;
    GenerationProfile disabled(data);
    assert(!disabled.terrain.regionalPlateaus && !disabled.terrain.completedBiomes &&
           !disabled.surface.surfaceMoss);
    assert(!disabled.cave.continuousSampling && !disabled.cave.boundedAquifers && !disabled.cave.deepLava &&
           !disabled.cave.largeHalls);
    assert(!disabled.cave.undergroundEcology && !disabled.cave.biomes && !disabled.cave.habitatRefinement &&
           !disabled.cave.oreProfiles);
    assert(!disabled.cave.stoneForestFalls && !disabled.cave.raisedHeight && !disabled.cave.uplandNetworks &&
           !disabled.cave.highMountainUnderground);
    c["regionalPlateaus"] = 1;
    c["cave"]["highMountainUnderground"] = 1;
    c["generatedMaxYExclusive"] = 320;
    assert(!GenerationProfile(data).terrain.regionalPlateaus &&
           !GenerationProfile(data).cave.highMountainUnderground);
    c["cave"]["irregularMegaHalls"] = false;
    assert(!GenerationProfile(data).cave.irregularMegaHalls);
    data["version"] = "karma-terrain-2.176.0-native-agent-a";
    assert(GenerationProfile(data).cave.irregularMegaHalls);
    for (auto const &[name, expected] :
         {std::pair{"", terrain_recipe::CaveAlgorithm::Density},
          {"unknown", terrain_recipe::CaveAlgorithm::Density},
          {"connected-passages-v1", terrain_recipe::CaveAlgorithm::ConnectedPassages},
          {"finite-karst-v2", terrain_recipe::CaveAlgorithm::FiniteKarst},
          {"bounded-cavern-groups-v3", terrain_recipe::CaveAlgorithm::CavernGroups}}) {
        c["cave"]["algorithm"] = name;
        assert(GenerationProfile(data).cave.algorithm == expected);
    }
}

void forestCompatibility() {
    auto data = legacy();
    auto &c = data["config"];
    c["cherryRevision"] = 4;
    c["naturalForestRevision"] = 1;
    GenerationProfile noForest(data);
    assert(noForest.forest.raisedCherryCenter() && !noForest.forest.reservesCherryCore() &&
           !noForest.forest.natural);
    data["capabilityProfile"] = forest_capabilities::Common;
    c["forestEcologyRevision"] = 1;
    GenerationProfile common(data);
    assert(common.forest.enabled && !common.forest.dappled && !common.forest.basinMangroves &&
           !common.forest.canopy);
    c["forestEcologyRevision"] = 2;
    GenerationProfile basin(data);
    assert(basin.forest.basinMangroves && !basin.forest.canopy && !basin.forest.natural);
    c["forestEcologyRevision"] = 3;
    rejected([&] { GenerationProfile p(data); });
    data["capabilityProfile"] = forest_capabilities::ModernCanopy;
    GenerationProfile modern(data);
    assert(modern.forest.enabled && modern.forest.dappled && modern.forest.canopy && modern.forest.natural);
    assert(modern.forest.reservesCherryCore());
    terrain_recipe::CherryShape const expected[] = {
        terrain_recipe::CherryShape::Legacy,       terrain_recipe::CherryShape::Legacy,
        terrain_recipe::CherryShape::Branching,    terrain_recipe::CherryShape::Natural,
        terrain_recipe::CherryShape::RaisedCenter, terrain_recipe::CherryShape::RaisedCenter};
    for (int i = 0; i < 6; ++i) {
        c["cherryRevision"] = i;
        assert(GenerationProfile(data).forest.cherryShape == expected[i]);
    }
    c.erase("cherryRevision");
    assert(!GenerationProfile(data).forest.reservesCherryCore());
    c["forestEcologyRevision"] = 4;
    rejected([&] { GenerationProfile p(data); });
    data.erase("capabilityProfile");
    rejected([&] { GenerationProfile p(data); });
}

void riverAndSurfaceCompatibility() {
    auto data = legacy();
    data["rivers"] = Json::object();
    auto &r = data["rivers"];
    auto &c = data["config"];
    GenerationProfile empty(data);
    assert(empty.river.present && !empty.river.fittedBanks && !empty.river.cutBanks);
    r["mainstems"] = Json::array(); // Presence, not non-empty contents, is the historical gate.
    r["cutBanks"] = 4;
    r["treeSubstrates"] = true;
    GenerationProfile soil(data);
    assert(soil.river.fittedBanks && soil.river.treeSubstrates && soil.river.cutBanks);
    assert(soil.river.submergedCutBanks && soil.river.naturalBendBanks && soil.river.soilCutBanks);
    assert(!soil.river.coherentBankProfiles && !soil.river.localBeds);
    r["cutBanks"] = 9;
    r["sectionProfiles"] = 1;
    GenerationProfile progressive(data);
    assert(progressive.river.matchedBanks && progressive.river.localBeds &&
           progressive.river.progressiveBeds);
    assert(progressive.river.gradedJunctionBeds && !progressive.river.deepMainstemBeds);
    r["cutBanks"] = 10;
    assert(GenerationProfile(data).river.deepMainstemBeds);
    c["waterContainment"] = 1;
    c["lakeJunctionRevision"] = 1;
    GenerationProfile contained(data);
    assert(contained.terrain.containedWaterways && !contained.terrain.voxelRiverConnections &&
           contained.terrain.connectedLakeBeds);
    c["waterContainment"] = 2;
    assert(GenerationProfile(data).terrain.voxelRiverConnections);
    c["glacierHaloBlocks"] = 4096.;
    assert(GenerationProfile(data).surface.glacierHaloBlocks == 1024.);
    c["glacierHaloBlocks"] = 128.;
    assert(GenerationProfile(data).surface.glacierHaloBlocks == 256.);
    c["glacierHaloBlocks"] = 512.;
    assert(GenerationProfile(data).surface.glacierHaloBlocks == 512.);
    c["volcanoRevision"] = 2;
    assert(GenerationProfile(data).terrain.volcanicGeology &&
           !GenerationProfile(data).terrain.continuousMagma);
    c["volcanoRevision"] = 3;
    assert(GenerationProfile(data).terrain.continuousMagma &&
           !GenerationProfile(data).terrain.irregularMagma);
    c["volcanoRevision"] = 4;
    assert(!GenerationProfile(data).terrain.continuousMagma &&
           GenerationProfile(data).terrain.irregularMagma);
    c["volcanoRevision"] = 5;
    assert(GenerationProfile(data).terrain.gentleVolcano && GenerationProfile(data).terrain.irregularMagma);
}
} // namespace

int main() {
    oldWorldDefaults();
    historicalRecipes();
    explicitOptIns();
    forestCompatibility();
    riverAndSurfaceCompatibility();
    std::cout
        << "frozen generation profiles: legacy defaults, historical milestones, exact switches, forest capabilities and water compatibility passed\n";
}
