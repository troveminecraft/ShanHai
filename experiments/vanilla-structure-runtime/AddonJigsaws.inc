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
            return choices.front()->mStructure->generate(ctx);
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
                                             return choice->mStructure->generate(ctx);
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
        auto const &placement = *set->mPlacement;
        auto const &spread = std::get<br::worldgen::RandomSpreadPlacement>(*placement.mType);
        int spacing = spread.mSpacing;
        if (spacing <= 0)
            continue;
        for (int z = cellAt(cp.z - reach, spacing); z <= cellAt(cp.z + reach, spacing); ++z)
            for (int x = cellAt(cp.x - reach, spacing); x <= cellAt(cp.x + reach, spacing); ++x) {
                auto anchor = spread.placementChunk(placement, state, {x * spacing, z * spacing});
                if (std::abs(anchor.x - cp.x) > reach || std::abs(anchor.z - cp.z) > reach)
                    continue;
                if (placement.mFrequency <= 0.0f)
                    continue;
                if (placement.mFrequency < 1.0f &&
                    (!placement.mReducer ||
                     !placement.mReducer(index.seed, placement.mSalt, anchor, placement.mFrequency)))
                    continue;
                auto key = StartKey{i, anchor.x, anchor.z};
                std::lock_guard cacheLock(index.cacheMutex);
                auto found = index.starts.find(key);
                if (found == index.starts.end()) {
                    std::lock_guard fieldLock(stageMutex);
                    PlanningHeights heights(planningTerrain.field(), PlanningHeightMode::Adapt);
                    auto instance = generateStart(index, dim, *set, anchor);
                    if (index.order.size() >= 512) {
                        index.starts.erase(index.order.front());
                        index.order.pop_front();
                    }
                    index.order.push_back(key);
                    found = index.starts.emplace(key, std::move(instance)).first;
                }
                if (!found->second)
                    continue;
                auto const &box = *found->second->mBox;
                if (box.min.x <= clip.max.x && box.max.x >= clip.min.x && box.min.z <= clip.max.z &&
                    box.max.z >= clip.min.z)
                    found->second->postProcess(blocks, random, clip);
            }
    }
}
