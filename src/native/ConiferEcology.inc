// Candidate ownership stays local to this generator; views do not escape.
using Conifer = features::Conifer;
features::ConiferSites coniferSites{terrainSeed};
bool coniferHabitat(Surface const &s) const {
    return features::coniferHabitat(s, field);
}
double coniferPatch(int x, int z) const {
    return features::coniferPatch(x, z, forestNoise, understoryNoise);
}
template <class Use> auto withConiferQuery(Use &&use) {
    auto veto = [this](int x, int z) { return blocked(x, z, false); };
    auto interior = [this](int x, int z) { return forestInterior(x, z, 1); };
    auto clear = [this](int x, int z) {
        for (auto const &g : giants(x, z, 1))
            if (std::hypot(x - g->x, z - g->z) < g->radius + 6)
                return false;
        return true;
    };
    features::ConiferTerrainView query{
        field,
        treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        forestNoise,
        understoryNoise,
        veto,
        interior,
        clear};
    return use(query);
}
Conifer coniferCandidate(int gx, int gz) {
    return withConiferQuery([&](auto const &query) { return coniferSites.candidate(gx, gz, query); });
}
std::vector<Conifer> conifers(int x0, int z0, int size) {
    return withConiferQuery([&](auto const &query) { return coniferSites.local(x0, z0, size, query); });
}
void coniferEcology(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                    std::vector<Structure> const &ss, std::vector<SmallTree> const &other) {
    withConiferQuery([&](auto const &query) {
        auto nearby = [&sites = coniferSites, &query](int x, int z, int size) {
            return sites.local(x, z, size, query);
        };
        auto neighbours = [this](int x, int z, int size) {
            auto areas = structures(x, z, size);
            auto trees = smallTrees(x, z, size, areas);
            return std::pair{std::move(areas), std::move(trees)};
        };
        features::drawConiferEcology(x0, z0, Height, terrainSeed, forestDesign,
                                     profile.surface.groundFeatures, raw, surfaces, ss, other,
                                     nativeReservations, query, nearby, neighbours);
    });
}
