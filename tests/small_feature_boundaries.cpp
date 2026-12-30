#undef NDEBUG
#include "native/features/UndergroundPockets.h"
#include "native/features/SurfaceFlora.h"
#include <cassert>
#include <iostream>
#include <tuple>

using nativegen::Surface;
namespace features = nativegen::features;

namespace {
constexpr uint32_t Seed = 7;
constexpr int PocketX = -64, PocketZ = -208, AnchorX = 5, AnchorZ = 8;
constexpr int FloraX = 32768, FloraZ = 32768, FlowerX = 5, FlowerZ = 3;

struct Volume {
    static constexpr size_t Guard = 128;
    static constexpr uint16_t Marker = 65535;
    int height;
    std::vector<uint16_t> storage;
    explicit Volume(int h, uint16_t block = 2) : height(h), storage(size_t(256) * h + Guard * 2, Marker) {
        std::fill(raw().begin(), raw().end(), block);
    }
    std::span<uint16_t> raw() {
        return {storage.data() + Guard, size_t(256) * height};
    }
    uint16_t &at(int x, int y, int z) {
        assert(x >= 0 && x < 16 && z >= 0 && z < 16 && y >= -64 && y <= height - 65);
        return storage.at(Guard + (z * 16 + x) * height + y + 64);
    }
    void chamber(int lo, int hi) {
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x)
                for (int y = lo; y <= hi; ++y)
                    at(x, y, z) = 0;
    }
    int count(uint16_t block) {
        return int(std::count(raw().begin(), raw().end(), block));
    }
    void guards() const {
        assert(std::all_of(storage.begin(), storage.begin() + Guard, [](auto b) { return b == Marker; }));
        assert(std::all_of(storage.end() - Guard, storage.end(), [](auto b) { return b == Marker; }));
    }
};

std::array<Surface, 256> ground(int height, double mount = 1) {
    std::array<Surface, 256> result;
    for (auto &s : result) {
        s.height = height;
        s.mount = mount;
    }
    return result;
}

void pocket(Volume &volume, std::array<Surface, 256> const &surfaces, bool upper, int x = PocketX,
            int z = PocketZ) {
    features::smallUndergroundPockets(x, z, volume.height, Seed, upper, volume.raw(), surfaces);
    volume.guards();
}

void lowerPockets() {
    // This fixed negative-coordinate owner has a radius-three pool. Published
    // ownership must not depend on the generated height or the upper-cave flag.
    for (int height : {384, 576}) {
        auto surfaces = ground(100);
        Volume source(height);
        source.chamber(50, 62);
        auto lower = source, raised = source;
        pocket(lower, surfaces, false);
        pocket(raised, surfaces, true);
        assert(lower.storage == raised.storage && lower.count(8) == 25);
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) {
                bool wet = lower.at(x, 49, z) == 8;
                assert(wet == (std::abs(x - AnchorX) <= 2 && std::abs(z - AnchorZ) <= 2));
                assert(lower.at(x, 48, z) == 2 && lower.at(x, 47, z) == 2);
            }
        // A hole anywhere in the retaining disk or either required floor
        // layer rejects the whole pocket, including a hole outside the water.
        for (int y : {48, 49}) {
            auto broken = source;
            broken.at(1, y, AnchorZ) = 0;
            auto before = broken.storage;
            pocket(broken, surfaces, false);
            assert(broken.storage == before);
        }
        for (int level : {-52, -51}) {
            Volume deep(height);
            deep.chamber(level + 1, level + 5);
            pocket(deep, surfaces, false);
            assert(deep.count(level == -52 ? 43 : 8) == 25);
            assert(deep.count(level == -52 ? 8 : 43) == 0);
        }
        // The ownership rule chooses exactly one of all 36 chunks in its cell.
        int owners = 0;
        for (int z = -288; z < -192; z += 16)
            for (int x = -96; x < 0; x += 16) {
                auto local = source;
                pocket(local, surfaces, false, x, z);
                if (local.storage != source.storage) {
                    ++owners;
                    assert(x == PocketX && z == PocketZ && local.count(8) == 25);
                }
            }
        assert(owners == 1);
    }
}

