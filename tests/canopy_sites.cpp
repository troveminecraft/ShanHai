#undef NDEBUG
#include "native/features/CanopySites.h"
#include "native/NativeReservations.h"
#include <cassert>
#include <iostream>

namespace {
using namespace nativegen;
using namespace nativegen::features;

auto values(CanopyTree const &a) {
    return std::tuple{a.x,          a.z,     a.ground, a.height, a.radius, a.biome,    a.door,
                      a.holeHeight, a.phase, a.hollow, a.lamp,   a.heart,  a.doorAngle};
}
Surface forest(int biome = forest_capabilities::Dark, int height = 120) {
    Surface s;
    s.biome = biome;
    s.height = height;
    return s;
}
struct Query {
    Surface sample = forest();
    bool soil = true, vegetation = true, blocked = false, throwSurface = false;
    double ecology = 1;
    int base = 120;
    mutable std::string events;
    std::function<Surface(int, int)> overrideSurface;
    Surface surface(int x, int z) const {
        events += 'S';
        if (throwSurface)
            throw std::runtime_error("surface unavailable");
        return overrideSurface ? overrideSurface(x, z) : sample;
    }
    int baseHeight(int, int) const {
        events += 'B';
        return base;
    }
    bool plantingGround(Surface const &, int, int) const {
        events += 'P';
        return soil;
    }
    bool plantKept(Surface const &, int, int) const {
        events += 'G';
        return vegetation;
    }
    bool structureBlocked(int, int) const {
        events += 'L';
        return blocked;
    }
    double ecologyWeight(Surface const &) const {
        events += 'E';
        return ecology;
    }
};
constexpr CanopyOptions legacy{true, false, 576}, natural{true, true, 576};

void candidateOrderAndBoundaries() {
    Query query;
    CanopySites planner(11);
    auto a = planner.tree(-3, 7, legacy, query);
    assert(a.height >= 40 && a.height <= 50 && a.radius >= 5 && a.radius <= 7);
    assert(query.events == "SPGLEBBBBSSSS");
    query.events.clear();
    assert(values(planner.tree(-3, 7, legacy, query)) == values(a) && query.events.empty());

    for (int veto = 0; veto < 6; ++veto) {
        Query q;
        if (veto == 0)
            q.sample.biome = 1;
        if (veto == 1)
            q.sample.water = q.sample.height;
        if (veto == 2)
            q.soil = false;
        if (veto == 3)
            q.vegetation = false;
        if (veto == 4)
            q.blocked = true;
        if (veto == 5)
            q.ecology = -1;
        CanopySites p(11);
        assert(!p.tree(-3, 7, legacy, q).height);
        std::array expected{"S", "S", "SP", "SPG", "SPGL", "SPGLE"};
        assert(q.events == expected[veto]);
    }
    for (int delta : {-1, 0, 1}) {
        Query q;
        CanopySites p(11);
        auto options = legacy;
        options.height = a.ground + a.height + 67 + delta;
        assert(bool(p.tree(-3, 7, options, q).height) == (delta >= 0));
    }
    // Footprint disagreement and a ten-block slope reject after the anchor.
    for (int failure : {0, 1, 2}) {
        Query q;
        CanopySites p(11);
        q.overrideSurface = [&](int x, int z) {
            auto s = forest();
            if (x == a.x + a.radius + 2 && z == a.z) {
                if (failure == 0)
                    s.biome = forest_capabilities::Pale;
                if (failure == 1)
                    s.kind = 1;
                if (failure == 2)
                    s.height += 10;
            }
            return s;
        };
        assert(!p.tree(-3, 7, legacy, q).height);
        assert(q.events == (failure == 2 ? "SPGLEBBBBSSSS" : "SPGLEBBBBS"));
    }
    Query q;
    CanopySites disabled(11);
    assert(!disabled.tree(0, 0, {false, true, 576}, q).height && q.events.empty());
    NativeReservations empty;
    assert(disabled.local(-32, -32, 16, {false, true, 576}, q, empty).empty() && q.events.empty());
}

void candidateFifoAndRetry() {
    Query q;
    q.sample.biome = 1;
    CanopySites planner(11);
    for (int x = 0; x < 2048; ++x)
        assert(!planner.tree(x, -3, legacy, q).height);
    assert(q.events.size() == 2048);
    q.events.clear();
    planner.tree(0, -3, legacy, q);
    planner.tree(1, -3, legacy, q);
    assert(q.events.empty());
    planner.tree(2048, -3, legacy, q);
    assert(q.events == "S");
    q.events.clear();
    planner.tree(1, -3, legacy, q);
    assert(q.events.empty());
    planner.tree(0, -3, legacy, q);
    assert(q.events == "S");
    planner.tree(1, -3, legacy, q);
    assert(q.events == "SS");
    CanopySites other(11);
    q.events.clear();
    other.tree(2, -3, legacy, q);
    assert(q.events == "S");

    CanopySites retry(11);
    q.throwSurface = true;
    q.events.clear();
    bool threw = false;
    try {
        retry.tree(-5, -3, legacy, q);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw && q.events == "S");
    q.throwSurface = false;
    retry.tree(-5, -3, legacy, q);
    assert(q.events == "SS");
    retry.tree(-5, -3, legacy, q);
    assert(q.events == "SS");
}

void sharedRoofAndFifo() {
    CanopySites planner(11);
    int calls = 0;
    auto flat = [&](int, int) {
        ++calls;
        return 120;
    };
    for (int x : {-65, -64, -63, -33, -32, -31, -1, 0, 1, 31, 32, 33})
        for (int z : {-33, -32, -1, 0, 1, 31, 32, 33})
            assert(std::abs(planner.roof(x, z, flat) - (165. + 2. * std::sin(x / 73. + z / 111.))) < 1.e-12);
    assert(calls < 96 * 4);
    CanopySites fifo(11);
    calls = 0;
    // Separate two-by-two samples exactly fill the 4096-node cache.
    for (int x = 0; x < 1024; ++x)
        fifo.roof(x * 64, 0, flat);
    assert(calls == 4096);
    fifo.roof(0, 0, flat);
    assert(calls == 4096);
    fifo.roof(1024 * 64, 0, flat);
    assert(calls == 4100);
    fifo.roof(64, 0, flat);
    assert(calls == 4100);
    fifo.roof(0, 0, flat);
    assert(calls == 4104);
    fifo.roof(64, 0, flat);
    assert(calls == 4108);
    CanopySites other(11);
    other.roof(64, 0, flat);
    assert(calls == 4112);
}

void naturalSpacingAndRecipes() {
    Query q;
    CanopySites planner(39119), reverse(39119);
    std::vector<CanopyTree> trees;
    int outsideOldWindow = 0;
    for (int z = -16; z < 16; ++z)
        for (int x = -16; x < 16; ++x) {
            auto a = planner.tree(x, z, natural, q);
            if (!a.height)
                continue;
            assert(a.x >= x * 32 && a.x < (x + 1) * 32 && a.z >= z * 32 && a.z < (z + 1) * 32);
            if (a.x - x * 32 < 10 || a.x - x * 32 > 21 || a.z - z * 32 < 10 || a.z - z * 32 > 21)
                ++outsideOldWindow;
            trees.push_back(a);
        }
    assert(trees.size() > 500 && outsideOldWindow > 400);
    for (size_t i = 0; i < trees.size(); ++i)
        for (size_t j = 0; j < i; ++j) {
            auto dx = trees[i].x - trees[j].x, dz = trees[i].z - trees[j].z;
            assert(dx * dx + dz * dz >= 400);
        }
    for (int z = 15; z >= -16; --z)
        for (int x = 15; x >= -16; --x)
            assert(values(reverse.tree(x, z, natural, q)) == values(planner.tree(x, z, natural, q)));
    CanopySites old(39119);
    for (int x = -64; x < 64; ++x) {
        auto a = old.tree(x, -3, legacy, q);
        assert(a.height && a.x - x * 32 >= 10 && a.x - x * 32 <= 21 && a.z + 3 * 32 >= 10 &&
               a.z + 3 * 32 <= 21);
    }
    q.sample.biome = forest_capabilities::Pale;
    CanopySites pale(11);
    int hollow = 0, lamp = 0, heart = 0;
    for (int z = -32; z < 32; ++z)
        for (int x = -32; x < 32; ++x) {
            auto a = pale.tree(x, z, legacy, q);
            assert(a.height && a.biome == forest_capabilities::Pale);
            assert(!a.lamp || a.hollow);
            assert(!a.heart || a.hollow);
            hollow += a.hollow;
            lamp += a.lamp;
            heart += a.heart;
        }
    assert(hollow > 1000 && lamp > 600 && heart > 60);
}

void liveReservations() {
    Query q;
    CanopySites planner(11);
    NativeReservations empty;
    auto initial = planner.local(-64, -64, 128, natural, q, empty);
    assert(initial.size() > 10);
    auto selected = initial[initial.size() / 2];
    int reach = int(std::ceil(selected.radius * 1.5));
    for (bool indexed : {false, true}) {
        std::vector<std::array<int, 4>> areas{
            {selected.x + reach, selected.z, selected.x + reach, selected.z}};
        if (indexed)
            for (int k = 0; k < 9; ++k)
                areas.push_back({10000 + k, 10000, 10000 + k, 10000});
        NativeReservations reserved(areas);
        q.events.clear();
        auto vetoed = planner.local(-64, -64, 128, natural, q, reserved);
        assert(q.events.empty());
        assert(std::none_of(vetoed.begin(), vetoed.end(),
                            [&](auto const &a) { return values(a) == values(selected); }));
        auto restored = planner.local(-64, -64, 128, natural, q, empty);
        assert(restored.size() == initial.size() && q.events.empty());
        for (size_t k = 0; k < initial.size(); ++k)
            assert(values(initial[k]) == values(restored[k]));
    }
    struct CountReservations {
        mutable int calls = 0;
        bool intersects(int, int, int) const {
            ++calls;
            return false;
        }
    } calls;
    Query bad;
    bad.sample.biome = 1;
    CanopySites rejected(11);
    assert(rejected.local(0, 0, 16, legacy, bad, calls).empty() && calls.calls == 9);
}

void explicitTerrainView() {
    struct Terrain {
        int surfaces = 0, materials = 0, bases = 0, ecology = 0;
        Surface sample = forest();
        Surface surface(int, int, bool rock) {
            assert(!rock);
            ++surfaces;
            return sample;
        }
        Surface base(int, int) {
            ++bases;
            return sample;
        }
        void surfaceRock(Surface &s, int, int) {
            s.rock = 0;
        }
        int material(Surface const &, int, int, int) {
            ++materials;
            return 4;
        }
        double ecologyTreeWeight(Surface const &) {
            ++ecology;
            return 1;
        }
    } terrain;
    TreeGround ground;
    int vetoCalls = 0;
    auto legacyVeto = [&](int, int) {
        ++vetoCalls;
        return false;
    };
    CanopyTerrainView view(terrain, ground, TreeGroundOptions{11, true, true, true}, legacyVeto);
    CanopySites planner(11);
    auto a = planner.tree(-3, 7, legacy, view);
    assert(a.height && terrain.surfaces == 5 && terrain.materials == 1 && terrain.bases == 4);
    assert(terrain.ecology == 1 && vetoCalls == 1);
    auto s = forest();
    assert(forestLandHabitat(s));
    s.cliffLow = 1;
    assert(!forestLandHabitat(s));
    s = forest();
    s.glacierVegetation = 0;
    assert(!glacierVegetationKept(s, -3, 7, 11));
    s.glacierVegetation = 1;
    assert(glacierVegetationKept(s, -3, 7, 11));
}
}

int main() {
    candidateOrderAndBoundaries();
    candidateFifoAndRetry();
    sharedRoofAndFifo();
    naturalSpacingAndRecipes();
    liveReservations();
    explicitTerrainView();
    std::cout
        << "PASS canopy sites: signed anchors, natural exclusion, ordered queries, live reservations, 2048/4096 FIFO, retry and worker isolation\n";
}
