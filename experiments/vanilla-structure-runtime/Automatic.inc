using SeededReads = terrain_runtime::SeededColumnCache<terrain_kernel::Surface, Block const *>;
thread_local SeededReads *seededTerrainReads = nullptr;
struct SeededReadScope {
    SeededReads values;
    SeededReads *previous = seededTerrainReads;
    SeededReadScope() {
        seededTerrainReads = &values;
    }
    ~SeededReadScope() {
        seededTerrainReads = previous;
    }
};
// Native chunk decoration, before a chunk can become Loaded.
worldgen_rules::StructureStageMutex stageMutex;
#include "StructureCheckpoints.inc"
std::atomic_bool structureStageFailed = false;
void reportStructureFailure(std::string_view phase, std::exception const &error,
                            std::optional<std::array<int, 2>> chunk = {}) {

    if (structureStageFailed.exchange(true))
        return;
    auto message = std::string(phase) + ": " + error.what();
    ll::mod::NativeMod::current()->getLogger().error(
        "Structure generation paused; unfinished chunks will not be accepted: {}", message);
    try {
#ifdef KARMA_CLIENT
        constexpr auto version = shanhai_release::Windows;
#else
        constexpr auto version = shanhai_release::Structures;
#endif
        terrain_runtime::writeFailure(
            folder / "structure-failure.json",
            terrain_runtime::failureRecord(
                "structures", version, phase,
                planningTerrain.recipe().value("seedManifest", J::object()).value("terrainSeed", J(nullptr)),
                activeWorld, chunk, error.what(),
                "Structure stage paused. Preserve the world and diagnostics; correct the cause before restarting."));
    } catch (...) {
    }
    std::ofstream out(folder / "structure-failure.txt");
    out << message << "\nRestart after correcting the cause; do not remove the mod from this world.\n";
    out.flush();
}
auto &entityLedger = structureSession.population.ledger;
auto &entityLedgerReady = structureSession.population.ready;
bool villageActorChunk(StructureStart *, BoundingBox const &);
using NativeEntityJob = worldgen_rules::StructureEntityJob<StructureStart *, BoundingBox>;
auto &nativeEntityQueue = structureSession.population.entities;
auto &nativeEntityJobs = nativeEntityQueue.pending;
auto &queuedEntityKeys = nativeEntityQueue.queued;
void queueStructureEntities(StructureStart *start, BoundingBox clip, std::string const &family,
                            ChunkPos anchor, uint seed) {
    if (!entityLedgerReady)
        return;
    nativeEntityQueue.enqueue(entityLedger, start, clip, family, {anchor.x, anchor.z}, seed,
                              family != "village" || villageActorChunk(start, clip));
}
#ifdef SHANHAI_DEV_TOOLS
unsigned storageLogRows = 0;
#endif
std::atomic_bool automaticStructures = false;
std::atomic_uint64_t stageCalls = 0, stageErrors = 0, savedStructureSkips = 0;
#ifdef SHANHAI_DEV_TOOLS
std::atomic_uint64_t adapterNanos = 0, adapterPeakNanos = 0, spacingRejectCalls = 0, spacingRejectNanos = 0;
std::array<std::atomic_uint64_t, 16> adapterHistogram{};
struct StageTimer {
    std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
    ~StageTimer() {
        uint64_t ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - began)
                .count();
        adapterNanos += ns;
        auto peak = adapterPeakNanos.load();
        while (peak < ns && !adapterPeakNanos.compare_exchange_weak(peak, ns)) {
        };
        size_t bin = 0;
        for (uint64_t limit = 1000; ns > limit && bin < 15; limit *= 2)
            ++bin;
        ++adapterHistogram[bin];
    }
};
#endif
int structureCell(int v) {
    return v >= 0 ? v / 32 : (v - 31) / 32;
}
ChunkPos nativeCandidateForCell(int x, int z, uint seed) {
    struct Slot {
        int x = 0, z = 0, cx = 0, cz = 0;
        uint seed = 0;
        bool valid = false;
    };
    thread_local std::array<Slot, 64> cache{};
    auto &entry = cache[(uint(x) * 73856093u ^ uint(z) * 19349663u) & 63u];
    if (!entry.valid || entry.x != x || entry.z != z || entry.seed != seed) {
        auto c = worldgen_rules::candidateForCell(x, z, seed, 32, 8, 14357617);
        entry = {x, z, c.x, c.z, seed, true};
    }
    return {entry.cx, entry.cz};
}
bool placeFrozenTemple(BlockSource &, AutoBlueprint &, Random &, BoundingBox const &);
extern thread_local BlockSource *portalWriteSource;
extern thread_local BoundingBox const *portalWriteClip;
extern thread_local BlockSource *seededReadSource;
extern thread_local BoundingBox const *seededReadClip;
extern thread_local LevelChunk *nativeFragmentOwner;
extern thread_local worldgen_rules::ScatteredSeededReadCache<Block const *> *scatteredReadCache;
worldgen_rules::StructureBox sharedBox(BoundingBox const &);
BoundingBox nativeBox(worldgen_rules::StructureBox const &);
bool placeScatteredNative(BlockSource &blocks, AutoBlueprint &plan, Random &rng, BoundingBox const &clip) {
    if (plan.igloo) {
        bool placed = placeIgloo(blocks, *plan.igloo, clip);
        if (placed && plan.igloo->program) {
            auto seed =
                bedrock_compat::seed(bedrock_compat::level(bedrock_compat::dimension(blocks)).getLevelData())
                    .to32BitRandomSeed();
            for (auto const &[owner, markers] : plan.igloo->program->population) {
                if (markers.empty() || owner.first * 16 > clip.max.x || owner.first * 16 + 15 < clip.min.x ||
                    owner.second * 16 > clip.max.z || owner.second * 16 + 15 < clip.min.z)
                    continue;
                queueStructureEntities(
                    plan.start,
                    {{owner.first * 16, -64, owner.second * 16},
                     {owner.first * 16 + 15, planningTerrain.field()->generationHeight() - 65,
                      owner.second * 16 + 15}},
                    "igloo", {int(plan.start->chunkX), int(plan.start->chunkZ)}, seed);
            }
        }
        return placed;
    }
    if (plan.start->getStructureName() == "minecraft:desert_pyramid")
        return placeFrozenTemple(blocks, plan, rng, clip);
    if (plan.fragments)
        return worldgen_rules::executeScatteredFragments(
            *plan.fragments, sharedBox(clip),
            [&](auto const &recipe, auto const &fragment) {
                auto &d = bedrock_compat::dimension(blocks);
                auto biome = d.getBiomeRegistry().lookupByName(
                    std::string(worldgen_rules::scatteredNativeBiome(recipe)));
                if (!biome)
                    throw std::runtime_error("Native scattered biome missing");
                FixedBiomeSource source(*biome);
                auto local = bedrock_compat::scatteredStart(d, source, planningTerrain.field()->seaLevel(),
                                                            recipe.anchor.x, recipe.anchor.z, provider);
                int dy = worldgen_rules::scatteredFreshMove(recipe, sharedBox(*local->boundingBox));
                bedrock_compat::moveBoundingBoxes(*local, dy);
                for (auto &piece : *local->pieces)
                    static_cast<ScatteredFeaturePiece *>(piece.get())->mHeightPosition = recipe.floor;
                bedrock_compat::calculateBoundingBox(*local);
                return local;
            },
            [&](auto &local, auto const &, auto const &fragment) {
                auto owner = nativeBox(fragment.clip);
                auto *oldWriteSource = portalWriteSource;
                auto *oldWriteClip = portalWriteClip;
                auto *oldReadSource = seededReadSource;
                auto *oldReadClip = seededReadClip;
                auto *oldOwner = nativeFragmentOwner;
                auto *oldCache = scatteredReadCache;
                worldgen_rules::ScatteredSeededReadCache<Block const *> cache;
                portalWriteSource = seededReadSource = &blocks;
                portalWriteClip = seededReadClip = &owner;
                nativeFragmentOwner = blocks.getChunkAt({owner.min.x, 0, owner.min.z});
                scatteredReadCache = &cache;
                struct Restore {
                    BlockSource *w;
                    BoundingBox const *wc;
                    BlockSource *r;
                    BoundingBox const *rc;
                    LevelChunk *owner;
                    worldgen_rules::ScatteredSeededReadCache<Block const *> *cache;
                    ~Restore() {
                        portalWriteSource = w;
                        portalWriteClip = wc;
                        seededReadSource = r;
                        seededReadClip = rc;
                        nativeFragmentOwner = owner;
                        scatteredReadCache = cache;
                    }
                } restore{oldWriteSource, oldWriteClip, oldReadSource, oldReadClip, oldOwner, oldCache};
                Random random(fragment.seed, true);
                return local->postProcess(blocks, random, owner);
            });
    auto &d = bedrock_compat::dimension(blocks);
    auto cp = ChunkPos{plan.start->chunkX, plan.start->chunkZ};
    auto s = planningTerrain.field()->surface(cp.x * 16 + 32768, cp.z * 16 + 32768);
    auto b = d.getBiomeRegistry().lookupByName(s.biome == 11   ? "minecraft:desert"
                                               : s.biome == 13 ? "minecraft:jungle"
                                                               : "minecraft:swampland");
    if (!b)
        throw std::runtime_error("Native scattered biome missing");
    FixedBiomeSource source(*b);
    auto localOwner =
        bedrock_compat::scatteredStart(d, source, planningTerrain.field()->seaLevel(), cp.x, cp.z, provider);
    auto &local = *localOwner;
    int floor = static_cast<ScatteredFeaturePiece *>((*plan.start->pieces)[0].get())->mHeightPosition;
    bedrock_compat::moveBoundingBoxes(local, floor - local.boundingBox->min.y);
    for (auto &piece : *local.pieces)
        static_cast<ScatteredFeaturePiece *>(piece.get())->mHeightPosition = floor;
    bedrock_compat::calculateBoundingBox(local);
    if (boxJson(*local.boundingBox) != boxJson(*plan.start->boundingBox))
        throw std::runtime_error("Scattered fragment layout diverged from native record");
    // Native per-piece placed-chest flags must not change the RNG consumed by
    // a different fresh fragment (including the desert archaeology chamber).
    auto *oldWriteSource = portalWriteSource;
    auto *oldWriteClip = portalWriteClip;
    auto *oldReadSource = seededReadSource;
    auto *oldReadClip = seededReadClip;
    auto *oldOwner = nativeFragmentOwner;
    portalWriteSource = &blocks;
    portalWriteClip = &clip;
    seededReadSource = &blocks;
    seededReadClip = &clip;
    nativeFragmentOwner = blocks.getChunkAt({clip.min.x, 0, clip.min.z});
    struct Reset {
        BlockSource *w;
        BoundingBox const *wc;
        BlockSource *r;
        BoundingBox const *rc;
        LevelChunk *owner;
        ~Reset() {
            portalWriteSource = w;
            portalWriteClip = wc;
            seededReadSource = r;
            seededReadClip = rc;
            nativeFragmentOwner = owner;
        }
    } reset{oldWriteSource, oldWriteClip, oldReadSource, oldReadClip, oldOwner};
    return local.postProcess(blocks, rng, clip);
}
auto &automaticBlueprints = structureSession.planning.scattered();
std::vector<std::pair<int, int>> iglooPopulationPlans;
AutoBlueprint &autoBlueprint(Dimension &, ChunkPos, uint);
bool storedChunk(Dimension &dim, ChunkPos cp) {
    std::string key(8, '\0');
    std::memcpy(key.data(), &cp.x, 4);
    std::memcpy(key.data() + 4, &cp.z, 4);
    key.push_back(char(LevelChunkTag::Version));
    auto &db = bedrock_compat::level(dim).getLevelStorage();
    if (db.hasKey(key, DBHelpers::Category::Chunk))
        return true;
    key.back() = char(LevelChunkTag::LegacyVersion);
    return db.hasKey(key, DBHelpers::Category::Chunk);
}
class TerrainScatteredFeature final : public RandomScatteredLargeFeature {
  public:
    explicit TerrainScatteredFeature(uint seed) : RandomScatteredLargeFeature(seed) {}
    bool getNearestGeneratedFeature(Dimension &dim, BiomeSource const &, BlockPos const &from,
                                    BlockPos &result, IPreliminarySurfaceProvider const &, bool fresh,
                                    std::optional<HashedString> const &wanted) override {
        uint seed = structureSeed(dim);
        struct Candidate {
            ChunkPos cp;
            int64_t distance;
        };
        std::vector<Candidate> ordered;
        // Finite configured terrain bounds. Query candidates only; never load chunks.
        for (int z = structureInfinite() ? structureCell(from.z / 16) - 32
                                         : structureCell(-terrain_bounds::HalfChunks);
             z <= (structureInfinite() ? structureCell(from.z / 16) + 32
                                       : structureCell(terrain_bounds::HalfChunks - 1));
             ++z)
            for (int x = structureInfinite() ? structureCell(from.x / 16) - 32
                                             : structureCell(-terrain_bounds::HalfChunks);
                 x <= (structureInfinite() ? structureCell(from.x / 16) + 32
                                           : structureCell(terrain_bounds::HalfChunks - 1));
                 ++x) {
                auto cp = nativeCandidateForCell(x, z, seed);
                if (!structureChunkInside(cp.x, cp.z) || !structureChunkInside(cp.x + 1, cp.z + 1))
                    continue;
                int64_t dx = int64_t(cp.x) * 16 + 8 - from.x, dz = int64_t(cp.z) * 16 + 8 - from.z;
                ordered.push_back({cp, dx * dx + dz * dz});
            }
        std::sort(ordered.begin(), ordered.end(),
                  [](auto const &a, auto const &b) { return a.distance < b.distance; });
        bool named = wanted && (wanted->getString() == "minecraft:desert_pyramid" ||
                                wanted->getString() == "minecraft:jungle_pyramid" ||
                                wanted->getString() == "minecraft:swamp_hut" ||
                                wanted->getString() == "minecraft:igloo");
        for (auto const &c : ordered) {
            auto &p = autoBlueprint(dim, c.cp, seed);
            if (!p.start || (named && p.start->getStructureName() != wanted->getString()))
                continue;
            auto const &b = *p.start->boundingBox;
            bool used = false;
            if (fresh)
                for (int z = chunk(b.min.z); z <= chunk(b.max.z); ++z)
                    for (int x = chunk(b.min.x); x <= chunk(b.max.x); ++x)
                        used |= storedChunk(dim, {x, z});
            if (used)
                continue;
            result = {(b.min.x + b.max.x) / 2, b.min.y, (b.min.z + b.max.z) / 2};
            return true;
        }
        return false;
    }
};
auto &ownedNativeFeatures = structureSession.nativeRegistry.ownership;
auto &scatteredFeatureRecord = structureSession.nativeRegistry.scattered;
TerrainScatteredFeature &registeredFeature(Dimension &dim) {
    auto *registry = &*bedrock_compat::generator(dim)->mStructureFeatureRegistry;
    if (!registry)
        throw std::runtime_error("Missing native structure registry");
    if (scatteredFeatureRecord)
        return *scatteredFeatureRecord;
    if (registry->mStructureFeatures->size() > 64)
        throw std::runtime_error("Invalid native registry ABI");
    auto f = std::make_unique<TerrainScatteredFeature>(structureSeed(dim));
    return structureSession.nativeRegistry.registerFeature(*registry->mStructureFeatures,
                                                           scatteredFeatureRecord, std::move(f));
}
using DecorationTaskContext = worldgen_rules::DecorationTaskScope<ChunkViewSource, LevelChunk>;
std::optional<ChunkPos> stageCenter(ChunkViewSource &view) {
    auto &owner = worldgen_rules::decorationTaskOwner<ChunkViewSource, LevelChunk>(
        view,
        [](LevelChunk &chunk) {
            auto p = bedrock_compat::position(chunk);
            return std::pair{p.x, p.z};
        },
        [&](int x, int z) { return view.$getExistingChunk({x, z}).get(); });
    auto p = bedrock_compat::position(owner);
    return p;
}
void prepareScatteredPlan(Dimension &dim, ChunkPos candidate, uint seed, AutoBlueprint &plan) {
    initialize();
    int x = candidate.x * 16, z = candidate.z * 16;
    if (!structureBoxInside(x, z, x + 20, z + 20))
        return;
    auto sample = structureSiteSampler(true);
    auto center = sample(x, z);
    bool landscape = structureLandscapeEnabled();
    if (!structureIncluded(worldgen_rules::scatteredName(center.biome)) ||
        !worldgen_rules::scatteredCenterAllowed(center))
        return;
    auto biome = dim.getBiomeRegistry().lookupByName(center.biome == 11   ? "minecraft:desert"
                                                     : center.biome == 13 ? "minecraft:jungle"
                                                     : center.biome == 10 ? "minecraft:swampland"
                                                                          : "minecraft:ice_plains");
    if (!biome)
        throw std::runtime_error("Missing native biome");
    FixedBiomeSource source(*biome);
    auto start = bedrock_compat::scatteredStart(dim, source, planningTerrain.field()->seaLevel(), candidate.x,
                                                candidate.z, provider);
    if (!start->isValid())
        return;
    auto initial = *start->boundingBox;
    std::unique_ptr<IglooLayout> igloo;
    std::optional<terrain_runtime::PopulationAnchorAppend> population;
    if (start->getStructureName() == "minecraft:igloo") {
        igloo = std::make_unique<IglooLayout>(planIgloo(dim, candidate, seed, center.height));
        initial = igloo->bounds;
        if (!structureBoxInside(initial.min.x, initial.min.z, initial.max.x, initial.max.z) ||
            initial.min.y < -58)
            return;
    }
    int lo = planningTerrain.field()->generationHeight() - 64, hi = -64, total = 0;
    // Full footprint (441 columns), only after the cheap native spacing rejection.
    int columns = 0;
    std::optional<worldgen_rules::FrozenIglooPlan> sharedIgloo;
    if (worldgen_rules::sharedStructurePlan(planningTerrain.recipe()
                                                .at("config")
                                                .value("sharedRules", J::object())
                                                .value("revision", std::string{}))) {
        worldgen_rules::ScatteredLayoutPlan fit;
        if (igloo) {
            sharedIgloo = sharedIglooGeometry(*igloo);
            fit = worldgen_rules::fitFrozenIglooFloor(*sharedIgloo, center.biome, sample,
                                                      planningTerrain.field()->generationHeight() - 65,
                                                      landscape);
        } else
            fit = worldgen_rules::planScatteredLayout({{initial.min.x, initial.min.y, initial.min.z},
                                                       {initial.max.x, initial.max.y, initial.max.z}},
                                                      center.biome, sample, landscape);
        if (!fit.accepted)
            return;
        lo = fit.low;
        hi = fit.high;
        total = fit.floor;
        columns = 1;
    } else {
        for (int zz = initial.min.z; zz <= initial.max.z; ++zz)
            for (int xx = initial.min.x; xx <= initial.max.x; ++xx) {
                auto s = sample(xx, zz);
                if (!worldgen_rules::scatteredFootprintAllowed(s, center.biome))
                    return;
                lo = std::min(lo, s.height);
                hi = std::max(hi, s.height);
                total += s.height + 1;
                ++columns;
                if (hi - lo > worldgen_rules::scatteredMaxSlope(center.biome, landscape))
                    return;
            }
    }
    TerrainPointBiomes actual(dim, *biome, planningTerrain);
    RandomScatteredLargeFeature feature(seed);
    Random rng(seed, true);
    PlanningHeights heights(planningTerrain.field(), PlanningHeightMode::Adapt);
    if (!feature.isFeatureChunk(actual, rng, candidate, seed, provider, dim))
        return;
    // Bind the whole-footprint ground level before any per-chunk writes. This avoids
    // the first processed chunk choosing a different height after restart/order changes.
    int floor = total / columns;
    bedrock_compat::moveBoundingBoxes(*start, floor - start->boundingBox->min.y);
    for (auto &piece : *start->pieces)
        static_cast<ScatteredFeaturePiece *>(piece.get())->mHeightPosition = floor;
    bedrock_compat::calculateBoundingBox(*start);
    if (igloo) {
        if (sharedIgloo) {
            for (size_t i = 0; i < igloo->parts.size(); ++i) {
                auto const &p = sharedIgloo->parts[i];
                igloo->parts[i].pos = {p.origin.x, p.origin.y, p.origin.z};
                igloo->parts[i].bounds = {{p.bounds.min.x, p.bounds.min.y, p.bounds.min.z},
                                          {p.bounds.max.x, p.bounds.max.y, p.bounds.max.z}};
            }
            igloo->bounds = {
                {sharedIgloo->bounds.min.x, sharedIgloo->bounds.min.y, sharedIgloo->bounds.min.z},
                {sharedIgloo->bounds.max.x, sharedIgloo->bounds.max.y, sharedIgloo->bounds.max.z}};
        } else {
            int dy = floor - 1 - center.height;
            for (auto &p : igloo->parts) {
                p.pos.y += dy;
                p.bounds.min.y += dy;
                p.bounds.max.y += dy;
            }
            igloo->bounds.min.y += dy;
            igloo->bounds.max.y += dy;
        }
        *start->boundingBox = igloo->bounds;
        for (auto &p : *start->pieces)
            *p->mBoundingBox = igloo->bounds;
        plan.igloo = std::move(igloo);
        if (worldgen_rules::sharedStructurePlan(planningTerrain.recipe()
                                                    .at("config")
                                                    .value("sharedRules", J::object())
                                                    .value("revision", std::string{}))) {
            compileIglooProgram(*plan.igloo);
            if (plan.igloo->ladders && !auditPlanningStarts)
                population.emplace(iglooPopulationPlans, std::pair{candidate.x, candidate.z});
        }
    }
    checkpointStructure(
        *start, "scattered",
        J{{"name", std::string(start->getStructureName())}, {"floor", floor}, {"low", lo}, {"high", hi}});
    plan.lo = lo;
    plan.hi = hi;
    if ((center.biome == 13 || center.biome == 10) &&
        worldgen_rules::sharedStructurePlan(planningTerrain.recipe()
                                                .at("config")
                                                .value("sharedRules", J::object())
                                                .value("revision", std::string{})))
        plan.fragments = worldgen_rules::planScatteredFragments(
            center.biome, {candidate.x, candidate.z}, seed, sharedBox(*start->boundingBox), floor,
            planningTerrain.field()->generationHeight() - 65);
    terrain_runtime::publishPlannedStart(plan, start, auditPlanningStarts, [&](auto &owner) {
        terrain_runtime::storeNativeStart(registeredFeature(dim), candidate, owner);
    });
    if (population)
        population->commit();
}

