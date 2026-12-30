#undef NDEBUG
#include "native/features/LegacyStructureSites.h"
#include "native/features/LegacySmallTreeSites.h"
#include <cassert>
#include <iostream>

namespace {
using namespace nativegen;
using features::LegacyStructureSites;

J settings() {
    return {{"structure", {{"chance", 1}, {"grid", 16}}},
            {"slope", {{"structure", 1}, {"tree", 2}}},
            {"treeModels", {{"trunkHeights", {3, 4, 5, 6, 7, 8}}, {"canopyRadii", {1, 2, 3, 4, 5, 6}}}}};
}

struct Terrain {
    Surface sample;
    int surfaceCalls = 0, baseCalls = 0, failX = -1, failZ = -1, relief = 0;
    Terrain() {
        sample.biome = 11;
        sample.e = .12;
        sample.treeD = .9;
        sample.height = 103;
    }
    Surface surface(int x, int z, bool rocks) {
        assert(!rocks);
        ++surfaceCalls;
        if (x == failX && z == failZ)
            throw std::runtime_error("surface sampling");
        return sample;
    }
    struct Base {
        int height;
    };
    Base base(int, int) {
        ++baseCalls;
        return {sample.height + relief};
    }
    double ecologyTreeWeight(Surface const &) const {
        return 1.;
    }
};
struct Reservations {
    bool value;
    bool contains(int, int) const {
        return value;
    }
};
template <class Error, class Op> bool throws(Op &&op) {
    try {
        op();
    } catch (Error const &) {
        return true;
    }
    return false;
}

void candidateTypesAndCache() {
    auto config = settings();
    for (auto [biome, kind, elevation, expected] : {std::tuple{8, 0, .12, 0},
                                                    {11, 3, -.2, 1},
                                                    {13, 0, .12, 2},
                                                    {5, 0, .12, 3},
                                                    {2, 3, -.2, 4},
                                                    {10, 0, .12, 5},
                                                    {7, 0, .03, -1},
                                                    {2, 3, -.42, -1}}) {
        LegacyStructureSites sites(config, 11);
        Terrain terrain;
        terrain.sample.biome = biome;
        terrain.sample.kind = kind;
        terrain.sample.e = elevation;
        if (expected == 4)
            terrain.relief = 200;
        auto result = sites.local(320, 320, 0, 0, true, terrain);
        assert(terrain.surfaceCalls == 1 && terrain.baseCalls == 4);
        if (expected < 0)
            assert(result.empty());
        else
            assert(result.size() == 1 && result.front().type == expected && result.front().e == elevation);
    }
    LegacyStructureSites sites(config, 11), independent(config, 11);
    Terrain terrain;
    auto point = [&](int gx) { return sites.local(16 * gx, 320, 0, 0, true, terrain); };
    for (int gx = 20; gx < 532; ++gx)
        assert(point(gx).size() == 1);
    assert(point(20).size() == 1 && terrain.surfaceCalls == 512);
    point(532);
    point(20);
    assert(terrain.surfaceCalls == 514); // Hits do not promote an old entry.
    terrain.sample.desert = 1;
    assert(independent.local(320, 320, 0, 0, true, terrain).empty());
    terrain.sample.desert = 0;
    assert(independent.local(320, 320, 0, 0, true, terrain).empty() && terrain.surfaceCalls == 515);
    assert(point(1).empty() && point(-100).empty() && point(4200).empty() && terrain.surfaceCalls == 515);

    config["structure"].erase("chance");
    assert(point(20).size() == 1);
    assert(throws<J::out_of_range>([&] { point(700); }));
    config["structure"]["chance"] = 1;
    assert(point(700).size() == 1); // An exception does not poison a miss.
}

void occupiedRegion() {
    auto config = settings();
    config["structure"]["grid"] = 32;
    LegacyStructureSites initial(config, 29), sites(config, 29);
    Terrain terrain;
    auto all = initial.local(1024, 1024, 0, 96, true, terrain);
    assert(all.size() == 49);
    assert(std::any_of(all.begin(), all.end() - 1, [](auto const &site) {
        return std::abs(1024 - site.x) < 80 && std::abs(1024 - site.z) < 80;
    }));
    terrain.failX = all.back().x;
    terrain.failZ = all.back().z;
    assert(throws<std::runtime_error>(
        [&] { sites.blocked(1024, 1024, true, true, terrain, Reservations{false}); }));
    terrain.failX = -1;
    int before = terrain.surfaceCalls;
    assert(sites.blocked(1024, 1024, true, true, terrain, Reservations{false}) &&
           terrain.surfaceCalls == before + 1);
    assert(!sites.blocked(1024, 1024, false, false, terrain, Reservations{true}));
    config.erase("structure");
    assert(sites.blocked(1024, 1024, true, false, terrain, Reservations{true}));
    assert(throws<J::out_of_range>(
        [&] { sites.blocked(1024, 1024, false, false, terrain, Reservations{true}); }));
}

void smallTreeCompetition() {
    auto config = settings();
    Terrain terrain;
    struct Noise {
        double fbm(double, double, int) const {
            return 0.;
        }
    } noise;
    struct Foot {
        int x, z;
        double radius;
    } foot{-12, -16, 3.};
    std::vector<Foot const *> giants;
    int groundQueries = 0, giantQueries = 0;
    bool forest = false, soil = true;
    auto forestHabitat = [&](Surface const &) { return forest; };
    auto allowed = [&](Surface const &, int, int) {
        ++groundQueries;
        return soil;
    };
    auto nearby = [&](int, int, int size) {
        assert(size == 1);
        ++giantQueries;
        return giants;
    };
    features::LegacySmallTreeView view{terrain, noise, forestHabitat, allowed, nearby};
    auto select = [&](int x, std::vector<Structure> const &structures) {
        return features::selectLegacySmallTrees(x, 0, 16, structures, 23, config, false, view);
    };
    auto trees = select(-1, {});
    assert(trees.size() == 156 && trees.front().x == -20 && trees.front().z == -16);
    assert(trees.back().x == 28 && trees.back().z == 28 && groundQueries == 156 && giantQueries == 156);
    auto adjacent = select(15, {});
    for (auto const &tree : adjacent) {
        if (tree.x > 28)
            continue;
        auto match = std::find_if(trees.begin(), trees.end(),
                                  [&](auto const &t) { return t.x == tree.x && t.z == tree.z; });
        assert(match != trees.end() && match->h == tree.h && match->radius == tree.radius);
    }
    giants.push_back(&foot);
    auto filtered = select(-1, {});
    assert(filtered.size() < trees.size());
    for (auto const &tree : filtered)
        assert(std::hypot(tree.x - foot.x, tree.z - foot.z) > 8);
    giants.clear();
    giantQueries = 0;
    assert(select(-1, {{0, 0, 1, 0}}).empty() && giantQueries == 0);
    forest = true;
    groundQueries = 0;
    assert(select(-1, {}).empty() && groundQueries == 0);
    forest = false;
    soil = false;
    assert(select(-1, {}).empty() && groundQueries == 156);
    terrain.sample.treeK = 5;
    auto cactus = select(-1, {});
    assert(cactus.size() == 156 && cactus.front().type == 5 && groundQueries == 156);
    terrain.sample.treeD = 0;
    config.erase("treeModels");
    assert(select(-1, {}).empty());
}
}

int main() {
    candidateTypesAndCache();
    occupiedRegion();
    smallTreeCompetition();
    std::cout << "Legacy structure candidates, occupancy, and small-tree selection passed\n";
}
