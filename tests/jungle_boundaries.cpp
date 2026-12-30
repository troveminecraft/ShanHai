#undef NDEBUG
#include "native/features/JungleWriter.h"
#include "native/NativeReservations.h"
#include <cassert>
#include <iostream>

namespace jungle_test {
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
    int mode = 0, ground = 140;
    bool fail = false, refresh = true;
    Surface value(int x, int z, bool rock) const {
        Surface s;
        s.height = ground + (mode == 1 ? roundJS(std::sin(x / 31.) + std::cos(z / 43.)) : 0);
        s.biome = mode == 3 ? 1 : 13;
        if (mode == 2) {
            double v = hash01(x, z, seed ^ 17);
            if (v < .01)
                s.biome = 1;
            else if (v < .02)
                s.water = s.height + 1;
            else if (v < .03)
                s.kind = 1;
            else if (v < .04)
                s.cliffLow = s.height - 20;
            if (rock && hash01(x, z, seed ^ 19) < .02)
                s.rock = 1;
            s.glacierVegetation = hash01(x, z, seed ^ 23) < .25 ? .65 : 1.;
        }
        return s;
    }
    Surface surface(int x, int z, bool rock = true) {
        trace.push_back({'S', x, int(rock), z});
        if (fail)
            throw std::runtime_error("surface unavailable");
        return value(x, z, rock);
    }
    double ecologyHeight(Surface const &s) const {
        trace.push_back({'H', s.biome, s.height, 0});
        return s.height - ground + 140.;
    }
    double ecologyTreeWeight(Surface const &s) const {
        trace.push_back({'E', s.biome, s.height, 0});
        return mode == 2 ? .85 : 1.;
    }
    int material(Surface const &, int x, int y, int z) {
        trace.push_back({'M', x, y, z});
        return mode == 2 && hash01(x, z, seed ^ 25) < .015 ? 2 : 4;
    }
    double interior(int x, int z) {
        trace.push_back({'I', x, 4, z});
        return mode == 2 ? .65 : 1.;
    }
    bool legacyBlocked(int x, int z) {
        trace.push_back({'L', x, 0, z});
        return mode == 2 && hash01(x, z, seed ^ 27) < .03;
    }
    bool landformRefreshEnabled() const {
        return refresh;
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
    Terrain terrain;
    Noise forest, understory;
    Reservations reservations{trace, NativeReservations{}};
    JungleSites sites;
    std::shared_ptr<JungleShapes> shapes;
    JungleOptions options;
    explicit Fixture(uint32_t seed = 11, int height = 576, std::shared_ptr<JungleShapes> shared = {})
        : terrain{trace, seed}, forest(trace, 'F', seedHash(seed, 41)),
          understory(trace, 'U', seedHash(seed, 809)), sites(seed),
          shapes(shared ? std::move(shared) : std::make_shared<JungleShapes>()), options{height, true} {}
    template <class Operation> decltype(auto) query(Operation &&operation) {
        auto interior = [&](int x, int z) { return terrain.interior(x, z); };
        auto blocked = [&](int x, int z) { return terrain.legacyBlocked(x, z); };
        JungleTerrainView view{terrain, forest, understory, reservations, interior, blocked};
        return operation(view);
    }
    JungleSite site(int x, int z) {
        return query([&](auto const &q) { return sites.site(x, z, options, q); });
    }
    auto tree(int x, int z) {
        return query(
            [&](auto const &q) { return jungleModel(x, z, terrain.seed, options, sites, *shapes, q); });
    }
    auto trees(int x, int z, int size = 16) {
        return query([&](auto const &q) {
            return jungleModels(x, z, size, terrain.seed, options, sites, *shapes, q);
        });
    }
    std::array<Surface, 256> surfaces(int x, int z) {
        std::array<Surface, 256> out;
        for (int i = 0; i < 256; ++i)
            out[i] = terrain.value(x + i % 16, z + i / 16, false);
        return out;
    }
    std::vector<uint16_t> draw(int x, int z, bool design, bool terrainOnly = false) {
        auto s = surfaces(x, z);
        if (terrainOnly)
            for (auto &v : s)
                v.biome = 1;
        std::vector<uint16_t> raw(256 * options.height);
        for (int i = 0; i < 256; ++i)
            raw[i * options.height + s[i].height + 64] = 4;
        query([&](auto const &q) {
            drawJungleEcology(x, z, terrain.seed, options, design, raw, s, sites, *shapes, q, reservations);
        });
        return raw;
    }
};
auto siteValues(JungleSite const &a) {
    return std::tuple{a.x, a.z, a.ground, a.h, a.width, a.layer, a.style, a.priority, a.phase, a.radius};
}

void siteCacheAndQueryOrder() {
    Fixture f;
    auto a = f.site(-2, -3);
    assert(a.x >= -14 && a.x < -7 && a.z >= -21 && a.z < -14);
    assert(f.trace[0].kind == 'S' && f.trace[0].y == 0 && f.trace[1].kind == 'H' && f.trace[2].kind == 'E');
    assert(f.trace[3].kind == 'S' && f.trace[3].y == 1 && f.trace[4].kind == 'L');
    assert(std::none_of(f.trace.begin(), f.trace.end(), [](auto c) { return c.kind == 'R'; }));
    f.trace.clear();
    assert(siteValues(a) == siteValues(f.site(-2, -3)) && f.trace.empty());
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
}

void realModelTilesAndWorldSharing() {
    Fixture f;
    auto trees = f.trees(-16, -16, 32);
    assert(trees.size() > 2);
    bool truncationDiffers = false;
    for (auto const &t : trees) {
        assert(!t->cells.empty() && t->tileBegin.front() == 0 && t->tileBegin.back() == t->cells.size());
        assert(t->tileCells.size() == t->cells.size());
        std::vector<bool> seen(t->cells.size());
        for (int bucket = 0; bucket < 150; ++bucket)
            for (uint32_t n = t->tileBegin[bucket]; n < t->tileBegin[bucket + 1]; ++n) {
                auto index = t->tileCells[n];
                assert(index < t->cells.size() && !seen[index]);
                seen[index] = true;
                auto p = t->cells[index];
                int x = p.x / 16 - t->site.x / 16 + 2, z = p.z / 16 - t->site.z / 16 + 2;
                assert(bucket == (z * 5 + x) * 6 + jungleKind(p.block));
                truncationDiffers |=
                    p.x / 16 != int(std::floor(p.x / 16.)) || p.z / 16 != int(std::floor(p.z / 16.));
                assert(std::abs(p.x - t->site.x) <= JungleHalo && std::abs(p.z - t->site.z) <= JungleHalo);
                assert(p.y > t->site.ground - 4 && p.y <= t->site.ground + t->site.h);
            }
        assert(std::all_of(seen.begin(), seen.end(), [](bool x) { return x; }));
    }
    assert(truncationDiffers);
    auto chosen = trees.front();
    int gx = int(std::floor(chosen->site.x / 7.)), gz = int(std::floor(chosen->site.z / 7.));
    auto before = f.shapes->statistics();
    Fixture other(11, 576, f.shapes);
    auto same = other.tree(gx, gz);
    assert(same == chosen && other.trace.empty() && f.shapes->statistics().builds == before.builds);
    Fixture failed;
    failed.terrain.fail = true;
    bool threw = false;
    try {
        failed.tree(gx, gz);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw && failed.shapes->statistics().pending == 0 && failed.shapes->statistics().entries == 0);
    failed.terrain.fail = false;
    assert(!failed.tree(gx, gz)->cells.empty());
}

void writerOrderTilesAndReservations() {
    for (int height : {384, 576})
        for (bool design : {false, true}) {
            Fixture f(11, height);
            auto trees = f.trees(0, 0);
            auto actual = f.draw(0, 0, design, true);
            auto surface = f.surfaces(0, 0);
            std::vector<uint16_t> expected(256 * height);
            for (int i = 0; i < 256; ++i)
                expected[i * height + surface[i].height + 64] = 4;
            struct Event {
                int pass;
                JungleCell cell;
            };
            std::vector<Event> events;
            for (auto const &t : trees)
                if (forestTreeKept(t->site.x, t->site.z, 11, design))
                    for (auto p : t->cells)
                        if (p.x / 16 == 0 && p.z / 16 == 0)
                            events.push_back({jungleKind(p.block), p});
            std::stable_sort(events.begin(), events.end(),
                             [](auto const &a, auto const &b) { return a.pass < b.pass; });
            // Independent full-cell traversal checks the tile index and global
            // pass ordering, without invoking the production writer's iterator.
            for (auto e : events) {
                auto p = e.cell;
                if (p.x < 0 || p.x >= 16 || p.z < 0 || p.z >= 16 || p.y < -60 || p.y > height - 65)
                    continue;
                auto const &s = surface[p.z * 16 + p.x];
                if (p.y <= std::max({s.height, s.water, s.lava}))
                    continue;
                int at = (p.z * 16 + p.x) * height + p.y + 64;
                auto &b = expected[at];
                if (p.block == 80 || p.block == 37) {
                    int below = expected[at - 1];
                    if (p.block == 37 ? below != 80 : below != 14 && below != 75)
                        continue;
                    if (b == 0 || b == 15)
                        b = p.block;
                } else if (b == 0 || (e.pass < 2 && (b == 11 || b == 13 || b == 15 || b == 17 || b == 66)))
                    b = p.block;
            }
            assert(actual == expected && std::count(actual.begin(), actual.end(), 14) > 0);
            auto populated = f.draw(0, 0, design);
            auto builds = f.shapes->statistics().builds;
            f.reservations.value = NativeReservations({{-100, -100, 100, 100}});
            auto reserved = f.draw(0, 0, design);
            assert(std::count(reserved.begin(), reserved.end(), 14) == 0 &&
                   std::count(reserved.begin(), reserved.end(), 15) == 0);
            assert(f.shapes->statistics().builds == builds);
            f.reservations.value = NativeReservations();
            assert(f.draw(0, 0, design) == populated);
        }
    Fixture forward, reverse;
    std::array<std::pair<int, int>, 4> chunks{{{-16, -16}, {0, -16}, {-16, 0}, {0, 0}}};
    std::vector<std::vector<uint16_t>> a, b(4);
    for (auto [x, z] : chunks)
        a.push_back(forward.draw(x, z, true));
    for (int i = 3; i >= 0; --i)
        b[i] = reverse.draw(chunks[i].first, chunks[i].second, true);
    assert(a == b);
}
}
#ifndef JUNGLE_BOUNDARIES_EMBED
int main() {
    jungle_test::siteCacheAndQueryOrder();
    jungle_test::realModelTilesAndWorldSharing();
    jungle_test::writerOrderTilesAndReservations();
    std::cout
        << "PASS jungle boundaries: 2048 FIFO, explicit rock sampling, negative truncation tiles, shared immutable models/retry, six passes, reservations and traversal order\n";
}
#endif
