// Snapshot native footprints under the registry lock. Pure vegetation work
// uses two independent Fields and only touches the caller-owned block buffer.
// Neither the shared planning Field nor native StructureStart escapes the lock.
auto &structureVegetation = structureSession.vegetation;
auto &reservationCache = structureVegetation.reservationCache();
auto &prefillSnapshotHits = structureVegetation.metrics.snapshotHits;
auto &prefillSnapshotMisses = structureVegetation.metrics.snapshotMisses;
auto &decorationSnapshotSkips = structureVegetation.metrics.decorationSkips;
auto &prefillJobs = structureVegetation.metrics.jobs;
auto &prefillComputeNanos = structureVegetation.metrics.computeNanos;
auto &regionalWarmJobs = structureVegetation.metrics.regionalWarmJobs;
auto &regionalWarmLatency = structureVegetation.metrics.regionalWarmLatency;
#ifdef SHANHAI_DEV_TOOLS
unsigned prefillLogRows = 0;
#endif
using ReservationAreas = terrain_runtime::StructureVegetationState::Areas;
void warmStructureRegions(std::vector<ChunkPos> const &points) {
    structureVegetation.warmRegions(planningTerrain.recipe(), planningTerrain.context(), points);
}
void clearPrefillWorkers() {
    structureVegetation.clearAfterDrain();
}
ReservationAreas pieceReservations(StructureStart const &start) {
    ReservationAreas areas;
    for (auto const &piece : *start.pieces)
        if (auto area = piecePlantReservation(*piece))
            areas.push_back(*area);
    return areas;
}
using PrefillEdits = terrain_runtime::StructurePrefillEdits<Block>;
std::span<Block const *> prefillVolumeStorage(BlockVolume const &volume) {
    return terrain_runtime::prefillStorage(volume.mBlocks->mBegin, volume.mBlocks->mEnd, volume.mWidth,
                                           volume.mHeight, volume.mDepth, volume.mDimensionBottom);
}

Block const *prefillAir() {
    auto air = Block::tryGetFromRegistry("minecraft:air");
    if (!air)
        throw std::runtime_error("Air block unavailable during structure prefill");
    return &*air;
}

unsigned planVegetationDifference(PrefillEdits &edits, BlockVolume const &volume,
                                  std::vector<uint16_t> const &before, std::vector<uint16_t> const &after) {
    return edits.plan(
        before, after,
        [&](int x, int y, int z) { return bedrock_compat::volumeIndex(volume, BlockPos{x, y, z}); },
        [](Block const &block) -> decltype(auto) { return block.getTypeName(); });
}