AutoBlueprint &autoBlueprint(Dimension &dim, ChunkPos candidate, uint seed) {
    return structureSession.planning.planScattered({candidate.x, candidate.z}, [&](AutoBlueprint &plan) {
        prepareScatteredPlan(dim, candidate, seed, plan);
    });
}
struct VegetationPair {
    std::unique_ptr<terrain_kernel::Generator> normal, reserved;
};
std::optional<std::array<int, 4>> piecePlantReservation(StructurePiece &piece) {
    auto bounds = sharedBox(*piece.mBoundingBox);
    if (piece.getType() == StructurePieceType::RuinedPortal) {
        auto &portal = static_cast<RuinedPortalPiece &>(piece);
        bounds = worldgen_rules::portalPlantFootprint(bounds, sharedBox(*portal.mStructureBounds));
        return worldgen_rules::structurePlantReservation(bounds, 2);
    }
    return worldgen_rules::structurePlantReservation(bounds);
}
std::map<std::pair<int, int>, VegetationPair> vegetationPairs;
bool plantRepairPreview = false;
J *plantRepairChanges = nullptr;
void clearPlantBlock(BlockSource &blocks, BlockPos pos, Block const &air) {
    if (plantRepairChanges)
        plantRepairChanges->push_back({pos.x, pos.y, pos.z, blocks.getBlock(pos).getTypeName()});
    if (!plantRepairPreview)
        bedrock_compat::setBlockNoUpdate(blocks, pos, air);
}
using ProtectedPlants = std::set<std::array<int, 3>>;
void protectTemplate(ProtectedPlants &keep, LegacyStructureTemplate const &model, BlockPos origin,
                     Rotation rotation) {
    for (auto const &i : *model.mBlockInfo) {
        auto const &name = i.mBlock.getTypeName();
        if (name == "minecraft:air" || name == "minecraft:structure_void")
            continue;
        auto p = bedrock_compat::transform(*i.mPos, Mirror::None, rotation);
        keep.insert({p.x + origin.x, p.y + origin.y, p.z + origin.z});
    }
}
bool removablePlant(std::string const &n) {
    return worldgen_rules::structureReservationPlant(n);
}
unsigned clearReservedPlants(BlockSource &blocks, ChunkPos cp, VegetationPair &pair,
                             ProtectedPlants const *keep = nullptr) {
    auto before = pair.normal->vegetationChunk(cp.x, cp.z),
         after = pair.reserved->vegetationChunk(cp.x, cp.z);
    auto air = Block::tryGetFromRegistry("minecraft:air");
    unsigned n = 0;
    int height = worldgen_rules::vegetationColumnHeight(before, after);
    if (!air)
        throw std::runtime_error("Air block unavailable during structure vegetation repair");
    worldgen_rules::visitVegetationReservations(
        before, after, [&](int x, int y, int z, int previous, int reserved) {
            BlockPos p{cp.x * 16 + x, y - 64, cp.z * 16 + z};
            if (keep && keep->contains({p.x, p.y, p.z}))
                return;
            auto name = blocks.getBlock(p).getTypeName();
            if (!worldgen_rules::structureReservationRemoves(previous, reserved, name))
                return;
            clearPlantBlock(blocks, p, *air);
            ++n;
            // Thin snow on the removed crown/trunk must not remain floating.
            BlockPos above{p.x, p.y + 1, p.z};
            if (y + 1 < height && blocks.getBlock(above).getTypeName() == "minecraft:snow_layer" &&
                (!keep || !keep->contains({above.x, above.y, above.z}))) {
                clearPlantBlock(blocks, above, *air);
                ++n;
            }
        });
    return n;
}
VegetationPair &structureVegetationPair(AutoBlueprint const &plan) {
    auto const &b = *plan.start->boundingBox;
    auto key = std::pair{b.min.x, b.min.z};
    auto it = vegetationPairs.find(key);
    if (it == vegetationPairs.end()) {
        if (vegetationPairs.size() >= 2)
            vegetationPairs.erase(vegetationPairs.begin());
        VegetationPair pair;
        pair.normal = std::make_unique<terrain_kernel::Generator>(
            planningTerrain.recipe(), std::vector<std::array<int, 4>>{}, true, planningTerrain.field());
        pair.reserved = std::make_unique<terrain_kernel::Generator>(
            planningTerrain.recipe(),
            std::vector<std::array<int, 4>>{
                {b.min.x + 32756, b.min.z + 32756, b.max.x + 32780, b.max.z + 32780}},
            true, planningTerrain.field());
        it = vegetationPairs.emplace(key, std::move(pair)).first;
    }
    return it->second;
}
unsigned reserveTrees(BlockSource &blocks, ChunkPos cp, AutoBlueprint const &plan,
                      ProtectedPlants const *keep = nullptr) {
    if (plan.start->getStructureName() == "minecraft:desert_pyramid")
        return 0;
    return clearReservedPlants(blocks, cp, structureVegetationPair(plan), keep);
}
#include "Village.inc"
#include "ExtraStructures.inc"
#include "StructurePrefill.inc"
#include "SmallFeatures.inc"
#include "FrozenFossils.inc"
#include "VillageDecor.inc"
#ifdef SHANHAI_MC_26_51
LL_STATIC_HOOK(DecorationTask, ll::memory::HookPriority::Normal, bedrock_compat::generationTaskEntry(2),
               TaskResult *, TaskResult *result, void *closure) {
    auto *owner = terrain_runtime::native26::taskOwner<LevelChunk>(closure);
    auto *view = terrain_runtime::native26::taskView<ChunkViewSource>(closure);
    if (!owner || !view)
        throw std::runtime_error("Native decoration closure missing owner or view");
    DecorationTaskContext context(*view, *owner);
    return origin(result, closure);
}
#else
LL_TYPE_INSTANCE_HOOK(DecorationTask, ll::memory::HookPriority::Normal, ChunkSource,
                      &ChunkSource::_decorationPostProcessingTask, void, LevelChunk &owner,
                      ChunkViewSource &view) {
    DecorationTaskContext context(view, owner);
    origin(owner, view);
}
#endif
#include "AddonBuildings.inc"
bool runAutomaticStage(Level &level, ChunkViewSource &view) {
    auto work = structureTasks.enter();
    ++stageCalls;
#ifdef SHANHAI_DEV_TOOLS
    StageTimer timer;
#endif
    std::optional<std::array<int, 2>> failureChunk;
    try {
        auto position = bedrock_compat::position(DecorationTaskContext::ownerFor(view));
        failureChunk = std::array<int, 2>{position.x, position.z};
        auto cp = stageCenter(view);
        if (!cp)
            throw std::runtime_error("No native center");
        failureChunk = std::array<int, 2>{cp->x, cp->z};
        worldgen_rules::StructureStageSiteScope site(1, cp->x, cp->z);
#ifdef SHANHAI_DEV_TOOLS
        terrain_runtime::LoadingSpan decoration(terrain_runtime::loadingRecorder, "structure.automatic",
                                                cp->x, cp->z);
#endif
        auto center = view.$getExistingChunk(*cp);
        if (!center || bedrock_compat::loadState(*center).load() != ChunkState::DecorationPostProcessing)
            throw std::runtime_error("Unexpected center phase");
        if (!structureChunkInside(cp->x, cp->z))
            return true;
        uint seed = bedrock_compat::seed(level.getLevelData()).to32BitRandomSeed();
        std::set<std::pair<int, int>> nearby;
        for (int z = structureCell(cp->z - 3); z <= structureCell(cp->z + 2); ++z)
            for (int x = structureCell(cp->x - 3); x <= structureCell(cp->x + 2); ++x) {
                auto c = nativeCandidateForCell(x, z, seed);
                if (c.x <= cp->x + 2 && c.x + 3 >= cp->x && c.z <= cp->z + 2 && c.z + 3 >= cp->z)
                    nearby.emplace(c.x, c.z);
            }
        std::vector<ChunkPos> nearbyVillages;
        for (int z = villageCell(cp->z - villageChunkReach()); z <= villageCell(cp->z + villageChunkReach());
             ++z)
            for (int x = villageCell(cp->x - villageChunkReach());
                 x <= villageCell(cp->x + villageChunkReach()); ++x) {
                auto c = villageCandidate(x, z, seed);
                if (std::abs(c.x - cp->x) <= villageChunkReach() &&
                    std::abs(c.z - cp->z) <= villageChunkReach())
                    nearbyVillages.push_back(c);
            }
        auto extras = nearbyExtra(*cp, seed);
        if (nearby.empty() && nearbyVillages.empty() && extras.empty() && !smallPotential(*cp, seed) &&
            !fossilPotential(*cp, seed)) {
#ifdef SHANHAI_DEV_TOOLS
            ++spacingRejectCalls;
            spacingRejectNanos += std::chrono::duration_cast<std::chrono::nanoseconds>(
                                      std::chrono::steady_clock::now() - timer.began)
                                      .count();
#endif
            return true;
        }
        std::vector<worldgen_rules::StructureReservationCache::Key> snapshotKeys;
        for (auto c : nearbyVillages)
            snapshotKeys.push_back({-2, c.x, c.z});
        for (auto [x, z] : nearby)
            snapshotKeys.push_back({-1, x, z});
        for (auto [type, c] : extras)
            snapshotKeys.push_back({type, c.x, c.z});
        // Only proven rejected candidates can bypass the registry. Unknown or
        // accepted plans always run their original placement/population paths.
        if (!smallPotential(*cp, seed) && !fossilPotential(*cp, seed) &&
            reservationCache.allAbsent(snapshotKeys)) {
            ++decorationSnapshotSkips;
            return true;
        }
        std::string dbKey(8, '\0');
        std::memcpy(dbKey.data(), &cp->x, 4);
        std::memcpy(dbKey.data() + 4, &cp->z, 4);
        dbKey.push_back(char(LevelChunkTag::Version));
        auto &db = level.getLevelStorage();
        bool stored = db.hasKey(dbKey, DBHelpers::Category::Chunk);
        if (!stored) {
            dbKey.back() = char(LevelChunkTag::LegacyVersion);
            stored = db.hasKey(dbKey, DBHelpers::Category::Chunk);
        }
        if (stored) {
            ++savedStructureSkips;
            if (fossilPotential(*cp, seed))
                ++fossilSavedSkips;
        }
        std::vector<ChunkPos> warming = nearbyVillages;
        for (auto const &[x, z] : nearby)
            warming.push_back({x, z});
        for (auto const &[type, c] : extras)
            warming.push_back(c);
        warming.push_back(*cp);
        {
#ifdef SHANHAI_DEV_TOOLS
            terrain_runtime::LoadingSpan warmingTrace(terrain_runtime::loadingRecorder,
                                                      "structure.regional_warm", cp->x, cp->z);
#endif
            warmStructureRegions(warming);
        }
#ifdef SHANHAI_DEV_TOOLS
        terrain_runtime::DeferredDiagnosticBatch deferredLogs; // destroyed after the registry guard
#endif
        std::unique_lock guard(stageMutex, std::defer_lock);
        {
#ifdef SHANHAI_DEV_TOOLS
            terrain_runtime::LoadingSpan waiting(terrain_runtime::loadingRecorder, "structure.lock_wait");
#endif
            guard.lock();
        }
#ifdef SHANHAI_DEV_TOOLS
        terrain_runtime::LoadingSpan held(terrain_runtime::loadingRecorder, "structure.lock_hold");
#endif
        SeededReadScope seededReads;
        if (structureStageFailed)
            return false;
        bool alreadyFiltered = structureVegetation.consumeFiltered(cp->x, cp->z);
        // Bound startup diagnostics; do not open a log file for every ordinary chunk.
#ifdef SHANHAI_DEV_TOOLS
        if (storageLogRows++ < 128)
            terrain_runtime::DeferredDiagnosticLine(folder / "automatic-storage-checks.jsonl")
                << J{{"chunk", {cp->x, cp->z}},
                     {"stored", stored},
                     {"world", bedrock_compat::levelName(level.getLevelData())}}
                       .dump()
                << '\n';
#endif
        // Restore seeded native cache records on stored chunks too; never replay
        // saved blocks, opened chests or player edits.
        if (stored)
            for (auto const &[type, anchor] : extras)
                extraPlan(bedrock_compat::dimension(*center), type, anchor);
        if (!stored && !extras.empty()) {
            auto tokens = bedrock_compat::blockActorAccess(view);
            bedrock_compat::BlockSourceView blocks(view, false, true);
            placeExtras(bedrock_compat::dimension(*center), blocks, *cp, extras, seed, alreadyFiltered);
        }
        for (auto anchor : nearbyVillages) {
            auto &p = villagePlan(bedrock_compat::dimension(*center), anchor, seed);
            if (!p.start)
                continue;
            auto b = *p.start->boundingBox;
            if (b.max.x + 28 < cp->x * 16 || b.min.x - 28 > cp->x * 16 + 15 || b.max.z + 28 < cp->z * 16 ||
                b.min.z - 28 > cp->z * 16 + 15)
                continue;
            if (stored) {
                if (!(b.max.x < cp->x * 16 || b.min.x > cp->x * 16 + 15 || b.max.z < cp->z * 16 ||
                      b.min.z > cp->z * 16 + 15))
                    queueStructureEntities(
                        p.start,
                        {{cp->x * 16, -64, cp->z * 16},
                         {cp->x * 16 + 15, planningTerrain.field()->generationHeight() - 65,
                          cp->z * 16 + 15}},
                        "village", anchor, seed);
                continue;
            }
            auto tokens = bedrock_compat::blockActorAccess(view);
            bedrock_compat::BlockSourceView blocks(view, false, true);
            auto t = std::chrono::steady_clock::now();
            auto cleared = alreadyFiltered ? 0 : reserveVillageTrees(blocks, *cp, p);
            unsigned pieces = 0;
            if (!(b.max.x + 6 < cp->x * 16 || b.min.x - 6 > cp->x * 16 + 15 || b.max.z + 6 < cp->z * 16 ||
                  b.min.z - 6 > cp->z * 16 + 15))
                pieces = placeVillage(blocks, *cp, p, seed);
            if (pieces)
                queueStructureEntities(
                    p.start,
                    {{cp->x * 16, -64, cp->z * 16},
                     {cp->x * 16 + 15, planningTerrain.field()->generationHeight() - 65, cp->z * 16 + 15}},
                    "village", anchor, seed);
            bedrock_compat::requestSave(*center);
#ifdef SHANHAI_DEV_TOOLS
            terrain_runtime::DeferredDiagnosticLine(folder / "village-placements.jsonl")
                << J{{"anchor", {anchor.x * 16, anchor.z * 16}},
                     {"chunk", {cp->x, cp->z}},
                     {"pieces", pieces},
                     {"cleared", cleared},
                     {"ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t)
                                .count()}}
                       .dump()
                << '\n';
#endif
        }
        for (auto const &[x, z] : nearby) {
            auto &plan = autoBlueprint(bedrock_compat::dimension(*center), {x, z}, seed);
            if (!plan.start)
                continue;
            auto const &bounds = *plan.start->boundingBox;
            bool intersects = !(bounds.max.x < cp->x * 16 || bounds.min.x > cp->x * 16 + 15 ||
                                bounds.max.z < cp->z * 16 || bounds.min.z > cp->z * 16 + 15);
            bool forest = plan.start->getStructureName() == "minecraft:jungle_pyramid" ||
                          plan.start->getStructureName() == "minecraft:swamp_hut" || bool(plan.igloo);
            if (!intersects && !forest)
                continue;
            if (bounds.max.x + 28 < cp->x * 16 || bounds.min.x - 28 > cp->x * 16 + 15 ||
                bounds.max.z + 28 < cp->z * 16 || bounds.min.z - 28 > cp->z * 16 + 15)
                continue;
            if (stored)
                continue; // Restore native records but never replay saved block edits.
            auto tokens = bedrock_compat::blockActorAccess(view);
            bedrock_compat::BlockSourceView blocks(view, false, true);
            if (forest && !alreadyFiltered) {
                auto t = std::chrono::steady_clock::now();
                auto cleared = reserveTrees(blocks, *cp, plan);
                if (cleared) {
                    bedrock_compat::requestSave(*center);
                }
#ifdef SHANHAI_DEV_TOOLS
                terrain_runtime::DeferredDiagnosticLine(folder / "vegetation-reservations.jsonl")
                    << J{{"anchor", {x * 16, z * 16}},
                         {"chunk", {cp->x, cp->z}},
                         {"cleared", cleared},
                         {"ms",
                          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t)
                              .count()}}
                           .dump()
                    << '\n';
#endif
            }
            if (!intersects)
                continue;
            BoundingBox clip{
                {cp->x * 16, -64, cp->z * 16},
                {cp->x * 16 + 15, planningTerrain.field()->generationHeight() - 65, cp->z * 16 + 15}};
            Random rng(seed, true);
            bedrock_compat::seedStructure(rng, cp->x, cp->z, 14357617, seed);
            auto t = std::chrono::steady_clock::now();
            bool placed = placeScatteredNative(blocks, plan, rng, clip);
            bedrock_compat::requestSave(*center);
            if (!plan.igloo) {
                queueStructureEntities(plan.start, clip, std::string(plan.start->getStructureName()), {x, z},
                                       seed);
                for (auto const &piece : *plan.start->pieces)
                    piece->addHardcodedSpawnAreas(*center);
            }
            double ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
#ifdef SHANHAI_DEV_TOOLS
            terrain_runtime::DeferredDiagnosticLine(folder / "automatic-placements.jsonl")
                << J{{"type", plan.start->getStructureName()},
                     {"anchor", {x * 16, z * 16}},
                     {"chunk", {cp->x, cp->z}},
                     {"box", boxJson(*plan.start->boundingBox)},
                     {"groundMin", plan.lo},
                     {"groundMax", plan.hi},
                     {"stage", 5},
                     {"ok", placed},
                     {"placementMs", ms}}
                       .dump()
                << '\n';
#endif
        }
        if (!stored && (smallPotential(*cp, seed) || fossilPotential(*cp, seed))) {
            std::vector<BoundingBox> occupied;
            for (auto const &[type, anchor] : extras) {
                auto it = extraPlans.find({type, anchor.x, anchor.z});
                if (it != extraPlans.end() && it->second.start)
                    occupied.push_back(*it->second.start->boundingBox);
            }
            for (auto anchor : nearbyVillages) {
                auto it = villages.find({anchor.x, anchor.z});
                if (it != villages.end() && it->second.start)
                    occupied.push_back(*it->second.start->boundingBox);
            }
            for (auto const &key : nearby) {
                auto it = automaticBlueprints.find(key);
                if (it != automaticBlueprints.end() && it->second.start)
                    occupied.push_back(*it->second.start->boundingBox);
            }
            auto tokens = bedrock_compat::blockActorAccess(view);
            bedrock_compat::BlockSourceView blocks(view, false, true);
            placeFrozenFossils(bedrock_compat::dimension(*center), blocks, *cp, seed, occupied);
            if (smallPotential(*cp, seed))
                placeSmallFeatures(bedrock_compat::dimension(*center), blocks, *cp, seed, occupied);
        }
        // Publish durable negative decisions after planning completed normally.
        // Accepted plans' vegetation snapshots remain owned by prefill.
        for (auto c : nearbyVillages)
            if (auto it = villages.find({c.x, c.z}); it != villages.end() && !it->second.start)
                reservationCache.put({-2, c.x, c.z}, {});
        for (auto [x, z] : nearby)
            if (auto it = automaticBlueprints.find({x, z});
                it != automaticBlueprints.end() && !it->second.start)
                reservationCache.put({-1, x, z}, {});
        for (auto [type, c] : extras)
            if (auto it = extraPlans.find({type, c.x, c.z}); it != extraPlans.end() && !it->second.start)
                reservationCache.put({type, c.x, c.z}, {});
    } catch (std::exception const &e) {
        ++stageErrors;
        reportStructureFailure("decoration", e, failureChunk);
        return false;
    }
    return true;
}
bool runWorldDecoration(Level &level, ChunkViewSource &view) {
    if (automaticStructures && !runAutomaticStage(level, view))
        return false;
    try {
        return addon_buildings::run(level, view);
    } catch (std::exception const &error) {
        ++stageErrors;
        auto p = bedrock_compat::position(DecorationTaskContext::ownerFor(view));
        reportStructureFailure("add-on decoration", error, std::array<int, 2>{p.x, p.z});
        return false;
    }
}
bool decorationGeneratorMatches(void const *generator, ChunkViewSource const &view) {
    // Void's true-return stub can also be its structure-phase method. Require
    // the exact task/view and decoration phase, without dereferencing this.
    auto *owner = DecorationTaskContext::ownerIf(view);
    if (!owner || bedrock_compat::loadState(*owner).load() != ChunkState::DecorationPostProcessing)
        return false;
    auto &dimension = bedrock_compat::dimension(*owner);
#ifdef KARMA_CLIENT
    if (addon_buildings::boundLevel.load(std::memory_order_acquire) != &bedrock_compat::level(dimension))
        return false;
#endif
    return static_cast<int>(dimension.getDimensionId()) == 0 &&
           bedrock_compat::levelName(bedrock_compat::level(dimension).getLevelData()) == activeWorld &&
           bedrock_compat::generator(dimension) == generator;
}
LL_TYPE_INSTANCE_HOOK(AutoStage, ll::memory::HookPriority::Normal, WorldGenerator,
                      ll::memory::unchecked(&FlatWorldGenerator::$decorationPostProcessChunk), bool,
                      ChunkViewSource &view) {
    return worldgen_rules::afterStructureDecoration(
        decorationGeneratorMatches(this, view), structureStageFailed, [&] { return origin(view); },
        [&] { return runWorldDecoration(*mLevel, view); });
}
std::optional<bool> locateNativeStructure(Dimension &d, HashedString type, BlockPos const &from,
                                          BlockPos &result, bool fresh, std::optional<HashedString> tag) {
    auto work = structureTasks.tryEnter();
    if (!work || structureStageFailed)
        return false;
    try {
#ifdef SHANHAI_DEV_TOOLS
        terrain_runtime::DeferredDiagnosticBatch deferredLogs; // destroyed after the registry guard
#endif
        std::unique_lock guard(stageMutex, std::defer_lock);
        {
#ifdef SHANHAI_DEV_TOOLS
            terrain_runtime::LoadingSpan waiting(terrain_runtime::loadingRecorder, "structure.lock_wait");
#endif
            guard.lock();
        }
#ifdef SHANHAI_DEV_TOOLS
        terrain_runtime::LoadingSpan held(terrain_runtime::loadingRecorder, "structure.lock_hold");
#endif
        SeededReadScope seededReads;
        initialize();
        auto &f = registeredFeature(d);
#ifdef SHANHAI_DEV_TOOLS
        terrain_runtime::DeferredDiagnosticLine(folder / "locate-requests.jsonl")
            << J{{"type", type.getString()},
                 {"registeredType", f.mStructureFeatureType->getString()},
                 {"from", {from.x, from.y, from.z}}}
                   .dump()
            << '\n';
#endif
        for (auto const &spec : extraSpecs)
            if (type.getString() == std::string("minecraft:") + extraNames[spec.type]) {
                auto b = d.getBiomeRegistry().lookupByName("minecraft:plains");
                FixedBiomeSource bs(*b);
                return registeredExtra(d, spec.type)
                    .getNearestGeneratedFeature(d, bs, from, result, provider, fresh, tag);
            }
        if (type.getString() == "minecraft:village")
            return locateVillage(d, from, result, fresh);
        if (type.getString() == "minecraft:desert_pyramid" ||
            type.getString() == "minecraft:jungle_pyramid" || type.getString() == "minecraft:swamp_hut" ||
            type.getString() == "minecraft:igloo") {
            auto biome = d.getBiomeRegistry().lookupByName("minecraft:plains");
            TerrainPointBiomes actual(d, *biome, planningTerrain);
            return f.getNearestGeneratedFeature(d, actual, from, result, provider, fresh,
                                                std::optional<HashedString>{type});
        }
        if (type != *f.mStructureFeatureType)
            return {};
        auto biome = d.getBiomeRegistry().lookupByName("minecraft:plains");
        TerrainPointBiomes actual(d, *biome, planningTerrain);
        // Void's modern structure-set registry is empty; dispatch the registered
        // legacy feature directly, preserving the vanilla /locate command result.
        return f.getNearestGeneratedFeature(d, actual, from, result, provider, fresh, tag);
    } catch (std::exception const &e) {
        ++stageErrors;
        reportStructureFailure("structure locate", e);
        return false;
    }
}
#ifdef SHANHAI_MC_26_60
// 26.60 adds a native search radius. mountains&seas structures keep their own
// bounded search; the radius is forwarded unchanged to native lookups.
#define SHANHAI_LOCATE_EXTRA_PARAMS , int searchRadiusCells
#define SHANHAI_LOCATE_EXTRA_ARGS , searchRadiusCells
#else
#define SHANHAI_LOCATE_EXTRA_PARAMS
#define SHANHAI_LOCATE_EXTRA_ARGS
#endif
// VoidGenerator inherits findNearestStructureFeature from WorldGenerator.
LL_TYPE_INSTANCE_HOOK(NativeLocate, ll::memory::HookPriority::Normal, WorldGenerator,
                      ll::memory::unchecked(&FlatWorldGenerator::$findNearestStructureFeature), bool,
                      HashedString type, BlockPos const &from, BlockPos &result, bool fresh,
                      std::optional<HashedString> tag SHANHAI_LOCATE_EXTRA_PARAMS) {
    if (automaticStructures && structureGeneratorMatches(this))
        if (auto handled = locateNativeStructure(*mDimension, type, from, result, fresh, tag))
            return *handled;
    return origin(type, from, result, fresh, tag SHANHAI_LOCATE_EXTRA_ARGS);
}
LL_TYPE_INSTANCE_HOOK(BaseNativeLocate, ll::memory::HookPriority::Normal, WorldGenerator,
                      &WorldGenerator::$findNearestStructureFeature, bool, HashedString type,
                      BlockPos const &from, BlockPos &result, bool fresh,
                      std::optional<HashedString> tag SHANHAI_LOCATE_EXTRA_PARAMS) {
    if (automaticStructures && structureGeneratorMatches(this))
        if (auto handled = locateNativeStructure(*mDimension, type, from, result, fresh, tag))
            return *handled;
    return origin(type, from, result, fresh, tag SHANHAI_LOCATE_EXTRA_ARGS);
}
#include "GeneratorDispatch.inc"
