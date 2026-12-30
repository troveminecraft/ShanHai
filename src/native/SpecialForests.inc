// Independent site and shape caches belong to this generator worker.
using ForestCell = features::ForestCell;
using ForestTree = features::ForestTree;
using ForestModel = features::ForestModel;
features::SpecialForestSites specialForestSites{terrainSeed};
features::SpecialForestModels specialForestShapes{terrainSeed};
features::SpecialForestOptions specialForestOptions() const {
    return {field.forestEcologyEnabled(),     field.basinMangrovesEnabled(), field.canopyForestsEnabled(),
            profile.forest.branchingCherry(), field.dappledForestEnabled(),  Height};
}
ForestTree specialTreeCandidate(int gx, int gz, bool denseMangrove = false) {
    auto legacyVeto = [this](int x, int z) { return blocked(x, z, false); };
    features::SpecialForestTerrainView query{
        field, treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        forestNoise, legacyVeto};
    return specialForestSites.candidate(gx, gz, denseMangrove, specialForestOptions(), query);
}
std::shared_ptr<ForestModel> specialTreeModel(int gx, int gz, bool denseMangrove = false) {
    auto legacyVeto = [this](int x, int z) { return blocked(x, z, false); };
    features::SpecialForestTerrainView query{
        field, treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        forestNoise, legacyVeto};
    return specialForestShapes.model(gx, gz, denseMangrove, specialForestOptions(), specialForestSites,
                                     query);
}
std::vector<std::shared_ptr<ForestModel>> specialForestModels(int x0, int z0, int size) {
    auto legacyVeto = [this](int x, int z) { return blocked(x, z, false); };
    features::SpecialForestTerrainView query{
        field, treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        forestNoise, legacyVeto};
    return specialForestShapes.local(x0, z0, size, specialForestOptions(), specialForestSites, query,
                                     nativeReservations);
}
void specialForests(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    if (!field.forestEcologyEnabled())
        return;
    joinedCanopyForest(x0, z0, raw, surfaces);
    centralCherryTree(x0, z0, raw, surfaces);
    auto models = specialForestModels(x0, z0, 16);
    features::drawSpecialForests(x0, z0, Height, terrainSeed, field.dappledForestEnabled(), models,
                                 nativeReservations, raw, surfaces, understoryNoise);
}
