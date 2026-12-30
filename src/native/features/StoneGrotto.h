#pragma once
#include "../Noise.h"
#include "../../WorldBounds.h"
#include <memory>
#include <mutex>
#include <span>

namespace nativegen::features {
struct GrottoRun {
    int column, lo, hi, block;
};
using GrottoColumns = std::unordered_map<uint64_t, std::vector<GrottoRun>>;

// Later runs may paint over earlier runs. Keep recipe order within each chunk.
class StoneGrotto {
    int height;
    GrottoColumns chunks;
    void append(J const &features) {
        for (auto const &feature : features) {
            for (auto const &run : feature.at("runs")) {
                int x = run.at(0), z = run.at(1), lo = run.at(2), hi = run.at(3), block = run.at(4);
                bool allowed = block == 0 || block == 2 || block == 8 || block == 94 || block == 126 ||
                               block == 6 || block == 48 || (block >= 127 && block <= 142);
                if (x < terrain_bounds::MinBlock || x > terrain_bounds::MaxBlock ||
                    z < terrain_bounds::MinBlock || z > terrain_bounds::MaxBlock || lo < -55 ||
                    hi > height - 65 || lo > hi || !allowed)
                    throw std::runtime_error("Invalid grotto run");
                int cx = int(std::floor(x / 16.)), cz = int(std::floor(z / 16.));
                chunks[key2(cx, cz)].push_back({(z - cz * 16) * 16 + x - cx * 16, lo, hi, block});
            }
        }
    }

  public:
    StoneGrotto(J const &package, uint32_t seed, int generatedHeight) : height(generatedHeight) {
        if (package.at("seed") != seed || package.at("algorithm") != "stone-forest-falls-v1")
            throw std::runtime_error("Stone grotto seed mismatch");
        append(package.at("features"));
        if (package.contains("lushPools"))
            append(package.at("lushPools"));
        if (package.contains("entrances"))
            append(package.at("entrances"));
    }
    GrottoColumns const *columns() const noexcept {
        return chunks.empty() ? nullptr : &chunks;
    }
    KARMA_NOINLINE void write(int cx, int cz, std::span<uint16_t> blocks) const {
        if (chunks.empty())
            return;
        auto found = chunks.find(key2(cx, cz));
        if (found == chunks.end())
            return;
        if (blocks.size() != 256u * height)
            throw std::invalid_argument("Invalid grotto chunk height");
        for (auto const &run : found->second) {
            auto *column = blocks.data() + run.column * height;
            std::fill(column + run.lo + 64, column + run.hi + 65, uint16_t(run.block));
        }
    }
};

// The world Context owns the immutable package. Workers using that exact
// recipe may share its index. Field height determines the validation limit.
class StoneGrottoCache {
    J const &package;
    struct Slot {
        std::once_flag once;
        std::shared_ptr<StoneGrotto const> plan;
    };
    Slot standard, extended;

  public:
    explicit StoneGrottoCache(J const &frozenPackage) : package(frozenPackage) {}
    std::shared_ptr<StoneGrotto const> get(uint32_t seed, int height) {
        if (package.at("seed") != seed)
            throw std::runtime_error("Stone grotto seed mismatch");
        if (height != 384 && height != 576)
            return std::make_shared<StoneGrotto const>(package, seed, height);
        auto &slot = height == 384 ? standard : extended;
        std::call_once(slot.once,
                       [&] { slot.plan = std::make_shared<StoneGrotto const>(package, seed, height); });
        return slot.plan;
    }
};
} // namespace nativegen::features
