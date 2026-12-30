// Stable Engine entry points; the query and its callbacks never escape.
static constexpr uint16_t SwampMud = features::SwampMud, SwampLily = features::SwampLily,
                          SwampReeds = features::SwampReeds, DryBush = features::DryBush,
                          AcaciaWood = features::AcaciaWood, CocoaBase = features::CocoaBase;
using WetDryTree = features::WetDryTree;
features::WetDrySites wetDrySites{terrainSeed};
bool wetDryHabitat(Surface const &s) const {
    return features::wetDryHabitat(s, field);
}
template <class Use> decltype(auto) withWetDryQuery(Use &&use) {
    auto veto = [this](int x, int z, bool reservations) { return blocked(x, z, reservations); };
    auto interior = [this](int x, int z, int family) { return forestInterior(x, z, family); };
    features::WetDryTerrainView query{
        field,
        treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        forestNoise,
        understoryNoise,
        veto,
        interior};
    return use(query);
}
WetDryTree wetDrySite(int gx, int gz) {
    return withWetDryQuery([&](auto const &query) { return wetDrySites.candidate(gx, gz, query); });
}
bool wetDryAccepted(int gx, int gz, WetDryTree const &a) {
    return withWetDryQuery([&](auto const &query) { return wetDrySites.accepted(gx, gz, a, query); });
}
void wetDryEcology(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    withWetDryQuery([&](auto const &query) {
        features::drawWetDryEcology(x0, z0, Height, terrainSeed, forestDesign, raw, surfaces,
                                    nativeReservations, wetDrySites, query);
    });
}
