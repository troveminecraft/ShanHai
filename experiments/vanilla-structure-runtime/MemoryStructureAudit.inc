// Native test chunks are not inserted into the main chunk source or saved.
// This harness exercises original placement against its own block source.
void memoryAuditProbe(Dimension &d) {
    bool human = false;
    bedrock_compat::level(d).forEachPlayer([&](Player &p) {
        human |= !p.isSimulated();
        return true;
    });
    if (human || interactionAuditActive)
        throw std::runtime_error("Memory audit requires an empty test session");
    BlockPos p{8, 80, 8};
    auto original = &d.getBlockSourceFromMainChunkSource().getBlock(p);
    J result;
    {
        AuditChunkSource source(d, {{0, -64, 0}, {15, planningTerrain.field()->generationHeight() - 65, 15}});
        auto tokens = source.access();
        bedrock_compat::BlockSourceView blocks(source, false, true);
        auto stone = Block::tryGetFromRegistry("minecraft:stone"),
             chest = Block::tryGetFromRegistry("minecraft:chest");
        bool first = bedrock_compat::setBlockNoUpdate(blocks, p, *stone);
        bool second = bedrock_compat::setBlockNoUpdate(blocks, p, *chest);
        auto *actor = blocks.getBlockEntity(p);
        if (!first || !second || !actor || blocks.getBlock(p).getTypeName() != "minecraft:chest")
            throw std::runtime_error("Memory native block source did not retain blocks/actor");
        static_cast<ChestBlockActor *>(actor)->setLootTable("loot_tables/chests/desert_pyramid.json", 123);
        CompoundTag tag;
        SaveContext context;
        bool saved = actor->save(tag, context);
        result = {{"saved", saved},
                  {"data", J::parse(tag.toSnbt(SnbtFormat::Jsonify), nullptr, false, true)}};
    }
    bool unchanged = *original == d.getBlockSourceFromMainChunkSource().getBlock(p);
    if (!unchanged)
        throw std::runtime_error("Memory probe changed a live block");
    result["liveBlockUnchanged"] = unchanged;
    std::ofstream(folder / "memory-audit-probe.json") << result.dump(2);
}

