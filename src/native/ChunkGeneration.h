#pragma once
#include "ClimateBiome.h"
#include "Noise.h"
#include "Surface.h"
#include "../SnowLayers.h"
#include <chrono>
#include <string_view>

namespace nativegen::pipeline {
enum class Stage {
    Columns,
    GlacierLandform,
    LegacyFeatures,
    NaturalFeatures,
    Plains,
    Conifer,
    Broadleaf,
    Birch,
    Jungle,
    WetDry,
    SpecialForests,
    CliffTrees,
    Mushrooms,
    Understory,
    Ocean,
    SealedCaves,
    Pockets,
    Underground,
    Mountain,
    RiparianDesert,
    CaveFalls,
    Grotto,
    IceFeatures,
    RiftCuts,
    Snow,
    Landscape,
    Flora,
    Lava,
    VariantSnow,
    FinalOres,
    CliffIce,
    Encode,
    Count
};
enum class Access { SampleAndWrite, ReadSurfaceWriteBlocks, ReadSurfaceWriteBlocksAndLayers, ReadOnlyEncode };
struct Contract {
    std::string_view name;
    Access access;
};
inline constexpr std::array<Contract, size_t(Stage::Count)> Contracts{
    {{"columns", Access::SampleAndWrite},
     {"glacier-landform", Access::ReadSurfaceWriteBlocks},
     {"legacy-features", Access::ReadSurfaceWriteBlocks},
     {"natural-features", Access::ReadSurfaceWriteBlocks},
     {"plains", Access::ReadSurfaceWriteBlocks},
     {"conifer", Access::ReadSurfaceWriteBlocks},
     {"broadleaf", Access::ReadSurfaceWriteBlocks},
     {"birch", Access::ReadSurfaceWriteBlocks},
     {"jungle", Access::ReadSurfaceWriteBlocks},
     {"wet-dry", Access::ReadSurfaceWriteBlocks},
     {"special-forests", Access::ReadSurfaceWriteBlocks},
     {"cliff-trees", Access::ReadSurfaceWriteBlocks},
     {"mushrooms", Access::ReadSurfaceWriteBlocks},
     {"understory", Access::ReadSurfaceWriteBlocks},
     {"ocean", Access::ReadSurfaceWriteBlocks},
     {"sealed-caves", Access::ReadSurfaceWriteBlocks},
     {"pockets", Access::ReadSurfaceWriteBlocks},
     {"underground", Access::ReadSurfaceWriteBlocks},
     {"mountain", Access::ReadSurfaceWriteBlocks},
     {"riparian-desert", Access::ReadSurfaceWriteBlocks},
     {"cave-falls", Access::ReadSurfaceWriteBlocks},
     {"grotto", Access::ReadSurfaceWriteBlocks},
     {"ice-features", Access::ReadSurfaceWriteBlocks},
     {"rift-cuts", Access::ReadSurfaceWriteBlocks},
     {"snow", Access::ReadSurfaceWriteBlocks},
     {"landscape", Access::ReadSurfaceWriteBlocks},
     {"flora", Access::ReadSurfaceWriteBlocks},
     {"lava", Access::ReadSurfaceWriteBlocks},
     {"variant-snow", Access::ReadSurfaceWriteBlocksAndLayers},
     {"final-ores", Access::ReadSurfaceWriteBlocks},
     {"cliff-ice", Access::ReadSurfaceWriteBlocks},
     {"encode", Access::ReadOnlyEncode}}};

// One synchronous owner executes the frozen sequence. Optional stages still
// consume their position when disabled; callbacks never run concurrently on a
// chunk. No heap task, virtual dispatch or clock call is introduced per voxel.
class Sequence {
    size_t next = 0;

  public:
    template <Stage S, class Work> void run(Work &&work) {
        if (next != size_t(S))
            throw std::logic_error("Chunk generation stage order mismatch");
        work();
        ++next;
    }
    void finish() const {
        if (next != size_t(Stage::Count))
            throw std::logic_error("Incomplete chunk generation pipeline");
    }
};

class ChunkBuffer {
    int height;
    std::array<Surface, 256> samples;
    std::vector<uint8_t> encoded{75, 87, 50, 0};

  public:
    int const x0, z0;
    std::vector<uint16_t> blocks;
    ChunkBuffer(int cx, int cz, int generatedHeight)
        : height(generatedHeight), x0(32768 + cx * 16), z0(32768 + cz * 16), blocks(256 * generatedHeight) {
        encoded.reserve(16384);
    }
    ChunkBuffer(ChunkBuffer const &) = delete;
    ChunkBuffer &operator=(ChunkBuffer const &) = delete;
    std::array<Surface, 256> const &surfaces() const {
        return samples;
    }
    // The only stage allowed to write the surface snapshot. A sampler needs
    // precisely these three operations, not an Engine or a game SDK object.
    template <class Sampler>
    void sampleColumns(Sampler &sampler, double &surfaceMs, double &columnMs, uint64_t &columnNoise) {
        using Clock = std::chrono::steady_clock;
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) {
                auto began = Clock::now();
                auto s = sampler.surface(x0 + x, z0 + z);
                samples[z * 16 + x] = s;
                surfaceMs += std::chrono::duration<double, std::milli>(Clock::now() - began).count();
                began = Clock::now();
                auto beforeNoise = noiseSamples;
                encoded.push_back(uint8_t(encodedClimateBiome(s, sampler.elevationVariantsEnabled())));
                int top = std::max({s.height + s.drip, s.water, s.lava});
                auto col = blocks.data() + (z * 16 + x) * height;
                std::fill(col, col + 4, 1);
                sampler.materialColumn(s, x0 + x, z0 + z, top, col);
                columnNoise += noiseSamples - beforeNoise;
                columnMs += std::chrono::duration<double, std::milli>(Clock::now() - began).count();
            }
    }
    std::vector<uint8_t> encode(std::vector<terrain_snow::Plant> const &plants) {
        for (int col = 0; col < 256; ++col) {
            size_t start = encoded.size();
            encoded.push_back(0);
            encoded.push_back(0);
            int count = 0;
            auto a = blocks.data() + col * height;
            for (int y = 0; y < height;) {
                int end = y + 1;
                while (end < height && a[end] == a[y])
                    ++end;
                int n = end - y;
                encoded.push_back(uint8_t(n));
                encoded.push_back(uint8_t(n >> 8));
                encoded.push_back(uint8_t(a[y]));
                encoded.push_back(uint8_t(a[y] >> 8));
                y = end;
                ++count;
            }
            encoded[start] = uint8_t(count);
            encoded[start + 1] = uint8_t(count >> 8);
        }
        terrain_snow::append(encoded, plants);
        return std::move(encoded);
    }
};
}
