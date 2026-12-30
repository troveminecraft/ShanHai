#undef NDEBUG
#include "native/features/GiantSites.h"
#include "native/features/GiantModels.h"
#include "native/features/GiantUnderstory.h"
#include "native/features/GiantView.h"
#include "native/NativeReservations.h"
#include <cassert>
#include <iostream>
#include <tuple>

namespace nativegen::features {
struct GiantForestBoundaryTest {
    static size_t bytes(GiantModels const &models) {
        return models.scratch.size();
    }
    static auto data(GiantModels const &models) {
        return models.scratch.data();
    }
};
}

namespace giant_test {
using namespace nativegen;
using namespace nativegen::features;
struct Call {
    char kind;
    int x, y, z;
    double a = 0, b = 0;
    bool operator==(Call const &) const = default;
};
struct Terrain {
    std::vector<Call> &trace;
    uint32_t seed;
    int mode = 0, ground = 112;
    bool fail = false, blocked = false;
    Surface value(int x, int z, bool) const {
        Surface s;
        s.height = ground + (mode == 1 ? roundJS(std::sin(x / 19.) + std::cos(z / 27.)) : 0);
        s.biome = 7;
        s.giant = 1;
        if (mode == 2) {
            double v = hash01(x, z, seed ^ 17);
            if (v < .025)
                s.river = 1, s.water = s.height + 2;
            else if (v < .05)
                s.cliffLow = s.height - 20;
            else if (v < .08)
                s.kind = 1;
            s.glacierVegetation = hash01(x, z, seed ^ 23) < .25 ? .65 : 1.;
            if (v > .91)
                s.iceHabitat = .08;
        }
        if (mode == 3)
            s.giant = 0;
        if (mode == 4 && x % 17 == 0)
            s.river = 1, s.water = s.height + 2;
        return s;
    }
    Surface surface(int x, int z, bool rock = true) {
        trace.push_back({'S', x, int(rock), z});
        if (fail)
            throw std::runtime_error("surface unavailable");
        return value(x, z, rock);
    }
    double giantWeight(int x, int z, Surface const &s) const {
        trace.push_back({'G', x, s.height, z});
        return s.giant;
    }
    int material(Surface const &, int x, int y, int z) {
        trace.push_back({'M', x, y, z});
        return mode == 2 && hash01(x, z, seed ^ 25) < .025 ? 2 : 4;
    }
    void surfaceRock(Surface &s, int x, int z) {
        trace.push_back({'K', x, s.height, z});
        s.rock = mode == 2 && hash01(x, z, seed ^ 26) < .02;
    }
    bool legacyBlocked(int x, int z) {
        trace.push_back({'L', x, 0, z});
        return blocked || (mode == 2 && hash01(x, z, seed ^ 27) < .025);
    }
};
struct Noise {
    std::vector<Call> &trace;
    Perlin noise;
    Noise(std::vector<Call> &trace, uint32_t seed) : trace(trace), noise(seed) {}
    double at(double x, double z) const {
        trace.push_back({'U', 0, 0, 0, x, z});
        return noise.at(x, z);
    }
};
struct Reservations {
    std::vector<Call> &trace;
    NativeReservations value;
    bool contains(int x, int z) const {
        trace.push_back({'R', x, 0, z});
        return value.contains(x, z);
    }
};
J recipe() {
    return J{{"outerRadius", 180},   {"centerX", -32768}, {"centerZ", -32768}, {"grid", 64},
             {"layoutAttempts", 64}, {"radiusMin", 1.75}, {"radiusMax", 2.75}, {"minGap", 12},
             {"minHeight", 90},      {"maxHeight", 120},  {"chance", 1},       {"maxGroundRange", 8}};
}
struct Fixture {
    std::vector<Call> trace;
    Terrain terrain;
    Noise noise;
    Reservations reservations{trace, NativeReservations{}};
    TreeGround ground;
    TreeGroundOptions soil;
    GiantSites sites;
    GiantModels models;
    J q = recipe();
    int height, recipeReads = 0;
    explicit Fixture(uint32_t seed = 11, int height = 576)
        : terrain{trace, seed}, noise(trace, seedHash(seed, 809)), soil{seed, true, true, true}, sites(seed),
          models(seed, height), height(height) {}
    template <class Operation> decltype(auto) query(Operation &&operation) {
        auto blocked = [&](int x, int z) { return terrain.legacyBlocked(x, z); };
        GiantSiteView view{terrain, ground, soil, reservations, blocked};
        return operation(view);
    }
    auto candidate(GiantSite const &site) {
        auto config = [&]() -> J const & {
            ++recipeReads;
            return q;
        };
        return query([&](auto const &view) { return sites.candidate(site, height, config, view); });
    }
    auto local(int x, int z, int size) {
        auto config = [&]() -> J const & {
            ++recipeReads;
            return q;
        };
        return query([&](auto const &view) { return sites.local(x, z, size, height, config, view); });
    }
    void model(Giant &tree) {
        models.build(tree, GiantSurfaceView{terrain});
    }
    std::array<Surface, 256> surfaces(int x, int z) const {
        std::array<Surface, 256> out;
        for (int i = 0; i < 256; ++i)
            out[i] = terrain.value(x + i % 16, z + i / 16, false);
        return out;
    }
    std::vector<uint16_t> raw(std::array<Surface, 256> const &surfaces) const {
        std::vector<uint16_t> blocks(256 * height);
        for (int i = 0; i < 256; ++i)
            blocks[i * height + surfaces[i].height + 64] = 4;
        return blocks;
    }
    void draw(int x, int z, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
              std::vector<Structure> const &structures, std::vector<std::shared_ptr<Giant>> const &trees) {
        drawGiantUnderstory(x, z, height, terrain.seed, raw, surfaces, structures, trees,
                            GiantUnderstoryView{terrain, noise});
    }
};

auto siteValues(GiantSite const &a) {
    return std::tuple{a.id, a.x, a.z, a.radius};
}
auto values(Giant const &a) {
    return std::tuple{a.id,    a.x,      a.z,      a.base,  a.h,    a.extent,      a.footLo,    a.footHi,
                      a.shape, a.voxels, a.radius, a.angle, a.lean, a.crownRadius, a.crownBase, a.aspect};
}
bool same(Giant const &a, Giant const &b) {
    if (values(a) != values(b) || a.tiers.size() != b.tiers.size() || a.limbs.size() != b.limbs.size() ||
        a.runs.size() != b.runs.size())
        return false;
    for (size_t i = 0; i < a.tiers.size(); ++i) {
        auto const &x = a.tiers[i];
        auto const &y = b.tiers[i];
        if (std::tie(x.base, x.top, x.radius, x.dx, x.dz, x.phase) !=
            std::tie(y.base, y.top, y.radius, y.dx, y.dz, y.phase))
            return false;
    }
    for (size_t i = 0; i < a.limbs.size(); ++i) {
        auto const &x = a.limbs[i];
        auto const &y = b.limbs[i];
        if (std::tie(x.angle, x.base, x.reach, x.rise, x.bare) !=
            std::tie(y.angle, y.base, y.reach, y.rise, y.bare))
            return false;
    }
    for (size_t i = 0; i < a.runs.size(); ++i) {
        auto const &x = a.runs[i];
        auto const &y = b.runs[i];
        if (std::tie(x.x, x.z, x.lo, x.n, x.color) != std::tie(y.x, y.z, y.lo, y.n, y.color))
            return false;
    }
    return true;
}

void layoutCloneAndLazyAllocation() {
    for (int height : {384, 576}) {
        Fixture source(11, height), copy(11, height);
        assert(GiantForestBoundaryTest::bytes(source.models) == 0 && source.recipeReads == 0);
        assert(source.sites.orderedSites().empty());
        source.sites.plan(source.q);
        auto layout = source.sites.orderedSites();
        assert(layout.size() > 20);
        assert(std::is_sorted(layout.begin(), layout.end(),
                              [](auto const &a, auto const &b) { return a.id < b.id; }));
        assert(std::any_of(layout.begin(), layout.end(), [](auto const &s) { return s.x < 0 && s.z < 0; }));
        copy.sites.copyLayoutFrom(source.sites);
        auto cloned = copy.sites.orderedSites();
        assert(cloned.size() == layout.size());
        for (size_t i = 0; i < layout.size(); ++i)
            assert(siteValues(layout[i]) == siteValues(cloned[i]));
        auto tree = source.candidate(layout.front());
        assert(tree && tree->runs.empty());
        auto local = source.local(tree->x - 16, tree->z - 16, 32);
        assert(!local.empty());
        assert(GiantForestBoundaryTest::bytes(source.models) == 0); // footprints only
        source.model(*tree);
        assert(!tree->runs.empty() && tree->voxels > 0);
        assert(GiantForestBoundaryTest::bytes(source.models) == size_t(57 * 57 * height));
        auto storage = GiantForestBoundaryTest::data(source.models);
        auto snapshot = *tree;
        source.trace.clear();
        source.model(*tree);
        assert(source.trace.empty() && same(*tree, snapshot));
        assert(GiantForestBoundaryTest::data(source.models) == storage);
        auto independently = copy.candidate(layout.front());
        assert(independently && independently != tree && independently->runs.empty());
        assert(GiantForestBoundaryTest::bytes(copy.models) == 0);
        // An already materialized borrowed model also needs no local scratch.
        copy.model(*tree);
        assert(GiantForestBoundaryTest::bytes(copy.models) == 0);
        auto next = source.candidate(layout[1]);
        assert(next);
        source.model(*next);
        assert(!next->runs.empty());
        assert(GiantForestBoundaryTest::data(source.models) == storage);
        copy.reservations.value = NativeReservations({{tree->x, tree->z, tree->x, tree->z}});
        copy.sites.copyLayoutFrom(source.sites);
        assert(!copy.candidate(layout.front()));
        assert(source.candidate(layout.front()) == tree); // no source cache copied/cleared
    }
}

void candidateFifoAndHistoricalReservations() {
    Fixture f;
    GiantSite site{17, -25, -73, 2.5};
    auto tree = f.candidate(site);
    assert(tree);
    assert(f.trace.size() > 5 && f.trace[0].kind == 'S' && f.trace[0].y == 0 && f.trace[1].kind == 'G');
    assert(f.trace[2].kind == 'R' && f.trace[3].kind == 'L' && f.trace[4].kind == 'S' &&
           f.trace[5].kind == 'R');
    assert(std::none_of(f.trace.begin(), f.trace.end(), [](auto c) { return c.kind == 'S' && c.y != 0; }));
    f.trace.clear();
    int reads = f.recipeReads;
    f.reservations.value = NativeReservations({{-25, -73, -25, -73}});
    tree->voxels = 9;
    assert(f.candidate(site) == tree && f.trace.empty() && f.recipeReads == reads);
    Fixture rejected;
    rejected.reservations.value = NativeReservations({{-25, -73, -25, -73}});
    assert(!rejected.candidate(site) && rejected.trace.back().kind == 'R');
    rejected.trace.clear();
    rejected.reservations.value = NativeReservations{};
    assert(!rejected.candidate(site) && rejected.trace.empty());
    // Null entries consume FIFO capacity and hits do not refresh insertion order.
    for (int i = 0; i < 127; ++i) {
        auto a = site;
        a.id = 1000 + i;
        rejected.terrain.mode = 3;
        assert(!rejected.candidate(a));
    }
    rejected.trace.clear();
    assert(!rejected.candidate(site) && rejected.trace.empty());
    auto a = site;
    a.id = 2000;
    assert(!rejected.candidate(a));
    rejected.trace.clear();
    rejected.terrain.mode = 0;
    assert(rejected.candidate(site) && !rejected.trace.empty());
    // Footprint native reservations are checked once while constructing a candidate.
    Fixture footprint;
    footprint.reservations.value = NativeReservations({{-26, -73, -26, -73}});
    assert(!footprint.candidate(site));
    assert(footprint.trace.back().kind == 'R');
    // Recipe fields irrelevant to layout/cached candidates are not decoded early.
    Fixture lazy;
    lazy.q.erase("chance");
    lazy.sites.plan(lazy.q);
    assert(lazy.recipeReads == 0);
    bool threw = false;
    try {
        lazy.candidate(site);
    } catch (J::exception const &) {
        threw = true;
    }
    assert(threw);
    lazy.q["chance"] = 1;
    auto ready = lazy.candidate(site);
    assert(ready);
    lazy.q = J::object();
    lazy.trace.clear();
    assert(lazy.candidate(site) == ready && lazy.trace.empty());
}

void modelBoundsShapesAndFailures() {
    for (int height : {384, 576}) {
        Fixture firstFailure(23, height);
        auto first = firstFailure.candidate({100, -21, -33, 2.25});
        assert(first);
        assert(GiantForestBoundaryTest::bytes(firstFailure.models) == 0);
        firstFailure.terrain.fail = true;
        bool initiallyThrew = false;
        try {
            firstFailure.model(*first);
        } catch (std::runtime_error const &) {
            initiallyThrew = true;
        }
        assert(initiallyThrew && first->runs.empty() && first->voxels == 0);
        assert(GiantForestBoundaryTest::bytes(firstFailure.models) == size_t(57 * 57 * height));
        auto initialStorage = GiantForestBoundaryTest::data(firstFailure.models);
        firstFailure.terrain.fail = false;
        firstFailure.model(*first);
        assert(!first->runs.empty());
        assert(GiantForestBoundaryTest::data(firstFailure.models) == initialStorage);
        Fixture f(23, height);
        f.terrain.mode = 1;
        std::array<bool, 4> shape{};
        for (int id = 0;
             id < 64 && !std::all_of(shape.begin(), shape.end(), [](bool v) { return v; }); ++id) {
            auto tree = f.candidate({id, -65 - id * 2, -97, 2.25});
            assert(tree);
            if (shape[tree->shape])
                continue;
            shape[tree->shape] = true;
            f.model(*tree);
            assert(!tree->runs.empty());
            int voxels = 0;
            std::tuple<int, int, int> previous{-100, -100, -100};
            for (auto r : tree->runs) {
                assert(std::abs(r.x) < 28 && std::abs(r.z) < 28 && r.lo >= -60 &&
                       r.lo + r.n - 1 <= height - 65);
                auto key = std::tuple{int(r.z), int(r.x), int(r.lo)};
                assert(previous < key);
                previous = key;
                voxels += r.n;
            }
            assert(voxels == tree->voxels);
        }
        assert(std::all_of(shape.begin(), shape.end(), [](bool v) { return v; }));
        auto failure = f.candidate({100, -21, -33, 2.25});
        assert(failure);
        auto intact = *failure;
        f.terrain.fail = true;
        bool threw = false;
        try {
            f.model(*failure);
        } catch (std::runtime_error const &) {
            threw = true;
        }
        assert(threw && failure->runs.empty() && failure->voxels == 0);
        auto storage = GiantForestBoundaryTest::data(f.models);
        f.terrain.fail = false;
        f.model(*failure);
        assert(!failure->runs.empty());
        assert(GiantForestBoundaryTest::data(f.models) == storage);
        auto geometry = intact;
        geometry.limbs.front().reach = 100;
        threw = false;
        try {
            f.model(geometry);
        } catch (std::runtime_error const &error) {
            threw = std::string(error.what()) == "Giant geometry exceeds query halo";
        }
        assert(threw && geometry.runs.empty() && geometry.voxels == 0);
        geometry.limbs = intact.limbs;
        f.model(geometry);
        assert(same(geometry, *failure));
        auto budget = intact;
        budget.voxels = 60001;
        threw = false;
        try {
            f.model(budget);
        } catch (std::runtime_error const &error) {
            threw = std::string(error.what()) == "Native giant budget exceeded";
        }
        assert(threw && !budget.runs.empty() && budget.voxels > 60001);
        auto saved = budget;
        f.trace.clear();
        f.model(budget);
        assert(f.trace.empty() && same(saved, budget));
        Fixture blank(23, height);
        blank.model(budget);
        assert(GiantForestBoundaryTest::bytes(blank.models) == 0 && blank.trace.empty());
    }
}

void understoryEligibilityAndExclusions() {
    Fixture f;
    int x = -48, z = -64;
    auto surfaces = f.surfaces(x, z);
    auto raw = f.raw(surfaces), before = raw;
    auto absent = surfaces;
    for (auto &s : absent)
        s.giant = 0;
    f.draw(x, z, raw, absent, {}, {});
    assert(raw == before && f.trace.empty());
    f.draw(x, z, raw, surfaces, {{x + 8, z + 8, 0, 0}}, {});
    assert(raw == before);
    f.trace.clear();
    f.draw(x, z, raw, surfaces, {}, {});
    assert(raw != before);
    assert(std::none_of(f.trace.begin(), f.trace.end(),
                        [](auto c) { return c.kind == 'R' || (c.kind == 'S' && c.y != 0); }));
    for (int i = 0; i < 256; ++i)
        assert(raw[i * f.height + surfaces[i].height + 64] == 4);
    // Existing floor occupants and non-soil remain untouched.
    auto occupied = before;
    for (int i = 0; i < 256; ++i)
        occupied[i * f.height + surfaces[i].height + 65] = 5;
    auto saved = occupied;
    f.draw(x, z, occupied, surfaces, {}, {});
    assert(occupied == saved);
    auto wet = before;
    for (int i = 0; i < 256; ++i)
        wet[i * f.height + surfaces[i].height + 64] = 6;
    saved = wet;
    f.draw(x, z, wet, surfaces, {}, {});
    assert(wet == saved);
    auto giant = std::make_shared<Giant>();
    giant->x = x + 8;
    giant->z = z + 8;
    giant->radius = 30;
    saved = before;
    f.draw(x, z, saved, surfaces, {}, {giant});
    assert(saved == before);
}
}

#ifndef GIANT_FOREST_BOUNDARIES_EMBED
int main() {
    giant_test::layoutCloneAndLazyAllocation();
    giant_test::candidateFifoAndHistoricalReservations();
    giant_test::modelBoundsShapesAndFailures();
    giant_test::understoryEligibilityAndExclusions();
    std::cout << "giant forest boundaries passed\n";
}
#endif
