// Engine adapters for the independently owned legacy layout, FIFO and model.
std::shared_ptr<Giant> giant(Site const &site) {
    auto recipe = [&config = C]() -> J const & { return config.at("giantForest"); };
    auto legacyBlocked = [this](int x, int z) { return blocked(x, z, false); };
    return giantSites.candidate(
        site, Height, recipe,
        features::GiantSiteView{
            field, treeGround,
            features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
            nativeReservations, legacyBlocked});
}
std::vector<std::shared_ptr<Giant>> giants(int x, int z, int size) {
    auto recipe = [&config = C]() -> J const & { return config.at("giantForest"); };
    auto legacyBlocked = [this](int X, int Z) { return blocked(X, Z, false); };
    return giantSites.local(
        x, z, size, Height, recipe,
        features::GiantSiteView{
            field, treeGround,
            features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
            nativeReservations, legacyBlocked});
}
void model(Giant &a) {
    giantModels.build(a, features::GiantSurfaceView{field});
}
