#undef NDEBUG
#include "native/features/LegacyStructures.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <tuple>

using namespace nativegen;
namespace {
constexpr int X0 = -48, Z0 = -80;
struct Volume {
    int height;
    std::vector<uint16_t> storage;
    std::array<Surface, 256> samples{};
    explicit Volume(int h) : height(h), storage(256 * h + 128, 0) {
        std::fill_n(storage.begin(), 64, 62000);
        std::fill(storage.end() - 64, storage.end(), 62000);
        for (auto &s : samples)
            s.height = 100;
    }
    features::LegacyChunkWriter writer() {
        return {X0, Z0, height, {storage.data() + 64, size_t(256) * height}, samples};
    }
    int at(int x, int y, int z) const {
        assert(x >= 0 && x < 16 && z >= 0 && z < 16 && y >= -64 && y <= height - 65);
        return storage[64 + (z * 16 + x) * height + y + 64];
    }
    void guards() const {
        assert(std::all_of(storage.begin(), storage.begin() + 64, [](auto id) { return id == 62000; }));
        assert(std::all_of(storage.end() - 64, storage.end(), [](auto id) { return id == 62000; }));
    }
};

void clippedColumns() {
    for (int height : {384, 576}) {
        Volume volume(height);
        auto put = volume.writer();
        volume.samples[0].water = 103;
        volume.samples[0].lava = 105;
        for (int y : {99, 100, 101, 103, 104, 105, 106})
            put(X0 + .9, y + .9, Z0 + .9, 25);
        for (int y : {99, 100, 101, 103, 104, 105, 106})
            assert(volume.at(0, y, 0) == (y <= 100 || y > 105 ? 25 : 0));
        put(X0 - .01, -64, Z0, 34);
        put(X0 + 16, -64, Z0, 34);
        put(X0, -64, Z0 - .01, 34);
        put(X0, -64, Z0 + 16, 34);
        assert(volume.at(0, -64, 0) == 0);
        put(X0, -64.01, Z0, 35);
        put(X0 + 15.99, height - 64., Z0 + 15.99, 35);
        assert(volume.at(0, -64, 0) == 0 && volume.at(15, height - 65, 15) == 0);
        put(X0, -64, Z0, 257);
        put(X0 + 15.99, height - 64.01, Z0 + 15.99, 258);
        assert(volume.at(0, -64, 0) == 1 && volume.at(15, height - 65, 15) == 2);
        volume.guards();
    }
}

void smallTreesAndCactus() {
    std::vector<SmallTree> trees;
    for (int t = 0; t <= 5; ++t)
        trees.push_back({X0 + 2 * t, Z0 + 4, 4, t, 2., 100.5});
    std::vector<std::pair<int, int>> checked;
    using Write = std::tuple<double, double, double, int>;
    std::vector<Write> writes;
    features::writeSmallTrees(
        trees,
        [&](int x, int z) {
            checked.emplace_back(x, z);
            return x != X0 + 4;
        },
        [&](double x, double y, double z, int id) { writes.emplace_back(x, y, z, id); });
    assert(checked.size() == 5);
    for (int t = 0; t < 5; ++t)
        assert((checked[t] == std::pair{X0 + 2 * t, Z0 + 4}));
    assert((writes.front() == Write{X0, 100.5, Z0 + 4, 3}));
    for (int t : {0, 1, 3, 4}) {
        int x = X0 + 2 * t, log = t == 0 ? 12 : t == 3 ? 16 : 10, leaf = t == 0 ? 13 : t == 3 ? 17 : 11;
        auto base = std::find(writes.begin(), writes.end(), Write{x, 100.5, Z0 + 4, 3});
        auto crown = std::find(base, writes.end(), Write{x, 104.5, Z0 + 4, leaf});
        auto top = std::find(crown, writes.end(), Write{x, 104.5, Z0 + 4, log});
        assert(base != writes.end() && crown != writes.end() && top != writes.end());
    }
    assert(std::find(writes.begin(), writes.end(), Write{X0 + 4, 100.5, Z0 + 4, 3}) == writes.end());
    for (int y = 1; y <= 4; ++y)
        assert((writes[writes.size() - 5 + y] == Write{X0 + 10, 100.5 + y, Z0 + 4, 18}));
}

struct GiantFixture {
    int x, z;
    std::vector<TreeRun> runs;
};
void giantPaths() {
    for (int height : {384, 576}) {
        Volume terrain(height), footprint(height);
        for (auto volume : {&terrain, &footprint}) {
            auto &river = volume->samples[17];
            river.river = .2;
            river.water = 103;
            river.lava = 110;
            volume->samples[18].water = 103;
            volume->samples[18].lava = 110;
        }
        using GiantPtr = std::shared_ptr<GiantFixture>;
        std::vector<GiantPtr> giants{
            std::make_shared<GiantFixture>(GiantFixture{X0 + 1,
                                                        Z0 + 1,
                                                        {{0, 0, 99, 7, 14},
                                                         {0, 0, 100, 6, 17},
                                                         {1, 0, 99, 7, 18},
                                                         {-2, 0, -64, 3, 16},
                                                         {2, 0, int16_t(height - 67), 3, 15},
                                                         {3, 0, -64, 2, 10}}}),
            std::make_shared<GiantFixture>(
                GiantFixture{X0 + 7, Z0 + 1, {{0, 0, 99, 3, 14}, {0, 0, 99, 3, 17}}}),
            std::make_shared<GiantFixture>(GiantFixture{X0 + 9, Z0 + 1, {}})};
        std::vector<int> checked, models;
        auto keep = [&](int x, int z) {
            assert(z == Z0 + 1);
            checked.push_back(x);
            return x != X0 + 7;
        };
        features::prepareGiantModels(giants, keep, [&](GiantFixture &giant) { models.push_back(giant.x); });
        assert((models == std::vector<int>{X0 + 1, X0 + 9} &&
                checked == std::vector<int>{X0 + 1, X0 + 7, X0 + 9}));
        checked.clear();
        features::writeTerrainGiants(giants, keep, terrain.writer());
        std::vector<int> pass(6, X0 + 1);
        pass.insert(pass.end(), 2, X0 + 7);
        auto twice = pass;
        twice.insert(twice.end(), pass.begin(), pass.end());
        assert(checked == twice);
        checked.clear();
        features::writeFootprintGiants(giants, keep, footprint.writer());
        assert((checked == std::vector<int>{X0 + 1, X0 + 7, X0 + 9, X0 + 1, X0 + 7, X0 + 9}));
        for (int y = 99; y <= 105; ++y) {
            int block = y == 99 ? 13 : 12;
            assert(terrain.at(1, y, 1) == (y <= 100 || y > 103 ? block : 0));
            assert(footprint.at(1, y, 1) == (y <= 100 ? block : 0));
            assert(terrain.at(2, y, 1) == 61 && footprint.at(2, y, 1) == (y <= 100 ? 61 : 0));
        }
        for (auto volume : {&terrain, &footprint}) {
            assert(volume->at(3, height - 65, 1) == 34 && volume->at(4, -64, 1) == 11 &&
                   volume->at(7, 99, 1) == 0);
            volume->guards();
        }
    }
}

void oldStructures() {
    struct Terrain {
        double glacier = .15;
        std::vector<std::pair<int, int>> surfaceCalls, groundCalls;
        Surface surface(int x, int z, bool slope) {
            assert(!slope);
            surfaceCalls.emplace_back(x, z);
            Surface s;
            s.glacier = glacier;
            return s;
        }
        Surface base(int x, int z) {
            groundCalls.emplace_back(x, z);
            Surface s;
            s.height = 100;
            return s;
        }
    } terrain;
    int gridCalls = 0;
    features::LegacyStructureView source{terrain, [&] {
                                             ++gridCalls;
                                             return 128.;
                                         }};
    Volume volume(576);
    std::vector<Structure> sites{{X0 + 8, Z0 + 8, 4}, {X0 + 26, Z0 + 8, 0}};
    features::writeLegacyStructures(X0, Z0, 19, sites, source, volume.writer());
    assert(terrain.surfaceCalls.size() == 2 && gridCalls == 2 && terrain.groundCalls.size() >= 8 &&
           terrain.groundCalls.size() <= 11);
    assert((terrain.groundCalls[0] == std::pair{X0 + 8, Z0 + 8} &&
            terrain.groundCalls[1] == terrain.groundCalls[0]));
    assert(volume.at(8, 117, 8) == 24); // the mast extends to the half-open top of its box
    auto before = volume.storage;
    terrain.glacier = std::nextafter(.15, 1.);
    terrain.groundCalls.clear();
    gridCalls = 0;
    features::writeLegacyStructures(X0, Z0, 19, sites, source, volume.writer());
    assert(volume.storage == before && terrain.groundCalls.empty() && gridCalls == 0);
    volume.guards();
}
}

int main() {
    clippedColumns();
    smallTreesAndCactus();
    giantPaths();
    oldStructures();
    std::cout
        << "PASS legacy vegetation: signed clipping, tree/cactus order, separate terrain/footprint giants, structure sampling\n";
}
