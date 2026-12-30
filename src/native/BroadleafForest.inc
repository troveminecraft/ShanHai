// Bounded worker-owned candidates; all terrain views are synchronous borrows.
using Broadleaf = features::Broadleaf;
features::BroadleafSites broadleafSites{terrainSeed};
bool broadleafHabitat(Surface const &s) const {
    auto conifer = [this](Surface const &sample) { return coniferHabitat(sample); };
    return features::broadleafHabitat(s, field, conifer);
}
template <class Use> auto withBroadleafQuery(Use &&use) {
    auto conifer = [this](Surface const &s) { return coniferHabitat(s); };
    auto legacyVeto = [this](int x, int z) { return blocked(x, z, false); };
    auto interior = [this](int x, int z) { return forestInterior(x, z, 2); };
    auto clear = [this](int x, int z) {
        auto nearbyStructures = structures(x, z, 0);
        for (auto const &t : smallTrees(x, z, 0, nearbyStructures))
            if (std::hypot(x - t.x, z - t.z) < 4)
                return false;
        for (auto const &c : conifers(x - 5, z - 5, 10))
            if (std::hypot(x - c.x, z - c.z) < 7)
                return false;
        for (auto const &g : giants(x, z, 1))
            if (std::hypot(x - g->x, z - g->z) < g->radius + 8)
                return false;
        return true;
    };
    features::BroadleafTerrainView query{
        field,
        treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        forestNoise,
        conifer,
        legacyVeto,
        interior,
        clear};
    return use(query);
}
Broadleaf broadleafCandidate(int gx, int gz) {
    return withBroadleafQuery([&](auto const &query) { return broadleafSites.candidate(gx, gz, query); });
}
std::vector<Broadleaf> broadleaves(int x0, int z0, int size) {
    return withBroadleafQuery([&](auto const &query) { return broadleafSites.local(x0, z0, size, query); });
}
std::vector<features::TreePoint> oakSpine(Broadleaf const &a) {
    return features::broadleafSpine(a, terrainSeed);
}
void broadleafForest(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    auto trees = broadleaves(x0, z0, 16);
    auto conifer = [this](Surface const &s) { return coniferHabitat(s); };
    auto habitat = [&terrain = field, &conifer](Surface const &s) {
        return features::broadleafHabitat(s, terrain, conifer);
    };
    features::drawBroadleafForest(x0, z0, Height, terrainSeed, forestDesign, trees, nativeReservations, raw,
                                  surfaces, habitat, understoryNoise);
}
