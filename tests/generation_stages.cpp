#undef NDEBUG
#include "native/ChunkGeneration.h"
#include "native/hydrology/LakeMasks.h"
#include "native/features/SurfaceFinish.h"
#include "ChunkCodec.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace nativegen;
    // The chunk owner must reject an out-of-order write before invoking it.
    pipeline::Sequence stages;
    bool called = false, rejected = false;
    try {
        stages.run<pipeline::Stage::GlacierLandform>([&] { called = true; });
    } catch (std::logic_error const &) {
        rejected = true;
    }
    assert(rejected && !called);
    stages.run<pipeline::Stage::Columns>([&] { called = true; });
    assert(called);
    rejected = false;
    try {
        stages.finish();
    } catch (std::logic_error const &) {
        rejected = true;
    }
    assert(rejected);

    // A retained water mask uses signed game coordinates on both sides of zero.
    hydrology::LakeMasks lakes, other;
    lakes.append(-17, {-18, -16, {140, true, false, true}}, true);
    lakes.append(-17, {-25, -22, {142, false, true, false}}, true);
    lakes.sort();
    assert(lakes.at(-18, -17, true)->level == 140 && lakes.at(-16, -17, true)->flooded);
    assert(lakes.at(-21, -17, true) == nullptr && lakes.at(-15, -17, true) == nullptr);
    assert(lakes.at(-23, -17, true)->frozen && other.at(-18, -17, true) == nullptr);
    lakes.append(terrain_bounds::MinBlock, {-2, 1, {120, true, false, true}}, false);
    lakes.sort(true);
    assert(lakes.at(0, terrain_bounds::MinBlock, false)->level == 120);
    assert(!lakes.row(terrain_bounds::MinBlock - 1, false));
    lakes.resetStreamed();
    assert(!lakes.at(-18, -17, true) && lakes.at(0, terrain_bounds::MinBlock, false));
    lakes.append(terrain_bounds::MinBlock, {1, 2, {120, true, false, true}}, false);
    rejected = false;
    try {
        lakes.sort(true);
    } catch (std::runtime_error const &) {
        rejected = true;
    }
    assert(rejected);

    struct Sampler {
        Surface surface(int x, int z) {
            Surface s;
            s.height = 100 + (x & 1);
            s.water = s.lava = -32768;
            s.biome = 8;
            return s;
        }
        bool elevationVariantsEnabled() const {
            return false;
        }
        void materialColumn(Surface const &s, int, int, int top, uint16_t *col) {
            assert(top == s.height);
            std::fill(col + 4, col + s.height + 65, 2);
        }
    } sampler;
    for (int height : {384, 576}) {
        pipeline::ChunkBuffer buffer(-1, 2, height);
        double a = 0, b = 0;
        uint64_t noise = 0;
        buffer.sampleColumns(sampler, a, b, noise);
        assert(buffer.surfaces()[0].height == 100 && buffer.surfaces()[1].height == 101);
        auto decoded = terrain_runtime::decodeChunk(buffer.encode({}), 256, 63, height);
        assert(decoded.height == height && decoded.snowPlants.empty());
        for (int biome : decoded.biomes)
            assert(biome == 8);
    }

    // Snow finishing must retain foliage in the secondary layer, remove lilies
    // only when their water is frozen, and keep the sampled terrain unchanged.
    std::array<Surface, 256> surface;
    for (auto &s : surface) {
        s.height = 100;
        s.water = s.lava = -32768;
    }
    surface[0].snowCover = 1;
    surface[1].snowCover = 1;
    surface[1].water = 102;
    std::vector<uint16_t> raw(256 * 576);
    raw[164] = 4;
    raw[165] = 36;
    raw[576 + 166] = 8;
    raw[576 + 167] = 86;
    std::vector<terrain_snow::Plant> plants;
    Perlin n(1);
    features::variantSnowCover(0, 0, 576, {true, true, true}, n, raw, surface, plants);
    assert(raw[165] == 146 && plants.size() == 1 && plants[0].block == 36);
    assert(raw[576 + 166] == 9 && raw[576 + 167] == 0 && surface[0].height == 100 && surface[1].water == 102);
    std::cout << "PASS phase ownership, signed lake masks, encoding and snow/plant boundary\n";
}
