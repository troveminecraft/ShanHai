using BirchOakCell = features::BirchOakCell;
using BirchOak = features::BirchOak;
std::shared_ptr<BirchOak> birchOak(int gx, int gz) {
    return withBirchQuery([&](auto const &query) { return birchModels.oak(gx, gz, birchSites, query); });
}
std::vector<std::shared_ptr<BirchOak>> birchOaks(int x0, int z0, int size) {
    return withBirchQuery(
        [&](auto const &query) { return birchModels.oaks(x0, z0, size, birchSites, query); });
}
void birchCompanions(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                     std::vector<std::shared_ptr<BirchTree>> const &trees, std::array<float, 256> &litter) {
    withBirchQuery([&](auto const &query) {
        features::drawBirchCompanions(x0, z0, Height, terrainSeed, forestDesign, raw, surfaces, trees, litter,
                                      birchSites, birchModels, query, nativeReservations);
    });
}
