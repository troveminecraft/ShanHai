#undef NDEBUG
#include "native/features/BirchWriter.h"
#include "native/NativeReservations.h"
#include <cassert>
#include <iostream>
#include <tuple>

namespace birch_test {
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
    uint32_t seed = 11;
    int mode = 0, ground = 140;
    bool fail = false;
    int elevation(int x, int z) const {
        return ground + (mode == 1 ? roundJS(2 * std::sin(x / 29.) + std::cos(z / 37.)) : 0);
    }
    Surface value(int x, int z, bool rock) const {
        Surface s;
        s.height = elevation(x, z);
        s.biome = mode == 3 ? 1 : 23;
        if (mode == 2) {
            double q = hash01(x, z, seed ^ 17);
            if (q < .02)
                s.biome = 1;
            else if (q < .04)
                s.water = s.height + 1;
            else if (q < .06)
                s.kind = 1;
            else if (q < .08)
                s.cliffLow = s.height - 20;
            else if (q < .1)
                s.fluvialType = 1;
            if (rock && hash01(x, z, seed ^ 19) < .08)
                s.rock = 1;
            s.glacierVegetation = hash01(x, z, seed ^ 23) < .3 ? .6 : 1.;
        }
        return s;
    }
    Surface surface(int x, int z, bool rock = true) {
        trace.push_back({'S', x, int(rock), z});
        if (fail)
            throw std::runtime_error("surface");
        return value(x, z, rock);
    }
    Surface base(int x, int z) {
        trace.push_back({'B', x, 0, z});
        auto s = Surface{};
        s.height = elevation(x, z);
        return s;
    }
    double ecologyHeight(Surface const &s) const {
        trace.push_back({'H', s.biome, s.height, 0});
        return double(s.height - ground + 140);
    }
    double ecologyTreeWeight(Surface const &s) const {
        trace.push_back({'E', s.biome, s.height, 0});
        return mode == 2 ? .8 : 1.;
    }
    void surfaceRock(Surface &s, int x, int z) {
        trace.push_back({'K', x, s.height, z});
        s.rock = 0;
    }
    int material(Surface const &, int x, int y, int z) {
        trace.push_back({'M', x, y, z});
        return mode == 2 && hash01(x, z, seed ^ 25) < .08 ? 2 : 4;
    }
    double interior(int x, int z) {
        trace.push_back({'I', x, 3, z});
        return mode == 2 ? .65 : 1.;
    }
    bool legacyBlocked(int x, int z) {
        trace.push_back({'L', x, 0, z});
        return mode == 2 && hash01(x, z, seed ^ 27) < .05;
    }
};
struct Noise {
    std::vector<Call> &trace;
    char kind;
    Perlin noise;
    Noise(std::vector<Call> &trace, char kind, uint32_t seed) : trace(trace), kind(kind), noise(seed) {}
    double at(double x, double z) const {
        trace.push_back({kind, 0, 0, 0, x, z});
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
struct Fixture {
    std::vector<Call> trace;
    Terrain terrain{trace};
    Noise forest{trace, 'F', seedHash(11, 41)}, understory{trace, 'U', seedHash(11, 809)};
    Reservations reservations{trace, NativeReservations{}};
    TreeGround soil;
    TreeGroundOptions soilOptions{11, true, true, true};
    BirchSites sites{11};
    BirchModels models{11};
    explicit Fixture(uint32_t seed = 11)
        : terrain{trace, seed}, forest{trace, 'F', seedHash(seed, 41)},
          understory{trace, 'U', seedHash(seed, 809)}, soilOptions{seed, true, true, true}, sites(seed),
          models(seed) {}
    template <class Operation> decltype(auto) query(Operation &&operation) {
        auto interior = [&](int x, int z) { return terrain.interior(x, z); };
        auto blocked = [&](int x, int z) { return terrain.legacyBlocked(x, z); };
        BirchTerrainView view{terrain,    soil,         soilOptions, forest,
                              understory, reservations, interior,    blocked};
        return operation(view);
    }
    auto site(int gx, int gz) {
        return query([&](auto const &q) { return sites.site(gx, gz, q); });
    }
    auto birch(int gx, int gz) {
        return query([&](auto const &q) { return models.birch(gx, gz, sites, q); });
    }
    auto oak(int gx, int gz) {
        return query([&](auto const &q) { return models.oak(gx, gz, sites, q); });
    }
    std::array<Surface, 256> surfaces(int x, int z) {
        std::array<Surface, 256> s;
        for (int i = 0; i < 256; ++i)
            s[i] = terrain.value(x + i % 16, z + i / 16, false);
        return s;
    }
    std::vector<uint16_t> draw(int x, int z, int height, bool design) {
        auto s = surfaces(x, z);
        std::vector<uint16_t> raw(256 * height);
        for (int i = 0; i < 256; ++i)
            raw[i * height + s[i].height + 64] = 4;
        query([&](auto const &q) {
            drawBirchForest(x, z, height, terrain.seed, design, raw, s, sites, models, q, reservations);
        });
        return raw;
    }
};
auto siteValues(BirchStandSite const &s) {
    return std::tuple{s.x, s.z, s.ground, s.height, s.oak, s.priority};
}
template <class Model> bool sameCells(Model const &a, Model const &b) {
    if (a.cells.size() != b.cells.size() || a.litter != b.litter)
        return false;
    for (size_t i = 0; i < a.cells.size(); ++i) {
        auto x = a.cells[i], y = b.cells[i];
        if (std::tuple{x.x, x.y, x.z, x.block} != std::tuple{y.x, y.y, y.z, y.block})
            return false;
    }
    return true;
}

void candidateFifoAndOrder() {
    Fixture f;
    auto a = f.site(-3, 7);
    assert(a.x >= -15 && a.x < -10 && a.z >= 35 && a.z < 40);
    assert(f.trace[0].kind == 'S' && f.trace[0].y == 0 && f.trace[1].kind == 'H' && f.trace[2].kind == 'E');
    assert(f.trace[3].kind == 'S' && f.trace[3].y == 1 && f.trace[4].kind == 'L');
    assert(std::none_of(f.trace.begin(), f.trace.end(), [](auto const &c) { return c.kind == 'R'; }));
    f.trace.clear();
    assert(siteValues(f.site(-3, 7)) == siteValues(a) && f.trace.empty());
    Fixture bad;
    bad.terrain.mode = 3;
    for (int x = 0; x < 2048; ++x)
        bad.site(x, -3);
    assert(bad.trace.size() == 2048);
    bad.trace.clear();
    bad.site(0, -3);
    assert(bad.trace.empty());
    bad.site(2048, -3);
    assert(bad.trace.size() == 1);
    bad.trace.clear();
    bad.site(1, -3);
    assert(bad.trace.empty());
    bad.site(0, -3);
    bad.site(1, -3);
    assert(bad.trace.size() == 2);
    Fixture retry;
    retry.terrain.fail = true;
    bool threw = false;
    try {
        retry.site(-1, -1);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw);
    retry.terrain.fail = false;
    retry.trace.clear();
    retry.site(-1, -1);
    assert(!retry.trace.empty());
    retry.trace.clear();
    retry.site(-1, -1);
    assert(retry.trace.empty());
}

void realModelsAndSharedLifetime() {
    Fixture f;
    std::pair<int, int> birchKey{}, oakKey{};
    std::shared_ptr<BirchTree> birch;
    std::shared_ptr<BirchOak> oak;
    for (int z = -10; z <= 10 && (!birch || !oak); ++z)
        for (int x = -10; x <= 10; ++x) {
            auto a = f.site(x, z);
            if (a.oak && !oak) {
                auto t = f.oak(x, z);
                if (!t->cells.empty()) {
                    oak = t;
                    oakKey = {x, z};
                }
            }
            if (!a.oak && !birch) {
                auto t = f.birch(x, z);
                if (!t->cells.empty()) {
                    birch = t;
                    birchKey = {x, z};
                }
            }
        }
    assert(birch && oak && birch->cells.size() > 50 && oak->cells.size() > 100);
    assert(std::any_of(birch->litter.begin(), birch->litter.end(), [](float x) { return x > 0; }));
    assert(std::any_of(oak->litter.begin(), oak->litter.end(), [](float x) { return x > 0; }));
    auto savedBirch = *birch;
    auto savedOak = *oak;
    assert(f.birch(birchKey.first, birchKey.second) == birch && f.oak(oakKey.first, oakKey.second) == oak);
    // Empty distant models still occupy the bounded caches; retained shared
    // models must outlive eviction and reproduce when their key is rebuilt.
    f.terrain.mode = 3;
    for (int x = 1000; x < 2025; ++x)
        f.birch(x, 1000);
    for (int x = 1000; x < 1257; ++x)
        f.oak(x, 1000);
    assert(sameCells(*birch, savedBirch) && sameCells(*oak, savedOak));
    f.terrain.mode = 0;
    auto regenerated = f.birch(birchKey.first, birchKey.second);
    auto regeneratedOak = f.oak(oakKey.first, oakKey.second);
    assert(regenerated != birch && regeneratedOak != oak);
    assert(sameCells(*regenerated, *birch) && sameCells(*regeneratedOak, *oak));
}

void writerReservationsAndHistory() {
    for (int height : {384, 576})
        for (bool design : {false, true}) {
            Fixture f;
            auto initial = f.draw(0, 0, height, design);
            assert(std::count(initial.begin(), initial.end(), 65) > 0);
            // Historical litter remains under reserved anchors; trunks, oaks, and
            // shrubs consult current reservations even when their models are cached.
            f.reservations.value = NativeReservations({{-100, -100, 100, 100}});
            auto blocked = f.draw(0, 0, height, design);
            assert(std::count(blocked.begin(), blocked.end(), 65) == 0);
            assert(std::count(blocked.begin(), blocked.end(), 10) == 0);
            assert(std::count_if(blocked.begin(), blocked.end(), [](int b) { return b >= 71 && b <= 74; }) >
                   0);
            f.reservations.value = NativeReservations();
            assert(f.draw(0, 0, height, design) == initial);
        }
    Fixture f;
    f.trace.clear();
    f.reservations.value = NativeReservations({{-1, -1, 1, 1}});
    f.query([&](auto const &q) {
        assert(q.blocked(0, 0, true));
        assert(!q.blocked(0, 0, false));
    });
    assert(f.trace.size() == 2 && f.trace[0].kind == 'R' && f.trace[1].kind == 'L');
}
}

#ifndef BIRCH_BOUNDARIES_EMBED
int main() {
    birch_test::candidateFifoAndOrder();
    birch_test::realModelsAndSharedLifetime();
    birch_test::writerReservationsAndHistory();
    std::cout
        << "PASS birch boundaries: site order/2048 FIFO, model ownership/eviction, current reservations, legacy litter, 384/576 height\n";
}
#endif
