// Native decoration owns the view and guarantees that its neighbours are ready.
namespace addon_buildings {
using Set = br::worldgen::StructureSet;
using Instance = br::worldgen::StructureInstance;
#ifdef SHANHAI_MC_26_60
using FeatureList = std::vector<BiomeDecorationFeature const *>;
#else
using FeatureList = std::vector<BiomeDecorationFeature>;
#endif
using StartKey = std::tuple<size_t, int, int>;
struct SetEntry {
    std::shared_ptr<Set const> definition;
    int reach;
};
struct Catalog {
    std::map<Biome const *, std::vector<FeatureList>> byBiome;
    std::vector<std::string> passes;
    std::vector<SetEntry> sets;
    std::unique_ptr<TerrainPointBiomes> biomes;
    terrain_runtime::AnchorCache<StartKey, std::shared_ptr<Instance>> starts;
    int64_t seed{};
};
std::unique_ptr<Catalog> catalog;
enum class Status { Unread, Empty, Active };
std::atomic<Status> status{Status::Unread};
std::mutex setupMutex;
#ifdef KARMA_CLIENT
std::atomic<Level *> boundLevel{nullptr};
#endif
void reset() {
    catalog.reset();
    status.store(Status::Unread, std::memory_order_release);
}

worldgen_rules::AddonBuildingCatalog readPacks(Level &level) {
    worldgen_rules::AddonBuildingCatalog graph;
    auto *manager = level.getServerResourcePackManager();
    if (!manager)
        return graph;
    std::shared_lock lock(*manager->mFullStackAccess);
    auto scan = [&](PackInstance const &entry, std::string const &directory) {
        auto const &pack = *entry.mPack;
        pack.forEachIn(
            Core::Path(directory),
            [&](Core::Path const &path) {
                if (!path.getUtf8StringView().ends_with(".json"))
                    return;
                std::string data;
                if (!pack.getResource(path, data, entry.mSubpackIndex))
                    return;
                auto doc = J::parse(data, nullptr, false, true);
                if (doc.is_discarded()) {
                    // Some accepted Bedrock JSON files use the native reader's lenient syntax.
                    ::Json::Reader reader;
                    ::Json::Value value;
                    if (reader.parse(data, value, false))
                        doc = J::parse(value.toStyledString(), nullptr, false, true);
                }
                if (!doc.is_discarded())
                    graph.add(directory, doc);
            },
            entry.mSubpackIndex, true);
    };
    for (auto *stack :
         {manager->mLevelStack.get(), manager->mUseGlobalPackStack ? manager->mGlobalStack.get() : nullptr}) {
        if (!stack)
            continue;
        for (auto const &entry : *stack->mStack)
            for (auto directory :
                 {"features", "feature_rules", "worldgen/structures", "worldgen/structure_sets"})
                scan(entry, directory);
    }
    if (graph.needsBaseFeatures() && manager->mBaseGameStack) {
        for (auto const &entry : *manager->mBaseGameStack->mStack)
            scan(entry, "features");
    }
    return graph;
}
void prepare(Level &level, Dimension &dim) {
    std::lock_guard lock(setupMutex);
    if (status.load(std::memory_order_relaxed) != Status::Unread)
        return;
    auto graph = readPacks(level);
    auto features = graph.buildingFeatures();
    auto next = std::make_unique<Catalog>();
    next->seed = static_cast<int64_t>(bedrock_compat::seed(level.getLevelData()).value);
    auto &registry = dim.getBiomeRegistry();
    if (!features.empty() && !graph.rules.empty()) {
        auto &fr = level.getFeatureRegistry();
        next->passes = *fr.mSmallFeaturePasses;
#ifdef SHANHAI_MC_26_60
        // Same component and span that native decorate() feeds to decorateBiome.
        // Borrow immutable rules only until the world's structure tasks drain.
        static_assert(offsetof(Biome, mBiomeComponentStorage) == 0x170);
        static_assert(sizeof(BiomeDecorationFeature) == 0x148);
        auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        auto id = *reinterpret_cast<unsigned short const *>(base + terrain_runtime::sites2660::componentId);
        for (auto const &[_, biome] : *registry.mBiomesByName) {
            if (!biome) continue;
            for (auto const &[type, component] : *biome->mBiomeComponentStorage->mComponentList) {
                if (type.value != id || !component) continue;
                auto const &rules = *reinterpret_cast<std::vector<BiomeDecorationFeature> const *>(
                    reinterpret_cast<std::byte const *>(component.get()) + sizeof(void *));
                for (auto const &rule : rules) {
                    auto target = graph.targets.find(rule.mIdentifier->getString());
                    if (target == graph.targets.end() || !features.contains(target->second)) continue;
                    auto pass = std::find(next->passes.begin(), next->passes.end(), *rule.mPass);
                    if (pass == next->passes.end()) continue;
                    auto &lists = next->byBiome[biome.get()];
                    if (lists.empty()) lists.resize(next->passes.size());
                    lists[pass - next->passes.begin()].push_back(&rule);
                }
            }
        }
#else
        auto const &rules = *level.getBiomeManager().mBiomeDecorationFeatureMap;
        BiomeStringList strings{};
        for (auto const &[_, biome] : *registry.mBiomesByName) {
            if (!biome)
                continue;
            BiomeDefinitionData data{};
            VanillaBiomeSerialization::serializeBiomeToData(*biome, data, true, *registry.mTagRegistry, fr,
                                                            strings);
            if (!*data.mChunkGenData)
                continue;
            auto const &merged = (*data.mChunkGenData)->mConsolidatedFeatures;
            if (!*merged)
                continue;
            auto const &names = *strings.mStrings;
            for (auto const &item : *(*merged)->mFeatures) {
                if (item.mIdentifier >= names.size() || item.mFeature >= names.size())
                    continue;
                auto const &id = names[item.mIdentifier];
                if (!graph.rules.contains(id) || !features.contains(names[item.mFeature]))
                    continue;
                auto rule = rules.find(HashedString(id));
                if (rule == rules.end())
                    continue;
                auto pass = std::find(next->passes.begin(), next->passes.end(), *rule->second.mPass);
                if (pass == next->passes.end())
                    continue;
                auto &lists = next->byBiome[biome.get()];
                if (lists.empty())
                    lists.resize(next->passes.size());
                lists[pass - next->passes.begin()].emplace_back(rule->second);
            }
        }
#endif
    }
    auto &pools = level.getJigsawStructureRegistry();
    auto const &sets = *pools.mStructureSetRegistry->mStructureSets;
    for (auto const &id : graph.structureSets) {
        auto it = sets.find(id);
        if (it == sets.end() || !it->second || !it->second->mPlacement ||
            !std::holds_alternative<br::worldgen::RandomSpreadPlacement>(*it->second->mPlacement->mType))
            continue;
        int distance = 0;
        for (auto const &item : *it->second->mItems) {
            if (!item.mStructure)
                continue;
            auto it = graph.reach.find(*item.mStructure->mKey);
            distance = std::max(distance, it == graph.reach.end() ? 128 : it->second);
        }
        // The starting template can reach past its connector (64-block template limit).
        next->sets.push_back({it->second, (distance + 64 + 15) / 16});
    }
    if (!next->sets.empty()) {
        auto *plains = registry.lookupByName("minecraft:plains");
        if (!plains)
            throw std::runtime_error("Overworld plains biome unavailable for Add-On structures");
        std::lock_guard fieldLock(stageMutex);
        next->biomes = std::make_unique<TerrainPointBiomes>(dim, *plains, planningTerrain);
    }
#ifdef SHANHAI_DEV_TOOLS
    J report{{"declaredRules", graph.rules.size()},
             {"templateGraphs", features.size()},
             {"eligibleBiomes", next->byBiome.size()},
             {"registeredSets", next->sets.size()}};
    std::ofstream(folder / "addon-buildings.json") << report.dump(2);
#endif
    bool active = !next->byBiome.empty() || !next->sets.empty();
    if (active)
        catalog = std::move(next);
    status.store(active ? Status::Active : Status::Empty, std::memory_order_release);
}

class Surface final : public IPreliminarySurfaceProvider {
    BlockSource &blocks;