void upperPockets() {
    // The old build height cannot gain upper pockets merely because the
    // optional flag was provided. The explicit new-height profile can.
    auto oldSurface = ground(300);
    Volume old(384);
    old.chamber(150, 162);
    auto unchanged = old.storage;
    pocket(old, oldSurface, true);
    assert(old.storage == unchanged);

    auto surfaces = ground(400);
    Volume source(576);
    source.chamber(350, 362);
    auto disabled = source;
    pocket(disabled, surfaces, false);
    assert(disabled.storage == source.storage);
    auto enabled = source;
    pocket(enabled, surfaces, true);
    assert(enabled.count(8) == 25);
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x)
            if (enabled.at(x, 349, z) == 8) {
                assert(enabled.at(x, 348, z) == 2 && enabled.at(x, 347, z) == 2);
                assert(enabled.at(x, 350, z) == 0 && enabled.at(x, 363, z) == 2);
            }
    // Reject side leaks, a thin floor, an obstructed wet column, a missing
    // rock ceiling, and a fluid ceiling. No partial upper pool may be written.
    for (int defect = 0; defect < 5; ++defect) {
        auto broken = source;
        if (defect == 0)
            broken.at(1, 349, AnchorZ) = 0;
        if (defect == 1)
            broken.at(AnchorX, 347, AnchorZ) = 0;
        if (defect == 2)
            broken.at(AnchorX + 1, 351, AnchorZ) = 2;
        if (defect == 3)
            for (int y = 363; y <= 382; ++y)
                broken.at(AnchorX, y, AnchorZ) = 0;
        if (defect == 4)
            broken.at(AnchorX, 363, AnchorZ) = 8;
        auto before = broken.storage;
        pocket(broken, surfaces, true);
        assert(broken.storage == before);
    }
    for (int habitat = 0; habitat < 5; ++habitat) {
        auto excluded = surfaces;
        for (auto &s : excluded) {
            if (habitat == 0)
                s.height = 180;
            if (habitat == 1)
                s.glacier = .1;
            if (habitat == 2)
                s.volcanic = .1;
            if (habitat == 3)
                s.mount = .2;
            if (habitat == 4)
                s.cliffLow = 300;
        }
        auto dry = source;
        pocket(dry, excluded, true);
        assert(dry.storage == source.storage);
    }
    // Adding an upper pocket leaves every original lower-volume cell intact.
    auto both = source;
    both.chamber(50, 62);
    auto lower = both;
    pocket(lower, surfaces, false);
    pocket(both, surfaces, true);
    assert(lower.count(8) == 25 && both.count(8) == 50);
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x)
            for (int y = -64; y <= 80; ++y)
                assert(lower.at(x, y, z) == both.at(x, y, z));

    auto topSurface = ground(511);
    Volume top(576);
    top.chamber(497, 500);
    pocket(top, topSurface, true);
    assert(top.count(8) == 25 && top.at(AnchorX, 496, AnchorZ) == 8);
}

struct ConstantNoise {
    double value = 0;
    double at(double, double) const {
        return value;
    }
};
constexpr auto Keep = [](Surface const &, int, int) { return true; };
constexpr auto Free = [](int, int) { return false; };
constexpr auto OnlyFlower = [](int x, int z) { return x != FloraX + FlowerX || z != FloraZ + FlowerZ; };

void plantGround(Volume &volume, int height) {
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x)
            volume.at(x, height, z) = 4;
}

