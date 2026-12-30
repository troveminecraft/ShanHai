#pragma once
#include "../rules/StructureLifecycle.h"
#include <atomic>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <tuple>

namespace terrain_runtime {

// Coordinate-only recovery work can survive native-start retirement. Actual
// reconstruction/readiness/spawning stays in the host and under its stage lock.
struct StructureRecoveryState {
    using Key = std::tuple<bool, int, int>;
    static constexpr size_t Capacity = 64;
    std::deque<Key> pending;
    std::set<Key> queued;
    unsigned ticks = 0, collectionTicks = 0;
    size_t collectionCursor = 0;
    std::string deferredCursor;

    bool enqueue(bool village, int x, int z) {
        Key key{village, x, z};
        if (pending.size() >= Capacity || !queued.insert(key).second)
            return false;
        pending.push_back(key);
        return true;
    }
    std::optional<Key> pop() {
        if (pending.empty())
            return {};
        auto key = pending.front();
        pending.pop_front();
        queued.erase(key);
        return key;
    }
    void clear() {
        pending.clear();
        queued.clear();
        ticks = collectionTicks = 0;
        collectionCursor = 0;
        deferredCursor.clear();
    }
};

// A world's ledger and transient native handles share one explicit lifetime.
// No handle is dereferenced here. Ledgers/queues use the host's existing stage
// lock. Tick counters also rely on the host's single main-thread tick and world
// shutdown ordering; this is not an independently thread-safe service. Methods
// deliberately do not introduce a second lock hierarchy.
template <class Handle, class Clip = worldgen_rules::StructureBox> struct StructurePopulationState {
    using Json = nlohmann::json;
    using Queue = worldgen_rules::StructureEntityQueue<Handle, Clip>;
    std::atomic_bool ready = false;
    Json ledger = Json::object();
    Queue entities;
    StructureRecoveryState recovery;
    unsigned entityTicks = 0, iglooTicks = 0;
    size_t villageCursor = 0, iglooCursor = 0;

    // Persistence/schema validation remains in StructureStore. Install only its
    // validated result, under the existing host stage lock before activation.
    void installLedger(Json data, bool enabled) {
        ready = false;
        ledger = std::move(data);
        ready = enabled;
    }

    // Drain accepted tasks before clearing. Persisted claims are not rewritten
    // or deleted; a subsequent world must install its own validated ledger.
    void clearAfterDrain() {
        ready = false;
        entities.clear();
        recovery.clear();
        ledger = Json::object();
        entityTicks = iglooTicks = 0;
        villageCursor = iglooCursor = 0;
    }
};
}
