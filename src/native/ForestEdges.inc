// The per-worker node FIFO owns values only, never this query or the Engine.
features::ForestEdges forestEdges;
template <class Use> decltype(auto) withForestEdgeQuery(Use &&use) const {
    auto conifer = [this](Surface const &s) { return coniferHabitat(s); };
    auto broadleaf = [this](Surface const &s) { return broadleafHabitat(s); };
    auto birch = [this](Surface const &s) { return birchHabitat(s); };
    auto jungle = [this](Surface const &s) { return jungleHabitat(s); };
    features::ForestEdgeView query{field, conifer, broadleaf, birch, jungle};
    return use(query);
}
int forestFamily(Surface const &s) const {
    return withForestEdgeQuery([&](auto const &query) { return features::forestFamily(s, query); });
}
double forestInterior(int x, int z, int family) {
    return withForestEdgeQuery([&](auto const &query) { return forestEdges.interior(x, z, family, query); });
}
