#undef NDEBUG
#include "native/features/ForestMushrooms.h"
#include <cassert>
#include <iostream>
#include <tuple>

using namespace nativegen;
using features::ForestMushroom;
using features::ForestMushrooms;
namespace {
enum Query { Sample, Plant, Conifer, Soil, Blocked, Reserved };
struct Source {
    Surface base;
    std::unordered_map<uint64_t, Surface> samples;
    bool conifer = false, soil = true, blocked = false, kept = true, limitArea = false;
    int cx = 0, cz = 0, radius = 0, reserveX = 0x123456, reserveZ = 0;
    mutable std::vector<Query> trace;
    Source() {
        base.height = 100;
        base.H = .45;
        base.biome = 9;
    }
    Surface surface(int x, int z) const {
        trace.push_back(Sample);
        auto it = samples.find(key2(x, z));
        if (it != samples.end())
            return it->second;
        auto s = base;
        if (limitArea && (std::abs(x - cx) > radius || std::abs(z - cz) > radius)) {
            s.biome = 1;
            s.mushroom = false;
        }
        return s;
    }
    bool plantKept(Surface const &s, int, int) const {
        trace.push_back(Plant);
        return kept && s.glacierVegetation > 0;
    }
    bool coniferHabitat(Surface const &) const {
        trace.push_back(Conifer);
        return conifer;
    }
    bool plantingGround(Surface const &, int, int) const {
        trace.push_back(Soil);
        return soil;
    }
    bool structureBlocked(int, int) const {
        trace.push_back(Blocked);
        return blocked;
    }
    bool reserved(int x, int z) const {
        trace.push_back(Reserved);
        return x == reserveX && z == reserveZ;
    }
    int count(Query q) const {
        return int(std::count(trace.begin(), trace.end(), q));
    }
};

void candidateRules() {
    Source source;
    ForestMushrooms mushrooms(11);
    auto red = mushrooms.site(-3, -2, source);
    assert(red.red && red.x == -66 && red.z == -32 && red.g == 100 && red.h == 7 && red.r == 2);
    assert(source.count(Sample) == 26 && source.count(Soil) == 26 && source.count(Reserved) == 25);
    assert(std::equal(
        source.trace.begin(), source.trace.begin() + 9,
        std::array<Query, 9>{Sample, Plant, Conifer, Soil, Blocked, Sample, Conifer, Soil, Reserved}
            .begin()));
    source.trace.clear();
    auto again = mushrooms.site(-3, -2, source);
    assert(again.h == 7 && source.trace.empty());
    auto brown = mushrooms.site(-8, -7, source);
    assert(!brown.red && brown.x == -183 && brown.z == -162 && brown.g == 100 && brown.h == 5 &&
           brown.r == 3 && source.count(Sample) == 50);

    for (int mode = 0; mode < 12; ++mode) {
        Source s;
        ForestMushrooms m(11);
        if (mode == 0)
            s.kept = false;
        if (mode == 1)
            s.base.biome = 1;
        if (mode == 2)
            s.conifer = true;
        if (mode == 3)
            s.base.H = std::nextafter(.45, 0.);
        if (mode == 4)
            s.base.kind = 1;
        if (mode == 5)
            s.base.lake = 1;
        if (mode == 6)
            s.base.river = .00001;
        if (mode == 7)
            s.base.stone = .01;
        if (mode == 8)
            s.base.barren = .01;
        if (mode == 9)
            s.base.iceHabitat = .01;
        if (mode == 10)
            s.soil = false;
        if (mode == 11)
            s.blocked = true;
        auto rejected = m.site(-3, -2, s);
        assert(rejected.x == -66 && rejected.z == -32 && rejected.red && !rejected.r && !rejected.h);
        assert(s.count(Sample) == 1 && s.count(Reserved) == 0);
        assert(s.count(Conifer) == (mode > 1));
        assert(s.count(Soil) == (mode >= 10));
        assert(s.count(Blocked) == (mode == 11));
    }
    for (int mode = 0; mode < 4; ++mode) {
        Source s;
        ForestMushrooms m(11);
        auto first = s.base;
        if (mode == 0) {
            s.reserveX = -68;
            s.reserveZ = -34;
        }
        if (mode == 1)
            first.iceHabitat = .01;
        if (mode == 2)
            first.height = 102;
        if (mode == 3)
            first.height = 101;
        s.samples[key2(-68, -34)] = first;
        auto site = m.site(-3, -2, s);
        if (mode == 3)
            assert(site.h == 7);
        else
            assert(!site.x && !site.z && !site.red && !site.h);
        assert(s.count(Sample) == (mode < 2 ? 2 : 26));
    }
    // These cells fall successively between the ordinary, swamp, dark, and
    // mushroom-island admission rates. Island ground bypasses tree substrates.
    for (auto [gx, gz, minHabitat] :
         {std::tuple{-14, -25, 0}, {-25, -25, 1}, {-5, -25, 2}, {-23, -25, 3}, {-24, -25, 4}}) {
        for (int family = 0; family < 4; ++family) {
            Source s;
            ForestMushrooms m(11);
            s.base.biome = std::array<int, 4>{23, 10, forest_capabilities::Dark, 13}[family];
            s.base.mushroom = family == 3;
            if (s.base.mushroom)
                s.soil = false;
            auto site = m.site(gx, gz, s);
            assert((site.h > 0) == (family >= minHabitat));
            if (s.base.mushroom)
                assert(s.count(Soil) == 0);
        }
    }
}

void workerCache() {
    ForestMushrooms m(11);
    Source s;
    s.kept = false;
    for (int gx = -512; gx < 512; ++gx)
        assert(!m.site(gx, -7, s).h);
    assert(s.count(Sample) == 1024);
    s.trace.clear();
    m.site(-512, -7, s);
    assert(s.trace.empty());
    m.site(512, -7, s);
    assert(s.count(Sample) == 1);
    m.site(-511, -7, s);
    assert(s.count(Sample) == 1);
    m.site(-512, -7, s);
    assert(s.count(Sample) == 2);
    ForestMushrooms other(11);
    other.site(-512, -7, s);
    assert(s.count(Sample) == 3);
}

using Cell = std::tuple<int, int, int, int>;
std::vector<Cell> shape(ForestMushroom const &a) {
    std::vector<Cell> cells;
    features::emitForestMushroom(a, [&](int x, int y, int z, int id) { cells.emplace_back(x, y, z, id); });
    return cells;
}
bool has(std::vector<Cell> const &cells, int x, int y, int z, int id) {
    return std::find(cells.begin(), cells.end(), Cell{x, y, z, id}) != cells.end();
}
struct Volume {
    int height;
    std::vector<uint16_t> storage;
    std::unique_ptr<std::array<Surface, 256>> samples = std::make_unique<std::array<Surface, 256>>();
    std::array<Surface, 256> &surfaces() {
        return *samples;
    }
    explicit Volume(int h) : height(h), storage(size_t(256) * h + 128) {
        std::fill_n(storage.begin(), 64, 62000);
        std::fill(storage.end() - 64, storage.end(), 62000);
        for (auto &s : surfaces())
            s.height = 100;
    }
    std::span<uint16_t> raw() {
        return {storage.data() + 64, size_t(256) * height};
    }
    uint16_t &at(int x, int y, int z) {
        assert(x >= 0 && x < 16 && z >= 0 && z < 16 && y >= -64 && y <= height - 65);
        return raw()[(z * 16 + x) * height + y + 64];
    }
    void guards() const {
        assert(std::all_of(storage.begin(), storage.begin() + 64, [](auto b) { return b == 62000; }));
        assert(std::all_of(storage.end() - 64, storage.end(), [](auto b) { return b == 62000; }));
    }
};

void capsAcrossChunks() {
    for (int height : {384, 576})
        for (bool red : {true, false}) {
            Source s;
            ForestMushrooms m(11);
            auto site = m.site(red ? -3 : -8, red ? -2 : -7, s);
            auto cap = shape(site);
            assert(cap.size() == (red ? 51 : 49));
            int low = site.g + (red ? site.h - 3 : site.h);
            assert(has(cap, site.x - site.r, low, site.z - site.r + 1, red ? 158 : 149));
            assert(has(cap, site.x, site.g + 1, site.z, 167));
            assert(has(cap, site.x, site.g + site.h, site.z, red ? 162 : 153));
            if (red)
                assert(has(cap, site.x + 1, site.g + site.h, site.z + 1, 166));
            s.limitArea = true;
            s.cx = site.x;
            s.cz = site.z;
            s.radius = site.r;
            int intersectingChunks = 0;
            for (int cz = int(std::floor((site.z - site.r) / 16.));
                 cz <= int(std::floor((site.z + site.r) / 16.)); ++cz)
                for (int cx = int(std::floor((site.x - site.r) / 16.));
                     cx <= int(std::floor((site.x + site.r) / 16.)); ++cx) {
                    ++intersectingChunks;
                    Volume volume(height), expected(height);
                    int x0 = cx * 16, z0 = cz * 16, calls = 0;
                    for (auto [x, y, z, id] : cap)
                        if (x >= x0 && x < x0 + 16 && z >= z0 && z < z0 + 16)
                            expected.at(x - x0, y, z - z0) = uint16_t(id);
                    m.write(x0, z0, height, true, volume.raw(), volume.surfaces(), s,
                            [&](ForestMushroom const &a) {
                                ++calls;
                                assert(a.x == site.x && a.z == site.z);
                                return false;
                            });
                    assert(volume.storage == expected.storage && calls == 1);
                    volume.guards();
                    Volume rejected(height);
                    auto before = rejected.storage;
                    m.write(x0, z0, height, true, rejected.raw(), rejected.surfaces(), s,
                            [](auto const &) { return true; });
                    assert(before == rejected.storage);
                    s.reserveX = site.x;
                    s.reserveZ = site.z;
                    m.write(x0, z0, height, true, rejected.raw(), rejected.surfaces(), s,
                            [](auto const &) -> bool {
                                assert(false);
                                return false;
                            });
                    assert(before == rejected.storage);
                    s.reserveX = 0x123456;
                }
            assert(intersectingChunks >= 2);
        }
}

void paletteAndBounds() {
    Source s;
    s.limitArea = true;
    s.cx = -66;
    s.cz = -32;
    s.radius = 2;
    ForestMushrooms m(11);
    for (int block :
         {0, 35, 36, 41, 42, 61, 62, 64, 65, 66, 67, 68, 69, 70, 71, 74, 75, 8, 9, 143, 146, 148, 167}) {
        Volume v(384);
        v.at(14, 101, 0) = uint16_t(block);
        m.write(-80, -32, 384, true, v.raw(), v.surfaces(), s, [](auto const &) { return false; });
        bool replaced = block == 0 || (block >= 36 && block <= 41) || (block >= 62 && block <= 64) ||
                        block == 67 || block == 68 || (block >= 71 && block <= 74);
        assert(v.at(14, 101, 0) == (replaced ? 167 : block));
    }
    for (int mode = 0; mode < 3; ++mode) {
        Volume v(576);
        auto &ground = v.surfaces()[14];
        if (mode == 0)
            ground.water = 103;
        if (mode == 1)
            ground.lava = 103;
        if (mode == 2)
            ground.height = 103;
        m.write(-80, -32, 576, true, v.raw(), v.surfaces(), s, [](auto const &) { return false; });
        assert(v.at(14, 103, 0) == 0 && v.at(14, 104, 0) == 167);
    }
    for (int height : {384, 576})
        for (bool upper : {false, true}) {
            Source boundary = s;
            boundary.base.height = upper ? height - 66 : -64;
            ForestMushrooms worker(11);
            Volume v(height);
            for (auto &sample : v.surfaces())
                sample.height = boundary.base.height;
            worker.write(-80, -32, height, true, v.raw(), v.surfaces(), boundary,
                         [](auto const &) { return false; });
            assert(v.at(14, boundary.base.height + 1, 0) == 167);
            v.guards();
        }
}

void islandFloor() {
    Source s;
    s.base.biome = 1;
    ForestMushrooms m(11);
    Volume v(576);
    for (auto &tile : v.surfaces())
        tile.mushroom = true;
    auto ignore = [](ForestMushroom const &) -> bool {
        assert(false);
        return false;
    };
    auto before = v.storage;
    m.write(-32, -32, 576, false, v.raw(), v.surfaces(), s, ignore);
    assert(v.storage == before && s.trace.empty());
    // Fixed seed 11 positions include red/brown mushrooms and deliberate vetoes.
    v.at(5, 101, 1) = 146;
    v.surfaces()[3 * 16 + 3].glacierVegetation = 0;
    s.reserveX = -30;
    s.reserveZ = -27;
    v.surfaces()[8 * 16 + 2].height = 511;
    m.write(-32, -32, 576, true, v.raw(), v.surfaces(), s, ignore);
    assert(v.at(5, 101, 1) == 146 && v.at(3, 101, 3) == 0 && v.at(2, 101, 5) == 0 && v.at(2, 511, 8) == 0);
    assert(v.at(5, 101, 8) == 68 && v.at(3, 101, 10) == 67 && v.at(10, 101, 10) == 68);
    assert(std::count(v.raw().begin(), v.raw().end(), 67) == 4 &&
           std::count(v.raw().begin(), v.raw().end(), 68) == 3);
    v.guards();
}
}

int main() {
    candidateRules();
    workerCache();
    capsAcrossChunks();
    paletteAndBounds();
    islandFloor();
    std::cout
        << "PASS forest mushrooms: seeded candidates, per-worker FIFO, reservations, cross-chunk cap faces, ecology and clipping\n";
}
