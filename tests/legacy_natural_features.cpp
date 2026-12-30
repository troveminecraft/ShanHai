#undef NDEBUG
#include "native/features/LegacyNaturalFeatures.h"
#include "native/features/LargeBoulders.h"
#include "native/features/LegacyVegetation.h"
#include <cassert>
#include <iostream>

namespace {
using namespace nativegen;
struct Source {
    Surface ground;
    mutable int samples = 0;
    std::optional<std::pair<int, int>> closed, failed;
    Source() {
        ground.height = 141;
        ground.biome = 7;
    }
    Surface surface(int x, int z) const {
        ++samples;
        if (failed == std::pair{x, z})
            throw std::runtime_error("terrain survey");
        return ground;
    }
    bool reserved(int x, int z) const {
        return closed == std::pair{x, z};
    }
};

void boulderCache() {
    Source source;
    features::LargeBoulders sites(29);
    source.closed = {-48, -19};
    assert(sites.site(-1, -1, source).height == 0);
    source.closed.reset();
    assert(sites.site(-1, -1, source).height == 0 && source.samples == 1);
    for (int gx = 0; gx < 255; ++gx)
        (void)sites.site(gx, 60, source);
    assert(sites.site(-1, -1, source).height == 0);
    (void)sites.site(255, 60, source);
    auto accepted = sites.site(-1, -1, source);
    assert(accepted.x == -48 && accepted.z == -19 && accepted.height > 3);

    features::LargeBoulders fresh(29);
    source.failed = {-48, -19};
    bool failed = false;
    try {
        (void)fresh.site(-1, -1, source);
    } catch (std::runtime_error const &) {
        failed = true;
    }
    assert(failed);
    source.failed.reset();
    assert(fresh.site(-1, -1, source).ground == 141);
}

void boulderColumns(int height) {
    Source source;
    source.ground.height = height - 67;
    features::LargeBoulders sites(29);
    assert(sites.site(-1, -1, source).height > 0);
    source.closed = {-48, -19};
    std::array<Surface, 256> surfaces;
    surfaces.fill(source.ground);
    for (int x0 : {-64, -48}) {
        constexpr int z0 = -32;
        std::vector<uint16_t> blocks(256 * height, 42);
        for (int i = 0; i < 256; ++i) {
            blocks[(i + 1) * height - 2] = 146;
            blocks[(i + 1) * height - 1] = 42;
        }
        auto original = blocks;
        sites.write(x0, z0, height, false, blocks, surfaces, source);
        assert(blocks == original);
        sites.write(x0, z0, height, true, blocks, surfaces, source);
        int rocks = 0;
        for (int i = 0; i < 256; ++i) {
            int x = x0 + i % 16, z = z0 + i / 16;
            int below = (i + 1) * height - 2;
            if (source.reserved(x, z))
                assert(blocks[below] == 146);
            else if (blocks[below] != 146) {
                assert(blocks[below] == (hash01(x / 3, z / 3, 29 ^ 89731) < .28 ? 20 : 2));
                ++rocks;
            }
            assert(blocks[below + 1] == 42);
        }
        assert(rocks > 0);
        auto first = blocks;
        sites.write(x0, z0, height, true, blocks, surfaces, source);
        assert(first == blocks);
    }
}

void smallFeatures(int height) {
    Source source;
    source.ground.height = height - 100;
    bool forest = false;
    int groundQueries = 0;
    auto habitat = [&](Surface const &) { return forest; };
    auto soil = [&](Surface const &, int, int) {
        ++groundQueries;
        return true;
    };
    struct Trunk {
        int x, z;
        double radius;
    };
    auto giants = [](int, int, int size) {
        assert(size == 1);
        return std::array<Trunk const *, 0>{};
    };
    features::NaturalFeatureEcology ecology{habitat, soil, giants};
    J settings{{"natural", {{"grid", 8}, {"chance", 1.}}}};
    std::array<int, 27> totals{};
    auto run = [&](int x, int z, auto const &put) {
        features::writeLegacyNaturalFeatures(x, z, height, 11, settings, false, {}, {}, source, ecology, put);
    };
    for (int z : {-32, -16, 0, 16})
        for (int x : {-32, -16, 0, 16}) {
            std::array<Surface, 256> surfaces;
            surfaces.fill(source.ground);
            std::vector<uint16_t> blocks(256 * height);
            run(x, z, features::LegacyChunkWriter{x, z, height, blocks, surfaces});
            for (auto block : blocks) {
                if (block)
                    ++totals.at(block);
            }
            for (auto &surface : surfaces)
                surface.water = surface.height + 20;
            std::fill(blocks.begin(), blocks.end(), 0);
            run(x, z, features::LegacyChunkWriter{x, z, height, blocks, surfaces});
            assert(std::ranges::all_of(blocks, [](int value) { return value == 0; }));
        }
    assert(totals[2] && totals[10] && totals[11] && totals[25] && totals[26] && groundQueries);
    settings["natural"].erase("chance");
    auto unexpected = [](int, int, int, int) { assert(false); };
    forest = true;
    run(0, 0, unexpected);
    forest = false;
    bool failed = false;
    try {
        run(0, 0, unexpected);
    } catch (J::out_of_range const &) {
        failed = true;
    }
    assert(failed);
}
}
int main() {
    boulderCache();
    for (int height : {384, 576}) {
        boulderColumns(height);
        smallFeatures(height);
    }
    std::cout << "Legacy natural features and cached boulder surveys passed\n";
}
