std::shared_ptr<Instance> generateStart(Catalog const &index, Dimension &dim, Set const &set, ChunkPos cp) {
    br::worldgen::ChunkAccessor access(dim, *index.biomes);
    auto &pools = bedrock_compat::level(dim).getJigsawStructureRegistry();
    std::vector<Set::Entry const *> choices;
    int remaining = 0;
    for (auto const &item : *set.mItems)
        if (item.mWeight > 0 && item.mStructure) {
            if (item.mWeight > std::numeric_limits<int>::max() - remaining)
                return {};
            remaining += item.mWeight;
            choices.push_back(&item);
        }
    if (choices.size() == 1) {
        auto instance = withModernContext(pools, index.seed, cp, access, [&](auto &ctx) {
            return generateModernStructure(*choices.front()->mStructure, ctx);
        });
        return instance && modernValid(*instance) ? instance : nullptr;
    }
    return withModernContext(pools, index.seed, cp, access,
                             [&](br::worldgen::GenerationContext &selection) -> std::shared_ptr<Instance> {
                                 while (!choices.empty()) {
                                     int pick =
                                         choices.size() == 1 ? 0 : selection.mRandom->nextInt(remaining);
                                     auto it = choices.begin();
                                     while (pick >= (*it)->mWeight) {
                                         pick -= (*it)->mWeight;
                                         ++it;
                                     }
                                     auto *choice = *it;
                                     auto instance =
                                         withModernContext(pools, index.seed, cp, access, [&](auto &ctx) {
                                             return generateModernStructure(*choice->mStructure, ctx);
                                         });
                                     if (instance && modernValid(*instance))
                                         return instance;
                                     remaining -= choice->mWeight;
                                     choices.erase(it);
                                 }
                                 return {};
                             });
}
int cellAt(int value, int spacing) {
    int q = value / spacing;
    return q - (value % spacing < 0);
}
void decorateJigsaws(Catalog &index, Dimension &dim, ChunkPos cp, BlockSource &blocks, Random &random) {
    if (index.sets.empty())
        return;
    auto const &range = bedrock_compat::heightRange(dim);
    BoundingBox clip{{cp.x * 16, range.mMin, cp.z * 16}, {cp.x * 16 + 15, range.mMax - 1, cp.z * 16 + 15}};
    br::worldgen::ChunkGeneratorStructureState state{index.seed, index.seed, 0, {}};
    for (size_t i = 0; i < index.sets.size(); ++i) {
        auto const &[set, reach] = index.sets[i];
        if (!set->mPlacement)
            continue;
        auto const &placement = *set->mPlacement;
        auto const *spreadPtr = std::get_if<br::worldgen::RandomSpreadPlacement>(&*placement.mType);
        if (!spreadPtr)
            continue;
        auto const &spread = *spreadPtr;
        int spacing = spread.mSpacing;
        if (spacing <= 0)
            continue;
        for (int z = cellAt(cp.z - reach, spacing); z <= cellAt(cp.z + reach, spacing); ++z)
            for (int x = cellAt(cp.x - reach, spacing); x <= cellAt(cp.x + reach, spacing); ++x) {
#ifdef SHANHAI_MC_26_60
                // Native member returns ChunkPos via RDX, with packed input in the fifth argument.
                using Place = ChunkPos *(*)(decltype(&spread), ChunkPos *, decltype(&placement),
                                            decltype(&state), ChunkPos);
                static auto place = reinterpret_cast<Place>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))
                                                            + terrain_runtime::sites2660::spread.offset);
                ChunkPos anchor{};
                place(&spread, &anchor, &placement, &state, {x * spacing, z * spacing});
#else
                auto anchor = spread.placementChunk(placement, state, {x * spacing, z * spacing});
#endif
                if (std::abs(anchor.x - cp.x) > reach || std::abs(anchor.z - cp.z) > reach)
                    continue;
                if (placement.mFrequency <= 0.0f)
                    continue;
                if (placement.mFrequency < 1.0f &&
                    (!placement.mReducer ||
                     !placement.mReducer(index.seed, placement.mSalt, anchor, placement.mFrequency)))
                    continue;
                auto key = StartKey{i, anchor.x, anchor.z};
                index.starts.visit(key, [&] {
                    std::lock_guard fieldLock(stageMutex);
                    PlanningHeights heights(planningTerrain.field(), PlanningHeightMode::Adapt);
                    return generateStart(index, dim, *set, anchor);
                }, [&](Instance &instance) {
                    auto const &box = *instance.mBox;
                    if (box.min.x <= clip.max.x && box.max.x >= clip.min.x && box.min.z <= clip.max.z &&
                        box.max.z >= clip.min.z)
                        instance.postProcess(blocks, random, clip);
                });
            }
    }
}