void floraCandidates() {
    struct Candidate {
        int x, z, block;
    };
    // Golden positions lock the world-coordinate hash stream independently of
    // a second implementation of the production selection loop.
    constexpr Candidate expected[]{{5, 3, 122}, {8, 4, 122},  {6, 5, 121},  {1, 7, 121},
                                   {0, 9, 122}, {7, 10, 121}, {15, 13, 121}};
    for (int height : {384, 576}) {
        auto surfaces = ground(100);
        Volume source(height, 0);
        plantGround(source, 100);
        auto actual = source, footprint = source;
        features::surfaceFlora(FloraX, FloraZ, height, Seed, {true, false}, actual.raw(), surfaces,
                               ConstantNoise{}, Keep, Free);
        assert(actual.storage == source.storage);
        features::surfaceFlora(FloraX, FloraZ, height, Seed, {true, true}, footprint.raw(), surfaces,
                               ConstantNoise{}, Keep, Free);
        assert(footprint.count(121) == 4 && footprint.count(122) == 3);
        for (auto p : expected)
            assert(footprint.at(p.x, 101, p.z) == p.block);
        for (auto p : expected)
            actual.at(p.x, 87, p.z) = 80;
        features::surfaceFlora(FloraX, FloraZ, height, Seed, {true, false}, actual.raw(), surfaces,
                               ConstantNoise{}, Keep, Free);
        for (auto p : expected)
            assert(actual.at(p.x, 101, p.z) == p.block);
        footprint.guards();
        actual.guards();
    }
    // The lush floor band includes h-160 and h-13; neither h-161 nor h-12
    // qualifies. The world-space lower bound is Y=-39 for the old scan range.
    for (auto [surfaceY, floorY, found] : {std::tuple{300, 140, true},
                                           {300, 139, false},
                                           {300, 287, true},
                                           {300, 288, false},
                                           {100, -39, true},
                                           {100, -40, false}}) {
        auto surfaces = ground(surfaceY);
        Volume volume(576, 0);
        plantGround(volume, surfaceY);
        volume.at(FlowerX, floorY, FlowerZ) = 80;
        features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, false}, volume.raw(), surfaces,
                               ConstantNoise{}, Keep, OnlyFlower);
        assert(volume.at(FlowerX, surfaceY + 1, FlowerZ) == (found ? 122 : 0));
        volume.guards();
    }
    for (int cover : {0, 120, 121, 122, 2, 8, 146}) {
        auto surfaces = ground(100);
        Volume volume(576, 0);
        plantGround(volume, 100);
        volume.at(FlowerX, 87, FlowerZ) = 80;
        volume.at(FlowerX, 88, FlowerZ) = uint16_t(cover);
        features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, false}, volume.raw(), surfaces,
                               ConstantNoise{}, Keep, OnlyFlower);
        bool lush = cover == 0 || cover == 120 || cover == 121 || cover == 122;
        assert(volume.at(FlowerX, 101, FlowerZ) == (lush ? 122 : 0));
        volume.guards();
    }
}

