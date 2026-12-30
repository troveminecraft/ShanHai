#undef NDEBUG
#include "native/features/SpecialForestSites.h"
#include <cassert>
#include <iostream>
#include <tuple>

namespace {
using namespace nativegen;
using namespace nativegen::features;
constexpr SpecialForestOptions oldForest{true, false, false, false, true, 576};
constexpr SpecialForestOptions basinForest{true, true, true, true, true, 576};

auto values(ForestTree const &a) {
    return std::tuple{a.x,          a.z,         a.ground,       a.height,     a.biome, a.width,
                      a.stemBottom, a.leafColor, a.fallenLength, a.fallenAxis, a.feet,  a.rootFeet,
                      a.angle,      a.crown,     a.heart,        a.exceptional};
}
Surface land(int biome = forest_capabilities::Dark, int height = 140) {
    Surface s;
    s.biome = biome;
    s.height = height;
    s.H = .7;
    return s;
}
Surface mangrove(bool basin) {
    auto s = land(forest_capabilities::Mangrove, 98);
    s.seaLevel = 100;
    s.water = 100;
    if (basin) {
        s.closedBasin = true;
        s.basinWeight = .9;
        s.basinWater = s.water;
    }
    return s;
}
struct Query {
    Surface sample = land();
    bool basin = true, soil = true, vegetation = true, blocked = false, rootRock = false,
         throwSurface = false;
    int materialBlock = 85;
    double ecology = 1, stand = 0;
    ForestCherryExclusion grove{false, 0, 0, 0};
    mutable std::string events;
    std::function<Surface(int, int, bool)> overrideSurface;
    Surface surface(int x, int z, bool rock = false) const {
        events += rock ? 'R' : 'S';
        if (throwSurface)
            throw std::runtime_error("surface unavailable");
        auto s = overrideSurface ? overrideSurface(x, z, rock) : sample;
        if (rock && rootRock)
            s.rock = 1;
        return s;
    }
    bool mangroveBasinAt(int, int) const {
        events += 'A';
        return basin;
    }
    bool plantingGround(Surface const &, int, int) const {
        events += 'P';
        return soil;
    }
    bool plantKept(Surface const &, int, int) const {
        events += 'G';
        return vegetation;
    }
    double ecologyWeight(Surface const &) const {
        events += 'E';
        return ecology;
    }
    bool structureBlocked(int, int) const {
        events += 'L';
        return blocked;
    }
    ForestCherryExclusion centralCherryGrove(int, int) const {
        events += 'C';
        return grove;
    }
    int material(Surface const &, int, int, int) const {
        events += 'M';
        return materialBlock;
    }
    double forestNoise(double, double) const {
        events += 'F';
        return stand;
    }
};
struct Site {
    int gx, gz;
    ForestTree tree;
};
Site findTree(Query query, SpecialForestOptions options, bool dense = false, bool fallen = false) {
    SpecialForestSites planner(11);
    for (int z = -16; z < 16; ++z)
        for (int x = -16; x < 16; ++x) {
            auto a = planner.candidate(x, z, dense, options, query);
            if (a.height && (!fallen || a.fallenLength))
                return {x, z, a};
        }
    assert(false);
    return {};
}
ForestTree single(Site const &site, Query const &query, SpecialForestOptions options, bool dense = false) {
    SpecialForestSites planner(11);
    return planner.candidate(site.gx, site.gz, dense, options, query);
}

void landOrderAndRecipeSwitches() {
    Query q;
    auto site = findTree(q, oldForest);
    auto tree = single(site, q, oldForest);
    assert(values(tree) == values(site.tree));
    assert(q.events == "SGPELSPSPSPSPSPSPSPSP");
    auto off = oldForest;
    off.enabled = false;
    q.events.clear();
    assert(values(single(site, q, off)) == values(tree) && !q.events.empty());
    for (int veto = 0; veto < 5; ++veto) {
        Query reject;
        if (veto == 0)
            reject.sample.water = reject.sample.height;
        if (veto == 1)
            reject.vegetation = false;
        if (veto == 2)
            reject.soil = false;
        if (veto == 3)
            reject.ecology = 0;
        if (veto == 4)
            reject.blocked = true;
        auto a = single(site, reject, oldForest);
        assert(!a.height && a.x == tree.x && a.z == tree.z);
        std::array expected{"S", "SG", "SGP", "SGPE", "SGPEL"};
        assert(reject.events == expected[veto]);
    }
    auto canopy = oldForest;
    canopy.canopy = true;
    q.events.clear();
    assert(!single(site, q, canopy).height && q.events == "SGPEL");
    for (int biome : {forest_capabilities::Dark, forest_capabilities::Pale, forest_capabilities::Cherry,
                      forest_capabilities::Dappled}) {
        Query biomeQuery;
        biomeQuery.sample = land(biome);
        auto a = findTree(biomeQuery, oldForest).tree;
        assert(a.width ==
               ((biome == forest_capabilities::Cherry || biome == forest_capabilities::Dappled) ? 1 : 2));
    }
    Query cherry;
    cherry.sample = land(forest_capabilities::Cherry);
    auto c = findTree(cherry, oldForest);
    auto branch = oldForest;
    branch.branchingCherry = true;
    auto raised = single(c, cherry, branch);
    assert(raised.height >= c.tree.height + 7 && raised.height <= c.tree.height + 10);
    branch.canopy = true;
    cherry.grove = {true, c.tree.x, c.tree.z, 15};
    cherry.events.clear();
    assert(!single(c, cherry, branch).height && cherry.events == "SGPELC");
    cherry.grove.x += 29;
    assert(single(c, cherry, branch).height); // Exact exclusion boundary is open.
    Query ceiling;
    auto capped = oldForest;
    capped.height = tree.ground + 68 + 10;
    assert(single(site, ceiling, capped).height == 10);
    capped.height -= 1;
    assert(!single(site, ceiling, capped).height);
}

void mangroveRootsAndHabitats() {
    for (bool dense : {false, true}) {
        Query q;
        q.sample = mangrove(dense);
        auto options = dense ? basinForest : oldForest;
        auto site = findTree(q, options, dense);
        q.events.clear();
        auto a = single(site, q, options, dense);
        assert(q.events == (dense ? "ASGELRMRMRMRM" : "SGELRMRMRMRM"));
        assert(a.width == 1 && a.stemBottom == (dense ? 102 : 103) && a.height >= (dense ? 13 : 14) &&
               a.height <= (dense ? 20 : 21));
        for (auto foot : a.rootFeet)
            assert(foot[1] == 98);
        q.rootRock = true;
        q.events.clear();
        assert(!single(site, q, options, dense).height);
        assert(q.events == (dense ? "ASGELR" : "SGELR"));
        q.rootRock = false;
        for (int block : {0, 1, 2, 3, 4, 5, 8, 20, 42, 85}) {
            q.materialBlock = block;
            bool allowed =
                block == 3 || block == 4 || block == 5 || block == 20 || block == 42 || block == 85;
            assert(bool(single(site, q, options, dense).height) == allowed);
        }
        q.materialBlock = 85;
        auto mismatch = options;
        mismatch.basinMangroves = !dense;
        q.events.clear();
        assert(!single(site, q, mismatch, dense).height && q.events == (dense ? "AS" : "S"));
        if (dense) {
            q.basin = false;
            q.events.clear();
            auto rejected = single(site, q, options, true);
            assert(!rejected.height && rejected.x == a.x && rejected.z == a.z && q.events == "A");
        }
    }
    auto s = mangrove(true);
    assert(specialForestHabitat(s, true));
    s.basinWeight = .75;
    assert(!specialForestHabitat(s, true));
    s = mangrove(true);
    s.water = s.basinWater = s.height + 6;
    assert(specialForestHabitat(s, true));
    ++s.water;
    ++s.basinWater;
    assert(!specialForestHabitat(s, true));
    s = mangrove(false);
    s.height = 96;
    assert(specialForestHabitat(s, false));
    --s.height;
    assert(!specialForestHabitat(s, false));
}

void dappledStandsAndFallenSupport() {
    Query q;
    q.sample = land(forest_capabilities::Dappled);
    auto site = findTree(q, oldForest, false, true);
    auto options = oldForest;
    options.dappled = false;
    assert(!single(site, q, options).height);
    options.dappled = true;
    for (double stand : {-.11, -.1, 0., .12, .13}) {
        q.stand = stand;
        auto a = single(site, q, options);
        assert(a.leafColor == (stand < -.1 ? 0 : stand > .12 ? 2 : 1));
        assert(a.height == 2 && a.fallenLength >= 6 && a.fallenLength <= 9);
    }
    auto fallen = site.tree;
    q.overrideSurface = [&](int x, int z, bool) {
        auto s = q.sample;
        if (x == fallen.x + (fallen.fallenAxis == 0 ? fallen.fallenLength - 1 : 0) &&
            z == fallen.z + (fallen.fallenAxis == 1 ? fallen.fallenLength - 1 : 0))
            ++s.height;
        return s;
    };
    auto standing = single(site, q, options);
    assert(standing.height >= 15 && !standing.fallenLength);
}

void independentFifosAndRetry() {
    Query q;
    q.sample.biome = 1;
    std::vector<int> keys;
    for (int x = -5000; keys.size() < 2049; ++x)
        if (hash01(x, -3, 11 ^ 88103) < .5)
            keys.push_back(x);
    SpecialForestSites planner(11);
    for (int x : keys) {
        planner.candidate(x, -3, true, basinForest, q);
    }
    for (size_t i = 0; i < 2048; ++i)
        planner.candidate(keys[i], -3, false, oldForest, q);
    q.events.clear();
    planner.candidate(keys[0], -3, false, oldForest, q);
    assert(q.events.empty());
    planner.candidate(keys[2048], -3, false, oldForest, q);
    assert(q.events == "S");
    q.events.clear();
    planner.candidate(keys[1], -3, false, oldForest, q);
    assert(q.events.empty());
    planner.candidate(keys[0], -3, false, oldForest, q);
    assert(q.events == "S");
    planner.candidate(keys[1], -3, false, oldForest, q);
    assert(q.events == "SS");
    q.events.clear();
    planner.candidate(keys[1], -3, true, basinForest, q);
    assert(q.events.empty());
    planner.candidate(keys[0], -3, true, basinForest, q);
    assert(q.events == "AS");
    q.events.clear();
    SpecialForestSites other(11);
    other.candidate(keys[2], -3, false, oldForest, q);
    assert(q.events == "S");
    SpecialForestSites retry(11);
    q.throwSurface = true;
    q.events.clear();
    bool threw = false;
    try {
        retry.candidate(keys[2], -3, false, oldForest, q);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw && q.events == "S");
    q.throwSurface = false;
    retry.candidate(keys[2], -3, false, oldForest, q);
    assert(q.events == "SS");
    retry.candidate(keys[2], -3, false, oldForest, q);
    assert(q.events == "SS");
}

void terrainViewPreservesSampling() {
    struct Terrain {
        int thin = 0, rock = 0, materialCalls = 0;
        Surface sample = mangrove(true);
        Surface surface(int, int, bool resolve = true) {
            ++(resolve ? rock : thin);
            return sample;
        }
        int material(Surface const &, int, int, int) {
            ++materialCalls;
            return 85;
        }
        void surfaceRock(Surface &, int, int) {}
        bool mangroveBasinAt(int, int) {
            return true;
        }
        bool mangroveBasinArea(int, int, int) {
            return true;
        }
        ForestCherryExclusion centralCherryGrove(int, int) {
            return {false, 0, 0, 0};
        }
        double ecologyTreeWeight(Surface const &) {
            return 1.;
        }
    } terrain;
    Query seedQuery;
    seedQuery.sample = terrain.sample;
    auto site = findTree(seedQuery, basinForest, true);
    TreeGround ground;
    Perlin noise(seedHash(11, 41));
    int blockedCalls = 0;
    auto blocked = [&](int, int) {
        ++blockedCalls;
        return false;
    };
    SpecialForestTerrainView view(terrain, ground, TreeGroundOptions{11, true, true, true}, noise, blocked);
    SpecialForestSites planner(11);
    auto tree = planner.candidate(site.gx, site.gz, true, basinForest, view);
    assert(tree.height && terrain.thin == 1 && terrain.rock == 4 && terrain.materialCalls == 4 &&
           blockedCalls == 1);
    assert(view.mangroveBasinArea(0, 0, 16));
    assert(view.forestNoise(1.25, -.75) == noise.at(1.25, -.75));
}
}

int main() {
    landOrderAndRecipeSwitches();
    mangroveRootsAndHabitats();
    dappledStandsAndFallenSupport();
    independentFifosAndRetry();
    terrainViewPreservesSampling();
    std::cout
        << "PASS special forest sites: legacy gates, root rock/material checks, cherry exclusion, dappled support, independent 2048 FIFOs, retry and view\n";
}