struct AuditPlanScope {
    PlanningHeights::SeparateField heightBoundary;
    SavedNativeAuditBindings previousNative;
    StructureSession::Plans::ScopedExchange plans{structureSession.planning};
    decltype(cityLinks) oldCityLinks;
    decltype(cityNeighbourCache) oldCityNeighbours;
    decltype(structureSession.nativeRegistry)::DelegateMap oldDelegates;
    decltype(vegetationPairs) oldVegetation;
    std::vector<std::unique_ptr<StructureStart>> owned;
    terrain_kernel::ContextPtr auditContext;
    terrain_kernel::Field auditField;
    std::unique_ptr<TerrainVillageFeature> villageDelegate;
    terrain_runtime::StructurePlanningTerrain::ScopedUse terrain;
    AuditPlanScope(Dimension &d, J const &data, uint seed)
        : auditContext(std::make_shared<terrain_kernel::Context>()), auditField(data, auditContext),
          villageDelegate(std::make_unique<TerrainVillageFeature>(seed, d.getBiomeRegistry())),
          terrain(planningTerrain, auditField, data, auditContext) {
        oldCityLinks.swap(cityLinks);
        oldCityNeighbours.swap(cityNeighbourCache);
        plans.exchange();
        oldDelegates.swap(extraDelegates);
        oldVegetation.swap(vegetationPairs);
        auditPlanningSeed = seed;
        auditPlanningStarts = &owned;
        auditVillageDelegate = villageDelegate.get();
    }
    ~AuditPlanScope() {
        cityLinks.clear();
        cityNeighbourCache.clear();
        cityLinks.swap(oldCityLinks);
        cityNeighbourCache.swap(oldCityNeighbours);
        structureSession.planning.clearAuditPlans(
            [] { iglooPopulationPlans.clear(); },
            [] { structureSession.nativeRegistry.clearDelegatesAfterPlans(); });
        vegetationPairs.clear();
        owned.clear();
        plans.restore();
        extraDelegates.swap(oldDelegates);
        vegetationPairs.swap(oldVegetation);
        terrain.restore();
        previousNative.restore();
    }
};
void auditFillChunk(LevelChunk &c, std::vector<uint8_t> const &bytes,
                    std::vector<Block const *> const &palette, VegetationPair *vegetation) {
    if (bytes.size() < 260 || bytes[0] != 75 || bytes[1] != 87 || (bytes[2] != 50 && bytes[2] != 51) ||
        bytes[3] != 0)
        throw std::runtime_error("Audit terrain encoding mismatch");
    int height = auditVolumeHeight(bedrock_compat::dimension(c)),
        generatedHeight = planningTerrain.field()->generationHeight();
    std::vector<Block const *> data(16 * 16 * height, palette[0]);
    bedrock_compat::Volume volume({data.data(), data.data() + data.size()}, 16, height, 16, *palette[0], -64);
    size_t offset = 260;
    std::array<size_t, 256> columnOffsets{};
    auto word = [&]() {
        if (offset + 2 > bytes.size())
            throw std::runtime_error("Audit terrain truncated");
        unsigned v = bytes[offset] | (bytes[offset + 1] << 8);
        offset += 2;
        return v;
    };
    for (int col = 0; col < 256; ++col) {
        columnOffsets[col] = offset;
        unsigned count = word(), y = 0;
        for (unsigned i = 0; i < count; ++i) {
            unsigned n = word(), id = word();
            if (n == 0 || y + n > unsigned(generatedHeight) || id >= palette.size())
                throw std::runtime_error("Audit terrain run invalid");
            for (unsigned k = 0; k < n; ++k)
                data[bedrock_compat::volumeIndex(volume, BlockPos{col % 16, int(y + k), col / 16})] =
                    palette[id];
            y += n;
        }
        if (y != unsigned(generatedHeight))
            throw std::runtime_error("Audit terrain column incomplete");
    }
    auto plants = terrain_snow::read(bytes, offset, generatedHeight, palette.size(), [&](int col, int at) {
        size_t p = columnOffsets[col];
        unsigned count = bytes[p] | (unsigned(bytes[p + 1]) << 8), y = 0;
        p += 2;
        for (unsigned i = 0; i < count; ++i, p += 4) {
            unsigned n = bytes[p] | (unsigned(bytes[p + 1]) << 8),
                     b = bytes[p + 2] | (unsigned(bytes[p + 3]) << 8);
            if (unsigned(at) < y + n)
                return int(b);
            y += n;
        }
        return 0;
    });
    Block const *snow = nullptr;
    if (!plants.empty()) {
        snow = bedrock_compat::withCoveredBit(*palette.at(146));
        if (!snow)
            throw std::runtime_error("Covered snow state unavailable");
        for (auto p : plants)
            data[bedrock_compat::volumeIndex(volume, BlockPos{p.column % 16, p.y, p.column / 16})] = snow;
    }
    if (vegetation)
        filterVegetationVolume(volume, bedrock_compat::position(c), *vegetation);
    auto biomes = nativeCaptureBiomes(bedrock_compat::dimension(c), "Audit biome missing");
    ChunkVolume::VolumeOf<Biome> biomeVolume;
    biomeVolume.mNumSubChunks = height / 16;
    std::vector<Biome const *> sub(4096);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = 0; y < 16; ++y)
                sub[(x << 8) | (z << 4) | y] = biomes.at(bytes[4 + z * 16 + x]);
    biomeVolume.mSubChunkVectors.assign(height / 16, sub);
    bedrock_compat::setBiomes(c, biomeVolume);
    c.setBlockVolume(volume, 0);
    c.setPreWorldGenHeightMap(volume.computeHeightMap());
    c.recomputeHeightMap(true);
    auto primary = [&](int x, int y, int z) {
        return data[bedrock_compat::volumeIndex(volume, BlockPos{x, y, z})];
    };
    terrain_runtime::placeRetainedSnowPlants(plants, snow, palette, primary, [&](auto p) {
        c.setExtraBlock(ChunkBlockPos{BlockPos{p.column % 16, int(p.y) - 64, p.column / 16}, -64},
                        *palette[p.block], nullptr);
    });
    // Match the production secondary-water layer without scheduling real ticks.
    offset = 260;
    for (int col = 0; col < 256; ++col) {
        unsigned count = word(), y = 0;
        for (unsigned i = 0; i < count; ++i) {
            unsigned n = word(), id = word();
            if (terrain_runtime::carriesGeneratedWater(id))
                terrain_runtime::visitRetainedRun(col, y, n, palette[id], primary, [&](int offsetY) {
                    c.setExtraBlock(ChunkBlockPos{BlockPos{col % 16, offsetY - 64, col / 16}, -64},
                                    *palette[8], nullptr);
                });
            y += n;
        }
    }
}
void memoryTempleAudit(Dimension &d, int order) {
    if (order < 0 || order > 2)
        throw std::runtime_error("Audit order must be 0 forward, 1 reverse, 2 whole");
    bool human = false;
    bedrock_compat::level(d).forEachPlayer([&](Player &p) {
        human |= !p.isSimulated();
        return true;
    });
    if (human || interactionAuditActive)
        throw std::runtime_error("Memory audit requires empty session");
    std::lock_guard guard(stageMutex);
    J data = planningTerrain.recipe();
    uint seed = structureSeed(d);
    AuditPlanScope scope(d, data, seed);
    auto &plan = autoBlueprint(d, {chunk(-15728), chunk(-15328)}, seed);
    if (!plan.start)
        throw std::runtime_error("Temple sample rejected");
    auto box = *plan.start->boundingBox;
    auto halo = box;
    halo.min.x -= 16;
    halo.min.z -= 16;
    halo.max.x += 16;
    halo.max.z += 16;
    AuditChunkSource source(d, halo);
    auto tokens = source.access();
    bedrock_compat::BlockSourceView blocks(source, false, true);
    auto palette = auditPalette();
    terrain_kernel::Generator engine(planningTerrain.recipe(), {}, false, planningTerrain.field());
    for (int z = chunk(halo.min.z); z <= chunk(halo.max.z); ++z)
        for (int x = chunk(halo.min.x); x <= chunk(halo.max.x); ++x)
            auditFillChunk(*source.getExistingChunk({x, z}), engine.chunk(x, z), palette, nullptr);
    std::vector<ChunkPos> chunks;
    for (int z = chunk(box.min.z); z <= chunk(box.max.z); ++z)
        for (int x = chunk(box.min.x); x <= chunk(box.max.x); ++x)
            chunks.push_back({x, z});
    if (order == 1)
        std::reverse(chunks.begin(), chunks.end());
    if (order == 2) {
        Random rng(seed, true);
        plan.start->postProcess(blocks, rng, box);
    } else
        for (auto cp : chunks) {
            Random rng(seed, true);
            bedrock_compat::seedStructure(rng, cp.x, cp.z, 14357617, seed);
            plan.start->postProcess(
                blocks, rng,
                {{cp.x * 16, -64, cp.z * 16},
                 {cp.x * 16 + 15, planningTerrain.field()->generationHeight() - 65, cp.z * 16 + 15}});
        }
    box.min.y = std::max(-58, box.min.y - 16);
    box.max.y = std::min(planningTerrain.field()->generationHeight() - 65, box.max.y + 8);
    uint64_t hash = 1469598103934665603ull;
    J actors = J::array(), counts = J::object(), invalid = J::array();
    unsigned invalidTotal = 0;
    for (int z = box.min.z; z <= box.max.z; ++z)
        for (int x = box.min.x; x <= box.max.x; ++x)
            for (int y = box.min.y; y <= box.max.y; ++y) {
                BlockPos p{x, y, z};
                auto const &b = blocks.getBlock(p);
                uint64_t h = b.mSerializationIdHash;
                for (int s = 0; s < 64; s += 8)
                    hash = (hash ^ ((h >> s) & 255)) * 1099511628211ull;
                counts[b.getTypeName()] = counts.value(b.getTypeName(), 0) + 1;
                auto const &name = b.getTypeName();
                bool bad = (groundPlant(name) || name == "minecraft:sculk_vein") && !b.canSurvive(blocks, p);
                bad |= name == "minecraft:hay_block" && blocks.getBlock({x, y - 1, z}).isAir();
                if (bad) {
                    ++invalidTotal;
                    if (invalid.size() < 100)
                        invalid.push_back({{"pos", {x, y, z}}, {"name", name}});
                }
                if (auto *a = blocks.getBlockEntity(p)) {
                    CompoundTag tag;
                    SaveContext context;
                    a->save(tag, context);
                    actors.push_back(J::parse(tag.toSnbt(SnbtFormat::Jsonify), nullptr, false, true));
                }
            }
    std::ofstream(folder / "memory-temple-audit.json")
        << J{{"order", order},   {"box", boxJson(box)},   {"stateHash", std::to_string(hash)},
             {"counts", counts}, {"blockActors", actors}, {"chunks", chunks.size()}}
               .dump(2);
}

