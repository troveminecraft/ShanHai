// Worker site cache and original world-shared immutable shape ownership.
static constexpr auto JungleWood = features::JungleWood, JungleVine = features::JungleVine,
                      JungleMoss = features::JungleMoss, JungleMelon = features::JungleMelon,
                      JungleBamboo = features::JungleBamboo;
static constexpr int JungleHalo = features::JungleHalo, JungleSpan = features::JungleSpan,
                     JungleKeyStride = features::JungleKeyStride;
static int jungleKind(uint16_t block) {
    return features::jungleKind(block);
}
features::JungleSites jungleSites{terrainSeed};
std::shared_ptr<JungleShapes> jungleShapes;
features::JungleOptions jungleOptions() const {
    return {Height, field.landformRefreshEnabled()};
}
template <class Operation> decltype(auto) withJungleQuery(Operation &&operation) {
    auto interior = [this](int x, int z) { return forestInterior(x, z, 4); };
    auto legacyBlocked = [this](int x, int z) { return blocked(x, z, false); };
    features::JungleTerrainView query{field,    forestNoise,  understoryNoise, nativeReservations,
                                      interior, legacyBlocked};
    return operation(query);
}
bool jungleHabitat(Surface const &s) const {
    features::JungleClimateView query{field, forestNoise, understoryNoise};
    return features::jungleHabitat(s, query);
}
double junglePatch(int x, int z) const {
    features::JungleClimateView query{field, forestNoise, understoryNoise};
    return features::junglePatch(x, z, query);
}
JungleSite jungleSite(int gx, int gz) {
    return withJungleQuery(
        [&](auto const &query) { return jungleSites.site(gx, gz, jungleOptions(), query); });
}
bool jungleAccepted(int gx, int gz, JungleSite const &site) {
    return withJungleQuery(
        [&](auto const &query) { return jungleSites.accepted(gx, gz, site, jungleOptions(), query); });
}
std::shared_ptr<JungleTree const> jungleTree(int gx, int gz) {
    return withJungleQuery([&](auto const &query) {
        return features::jungleModel(gx, gz, terrainSeed, jungleOptions(), jungleSites, *jungleShapes, query);
    });
}
std::vector<std::shared_ptr<JungleTree const>> jungles(int x0, int z0, int size) {
    return withJungleQuery([&](auto const &query) {
        return features::jungleModels(x0, z0, size, terrainSeed, jungleOptions(), jungleSites, *jungleShapes,
                                      query);
    });
}
void jungleEcology(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    withJungleQuery([&](auto const &query) {
        features::drawJungleEcology(x0, z0, terrainSeed, jungleOptions(), forestDesign, raw, surfaces,
                                    jungleSites, *jungleShapes, query, nativeReservations);
    });
}
