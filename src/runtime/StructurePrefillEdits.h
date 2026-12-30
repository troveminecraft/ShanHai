#pragma once

#include "../rules/StructureReservations.h"
#include <bit>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <vector>

namespace terrain_runtime {

// Bedrock owns a mutable array of block pointers. Check the advertised byte
// extent before constructing a C++ span or reading even the bottom block.
template <class Block>
std::span<Block const *> prefillStorage(Block const **begin, Block const **end, unsigned width,
                                        unsigned height, unsigned depth, int bottom) {
    if (width != 16 || depth != 16 || (height != 384 && height != 576) || bottom != -64)
        throw std::runtime_error("Unsupported structure prefill volume dimensions");
    auto first = reinterpret_cast<std::uintptr_t>(begin);
    auto last = reinterpret_cast<std::uintptr_t>(end);
    auto count = size_t{256} * height;
    if (!begin || !end || first % alignof(Block const *) || last < first ||
        (last - first) % sizeof(Block const *) || (last - first) / sizeof(Block const *) < count)
        throw std::runtime_error("Incomplete structure prefill block storage");
    return {begin, count};
}

template <class Block> Block const &prefillBlockAt(std::span<Block const *> cells, size_t index) {
    if (index >= cells.size() || !cells[index])
        throw std::runtime_error("Missing block in structure prefill volume");
    return *cells[index];
}

// One plan per privately owned volume, spanning every reservation group.
// Candidates and their snow supports are visited in generation order. A later
// visit reads pending clears as air even though the native volume is untouched.
template <class Block, class Allocator = std::allocator<std::uint64_t>> class StructurePrefillEdits {
    enum class State { Planning, Failed, Submitted };
    std::span<Block const *> cells;
    unsigned height;
    Block const *air;
    std::vector<std::uint64_t, Allocator> removed;
    unsigned count = 0;
    State state = State::Planning;

    void requirePlanning() const {
        if (state != State::Planning)
            throw std::logic_error("Structure prefill edits already failed or submitted");
    }
    Block const &effectiveBlock(size_t index) const {
        if (index >= cells.size())
            throw std::runtime_error("Structure prefill index outside volume");
        if (!removed.empty() && (removed[index / 64] & (std::uint64_t{1} << (index % 64))))
            return *air;
        return prefillBlockAt(cells, index);
    }
    void remove(size_t index) {
        if (removed.empty())
            removed.resize(cells.size() / 64);
        auto bit = std::uint64_t{1} << (index % 64);
        auto &word = removed[index / 64];
        if (!(word & bit)) {
            word |= bit;
            ++count;
        }
    }
    void write() noexcept {
        state = State::Submitted;
        for (size_t i = 0; i < removed.size(); ++i)
            for (auto bits = removed[i]; bits; bits &= bits - 1)
                cells[64 * i + std::countr_zero(bits)] = air;
    }

  public:
    StructurePrefillEdits(std::span<Block const *> storage, unsigned volumeHeight, Block const *airBlock,
                          Allocator const &allocator = {})
        : cells(storage), height(volumeHeight), air(airBlock), removed(allocator) {
        if (!air || (height != 384 && height != 576) || cells.size() != size_t{256} * height)
            throw std::runtime_error("Invalid structure prefill inputs");
    }
    StructurePrefillEdits(StructurePrefillEdits const &) = delete;
    StructurePrefillEdits &operator=(StructurePrefillEdits const &) = delete;

    template <class Index, class Name>
    unsigned plan(std::span<uint16_t const> before, std::span<uint16_t const> after, Index index, Name name) {
        requirePlanning();
        unsigned previousCount = count;
        try {
            auto generatedHeight = worldgen_rules::vegetationColumnHeight(before, after);
            if (static_cast<unsigned>(generatedHeight) > height)
                throw std::runtime_error("Structure prefill native volume height mismatch");
            worldgen_rules::visitVegetationReservations(
                before, after, [&](int x, int y, int z, int old, int reserved) {
                    auto cell = index(x, y, z);
                    if (!worldgen_rules::structureReservationRemoves(old, reserved,
                                                                     name(effectiveBlock(cell))))
                        return;
                    remove(cell);
                    if (static_cast<unsigned>(y + 1) < height) {
                        auto above = index(x, y + 1, z);
                        if (name(effectiveBlock(above)) == "minecraft:snow_layer")
                            remove(above);
                    }
                });
        } catch (...) {
            state = State::Failed;
            throw;
        }
        return count - previousCount;
    }

    // The in-memory audit owns its isolated scratch volume. It calls the
    // native chunk API later as part of its own initialization.
    void commitBuffer() {
        requirePlanning();
        write();
    }

    template <class Check, class NativeSetVolume, class PublishHint>
    void submit(Check check, NativeSetVolume setVolume, PublishHint publishHint) {
        requirePlanning();
        state = State::Failed;
        check();
        write();
        // Native code can partially change its chunk before throwing. At
        // this point neither restoring the buffer nor replaying it is safe.
        setVolume();
        publishHint();
    }
};
} // namespace terrain_runtime