  public:
    explicit Surface(BlockSource &value) : blocks(value) {}
    std::optional<short> getPreliminarySurfaceLevel(DividedPos2d<4> pos) const override {
        return static_cast<short>(blocks.getHeightmapPos({pos.x * 4, 0, pos.z * 4}).y);
    }
};
void decorateFeatures(Catalog const &index, LevelChunk &chunk, BlockSource &blocks, Random &random) {
    if (index.byBiome.empty())
        return;
    // All subchunks use the same column biome volume. Native storage uses 4x4 cells.
    std::array<Biome const *, 16> unique{};
    size_t count = 0;
    for (int x = 0; x < 16; x += 4)
        for (int z = 0; z < 16; z += 4) {
            auto *biome = &chunk.getBiome(ChunkBlockPos{BlockPos{x, 0, z}, -64});
            if (std::find(unique.begin(), unique.begin() + count, biome) == unique.begin() + count)
                unique[count++] = biome;
        }
    Surface surface(blocks);
    for (size_t pass = 0; pass < index.passes.size(); ++pass)
        for (size_t i = 0; i < count; ++i) {
            auto found = index.byBiome.find(unique[i]);
            if (found == index.byBiome.end())
                continue;
            auto const &list = found->second[pass];
#ifdef SHANHAI_MC_26_60
            for (auto *rule : list)
                BiomeDecorationSystem::decorateBiome(chunk, blocks, random, {rule, 1},
                                                     index.passes[pass], unique[i], surface);
#else
            if (!list.empty())
                BiomeDecorationSystem::decorateBiome(chunk, blocks, random, {list.data(), list.size()},
                                                     index.passes[pass], unique[i], surface);
#endif
        }
}
#include "AddonJigsaws.inc"

bool run(Level &level, ChunkViewSource &view) {
    if (status.load(std::memory_order_acquire) == Status::Empty)
        return true;
    auto lease = structureTasks.tryEnter();
    if (!lease)
        return true;
    auto &owner = DecorationTaskContext::ownerFor(view);
    auto &dim = bedrock_compat::dimension(owner);
    if (status.load(std::memory_order_acquire) == Status::Unread)
        prepare(level, dim);
    if (status.load(std::memory_order_acquire) != Status::Active)
        return true;
    auto cp = bedrock_compat::position(owner);
    if (!structureChunkInside(cp.x, cp.z))
        return true;
    std::string key(9, '\0');
    std::memcpy(key.data(), &cp.x, 4);
    std::memcpy(key.data() + 4, &cp.z, 4);
    key.back() = char(LevelChunkTag::Version);
    auto &storage = level.getLevelStorage();
    if (storage.hasKey(key, DBHelpers::Category::Chunk))
        return true;
    key.back() = char(LevelChunkTag::LegacyVersion);
    if (storage.hasKey(key, DBHelpers::Category::Chunk))
        return true;
    auto tokens = bedrock_compat::blockActorAccess(view);
    bedrock_compat::BlockSourceView blocks(view, false, true);
    auto seed = uint64_t(catalog->seed);
    Random random(uint32_t(seed ^ (seed >> 32) ^ uint64_t(uint32_t(cp.x)) * 341873128712ULL ^
                           uint64_t(uint32_t(cp.z)) * 132897987541ULL),
                  true);
    decorateJigsaws(*catalog, dim, cp, blocks, random);
    decorateFeatures(*catalog, owner, blocks, random);
    return true;
}
} // namespace addon_buildings