struct AuditInput {
    J data;
    uint seed;
    std::string worldSeed;
};
AuditInput loadAuditInput(Dimension &d, int index) {
    if (index == 0)
        return {planningTerrain.recipe(), structureSeed(d),
                bedrock_compat::seed(bedrock_compat::level(d).getLevelData()).toUiString()};
    J profiles;
    std::ifstream(folder / "audit-inputs.json") >> profiles;
    auto const &r = profiles.at("profiles").at(index - 1);
    J data;
    auto pathText = r.at("path").get<std::string>();
    std::ifstream f(std::filesystem::path(std::u8string(pathText.begin(), pathText.end())));
    f >> data;
    if (data.at("version") != planningTerrain.recipe().at("version") ||
        !data.at("seedManifest").value("ready", false))
        throw std::runtime_error("Audit input not a current complete seed package");
    std::string ui = r.at("worldSeed");
    return {std::move(data), uint32_t(uint64_t(std::stoll(ui))), ui};
}
void auditSessionGuard(Dimension &d) {
    bool human = false;
    bedrock_compat::level(d).forEachPlayer([&](Player &p) {
        human |= !p.isSimulated();
        return true;
    });
    if (human || interactionAuditActive)
        throw std::runtime_error("Audit requires empty session");
}
StructureStart *auditPlan(Dimension &d, int type, ChunkPos cp, uint seed) {
    if (type == 12)
        return villagePlan(d, cp, seed).start;
    if (type == 13)
        return autoBlueprint(d, cp, seed).start;
    if (type < 0 || type > 11)
        throw std::runtime_error("Audit family must be 0..13");
    return extraPlan(d, type, cp).start;
}
void surveyAuditPlans(Dimension &d, int profile, int type, int offset, int count) {
    if (count < 1 || count > 64 || offset < 0 || type < 0 || type > 13)
        throw std::runtime_error("Audit survey batch outside bounds");
    auditSessionGuard(d);
    std::lock_guard guard(stageMutex);
    auto data = loadAuditInput(d, profile);
    AuditPlanScope scope(d, data.data, data.seed);
    J rows = J::array(), villageCandidates = J::array();
    int spacing = type == 12 ? villageSpacing() : type == 13 ? 32 : extraSpec(type)->spacing;
    int low = spacingCell(-terrain_bounds::HalfChunks, spacing),
        high = spacingCell(terrain_bounds::HalfChunks - 1, spacing), side = high - low + 1,
        total = side * side;
    for (int i = offset; i < std::min(offset + count, total); ++i) {
        int x = low + i % side, z = low + i / side;
        ChunkPos cp = type == 12   ? villageCandidate(x, z, data.seed)
                      : type == 13 ? nativeCandidateForCell(x, z, data.seed)
                                   : extraCandidate(*extraSpec(type), x, z, data.seed);
        auto *p = auditPlan(d, type, cp, data.seed);
        if (type == 12) {
            auto const &v = villages.at({cp.x, cp.z});
            villageCandidates.push_back({{"anchor", {cp.x * 16, cp.z * 16}},
                                         {"accepted", p != nullptr},
                                         {"diagnostics", v.diagnostics}});
        }
        if (!p)
            continue;
        auto surface = planningTerrain.field()->surface(cp.x * 16 + 32768, cp.z * 16 + 32768);
        rows.push_back(
            {{"family", p->getStructureName()},
             {"anchor", {cp.x * 16, cp.z * 16}},
             {"box", boxJson(*p->boundingBox)},
             {"biome", worldgen_rules::structureClimateBiome(surface, structureLandscapeEnabled())},
             {"pieces", p->pieces->size()}});
    }
    std::ofstream(folder / "audit-survey.json")
        << J{{"profile", profile},      {"type", type},     {"worldSeed", data.worldSeed},
             {"nativeSeed", data.seed}, {"offset", offset}, {"count", count},
             {"total", total},          {"rows", rows},     {"villageCandidates", villageCandidates}}
               .dump(2);
}
J readAuditVolume(BlockSource &blocks, BoundingBox box) {
    uint64_t hash = 1469598103934665603ull;
    J actors = J::array(), counts = J::object(), states = J::object(), invalid = J::array();
    unsigned invalidTotal = 0;
    std::ofstream raw(folder / "memory-plan-audit.bin", std::ios::binary);
    for (int z = box.min.z; z <= box.max.z; ++z)
        for (int x = box.min.x; x <= box.max.x; ++x)
            for (int y = box.min.y; y <= box.max.y; ++y) {
                BlockPos p{x, y, z};
                auto const &b = blocks.getBlock(p);
                for (auto const *state : {&b, &blocks.getExtraBlock(p)}) {
                    uint64_t h = state->mSerializationIdHash;
                    auto key = std::to_string(h);
                    if (!states.contains(key))
                        states[key] = J::parse(state->mSerializationId->toSnbt(SnbtFormat::Jsonify), nullptr,
                                               false, true);
                    raw.write(reinterpret_cast<char const *>(&h), 8);
                    for (int shift = 0; shift < 64; shift += 8)
                        hash = (hash ^ ((h >> shift) & 255)) * 1099511628211ull;
                }
                counts[b.getTypeName()] = counts.value(b.getTypeName(), 0) + 1;
                auto const &name = b.getTypeName();
                bool bad = (groundPlant(name) || name == "minecraft:sculk_vein") && !b.canSurvive(blocks, p);
                bad |= name == "minecraft:hay_block" && blocks.getBlock({x, y - 1, z}).isAir();
                if (bad) {
                    ++invalidTotal;
                    if (invalid.size() < 100)
                        invalid.push_back({{"pos", {x, y, z}}, {"name", name}});
                }
                if (auto *a = blocks.getBlockEntity(p)) {
                    CompoundTag tag;
                    SaveContext context;
                    if (!a->save(tag, context))
                        throw std::runtime_error("Audit block actor save failed");
                    actors.push_back(J::parse(tag.toSnbt(SnbtFormat::Jsonify), nullptr, false, true));
                }
            }
    if (!raw)
        throw std::runtime_error("Audit raw volume write failed");
    return {{"box", boxJson(box)},
            {"stateHash", std::to_string(hash)},
            {"counts", counts},
            {"blockActors", actors},
            {"states", states},
            {"invalidPlacementCount", invalidTotal},
            {"invalidPlacements", invalid}};
}
void runMemoryPlanAudit(Dimension &d, int profile, int type, int x, int z, int order) {
    if (order < 0 || order > 1)
        throw std::runtime_error("Memory plan order must be forward/reverse");
    auditSessionGuard(d);
    std::lock_guard guard(stageMutex);
    auto data = loadAuditInput(d, profile);
    AuditPlanScope scope(d, data.data, data.seed);
    ChunkPos anchor{chunk(x), chunk(z)};
    auto *start = auditPlan(d, type, anchor, data.seed);
    if (!start)
        throw std::runtime_error("Audit plan rejected actual terrain");
    auto box = *start->boundingBox;
    auto halo = box;
    halo.min.x -= 32;
    halo.min.z -= 32;
    halo.max.x += 32;
    halo.max.z += 32;
    auto began = std::chrono::steady_clock::now();
    AuditChunkSource source(d, halo);
    auto tokens = source.access();
    bedrock_compat::BlockSourceView blocks(source, false, true);
    auto palette = auditPalette();
    terrain_kernel::Generator engine(planningTerrain.recipe(), {}, false, planningTerrain.field());
    VegetationPair *reservation = nullptr;
    if (type == 12)
        reservation = &villageVegetationPair(villages.at({anchor.x, anchor.z}));
    else if (type < 12 && extraSurface(type))
        reservation = &extraVegetationPair(extraPlans.at({type, anchor.x, anchor.z}));
    else if (type == 13 && start->getStructureName() != "minecraft:desert_pyramid")
        reservation = &structureVegetationPair(automaticBlueprints.at({anchor.x, anchor.z}));
    for (int zz = chunk(halo.min.z); zz <= chunk(halo.max.z); ++zz)
        for (int xx = chunk(halo.min.x); xx <= chunk(halo.max.x); ++xx)
            auditFillChunk(*source.getExistingChunk({xx, zz}), engine.chunk(xx, zz), palette, reservation);
    std::set<int64_t> originalActors;
    for (auto *a : bedrock_compat::level(d).getRuntimeActorList())
        originalActors.insert(a->getOrCreateUniqueID().rawID);
    struct ActorCleanup {
        Level &level;
        std::set<int64_t> const &baseline;
        ~ActorCleanup() {
            std::vector<Actor *> drop;
            for (auto *a : level.getRuntimeActorList())
                if (!baseline.contains(a->getOrCreateUniqueID().rawID))
                    drop.push_back(a);
            for (auto *a : drop)
                a->remove();
        }
    } actorCleanup{bedrock_compat::level(d), originalActors};
    std::vector<ChunkPos> orderChunks;
    for (int zz = chunk(halo.min.z); zz <= chunk(halo.max.z); ++zz)
        for (int xx = chunk(halo.min.x); xx <= chunk(halo.max.x); ++xx)
            orderChunks.push_back({xx, zz});
    if (order)
        std::reverse(orderChunks.begin(), orderChunks.end());
    for (auto cp : orderChunks) {
        BoundingBox clip{{cp.x * 16, -64, cp.z * 16},
                         {cp.x * 16 + 15, planningTerrain.field()->generationHeight() - 65, cp.z * 16 + 15}};
        if (type == 12)
            placeVillage(blocks, cp, villages.at({anchor.x, anchor.z}), data.seed);
        else if (type < 12)
            placeExtras(d, blocks, cp, {{type, anchor}}, data.seed, true);
        else {
            auto &plan = automaticBlueprints.at({anchor.x, anchor.z});
            Random rng(data.seed, true);
            bedrock_compat::seedStructure(rng, cp.x, cp.z, 14357617, data.seed);
            if (plan.igloo)
                placeIgloo(blocks, *plan.igloo, clip);
            else if (!(box.max.x < clip.min.x || box.min.x > clip.max.x || box.max.z < clip.min.z ||
                       box.min.z > clip.max.z))
                placeScatteredNative(blocks, plan, rng, clip);
        }
    }
    auto sample = halo;
    sample.min.y = std::max(-58, box.min.y - 20);
    sample.max.y = std::min(planningTerrain.field()->generationHeight() - 65, box.max.y + 12);
    J result = readAuditVolume(blocks, sample);
    result.update(J{
        {"profile", profile},
        {"family", start->getStructureName()},
        {"type", type},
        {"anchor", {x, z}},
        {"worldSeed", data.worldSeed},
        {"nativeSeed", data.seed},
        {"order", order},
        {"chunks", orderChunks.size()},
        {"ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count()}});
    if (type == 8)
        result["cityConnectionSpans"] =
            cityConnections(*start, data.seed, cityNeighbours(d, *start, data.seed)).size();
    if (type == 12) {
        auto const &v = villages.at({anchor.x, anchor.z});
        result["villageDiagnostics"] = v.diagnostics;
        result["oasisColumns"] = v.oasis.size();
    }
    if (type < 12)
        result["planDiagnostics"] = extraPlans.at({type, anchor.x, anchor.z}).diagnostics;
    std::ofstream(folder / "memory-plan-audit.json") << result.dump(2);
}