// The explicit memory audit owns the planning lock and an isolated volume.
unsigned filterVegetationVolume(BlockVolume const &volume, ChunkPos cp, VegetationPair &pair) {
    auto before = pair.normal->vegetationChunk(cp.x, cp.z);
    auto after = pair.reserved->vegetationChunk(cp.x, cp.z);
    PrefillEdits edits(prefillVolumeStorage(volume), volume.mHeight, prefillAir());
    auto cleared = planVegetationDifference(edits, volume, before, after);
    edits.commitBuffer();
    return cleared;
}
LL_TYPE_INSTANCE_HOOK(StructurePrefill, ll::memory::HookPriority::Normal, LevelChunk,
                      &LevelChunk::setBlockVolume, void, BlockVolume const &volume, uint yOffset) {
    auto cp = bedrock_compat::position(*this);
    auto &dim = bedrock_compat::dimension(*this);
    if (!automaticStructures || volume.mWidth != 16 || volume.mDepth != 16 ||
        (volume.mHeight != 384 && volume.mHeight != 576) || volume.mDimensionBottom != -64 || yOffset != 0 ||
        bedrock_compat::loadState(*this).load() > ChunkState::Generated ||
        static_cast<int>(dim.getDimensionId()) != 0 ||
        bedrock_compat::levelName(bedrock_compat::level(dim).getLevelData()) != activeWorld ||
        !structureChunkInside(cp.x, cp.z)) {
        origin(volume, yOffset);
        return;
    }
    auto work = structureTasks.enter();
    // Vanilla void initialization precedes the custom terrain buffer.
    auto storage = prefillVolumeStorage(volume);
    auto bottom = bedrock_compat::volumeIndex(volume, BlockPos{0, 0, 0});
    if (terrain_runtime::prefillBlockAt(storage, bottom).getTypeName() != "minecraft:bedrock") {
        origin(volume, yOffset);
        return;
    }
    if (structureStageFailed)
        throw std::runtime_error("Structure generation paused after an earlier error");
    uint seed = bedrock_compat::seed(bedrock_compat::level(dim).getLevelData()).to32BitRandomSeed();
    // A root-intersecting giant tree can extend well beyond a native piece.
    // Discover the same reservation at its distant crown chunks as its trunk.
    // This widens pure prefill discovery only, not native placement/dependency
    // requests. Old non-canopy worlds retain their original 28-block halo.
    int plantReach = planningTerrain.recipe().at("config").value("forestEcologyRevision", 0) >= 3 ? 128 : 28;
    int padding = (plantReach - 28 + 15) / 16, villageRadius = villageChunkReach() + padding;
    std::vector<ChunkPos> vc, sc;
    for (int z = villageCell(cp.z - villageRadius); z <= villageCell(cp.z + villageRadius); ++z)
        for (int x = villageCell(cp.x - villageRadius); x <= villageCell(cp.x + villageRadius); ++x) {
            auto c = villageCandidate(x, z, seed);
            if (std::abs(c.x - cp.x) <= villageRadius && std::abs(c.z - cp.z) <= villageRadius)
                vc.push_back(c);
        }
    for (int z = structureCell(cp.z - 3 - padding); z <= structureCell(cp.z + 2 + padding); ++z)
        for (int x = structureCell(cp.x - 3 - padding); x <= structureCell(cp.x + 2 + padding); ++x) {
            auto c = nativeCandidateForCell(x, z, seed);
            if (c.x <= cp.x + 2 + padding && c.x + 3 + padding >= cp.x && c.z <= cp.z + 2 + padding &&
                c.z + 3 + padding >= cp.z)
                sc.push_back(c);
        }
    auto ec = nearbyExtra(cp, seed, padding);
    std::erase_if(ec, [](auto const &e) { return !extraSurface(e.first); });
    if (vc.empty() && sc.empty() && ec.empty()) {
        origin(volume, yOffset);
        return;
    }
    std::string_view failurePhase = "prefill";
    try {
        worldgen_rules::StructureStageSiteScope site(0, cp.x, cp.z);
        std::vector<ReservationAreas> groups;
        std::vector<worldgen_rules::StructureReservationCache::Key> keys;
        for (auto c : vc)
            keys.push_back({-2, c.x, c.z});
        for (auto c : sc)
            keys.push_back({-1, c.x, c.z});
        for (auto [type, c] : ec)
            keys.push_back({type, c.x, c.z});
        if (!storedChunk(dim, cp)) {
            if (reservationCache.get(keys, cp.x, cp.z, groups, plantReach))
                ++prefillSnapshotHits;
            else {
                ++prefillSnapshotMisses;
                std::vector<ChunkPos> warming = vc;
                warming.insert(warming.end(), sc.begin(), sc.end());
                for (auto const &[type, c] : ec)
                    warming.push_back(c);
                {
#ifdef SHANHAI_DEV_TOOLS
                    terrain_runtime::LoadingSpan warm(terrain_runtime::loadingRecorder,
                                                      "structure.prefill_regional_warm", cp.x, cp.z);
#endif
                    warmStructureRegions(warming);
                }
#ifdef SHANHAI_DEV_TOOLS
                terrain_runtime::DeferredDiagnosticBatch deferredLogs; // destroyed after the registry guard
#endif
                std::unique_lock guard(stageMutex, std::defer_lock);
                {
#ifdef SHANHAI_DEV_TOOLS
                    terrain_runtime::LoadingSpan waiting(terrain_runtime::loadingRecorder,
                                                         "structure.prefill_lock_wait", cp.x, cp.z);
#endif
                    guard.lock();
                }
#ifdef SHANHAI_DEV_TOOLS
                terrain_runtime::LoadingSpan held(terrain_runtime::loadingRecorder,
                                                  "structure.prefill_lock_hold", cp.x, cp.z);
#endif
                if (structureStageFailed)
                    throw std::runtime_error("Structure generation paused");
                auto save = [&](auto key, StructureStart const *start, bool scattered = false) {
                    worldgen_rules::StructureReservationCache::Entry e;
                    if (start) {
                        auto b = *start->boundingBox;
                        e.bounds = std::array{b.min.x, b.min.z, b.max.x, b.max.z};
                        if (scattered) {
                            if (start->getStructureName() != "minecraft:desert_pyramid")
                                e.areas = {
                                    {b.min.x + 32756, b.min.z + 32756, b.max.x + 32780, b.max.z + 32780}};
                        } else
                            e.areas = pieceReservations(*start);
                        if (!(b.max.x + plantReach < cp.x * 16 || b.min.x - plantReach > cp.x * 16 + 15 ||
                              b.max.z + plantReach < cp.z * 16 || b.min.z - plantReach > cp.z * 16 + 15) &&
                            !e.areas.empty())
                            groups.push_back(e.areas);
                    }
                    reservationCache.put(key, std::move(e));
                };
                for (auto c : vc) {
                    auto &p = villagePlan(dim, c, seed);
                    // "Templates not ready" is transient, not a negative plan.
                    if (structureSession.templates.ready(TemplateGroup::Village))
                        save(std::array{-2, c.x, c.z}, p.start);
                }
                for (auto c : sc)
                    save(std::array{-1, c.x, c.z}, autoBlueprint(dim, c, seed).start, true);
                for (auto [type, candidate] : ec) {
                    auto &plan = extraPlan(dim, type, candidate);
                    if (structureSession.templates.extraPlanReady(type, mansionHabitatAvailable))
                        save(std::array{type, candidate.x, candidate.z}, plan.start);
                }
            }
        }
        // Underground/native starts can have no plant reservation at all.
        // Avoid rebuilding two identical vegetation buffers for those starts.
        std::erase_if(groups, [](auto const &areas) { return areas.empty(); });
        if (!groups.empty()) {
            auto began = std::chrono::steady_clock::now();
            PrefillEdits edits(storage, volume.mHeight, prefillAir());
            unsigned cleared = structureVegetation.filterChunk(
                planningTerrain.recipe(), planningTerrain.context(), cp.x, cp.z, groups,
                [&](auto const &before, auto const &after) {
                    return planVegetationDifference(edits, volume, before, after);
                });
            double filterMs = 0;
            edits.submit(
                [] {
                    if (structureStageFailed)
                        throw std::runtime_error("Structure generation paused during prefill");
                },
                [&] {
                    failurePhase = "prefill-native-volume";
                    filterMs =
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began)
                            .count();
                    origin(volume, yOffset);
                },
                [&] {
                    failurePhase = "prefill-completion";
                    // The outer terrain fill is still executing here. It can
                    // only release the chunk to decoration after we return.
                    structureVegetation.markFiltered(cp.x, cp.z, [&] {
#ifdef SHANHAI_DEV_TOOLS
                        if (prefillLogRows++ < 2048)
                            terrain_runtime::DeferredDiagnosticLine(folder / "structure-prefill.jsonl")
                                << J{{"chunk", {cp.x, cp.z}},
                                     {"cleared", cleared},
                                     {"plans", groups.size()},
                                     {"ms", filterMs}}
                                       .dump()
                                << '\n';
#endif
                    });
                });
            return;
        }
    } catch (std::exception const &e) {
        ++stageErrors;
        reportStructureFailure(
            failurePhase, e,
            std::array<int, 2>{bedrock_compat::position(*this).x, bedrock_compat::position(*this).z});
        // Generate's failure handler stops the process instead of saving an
        // unfiltered terrain buffer as successful, permanently losing structures.
        throw;
    }
    origin(volume, yOffset);
}
