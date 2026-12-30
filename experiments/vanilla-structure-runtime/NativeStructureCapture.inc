// Native capture helpers shared by automatic generation and development audits.
#ifdef SHANHAI_MC_26_51
using AuditSourceBase = ChunkViewSource;
#else
using AuditSourceBase = ChunkSource;
#endif
class AuditChunkSource final : public AuditSourceBase {
    std::map<std::pair<int, int>, std::shared_ptr<LevelChunk>> chunks;

  public:
    AuditChunkSource(Dimension &d, BoundingBox const &box)
#ifdef SHANHAI_MC_26_51
        // Native copy constructor creates independent lifetime/grid state and copies
        // mMainSource, not the temporary view address (server 0x9e8d00).
        : AuditSourceBase(*bedrock_compat::deferredView(bedrock_compat::chunkSource(d)))
#else
        : AuditSourceBase(&d, 16)
#endif
    {
        int count = (chunk(box.max.x) - chunk(box.min.x) + 1) * (chunk(box.max.z) - chunk(box.min.z) + 1);
        if (count < 1 || count > 2048)
            throw std::runtime_error("Memory audit chunk bound exceeded");
        for (int z = chunk(box.min.z); z <= chunk(box.max.z); ++z)
            for (int x = chunk(box.min.x); x <= chunk(box.max.x); ++x) {
                auto c = std::make_shared<LevelChunk>(d, ChunkPos{x, z}, false,
                                                      SubChunkInitMode::ReplaceWithAllAir, false,
                                                      LevelChunkBlockActorStorage::TrackingMode::None);
                const_cast<std::atomic<ChunkState> &>(bedrock_compat::loadState(*c))
                    .store(ChunkState::Loaded);
                chunks.emplace(std::pair{x, z}, std::move(c));
            }
    }
    std::shared_ptr<LevelChunk> getExistingChunk(ChunkPos const &p) override {
        auto i = chunks.find({p.x, p.z});
        return i == chunks.end() ? nullptr : i->second;
    }
    std::shared_ptr<LevelChunk> getOrLoadChunk(ChunkPos const &p, LoadMode, bool) override {
        return getExistingChunk(p);
    }
    std::shared_ptr<LevelChunk> createNewChunk(ChunkPos const &p, LoadMode, bool) override {
        return getExistingChunk(p);
    }
    bool isChunkKnown(ChunkPos const &p) override {
        return bool(getExistingChunk(p));
    }
    bool isChunkSaved(ChunkPos const &) override {
        return false;
    }
    bool saveLiveChunk(LevelChunk &) override {
        return false;
    }
    void writeEntityChunkTransfer(LevelChunk &) override {}
    void deserializeActorStorageToLevelChunk(LevelChunk &) override {}
    bool canCreateViews() const override {
        return false;
    }
    bool canLaunchTasks() const override {
        return false;
    }
    void shutdown() override {
        chunks.clear();
    }
    bool isShutdownDone() override {
        return true;
    }
    std::vector<LevelChunkBlockActorAccessToken> access() {
        std::vector<LevelChunkBlockActorAccessToken> tokens;
        for (auto const &[p, c] : chunks)
            tokens.push_back(bedrock_compat::blockActorAccess(*c));
        return tokens;
    }
};
std::vector<Block const *> auditPalette() {
    J metadata;
    std::ifstream((terrainFolder() / "terrain.json")) >> metadata;
    std::vector<Block const *> result;
    for (auto const &entry : metadata["palette"]) {
        std::string name;
        J states = J::object();
        if (entry.is_object()) {
            name = entry.at("name");
            states = entry.at("states");
        } else {
            name = entry.get<std::string>();
            if (name == "kelp")
                states["kelp_age"] = 25;
            if (name.ends_with("_leaves")) {
                states["persistent_bit"] = true;
                states["update_bit"] = false;
            }
            if (name == "tall_grass_lower" || name == "tall_grass_upper" || name == "large_fern_lower" ||
                name == "large_fern_upper") {
                states["upper_block_bit"] = name.ends_with("_upper");
                name = name.starts_with("tall_grass") ? "tall_grass" : "large_fern";
            }
            if (name == "oak_log_x" || name == "oak_log_z" || name == "spruce_log_x" ||
                name == "spruce_log_z") {
                states["pillar_axis"] = name.ends_with("_x") ? "x" : "z";
                name = name.substr(0, name.size() - 2);
            }
            if (name.starts_with("pointed_dripstone_up_") || name.starts_with("pointed_dripstone_down_")) {
                bool down = name.starts_with("pointed_dripstone_down_");
                states["hanging"] = down;
                states["dripstone_thickness"] = name.substr(
                    std::string(down ? "pointed_dripstone_down_" : "pointed_dripstone_up_").size());
                name = "pointed_dripstone";
            }
            name = "minecraft:" + name;
        }
        auto base = Block::tryGetFromRegistry(name);
        if (!base)
            throw std::runtime_error("Audit palette block missing: " + name);
        if (!states.empty()) {
            auto parsed = CompoundTag::fromSnbt(states.dump());
            if (!parsed)
                throw std::runtime_error("Audit palette states invalid");
            auto tag = *base->mSerializationId;
            tag["states"] = std::move(*parsed);
            base = Block::tryGetFromRegistry(tag);
            if (!base)
                throw std::runtime_error("Audit palette permutation missing: " + name + states.dump());
        }
        result.push_back(&*base);
    }
    return result;
}
int auditVolumeHeight(Dimension &dimension) {
    auto const &range = bedrock_compat::heightRange(dimension);
    return terrain_runtime::BuildHeight::nativeVolumeHeight(range.mMin, range.mMax,
                                                            planningTerrain.field()->generationHeight());
}
std::vector<Biome const *> nativeCaptureBiomes(Dimension &dimension,
                                               char const *missing = "Native capture biome missing") {
    auto const &names = planningTerrain.biomeNames();
    std::vector<Biome const *> result;
    result.reserve(names.size());
    for (auto const &name : names) {
        auto biome = dimension.getBiomeRegistry().lookupByName("minecraft:" + name);
        if (!biome)
            throw std::runtime_error(missing);
        result.push_back(&*biome);
    }
    return result;
}
// RuinedPortalPiece is a whole-feature native program, not a clipped template:
// it tests one owner chunk and also spreads terrain outside that chunk.
// Run it once against bounded seeded native chunks, then publish local deltas.
void fillPortalGround(LevelChunk &c, std::vector<Block const *> const &palette) {
    // Native structural planning needs seeded geology and climate, not another
    // complete vegetation/ore/landscape decoration pass for 36 neighbours.
    int height = auditVolumeHeight(bedrock_compat::dimension(c)),
        generatedHeight = planningTerrain.field()->generationHeight();
    std::vector<Block const *> data(16 * height * 16, palette[0]);
    bedrock_compat::Volume volume({data.data(), data.data() + data.size()}, 16, height, 16, *palette[0], -64);
    auto biomes = nativeCaptureBiomes(bedrock_compat::dimension(c), "Portal biome missing");
    bool landscape = structureLandscapeEnabled();
    std::vector<Biome const *> sub(4096);
    auto cp = bedrock_compat::position(c);
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x) {
            int wx = cp.x * 16 + x + 32768, wz = cp.z * 16 + z + 32768;
            auto s = planningTerrain.field()->surface(wx, wz);
            std::vector<uint16_t> column(generatedHeight);
            std::fill_n(column.begin(), 4, uint16_t(1));
            planningTerrain.field()->materialColumn(s, wx, wz, generatedHeight - 65, column.data());
            for (int y = 0; y < generatedHeight; ++y)
                data[bedrock_compat::volumeIndex(volume, BlockPos{x, y, z})] = palette.at(column[y]);
            for (int y = 0; y < 16; ++y)
                sub[(x << 8) | (z << 4) | y] = biomes.at(worldgen_rules::structureClimateBiome(s, landscape));
        }
    ChunkVolume::VolumeOf<Biome> biomeVolume;
    biomeVolume.mNumSubChunks = height / 16;
    biomeVolume.mSubChunkVectors.assign(height / 16, sub);
    bedrock_compat::setBiomes(c, biomeVolume);
    c.setBlockVolume(volume, 0);
    c.setPreWorldGenHeightMap(volume.computeHeightMap());
    c.recomputeHeightMap(true);
}
void fillSharedCaptureGround(LevelChunk &c, std::vector<Block const *> const &palette,
                             std::vector<Biome const *> const &biomes) {
    int height = auditVolumeHeight(bedrock_compat::dimension(c));
    auto climate = [landscape = structureLandscapeEnabled()](auto const &s) {
        return worldgen_rules::structureClimateBiome(s, landscape);
    };
    auto cp = bedrock_compat::position(c);
    auto ground = worldgen_rules::buildFrozenCaptureGround(*planningTerrain.field(), {cp.x, cp.z}, climate);
    std::vector<Block const *> data(16 * height * 16, palette[0]);
    bedrock_compat::Volume volume({data.data(), data.data() + data.size()}, 16, height, 16, *palette[0], -64);
    std::vector<Biome const *> sub(4096);
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x) {
            size_t col = z * 16 + x;
            for (int y = 0; y < ground.height; ++y)
                data[bedrock_compat::volumeIndex(volume, BlockPos{x, y, z})] =
                    palette.at(ground.blocks[col * ground.height + y]);
            for (int y = 0; y < 16; ++y)
                sub[(x << 8) | (z << 4) | y] = biomes.at(ground.biomes[col]);
        }
    ChunkVolume::VolumeOf<Biome> biomeVolume;
    biomeVolume.mNumSubChunks = height / 16;
    biomeVolume.mSubChunkVectors.assign(height / 16, sub);
    bedrock_compat::setBiomes(c, biomeVolume);
    c.setBlockVolume(volume, 0);
    c.setPreWorldGenHeightMap(volume.computeHeightMap());
    c.recomputeHeightMap(true);
}
worldgen_rules::FrozenCaptureState nativeCaptureRead(BlockSource &blocks, worldgen_rules::StructurePoint p) {
    BlockPos q{p.x, p.y, p.z};
    return {uintptr_t(&blocks.getBlock(q)), uintptr_t(&blocks.getExtraBlock(q))};
}
bool nativeCaptureEqual(worldgen_rules::FrozenCaptureState a, worldgen_rules::FrozenCaptureState b) {
    return *reinterpret_cast<Block const *>(a.primary) == *reinterpret_cast<Block const *>(b.primary) &&
           *reinterpret_cast<Block const *>(a.secondary) == *reinterpret_cast<Block const *>(b.secondary);
}
std::string_view nativeCaptureName(uintptr_t handle) {
    return reinterpret_cast<Block const *>(handle)->getTypeName();
}
std::optional<worldgen_rules::FrozenCaptureLoot> nativeCaptureLoot(BlockSource &blocks,
                                                                   worldgen_rules::StructurePoint p,
                                                                   worldgen_rules::FrozenLootKind kind) {
    auto *actor = blocks.getBlockEntity({p.x, p.y, p.z});
    if (!actor)
        return {};
    std::string table;
    uint32_t seed;
    if (kind == worldgen_rules::FrozenLootKind::Chest) {
        auto *a = static_cast<ChestBlockActor *>(actor);
        table = *a->mLootTable;
        seed = a->mLootTableSeed;
    } else {
        auto *a = static_cast<BrushableBlockActor *>(actor);
        table = *a->mLootTable;
        seed = a->mLootTableSeed;
    }
    return worldgen_rules::FrozenCaptureLoot{{p, std::move(table), seed}, kind};
}
bool publishNativeCapture(BlockSource &blocks, worldgen_rules::FrozenCaptureProgram const &program,
                          BoundingBox const &clip) {
    return worldgen_rules::executeFrozenCapture(
        program, sharedBox(clip),
        [&](auto p) { return blocks.getBlock({p.x, p.y, p.z}).getTypeName() == "minecraft:bedrock"; },
        [&](auto const &w) {
            BlockPos p{w.position.x, w.position.y, w.position.z};
            auto const &primary = *reinterpret_cast<Block const *>(w.state.primary);
            auto const &secondary = *reinterpret_cast<Block const *>(w.state.secondary);
            if (blocks.getBlock(p) != primary && !bedrock_compat::setBlockNoUpdate(blocks, p, primary))
                return false;
            return blocks.getExtraBlock(p) == secondary ||
                   bedrock_compat::setExtraBlockSimple(blocks, p, secondary);
        },
        [&](auto const &l) {
            auto const &a = l.assignment;
            auto *actor = blocks.getBlockEntity({a.position.x, a.position.y, a.position.z});
            if (!actor)
                throw std::runtime_error("Native captured fragment loot actor missing");
            if (l.kind == worldgen_rules::FrozenLootKind::Chest)
                static_cast<ChestBlockActor *>(actor)->setLootTable(a.table, a.seed);
            else
                static_cast<BrushableBlockActor *>(actor)->setLootTable(a.table, a.seed);
        });
}
void placeSharedFrozenPortal(Dimension &d, BlockSource &blocks, ChunkPos cp, ExtraPlan &plan, ChunkPos anchor,
                             uint seed) {
    if (!plan.portal) {
        auto began = std::chrono::steady_clock::now();
        auto spec = worldgen_rules::planFrozenCapture(
            worldgen_rules::FrozenCaptureKind::Portal, {anchor.x, anchor.z}, seed,
            sharedBox(*plan.start->boundingBox), plan.floor, plan.start->pieces->size(),
            planningTerrain.field()->generationHeight() - 65);
        AuditChunkSource source(d, nativeBox(spec.chunks));
        auto tokens = source.access();
        bedrock_compat::BlockSourceView native(source, false, true);
        auto palette = auditPalette();
        auto biomes = nativeCaptureBiomes(d);
        worldgen_rules::forEachFrozenCaptureChunk(spec, [&](auto cp) {
            fillSharedCaptureGround(*source.getExistingChunk({cp.x, cp.z}), palette, biomes);
            villageTerrain(native, {cp.x, cp.z}, plan.terrain);
        });
        auto program = worldgen_rules::captureFrozenStructure(
            spec, [&](auto p) { return nativeCaptureRead(native, p); },
            [&](size_t i, uint32_t partSeed, auto const &full) {
                Random rng(partSeed, true);
                return (*plan.start->pieces)[i]->postProcess(native, rng, nativeBox(full));
            },
            nativeCaptureEqual, nativeCaptureName,
            [&](auto p, auto kind) { return nativeCaptureLoot(native, p, kind); });
        plan.diagnostics["frozenPortal"] = {
            {"chunks", spec.chunkCount},
            {"writes", program.writes},
            {"chests", program.chests},
            {"classifiedStates", program.classifiedStates},
            {"ms",
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count()}};
        plan.portal = std::make_shared<worldgen_rules::FrozenCaptureProgram>(std::move(program));
    }
    publishNativeCapture(
        blocks, *plan.portal,
        {{cp.x * 16, -64, cp.z * 16},
         {cp.x * 16 + 15, planningTerrain.field()->generationHeight() - 65, cp.z * 16 + 15}});
}
void placeFrozenPortal(Dimension &d, BlockSource &blocks, ChunkPos cp, ExtraPlan &plan, ChunkPos anchor,
                       uint seed) {
    if (worldgen_rules::sharedStructurePlan(planningTerrain.recipe()
                                                .at("config")
                                                .value("sharedRules", J::object())
                                                .value("revision", std::string{}))) {
        placeSharedFrozenPortal(d, blocks, cp, plan, anchor, seed);
        return;
    }
    if (!plan.portalReady) {
        auto began = std::chrono::steady_clock::now();
        auto halo = *plan.start->boundingBox;
        halo.min.x -= 16;
        halo.min.z -= 16;
        halo.max.x += 16;
        halo.max.z += 16;
        int n = (chunk(halo.max.x) - chunk(halo.min.x) + 1) * (chunk(halo.max.z) - chunk(halo.min.z) + 1);
        if (n > 64)
            throw std::runtime_error("Portal frozen footprint exceeds 64 chunks");
        AuditChunkSource source(d, halo);
        auto tokens = source.access();
        bedrock_compat::BlockSourceView native(source, false, true);
        auto palette = auditPalette();
        for (int z = chunk(halo.min.z); z <= chunk(halo.max.z); ++z)
            for (int x = chunk(halo.min.x); x <= chunk(halo.max.x); ++x) {
                fillPortalGround(*source.getExistingChunk({x, z}), palette);
                villageTerrain(native, {x, z}, plan.terrain);
            }
        halo.min.x = chunk(halo.min.x) * 16;
        halo.min.z = chunk(halo.min.z) * 16;
        halo.max.x = chunk(halo.max.x) * 16 + 15;
        halo.max.z = chunk(halo.max.z) * 16 + 15;
        halo.min.y = std::max(-58, plan.floor - 24);
        halo.max.y = std::min(planningTerrain.field()->generationHeight() - 65, plan.floor + 48);
        std::vector<std::pair<Block const *, Block const *>> original;
        original.reserve((halo.max.x - halo.min.x + 1) * (halo.max.z - halo.min.z + 1) *
                         (halo.max.y - halo.min.y + 1));
        for (int z = halo.min.z; z <= halo.max.z; ++z)
            for (int x = halo.min.x; x <= halo.max.x; ++x)
                for (int y = halo.min.y; y <= halo.max.y; ++y) {
                    BlockPos q{x, y, z};
                    original.emplace_back(&native.getBlock(q), &native.getExtraBlock(q));
                }
        BoundingBox full = halo;
        full.min.y = -64;
        full.max.y = planningTerrain.field()->generationHeight() - 65;
        for (size_t i = 0; i < plan.start->pieces->size(); ++i) {
            Random rng(seed, true);
            bedrock_compat::seedStructure(rng, anchor.x, anchor.z, extraSpec(1)->salt + int(i), seed);
            if (!(*plan.start->pieces)[i]->postProcess(native, rng, full))
                throw std::runtime_error("Native whole portal placement refused seeded ground");
        }
        size_t offset = 0;
        unsigned frames = 0;
        for (int z = halo.min.z; z <= halo.max.z; ++z)
            for (int x = halo.min.x; x <= halo.max.x; ++x)
                for (int y = halo.min.y; y <= halo.max.y; ++y) {
                    BlockPos q{x, y, z};
                    auto const &a = native.getBlock(q);
                    auto const &extra = native.getExtraBlock(q);
                    auto before = original.at(offset++);
                    if (a != *before.first || extra != *before.second)
                        plan.portalWrites[{x, y, z}] = {&a, &extra};
                    if (a.getTypeName() == "minecraft:obsidian" ||
                        a.getTypeName() == "minecraft:crying_obsidian")
                        ++frames;
                    if (a.getTypeName() == "minecraft:chest") {
                        auto *actor = native.getBlockEntity(q);
                        if (!actor)
                            throw std::runtime_error("Native portal chest actor missing");
                        auto *chest = static_cast<ChestBlockActor *>(actor);
                        plan.portalChests[{x, y, z}] = {*chest->mLootTable, chest->mLootTableSeed};
                    }
                }
        if (frames < 4 || plan.portalChests.empty())
            throw std::runtime_error("Native portal is missing frame or original loot chest");
        plan.portalReady = true;
        plan.diagnostics["frozenPortal"] = {
            {"chunks", n},
            {"writes", plan.portalWrites.size()},
            {"chests", plan.portalChests.size()},
            {"ms",
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count()}};
    }
    for (auto const &[p, states] : plan.portalWrites)
        if (chunk(p[0]) == cp.x && chunk(p[2]) == cp.z) {
            BlockPos q{p[0], p[1], p[2]};
            if (blocks.getBlock(q).getTypeName() == "minecraft:bedrock")
                throw std::runtime_error("Portal fragment would replace bedrock");
            bedrock_compat::setBlockNoUpdate(blocks, q, *states.first);
            bedrock_compat::setExtraBlockSimple(blocks, q, *states.second);
        }
    for (auto const &[p, loot] : plan.portalChests)
        if (chunk(p[0]) == cp.x && chunk(p[2]) == cp.z) {
            auto *actor = blocks.getBlockEntity({p[0], p[1], p[2]});
            if (!actor)
                throw std::runtime_error("Portal fragment chest actor missing");
            static_cast<ChestBlockActor *>(actor)->setLootTable(loot.first, loot.second);
        }
}
bool placeSharedFrozenTemple(BlockSource &blocks, AutoBlueprint &plan, BoundingBox const &clip) {
    if (!plan.temple) {
        auto &d = bedrock_compat::dimension(blocks);
        auto cp = ChunkPos{plan.start->chunkX, plan.start->chunkZ};
        uint seed = structureSeed(d);
        auto began = std::chrono::steady_clock::now();
        auto spec = worldgen_rules::planFrozenCapture(worldgen_rules::FrozenCaptureKind::Pyramid,
                                                      {cp.x, cp.z}, seed, sharedBox(*plan.start->boundingBox),
                                                      0, plan.start->pieces->size(),
                                                      planningTerrain.field()->generationHeight() - 65);
        AuditChunkSource source(d, nativeBox(spec.chunks));
        auto tokens = source.access();
        bedrock_compat::BlockSourceView native(source, false, true);
        auto palette = auditPalette();
        auto biomes = nativeCaptureBiomes(d);
        worldgen_rules::forEachFrozenCaptureChunk(spec, [&](auto cp) {
            fillSharedCaptureGround(*source.getExistingChunk({cp.x, cp.z}), palette, biomes);
        });
        auto biome = d.getBiomeRegistry().lookupByName("minecraft:desert");
        FixedBiomeSource biomeSource(*biome);
        auto wholeOwner = bedrock_compat::scatteredStart(d, biomeSource, planningTerrain.field()->seaLevel(),
                                                         cp.x, cp.z, provider);
        auto &whole = *wholeOwner;
        int floor = static_cast<ScatteredFeaturePiece *>((*plan.start->pieces)[0].get())->mHeightPosition;
        bedrock_compat::moveBoundingBoxes(whole, floor - whole.boundingBox->min.y);
        for (auto &piece : *whole.pieces)
            static_cast<ScatteredFeaturePiece *>(piece.get())->mHeightPosition = floor;
        bedrock_compat::calculateBoundingBox(whole);
        auto program = worldgen_rules::captureFrozenStructure(
            spec, [&](auto p) { return nativeCaptureRead(native, p); },
            [&](size_t, uint32_t nativeSeed, auto const &full) {
                Random rng(nativeSeed, true);
                return whole.postProcess(native, rng, nativeBox(full));
            },
            nativeCaptureEqual, nativeCaptureName,
            [&](auto p, auto kind) { return nativeCaptureLoot(native, p, kind); });

#ifdef SHANHAI_DEV_TOOLS
        if (!auditPlanningStarts)
            std::ofstream(folder / "temple-plan-metrics.jsonl", std::ios::app)
                << J{{"anchor", {cp.x * 16, cp.z * 16}},
                     {"writes", program.writes},
                     {"chests", program.chests},
                     {"brushable", program.brushable},
                     {"classifiedStates", program.classifiedStates},
                     {"ms",
                      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began)
                          .count()}}
                       .dump()
                << '\n';
#endif

        plan.temple = std::make_shared<worldgen_rules::FrozenCaptureProgram>(std::move(program));
    }
    publishNativeCapture(blocks, *plan.temple, clip);
    return true;
}
bool placeFrozenTemple(BlockSource &blocks, AutoBlueprint &plan, Random &, BoundingBox const &clip) {
    if (worldgen_rules::sharedStructurePlan(planningTerrain.recipe()
                                                .at("config")
                                                .value("sharedRules", J::object())
                                                .value("revision", std::string{})))
        return placeSharedFrozenTemple(blocks, plan, clip);
    if (!plan.templeReady) {
        auto &d = bedrock_compat::dimension(blocks);
        auto cp = ChunkPos{plan.start->chunkX, plan.start->chunkZ};
        auto b = *plan.start->boundingBox;
        auto halo = b;
        halo.min.x -= 8;
        halo.min.z -= 8;
        halo.max.x += 8;
        halo.max.z += 8;
        auto began = std::chrono::steady_clock::now();
        AuditChunkSource source(d, halo);
        auto tokens = source.access();
        bedrock_compat::BlockSourceView native(source, false, true);
        auto palette = auditPalette();
        for (int z = chunk(halo.min.z); z <= chunk(halo.max.z); ++z)
            for (int x = chunk(halo.min.x); x <= chunk(halo.max.x); ++x)
                fillPortalGround(*source.getExistingChunk({x, z}), palette);
        halo.min.x = chunk(halo.min.x) * 16;
        halo.min.z = chunk(halo.min.z) * 16;
        halo.max.x = chunk(halo.max.x) * 16 + 15;
        halo.max.z = chunk(halo.max.z) * 16 + 15;
        halo.min.y = std::max(-58, b.min.y - 24);
        halo.max.y = std::min(planningTerrain.field()->generationHeight() - 65, b.max.y + 8);
        std::vector<std::pair<Block const *, Block const *>> before;
        for (int z = halo.min.z; z <= halo.max.z; ++z)
            for (int x = halo.min.x; x <= halo.max.x; ++x)
                for (int y = halo.min.y; y <= halo.max.y; ++y) {
                    BlockPos p{x, y, z};
                    before.emplace_back(&native.getBlock(p), &native.getExtraBlock(p));
                }
        auto biome = d.getBiomeRegistry().lookupByName("minecraft:desert");
        FixedBiomeSource biomes(*biome);
        auto wholeOwner = bedrock_compat::scatteredStart(d, biomes, planningTerrain.field()->seaLevel(), cp.x,
                                                         cp.z, provider);
        auto &whole = *wholeOwner;
        int floor = static_cast<ScatteredFeaturePiece *>((*plan.start->pieces)[0].get())->mHeightPosition;
        bedrock_compat::moveBoundingBoxes(whole, floor - whole.boundingBox->min.y);
        for (auto &piece : *whole.pieces)
            static_cast<ScatteredFeaturePiece *>(piece.get())->mHeightPosition = floor;
        bedrock_compat::calculateBoundingBox(whole);
        Random random(structureSeed(d), true);
        bedrock_compat::seedStructure(random, cp.x, cp.z, 14357617, structureSeed(d));
        auto full = halo;
        full.min.y = -64;
        full.max.y = planningTerrain.field()->generationHeight() - 65;
        if (!whole.postProcess(native, random, full))
            throw std::runtime_error("Whole native pyramid placement refused");
        size_t offset = 0;
        unsigned chests = 0, brushable = 0;
        for (int z = halo.min.z; z <= halo.max.z; ++z)
            for (int x = halo.min.x; x <= halo.max.x; ++x)
                for (int y = halo.min.y; y <= halo.max.y; ++y) {
                    BlockPos p{x, y, z};
                    auto const &block = native.getBlock(p);
                    auto const &extra = native.getExtraBlock(p);
                    auto old = before.at(offset++);
                    if (block != *old.first || extra != *old.second)
                        plan.templeWrites[{x, y, z}] = {&block, &extra};
                    if (block.getTypeName() == "minecraft:chest" ||
                        block.getTypeName() == "minecraft:suspicious_sand") {
                        auto *actor = native.getBlockEntity(p);
                        if (!actor)
                            throw std::runtime_error("Pyramid native loot actor missing");
                        if (block.getTypeName() == "minecraft:chest") {
                            auto *a = static_cast<ChestBlockActor *>(actor);
                            plan.templeLoot[{x, y, z}] = {*a->mLootTable, a->mLootTableSeed};
                            ++chests;
                        } else {
                            auto *a = static_cast<BrushableBlockActor *>(actor);
                            plan.templeLoot[{x, y, z}] = {*a->mLootTable, a->mLootTableSeed};
                            ++brushable;
                        }
                    }
                }
        if (chests != 4 || !brushable)
            throw std::runtime_error("Pyramid trap/archaeology loot is incomplete");
        plan.templeReady = true;

#ifdef SHANHAI_DEV_TOOLS
        if (!auditPlanningStarts)
            std::ofstream(folder / "temple-plan-metrics.jsonl", std::ios::app)
                << J{{"anchor", {cp.x * 16, cp.z * 16}},
                     {"writes", plan.templeWrites.size()},
                     {"chests", chests},
                     {"brushable", brushable},
                     {"ms",
                      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began)
                          .count()}}
                       .dump()
                << '\n';
#endif
    }
    for (auto const &[p, states] : plan.templeWrites)
        if (p[0] >= clip.min.x && p[0] <= clip.max.x && p[2] >= clip.min.z && p[2] <= clip.max.z) {
            BlockPos q{p[0], p[1], p[2]};
            if (blocks.getBlock(q).getTypeName() == "minecraft:bedrock")
                throw std::runtime_error("Temple fragment would replace bedrock");
            bedrock_compat::setBlockNoUpdate(blocks, q, *states.first);
            bedrock_compat::setExtraBlockSimple(blocks, q, *states.second);
        }
    for (auto const &[p, loot] : plan.templeLoot)
        if (p[0] >= clip.min.x && p[0] <= clip.max.x && p[2] >= clip.min.z && p[2] <= clip.max.z) {
            BlockPos q{p[0], p[1], p[2]};
            auto *actor = blocks.getBlockEntity(q);
            if (!actor)
                throw std::runtime_error("Temple fragment loot actor missing");
            if (blocks.getBlock(q).getTypeName() == "minecraft:chest")
                static_cast<ChestBlockActor *>(actor)->setLootTable(loot.first, loot.second);
            else
                static_cast<BrushableBlockActor *>(actor)->setLootTable(loot.first, loot.second);
        }
    return true;
}
