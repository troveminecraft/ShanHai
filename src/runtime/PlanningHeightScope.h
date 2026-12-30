#pragma once
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace terrain_runtime {

enum class PlanningHeightMode { Native, Adapt, Cache };

// Native height hooks are synchronous on the calling thread. A frame borrows
// its Field only for this planning scope. Cache creates a private map for the
// current plan; Adapt may borrow an existing map for the same Field.
template <class Field> class PlanningHeightScope {
    using HeightMap = std::vector<short>;
    using Cache = std::map<std::pair<int, int>, HeightMap>;
    inline static thread_local PlanningHeightScope *current = nullptr;
    PlanningHeightScope *previous = current;
    Field *source;
    bool adapted;
    std::optional<Cache> localCache;
    Cache *cache = nullptr;
    unsigned localTotal = 0;
    unsigned *total = &localTotal;
    unsigned atEntry;

  public:
    PlanningHeightScope(Field *field, PlanningHeightMode mode)
        : source(field), adapted(mode != PlanningHeightMode::Native) {
        if (previous && previous->source == source) {
            cache = previous->cache;
            total = previous->total;
        }
        if (mode == PlanningHeightMode::Cache)
            cache = &localCache.emplace();
        atEntry = *total;
        current = this;
    }
    PlanningHeightScope(PlanningHeightScope const &) = delete;
    PlanningHeightScope &operator=(PlanningHeightScope const &) = delete;
    ~PlanningHeightScope() {
        current = previous;
    }

    // A catalog or audit swaps the host Field while holding the stage lock.
    // Suspend the live frame for the entire exchange, including nested plans
    // and exception unwinding. Each temporary Field starts with cold heights.
    class SeparateField {
        PlanningHeightScope *outer = std::exchange(current, nullptr);

      public:
        SeparateField() = default;
        SeparateField(SeparateField const &) = delete;
        SeparateField &operator=(SeparateField const &) = delete;
        ~SeparateField() {
            current = outer;
        }
    };

    static Field *adaptedField() noexcept {
        return current && current->adapted ? current->source : nullptr;
    }

    // Only the computeChunkHeightMap hook contributes to its diagnostic,
    // including cache hits and calls that fail during sampling.
    static Field *countNativeMap() noexcept {
        auto *field = adaptedField();
        if (field)
            ++*current->total;
        return field;
    }
    unsigned calls() const noexcept {
        return *total - atEntry;
    }

    // Sample receives world block coordinates and returns first-free height.
    // The native ABI returns the map by value, including on cache hits.
    template <class Sample> static HeightMap chunk(Field const *field, int cx, int cz, Sample &&sample) {
        auto *heights = field && field == adaptedField() ? current->cache : nullptr;
        auto key = std::pair{cx, cz};
        if (heights) {
            auto it = heights->find(key);
            if (it != heights->end())
                return it->second;
        }
        HeightMap result(256);
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x)
                result[z * 16 + x] = static_cast<short>(sample(cx * 16 + x, cz * 16 + z));
        if (heights)
            heights->emplace(key, result);
        return result;
    }
};

} // namespace terrain_runtime