void floraBoundaries() {
    for (int height : {384, 576})
        for (int y : {-40, -39, height - 67, height - 66}) {
            auto surfaces = ground(y);
            Volume volume(height, 0);
            plantGround(volume, y);
            features::surfaceFlora(FloraX, FloraZ, height, Seed, {true, true}, volume.raw(), surfaces,
                                   ConstantNoise{}, Keep, OnlyFlower);
            bool allowed = y >= -39 && y < height - 66;
            assert(volume.at(FlowerX, y + 1, FlowerZ) == (allowed ? 122 : 0));
            volume.guards();
        }
    auto surfaces = ground(100);
    Volume source(576, 0);
    plantGround(source, 100);
    // Disabled recipes must not even call injected queries. A glacier veto
    // precedes reservations; reservations must suppress both actual/footprints.
    auto noQuery = [](auto const &...) -> bool {
        assert(false);
        return false;
    };
    auto disabled = source;
    features::surfaceFlora(FloraX, FloraZ, 576, Seed, {false, true}, disabled.raw(), surfaces,
                           ConstantNoise{1}, noQuery, noQuery);
    assert(disabled.storage == source.storage);
    auto cold = source;
    features::surfaceFlora(
        FloraX, FloraZ, 576, Seed, {true, true}, cold.raw(), surfaces, ConstantNoise{1},
        [](Surface const &, int, int) { return false; }, noQuery);
    assert(cold.storage == source.storage);
    for (bool footprint : {false, true}) {
        auto reserved = source;
        features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, footprint}, reserved.raw(), surfaces,
                               ConstantNoise{1}, Keep, [](int, int) { return true; });
        assert(reserved.storage == source.storage);
    }
    // Existing snow, single/tall grass, and unsupported substrates survive.
    for (int block : {36, 38, 146}) {
        auto occupied = source;
        occupied.at(FlowerX, 101, FlowerZ) = uint16_t(block);
        if (block == 38)
            occupied.at(FlowerX, 102, FlowerZ) = 39;
        auto before = occupied.storage;
        features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, true}, occupied.raw(), surfaces,
                               ConstantNoise{1}, Keep, OnlyFlower);
        assert(occupied.storage == before);
    }
    for (int block : {3, 4, 32, 33, 80, 2, 5, 9}) {
        auto substrate = source;
        substrate.at(FlowerX, 100, FlowerZ) = uint16_t(block);
        features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, true}, substrate.raw(), surfaces,
                               ConstantNoise{}, Keep, OnlyFlower);
        bool supported = block == 3 || block == 4 || block == 32 || block == 33 || block == 80;
        assert(substrate.at(FlowerX, 101, FlowerZ) == (supported ? 122 : 0));
    }
    for (int habitat = 0; habitat < 7; ++habitat) {
        auto excluded = surfaces;
        for (auto &s : excluded) {
            if (habitat == 0)
                s.water = 100;
            if (habitat == 1)
                s.lava = 100;
            if (habitat == 2)
                s.iceHabitat = .051;
            if (habitat == 3)
                s.desert = .101;
            if (habitat == 4)
                s.badlands = 1;
            if (habitat == 5)
                s.mushroom = true;
            if (habitat == 6)
                s.volcanic = .101;
        }
        auto blocked = source;
        features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, true}, blocked.raw(), excluded,
                               ConstantNoise{1}, Keep, Free);
        assert(blocked.storage == source.storage);
    }
    auto edge = surfaces;
    for (auto &s : edge) {
        s.water = s.lava = 99;
        s.iceHabitat = .05;
        s.desert = s.volcanic = .1;
    }
    auto allowed = source;
    features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, true}, allowed.raw(), edge, ConstantNoise{},
                           Keep, OnlyFlower);
    assert(allowed.at(FlowerX, 101, FlowerZ) == 122);
}

void floraNoiseAndHeights() {
    // Use real continuous noise for the moss/carpet path. Raising the buffer
    // ceiling alone must not alter plants or geology in an old lowland column.
    nativegen::Perlin noise(193);
    auto surfaces = ground(100);
    Volume old(384, 0), raised(576, 0);
    plantGround(old, 100);
    plantGround(raised, 100);
    features::surfaceFlora(FloraX, FloraZ, 384, Seed, {true, false}, old.raw(), surfaces, noise, Keep, Free);
    features::surfaceFlora(FloraX, FloraZ, 576, Seed, {true, false}, raised.raw(), surfaces, noise, Keep,
                           Free);
    assert(old.count(80) > 0 && old.count(120) > 0);
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x)
            for (int y = -64; y <= 319; ++y)
                assert(old.at(x, y, z) == raised.at(x, y, z));
    old.guards();
    raised.guards();
}
}

int main() {
    lowerPockets();
    upperPockets();
    floraCandidates();
    floraBoundaries();
    floraNoiseAndHeights();
    std::cout
        << "PASS small feature boundaries: old/new heights, signed ownership, sealed pockets, lush/footprint flora, plant preservation\n";
}
