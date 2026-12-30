#pragma once
#include "../rules/BranchingCherry.h"
#include "../rules/NaturalCherry.h"
#include "Field.h"
#include "OreCluster.h"
#include "JungleShapeCache.h"
#include "NativeReservations.h"
#include "../WorldBounds.h"
#include "../rules/HighMountainUnderground.h"
#include "../rules/GlacierCliffSkin.h"
#include "../SnowLayers.h"
#include "../recipe/GenerationProfile.h"
#include "ChunkGeneration.h"
#include "features/SurfaceFinish.h"
#include "features/NaturalCherryWriter.h"
#include "features/VanillaOreWriter.h"
#include "features/UndergroundPockets.h"
#include "features/UndergroundStrata.h"
#include "features/SurfaceFlora.h"
#include "features/CaveWaterfalls.h"
#include "features/OreExposure.h"
#include "features/TreeGround.h"
#include "features/ForestMushrooms.h"
#include "features/CanopySites.h"
#include "features/JoinedCanopy.h"
#include "features/SpecialForestSites.h"
#include "features/SpecialForestModels.h"
#include "features/SpecialForestWriter.h"
#include "features/BroadleafSites.h"
#include "features/BroadleafGeometry.h"
#include "features/BroadleafWriter.h"
#include "features/BirchWriter.h"
#include "features/ConiferSites.h"
#include "features/ConiferWriter.h"
#include "features/JungleWriter.h"
#include "features/ForestEdges.h"
#include "features/WetDrySites.h"
#include "features/WetDryWriter.h"
#include "features/GiantUnderstory.h"
#include "features/GiantModels.h"
#include "features/GiantSites.h"
#include "features/GiantView.h"
#include "features/LavaFlows.h"
#include "features/StoneGrotto.h"
#include <optional>
#include "features/LegacyVegetation.h"
#include "features/LegacyStructures.h"
#include "features/LegacyStructureSites.h"
#include "features/LegacySmallTreeSites.h"
#include "features/LegacyNaturalFeatures.h"
#include "features/LargeBoulders.h"
#include <chrono>
#include <unordered_set>
namespace nativegen {
class Engine {
    friend struct ForestEcologyTest;
    friend struct CanopyForestRegression;
    friend struct NaturalLandformsRegression;
    friend struct LandscapeRedoTest;
    friend struct ElevationVariantsTest;
    friend struct IceSpireRegression;
    friend struct GlacierEcologyRegression;
    friend struct IceSnowRegression;
    friend struct UplandTerrainRegression;
    friend struct EngineBoundaryTest; // Offline regression exercises the production passes.
    NativeReservations nativeReservations;
    bool forestDesign = false, sealedFluidsEnabled = false, gradualIceEcotone = false;
    double iceVegetation(Surface const &s) const {
        return gradualIceEcotone ? 1 - smooth(.06, .60, s.iceHabitat) : 1.;
    }
    bool forestTreeKept(int x, int z) const {
        return features::forestTreeKept(x, z, terrainSeed, forestDesign);
    }
    // One lottery at the feature anchor; never clip individual tree/shrub voxels.
    bool glacierPlantKept(Surface const &s, int x, int z) const {
        return features::glacierVegetationKept(s, x, z, terrainSeed);
    }
    bool nativeReserved(int x, int z) const {
        return nativeReservations.contains(x, z);
    }
    J const &C;
    terrain_recipe::GenerationProfile const profile;
    uint32_t terrainSeed;
    std::unique_ptr<Field> ownedField;
    Field &field;
    Perlin forestNoise, understoryNoise;
    bool legacyStructures = true;
    bool treeSubstrates = false, glacierEcologyEnabled = false, rootedTreeSoil = false;
    features::TreeGround treeGround;
    bool treeGroundAllowed(Surface const &s, int x, int z, bool reservations = true) {
        return treeGround.allowed(s, x, z, reservations,
                                  {terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
                                  features::TreeGroundView{field, nativeReservations});
    }
    using Site = features::GiantSite;
    features::LegacyStructureSites legacyStructureSites{C, terrainSeed};
    const int Height = field.generationHeight();
    features::GiantSites giantSites{terrainSeed};
    features::GiantModels giantModels{terrainSeed, Height};
    std::vector<Structure> structures(int x, int z, int size, int halo = 96) {
        return legacyStructureSites.local(x, z, size, halo, legacyStructures, field);
    }
    bool blocked(int x, int z, bool reservations = true) {
        return legacyStructureSites.blocked(x, z, reservations, legacyStructures, field, nativeReservations);
    }
#include "GiantForest.inc"
#include "Understory.inc"
#include "OceanFeatures.inc"
#include "ForestEdges.inc"
#include "ConiferEcology.inc"
#include "PlainsEcology.inc"
#include "MountainEcology.inc"
#include "RiparianEcology.inc"
    using OakPoint = features::TreePoint;
#include "BroadleafForest.inc"
#include "BirchForest.inc"
#include "BirchCompanions.inc"
#include "JungleEcology.inc"
#include "WetDryEcology.inc"
#include "SpecialForests.inc"
#include "CanopyForests.inc"
    features::LargeBoulders largeBoulders{terrainSeed};
#include "ForestMushrooms.inc"
#include "DesertEcology.inc"
#include "UndergroundEcology.inc"
#include "SurfaceFlora.inc"
#include "UndergroundPockets.inc"
#include "SealedFluidCaves.inc"
    std::shared_ptr<features::StoneGrotto const> stoneGrottoPlan;
    bool stoneForestFalls = false;
    features::GrottoColumns const *grottoColumns() const {
        return stoneGrottoPlan ? stoneGrottoPlan->columns() : nullptr;
    }
#include "SnowRifts.inc"
#include "IceFractures.inc"
#include "ClosedIceRifts.inc"
#include "IceSpires.inc"
    std::vector<terrain_snow::Plant> snowPlants;
    KARMA_NOINLINE void variantSnowCover(int x0, int z0, std::vector<uint16_t> &raw,
                                         std::array<Surface, 256> const &surfaces) {
        features::variantSnowCover(x0, z0, Height,
                                   {field.elevationVariantsEnabled(), profile.surface.glacierEcology,
                                    profile.surface.snowPlantLayers, profile.revision >= 226},
                                   fractureNoise, raw, surfaces, snowPlants);
    }
    KARMA_NOINLINE void glacierCliffSkin(int x0, int z0, std::vector<uint16_t> &raw,
                                         std::array<Surface, 256> const &surfaces) {
        features::glacierCliffSkin(x0, z0, Height, profile.surface.glacierCliffSkin, raw, surfaces,
                                   [&](int x, int z) { return field.surface(x, z); });
    }
#include "SmallIceSpikes.inc"
#include "IceFeatures.inc"
    std::optional<features::LavaFlows> lavaFlowPlan;
#include "LandscapeDetails.inc"
#include "FinalTerrainOres.inc"
#include "VanillaOres.inc"
    std::vector<SmallTree> smallTrees(int x, int z, int size,
                                      std::vector<Structure> const &nearbyStructures) {
        auto forestHabitat = [this](Surface const &surface) {
            return coniferHabitat(surface) || broadleafHabitat(surface) || birchHabitat(surface) ||
                   jungleHabitat(surface) || wetDryHabitat(surface);
        };
        auto ground = [this](Surface const &surface, int X, int Z) {
            return treeGroundAllowed(surface, X, Z);
        };
        auto nearbyGiants = [this](int X, int Z, int extent) { return giants(X, Z, extent); };
        return features::selectLegacySmallTrees(
            x, z, size, nearbyStructures, terrainSeed, C, profile.terrain.largeStoneForest,
            features::LegacySmallTreeView{field, forestNoise, forestHabitat, ground, nearbyGiants});
    }

  public:
    explicit Engine(J const &data, std::vector<std::array<int, 4>> reservations = {},
                    bool vegetationOnly = false, Field *sharedField = nullptr,
                    Engine const *vegetationSource = nullptr,
                    std::shared_ptr<JungleShapes> sharedJungles = {},
                    features::StoneGrottoCache *sharedGrottos = nullptr)
        : nativeReservations(std::move(reservations)), C(data.at("config")), profile(data),
          terrainSeed(C.at("seed").get<uint32_t>()),
          ownedField(sharedField ? nullptr : std::make_unique<Field>(data)),
          field(sharedField ? *sharedField : *ownedField), forestNoise(seedHash(terrainSeed, 41)),
          understoryNoise(seedHash(terrainSeed, 809)) {
        jungleShapes = sharedJungles ? std::move(sharedJungles) : std::make_shared<JungleShapes>();
        auto const &history = profile.historical;
        gradualIceEcotone = history.gradualIceEcotone;
        forestDesign = history.forestDesign;
        sealedFluidsEnabled = history.sealedFluids;
        if (!vegetationOnly && data.contains("lavaFlows"))
            lavaFlowPlan.emplace(data.at("lavaFlows"), terrainSeed, Height,
                                 [&](int x, int z) { return field.surface(x, z, false); });
        legacyStructures = history.legacyStructures;
        rootedTreeSoil = history.rootedTreeSoil;
        vanillaOres = history.vanillaOres;
        finalTerrainOres = history.finalTerrainOres;
        landscapeDetails = history.landscapeDetails;
        if (!vegetationOnly && landscapeDetails && !field.streamed())
            for (auto const &v : field.inspectVolcanoes())
                detailVolcanoes.push_back({v.at("x"), v.at("z"), v.at("crater"), v.at("outer")});
        oreBoundaryAir = history.oreBoundaryAir;
        bedrockIceRifts = history.bedrockIceRifts;
        closedIceRifts = history.closedIceRifts;
        thinSnowRifts = history.thinSnowRifts;
        snowRifts = history.snowRifts;
        glacierEcologyEnabled = history.glacierEcology;
        continuousGlacierBodies = history.continuousGlacierBodies;
        smallIceEnabled = history.smallIce;
        slantedGlaciers = history.slantedGlaciers;
        refinedGlaciers = history.refinedGlaciers;
        fracturedGlaciers = history.fracturedGlaciers;
        treeSubstrates = profile.river.treeSubstrates;
        undergroundEcologyEnabled = profile.cave.undergroundEcology;
        caveBiomesEnabled = profile.cave.biomes;
        caveHabitatRefinement = profile.cave.habitatRefinement;
        if (!vegetationOnly) {
            stoneForestFalls = profile.cave.stoneForestFalls;
            if (auto it = data.find("stoneForestGrotto"); it != data.end()) {
                stoneGrottoPlan =
                    sharedGrottos ? sharedGrottos->get(terrainSeed, Height)
                                  : std::make_shared<features::StoneGrotto const>(*it, terrainSeed, Height);
            }
        }
        oreProfilesEnabled = profile.cave.oreProfiles;
        // Optional platform adapter: reuse already planned giant anchors without
        // performing global layout work in every lightweight footprint engine.
        if (vegetationOnly) {
            if (vegetationSource) {
                giantSites.copyLayoutFrom(vegetationSource->giantSites);
                // Shared Fields are already restricted to serial use. Do not share mutable
                // caches across independent workers or mismatched recipes.
                if (&field == &vegetationSource->field && C == vegetationSource->C)
                    jungleShapes = vegetationSource->jungleShapes;
            }
            return;
        }
        giantSites.plan(C.at("giantForest"));
    }
    void setSealedFluidDiagnostics(bool enabled) {
        sealedFluidsEnabled = enabled;
    }
    J inspectFeatureFlags() const {
        return J{{"forestDesign", forestDesign},
                 {"legacyStructures", legacyStructures},
                 {"vanillaOres", vanillaOres},
                 {"finalTerrainOres", finalTerrainOres},
                 {"glacierEcology", glacierEcologyEnabled},
                 {"sealedFluids", sealedFluidsEnabled}};
    }
    J inspectSealedFluids(int min, int max) {
        J rows = J::array();
        if (!sealedFluidsEnabled)
            return rows;
        for (int gz = int(std::floor((min + 32768) / 128.)); gz <= int(std::floor((max + 32768) / 128.));
             ++gz)
            for (int gx = int(std::floor((min + 32768) / 128.)); gx <= int(std::floor((max + 32768) / 128.));
                 ++gx)
                for (bool lava : {false, true}) {
                    auto p = sealedFluidPlan(gx, gz, lava);
                    if (p->columns.empty())
                        continue;
                    J columns = J::array();
                    for (auto const &c : p->columns)
                        columns.push_back({c.x - 32768, c.z - 32768, c.lo, c.hi});
                    rows.push_back({{"centre", {p->x - 32768, p->y, p->z - 32768}},
                                    {"ground", p->ground},
                                    {"fluid", p->fluid},
                                    {"columns", columns}});
                }
        return rows;
    }
    std::array<double, 5> forestMs{};
    double surfaceMs = 0, columnMs = 0, featureMs = 0, undergroundMs = 0;
    uint64_t columnNoise = 0;
    J inspectForest(bool includeRuns = false, int limit = 0, bool footprintsOnly = false) {
        J rows = J::array();
        auto ordered = giantSites.orderedSites();
        for (auto const &site : ordered)
            if (auto a = giant(site)) {
                if (!footprintsOnly)
                    model(*a);
                int bare = 0;
                for (auto const &b : a->limbs)
                    bare += b.bare;
                J row = {{"id", a->id},
                         {"x", a->x - 32768},
                         {"z", a->z - 32768},
                         {"base", a->base},
                         {"height", a->h},
                         {"groundRange", a->footHi - a->footLo},
                         {"radius", a->radius},
                         {"crownRadius", a->crownRadius},
                         {"crownBase", a->crownBase},
                         {"shape", a->shape},
                         {"tiers", a->tiers.size()},
                         {"bareLimbs", bare},
                         {"voxels", a->voxels},
                         {"runCount", a->runs.size()}};
                if (includeRuns) {
                    row["runs"] = J::array();
                    for (auto const &r : a->runs)
                        row["runs"].push_back({r.x, r.z, r.lo, r.n, r.color});
                }
                rows.push_back(std::move(row));
                if (limit > 0 && int(rows.size()) >= limit)
                    break;
            }
        return rows;
    }
    J inspectBroadleaves(int x, int z, int size) {
        J a = J::array();
        for (auto const &t : broadleaves(x + 32768, z + 32768, size)) {
            J spine = J::array();
            for (auto p : oakSpine(t))
                spine.push_back({p.x - 32768, p.y, p.z - 32768});
            a.push_back({{"kept", forestTreeKept(t.x, t.z)},
                         {"x", t.x - 32768},
                         {"z", t.z - 32768},
                         {"height", t.h},
                         {"ground", t.ground},
                         {"species", t.species},
                         {"spine", spine}});
        }
        return a;
    }
    J inspectConifers(int x, int z, int size) {
        J rows = J::array();
        for (auto const &a : conifers(x + 32768, z + 32768, size))
            rows.push_back({{"kept", forestTreeKept(a.x, a.z)},
                            {"x", a.x - 32768},
                            {"z", a.z - 32768},
                            {"height", a.h},
                            {"ground", a.ground},
                            {"radius", a.radius},
                            {"shape", a.shape}});
        return rows;
    }
    J inspectBirches(int x, int z, int size) {
        J rows = J::array();
        for (auto const &t : birches(x + 32768, z + 32768, size)) {
            J cells = J::array();
            for (auto const &p : t->cells)
                cells.push_back({p.x - 32768, p.y, p.z - 32768, p.block});
            rows.push_back({{"x", t->x - 32768},
                            {"z", t->z - 32768},
                            {"height", t->height},
                            {"ground", t->ground},
                            {"cells", cells}});
        }
        return rows;
    }
    J inspectJungles(int x, int z, int size) {
        J rows = J::array();
        for (auto const &t : jungles(x + 32768, z + 32768, size)) {
            J cells = J::array();
            for (auto p : t->cells)
                cells.push_back({p.x - 32768, p.y, p.z - 32768, p.block});
            auto const &a = t->site;
            J stem = J::array();
            for (auto v : t->stem)
                stem.push_back({v[0] - 32768, v[1], v[2] - 32768, v[3]});
            rows.push_back({{"x", a.x - 32768},
                            {"z", a.z - 32768},
                            {"height", a.h},
                            {"ground", a.ground},
                            {"layer", a.layer},
                            {"width", a.width},
                            {"style", a.style},
                            {"primaryBranches", t->primaryBranches},
                            {"secondaryBranches", t->secondaryBranches},
                            {"brokenBranches", t->brokenBranches},
                            {"attachedVines", t->attachedVines},
                            {"epiphytes", t->epiphytes},
                            {"stem", stem},
                            {"cells", cells}});
        }
        return rows;
    }
    J inspectSnowRift(int x, int z) {
        auto r = riftAt(x, z);
        auto s = field.surface(x + 32768, z + 32768, false);
        return J{{"x", x},
                 {"z", z},
                 {"cut", r.cut},
                 {"lip", r.lip},
                 {"glacier", s.glacier},
                 {"super", s.superGlacier},
                 {"ground", s.height},
                 {"interior", closedIceRifts ? closedRiftInterior(x, z) : 0.},
                 {"width", r.width},
                 {"distance", std::isfinite(r.distance) ? r.distance : -1.},
                 {"end", r.end},
                 {"protected", bool(s.kind || s.river || s.lake || s.fluvialType || s.water >= s.height)}};
    }
    J landscapeSites(int lo, int hi) {
        return inspectLandscapeSites(lo, hi);
    }
    Field &terrain() {
        return field;
    }
    J inspectWetDry(int x, int z, int size) {
        J rows = J::array();
        for (int gz = (z + 32768) / 16; gz <= (z + 32768 + size) / 16; gz++)
            for (int gx = (x + 32768) / 16; gx <= (x + 32768 + size) / 16; gx++) {
                auto a = wetDrySite(gx, gz);
                auto s = field.surface(a.x, a.z);
                rows.push_back({{"x", a.x - 32768},
                                {"z", a.z - 32768},
                                {"height", a.h},
                                {"ground", s.height},
                                {"biome", s.biome},
                                {"rock", s.rock},
                                {"blocked", blocked(a.x, a.z)},
                                {"material", field.material(s, a.x, s.height, a.z)},
                                {"accepted", wetDryAccepted(gx, gz, a)}});
            }
        return rows;
    }
    J inspectStandEdge(int x, int z) {
        auto s = field.surface(x + 32768, z + 32768, false);
        int f = forestFamily(s);
        return J{{"family", f}, {"interior", f ? forestInterior(x + 32768, z + 32768, f) : 0.}};
    }
    J inspectBirchOaks(int x, int z, int size) {
        J rows = J::array();
        for (auto const &t : birchOaks(x + 32768, z + 32768, size)) {
            J cells = J::array();
            for (auto const &p : t->cells)
                cells.push_back({p.x - 32768, p.y, p.z - 32768, p.block});
            auto const &a = t->site;
            rows.push_back({{"x", a.x - 32768},
                            {"z", a.z - 32768},
                            {"height", a.height},
                            {"ground", a.ground},
                            {"cells", cells}});
        }
        return rows;
    }
    void naturalFeatures(int x0, int z0, std::span<Structure const> structures,
                         std::span<SmallTree const> trees, std::span<uint16_t> blocks,
                         std::array<Surface, 256> const &surfaces) {
        features::NaturalTerrainView source{field, nativeReservations};
        auto forestHabitat = [this](Surface const &surface) {
            return coniferHabitat(surface) || broadleafHabitat(surface) || birchHabitat(surface) ||
                   jungleHabitat(surface) || wetDryHabitat(surface);
        };
        auto ground = [this](Surface const &surface, int x, int z) {
            return treeGroundAllowed(surface, x, z);
        };
        auto nearbyGiants = [this](int x, int z, int size) { return giants(x, z, size); };
        features::writeLegacyNaturalFeatures(
            x0, z0, Height, terrainSeed, C, profile.terrain.largeStoneForest, structures, trees, source,
            features::NaturalFeatureEcology{forestHabitat, ground, nearbyGiants},
            features::LegacyChunkWriter{x0, z0, Height, blocks, surfaces});
        largeBoulders.write(x0, z0, Height, profile.surface.groundFeatures, blocks, surfaces, source);
    }
    // Native structure reservations need only the existing forest model and its
    // surface substrate. Do not repeat caves, ores, fluids or terrain serialization.
    std::vector<uint16_t> vegetationChunk(int cx, int cz, bool includeGiants = false) {
        if (!(field.unbounded() ? terrain_bounds::gameContainsChunk(cx, cz)
                                : terrain_bounds::containsChunk(cx, cz)))
            throw std::out_of_range("Native vegetation bounds");
        int x0 = 32768 + cx * 16, z0 = 32768 + cz * 16;
        std::array<Surface, 256> surfaces;
        std::vector<uint16_t> raw(256 * Height);
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) {
                auto s = field.surface(x0 + x, z0 + z);
                surfaces[z * 16 + x] = s;
                if (s.height >= -64 && s.height <= Height - 65)
                    raw[(z * 16 + x) * Height + s.height + 64] = field.material(s, x0 + x, s.height, z0 + z);
            }
        features::LegacyChunkWriter put{x0, z0, Height, raw, surfaces};
        auto ss = structures(x0, z0, 16);
        auto ts = smallTrees(x0, z0, 16, ss);
        auto gs = giants(x0, z0, 16);
        auto keepTree = [&](int x, int z) { return forestTreeKept(x, z); };
        features::writeSmallTrees(ts, keepTree, put);
        if (includeGiants) {
            features::prepareGiantModels(gs, keepTree, [&](Giant &tree) { model(tree); });
            features::writeFootprintGiants(gs, keepTree, put);
        }
        naturalFeatures(x0, z0, ss, ts, raw, surfaces);
        coniferEcology(x0, z0, raw, surfaces, ss, ts);
        broadleafForest(x0, z0, raw, surfaces);
        birchForest(x0, z0, raw, surfaces);
        jungleEcology(x0, z0, raw, surfaces);
        wetDryEcology(x0, z0, raw, surfaces);
        specialForests(x0, z0, raw, surfaces);
        cliffSideTrees(x0, z0, raw, surfaces);
        forestMushrooms(x0, z0, raw, surfaces);
        surfaceFlora(x0, z0, raw, surfaces, true);
        return raw;
    }
    void caveWaterfalls(int x0, int z0, std::vector<uint16_t> &raw) {
        if (!forestDesign)
            return;
        auto candidates = field.caveFalls((x0 - 32768) / 16, (z0 - 32768) / 16);
        if (profile.revision >= 226)
            std::erase_if(candidates, [&](auto const &p) {
                auto s = field.surface(p[0] + 32768, p[2] + 32768, false);
                return features::opensOnFrozenCliff(s, p[1], [&](int dx, int dz) {
                    return field.surface(p[0] + 32768 + dx, p[2] + 32768 + dz, false);
                });
            });
        features::caveWaterfalls(x0, z0, Height, raw, candidates, [&](int x, int y, int z) {
            auto s = field.surface(x, z);
            return field.material(s, x, y, z);
        });
    }
    std::vector<uint8_t> chunk(int cx, int cz) {
        if (!(field.unbounded() ? terrain_bounds::gameContainsChunk(cx, cz)
                                : terrain_bounds::containsChunk(cx, cz)))
            throw std::out_of_range("Native chunk bounds");
        surfaceMs = columnMs = featureMs = 0;
        forestMs.fill(0);
        columnNoise = 0;
        snowPlants.clear();
        closedRiftColumns.fill({});
        if (landscapeDetails && field.streamed()) {
            detailVolcanoes.clear();
            for (auto const &v : field.inspectLocalVolcanoes(cx * 16, cz * 16))
                detailVolcanoes.push_back({v.at("x"), v.at("z"), v.at("crater"), v.at("outer")});
        }
        auto clock = []() { return std::chrono::steady_clock::now(); };
        auto chunkBegin = clock();
        pipeline::ChunkBuffer buffer(cx, cz, Height);
        pipeline::Sequence sequence;
        using Stage = pipeline::Stage;
        int x0 = buffer.x0, z0 = buffer.z0;
        auto &raw = buffer.blocks;
        auto const &surfaces = buffer.surfaces();
        sequence.run<Stage::Columns>([&] { buffer.sampleColumns(field, surfaceMs, columnMs, columnNoise); });
        sequence.run<Stage::GlacierLandform>([&] {
            // Build the glacier landform before plants. Cave decoration still runs at
            // its old post-underground stage, so cave habitats keep their existing order.
            if (glacierEcologyEnabled) {
                bool icy = false;
                for (auto const &s : surfaces)
                    icy |= s.glacier > .18;
                if (icy) {
                    refinedIceSpires(x0, z0, raw, surfaces);
                    smallIceSpikes(x0, z0, raw, surfaces);
                }
            }
        });
        features::LegacyChunkWriter put{x0, z0, Height, raw, surfaces};
        auto ss = structures(x0, z0, 16);
        auto ts = smallTrees(x0, z0, 16, ss);
        auto gs = giants(x0, z0, 16);
        auto keepTree = [&](int x, int z) { return forestTreeKept(x, z); };
        sequence.run<Stage::LegacyFeatures>([&] {
            features::writeSmallTrees(ts, keepTree, put);
            features::writeLegacyStructures(
                x0, z0, terrainSeed, ss,
                features::LegacyStructureView{field, [&] { return num(C.at("structure"), "grid"); }}, put);
            features::prepareGiantModels(gs, keepTree, [&](Giant &tree) { model(tree); });
            features::writeTerrainGiants(gs, keepTree, put);
        });
        sequence.run<Stage::NaturalFeatures>([&] { naturalFeatures(x0, z0, ss, ts, raw, surfaces); });
        sequence.run<Stage::Plains>([&] { plainsEcology(x0, z0, raw, surfaces, ss); });
        sequence.run<Stage::Conifer>([&] {
            {
                auto t = clock();
                coniferEcology(x0, z0, raw, surfaces, ss, ts);
                forestMs[0] = std::chrono::duration<double, std::milli>(clock() - t).count();
            }
        });
        sequence.run<Stage::Broadleaf>([&] {
            {
                auto t = clock();
                broadleafForest(x0, z0, raw, surfaces);
                forestMs[1] = std::chrono::duration<double, std::milli>(clock() - t).count();
            }
        });
        sequence.run<Stage::Birch>([&] {
            {
                auto t = clock();
                birchForest(x0, z0, raw, surfaces);
                forestMs[2] = std::chrono::duration<double, std::milli>(clock() - t).count();
            }
        });
        sequence.run<Stage::Jungle>([&] {
            {
                auto t = clock();
                jungleEcology(x0, z0, raw, surfaces);
                forestMs[3] = std::chrono::duration<double, std::milli>(clock() - t).count();
            }
        });
        sequence.run<Stage::WetDry>([&] { wetDryEcology(x0, z0, raw, surfaces); });
        sequence.run<Stage::SpecialForests>([&] {
            if (field.forestEcologyEnabled()) {
                auto t = clock();
                specialForests(x0, z0, raw, surfaces);
                forestMs[4] = std::chrono::duration<double, std::milli>(clock() - t).count();
            }
        });
        sequence.run<Stage::CliffTrees>([&] { cliffSideTrees(x0, z0, raw, surfaces); });
        sequence.run<Stage::Mushrooms>([&] { forestMushrooms(x0, z0, raw, surfaces); });
        sequence.run<Stage::Understory>([&] { understory(x0, z0, raw, surfaces, ss, gs); });
        sequence.run<Stage::Ocean>([&] { oceanFeatures(x0, z0, raw, surfaces); });
        sequence.run<Stage::SealedCaves>([&] { sealedFluidCaves(x0, z0, raw); });
        sequence.run<Stage::Pockets>([&] { smallUndergroundPockets(x0, z0, raw, surfaces); });
        sequence.run<Stage::Underground>([&] {
            auto undergroundBegin = clock();
            undergroundEcology(x0, z0, raw, surfaces);
            undergroundMs = std::chrono::duration<double, std::milli>(clock() - undergroundBegin).count();
        });
        sequence.run<Stage::Mountain>([&] { mountainEcology(x0, z0, raw, surfaces, ss); });
        sequence.run<Stage::RiparianDesert>([&] {
            riparianEcology(x0, z0, raw, surfaces, ss);
            desertEcology(x0, z0, raw, surfaces, ss);
        });
        sequence.run<Stage::CaveFalls>([&] { caveWaterfalls(x0, z0, raw); });
        sequence.run<Stage::Grotto>([&] {
            if (stoneGrottoPlan)
                stoneGrottoPlan->write(cx, cz, raw);
        });
        sequence.run<Stage::IceFeatures>([&] { iceFeatures(x0, z0, raw, surfaces); });
        sequence.run<Stage::RiftCuts>([&] { cutClosedRifts(raw); });
        sequence.run<Stage::Snow>([&] { snowCover(x0, z0, raw, surfaces); });
        sequence.run<Stage::Landscape>([&] { landscapePass(x0, z0, raw, surfaces); });
        sequence.run<Stage::Flora>([&] { surfaceFlora(x0, z0, raw, surfaces); });
        sequence.run<Stage::Lava>([&] {
            if (lavaFlowPlan)
                lavaFlowPlan->write(cx, cz, raw, surfaces);
        });
        sequence.run<Stage::VariantSnow>([&] { variantSnowCover(x0, z0, raw, surfaces); });
        sequence.run<Stage::FinalOres>([&] {
            if (finalTerrainOres) {
                cleanupSnowSupports(raw, surfaces);
                if (oreProfilesEnabled && undergroundEcologyEnabled) {
                    if (vanillaOres)
                        vanillaOreProfiles(x0, z0, raw, surfaces);
                    else
                        oreProfiles(x0, z0, raw, surfaces, oreRockField, oreHabitat);
                }
            }
        });
        sequence.run<Stage::CliffIce>([&] { glacierCliffSkin(x0, z0, raw, surfaces); });
        featureMs =
            std::chrono::duration<double, std::milli>(clock() - chunkBegin).count() - surfaceMs - columnMs;
        std::vector<uint8_t> out;
        sequence.run<Stage::Encode>([&] { out = buffer.encode(snowPlants); });
        sequence.finish();
        return out;
    }
};
}
