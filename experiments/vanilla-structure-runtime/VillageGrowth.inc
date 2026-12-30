// The native jigsaw builder still owns road connections, collision checks and
// template selection. Only the shared size budget changes for a planned village.
using VillageJigsaw = terrain_runtime::VillageJigsawScope<LegacyJigsawPlacement::PieceFactory>;
bool nativeVillageBuilding(std::unique_ptr<StructurePiece> const &piece) {
    auto const &poolPiece = *static_cast<PoolElementStructurePiece *>(piece.get());
    return worldgen_rules::villageBuilding(*poolPiece.mElement.mLocation);
}
int villageBuildingCount(std::vector<std::unique_ptr<StructurePiece>> const &pieces) {
    int count = 0;
    for (auto const &piece : pieces)
        count += nativeVillageBuilding(piece);
    return count;
}
LL_TYPE_INSTANCE_HOOK(VillageBuilderDepth, ll::memory::HookPriority::Normal, LegacyJigsawPlacement,
                      &LegacyJigsawPlacement::$ctor, void *, int depth,
                      LegacyJigsawPlacement::PieceFactory factory) {
    int nativeDepth = VillageJigsaw::builderDepth(depth, factory);
    return origin(nativeDepth, std::move(factory));
}
LL_TYPE_INSTANCE_HOOK(VillageBuilderBudget, ll::memory::HookPriority::Normal, LegacyJigsawPlacement,
                      &LegacyJigsawPlacement::_tryPlacingPiece, bool,
                      std::vector<std::unique_ptr<StructurePiece>> &pieces,
                      PoolElementStructurePiece const &source, Random &random, JigsawBlockInfo const &jigsaw,
                      BoundingBox const &sourceBox, std::vector<BoundingBox> &internal,
                      BlockPos const &attach, StructureTemplatePool const *pool,
                      JigsawStructureRegistry const &pools, Dimension &dimension, BlockVolume &volume,
                      BlockPos const &reference) {
    if (!VillageJigsaw::allowsPiece(pieces, nativeVillageBuilding))
        return false;
    return origin(pieces, source, random, jigsaw, sourceBox, internal, attach, pool, pools, dimension, volume,
                  reference);
}
