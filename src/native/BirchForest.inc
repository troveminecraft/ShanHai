// Stable Engine entry points delegate to independently owned birch modules.
using BirchCell = features::BirchCell;
using BirchTree = features::BirchTree;
using BirchStandSite = features::BirchStandSite;
features::BirchSites birchSites{terrainSeed};
features::BirchModels birchModels{terrainSeed};
static std::array<int, 3> birchRotate(int x, int y, int z, int yaw) {
    return features::birchRotate(x, y, z, yaw);
}
template <class Operation> decltype(auto) withBirchQuery(Operation &&operation) {
    auto interior = [this](int x, int z) { return forestInterior(x, z, 3); };
    auto legacyBlocked = [this](int x, int z) { return blocked(x, z, false); };
    features::BirchTerrainView query{
        field,
        treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        forestNoise,
        understoryNoise,
        nativeReservations,
        interior,
        legacyBlocked};
    return operation(query);
}
bool birchHabitat(Surface const &s) const {
    features::BirchEcologyView query{field};
    return features::birchHabitat(s, query);
}
BirchStandSite birchStandSite(int gx, int gz) {
    return withBirchQuery([&](auto const &query) { return birchSites.site(gx, gz, query); });
}
bool birchStandAccepted(int gx, int gz, BirchStandSite const &site) {
    return withBirchQuery([&](auto const &query) { return birchSites.accepted(gx, gz, site, query); });
}
std::vector<BirchStandSite> birchStandNeighbors(int x, int z) {
    return withBirchQuery([&](auto const &query) { return birchSites.neighbors(x, z, query); });
}
std::shared_ptr<BirchTree> birch(int gx, int gz) {
    return withBirchQuery([&](auto const &query) { return birchModels.birch(gx, gz, birchSites, query); });
}
std::vector<std::shared_ptr<BirchTree>> birches(int x0, int z0, int size) {
    return withBirchQuery(
        [&](auto const &query) { return birchModels.birches(x0, z0, size, birchSites, query); });
}
static bool birchLitterGround(uint16_t block) {
    return features::birchLitterGround(block);
}
void birchForest(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    withBirchQuery([&](auto const &query) {
        features::drawBirchForest(x0, z0, Height, terrainSeed, forestDesign, raw, surfaces, birchSites,
                                  birchModels, query, nativeReservations);
    });
}
