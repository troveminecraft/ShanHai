#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <tuple>
#include <utility>

namespace terrain_runtime {

// Per-world plan values; each plan's `start` is borrowed from a native owner.
// No handle is dereferenced or destroyed here. The host retains its stage lock,
// original calling thread and native retirement decision. No internal lock is
// added: temporary exchanges and native collection must share that host lock.
template <class VillagePlan, class ScatteredPlan, class ExtraPlan> class StructurePlanState {
  public:
    using Anchor = std::pair<int, int>;
    using VillageCache = std::map<Anchor, VillagePlan>;
    using ScatteredCache = std::map<Anchor, ScatteredPlan>;
    using ExtraCache = std::map<std::tuple<int, int, int>, ExtraPlan>;
    static constexpr size_t RejectedRetentionLimit = 2048;

    // Concrete value storage, never decltype(reference-alias). Member order
    // retains extra -> village -> scattered destruction of the old map owners.
    struct Snapshot {
        ScatteredCache scattered;
        VillageCache villages;
        ExtraCache extras;
        void swap(Snapshot &other) noexcept {
            scattered.swap(other.scattered);
            villages.swap(other.villages);
            extras.swap(other.extras);
        }
    };

  private:
    Snapshot cache;

    // Insert before calling the planner so recursive queries for this key see
    // the same node. A rejected or interrupted plan stays cached until retire().
    template <class Cache, class Build>
    static auto &planOnce(Cache &plans, typename Cache::key_type key, Build &&build) {
        auto [entry, inserted] = plans.try_emplace(key);
        if (inserted)
            std::invoke(std::forward<Build>(build), entry->second);
        return entry->second;
    }

  public:
    StructurePlanState() = default;
    StructurePlanState(StructurePlanState const &) = delete;
    StructurePlanState &operator=(StructurePlanState const &) = delete;
    VillageCache &villages() {
        return cache.villages;
    }
    VillageCache const &villages() const {
        return cache.villages;
    }
    ScatteredCache &scattered() {
        return cache.scattered;
    }
    ScatteredCache const &scattered() const {
        return cache.scattered;
    }
    ExtraCache &extras() {
        return cache.extras;
    }
    ExtraCache const &extras() const {
        return cache.extras;
    }

    template <class Build> VillagePlan &planVillage(Anchor key, Build &&build) {
        return planOnce(cache.villages, key, std::forward<Build>(build));
    }
    template <class Build> ScatteredPlan &planScattered(Anchor key, Build &&build) {
        return planOnce(cache.scattered, key, std::forward<Build>(build));
    }
    template <class Build> ExtraPlan &planExtra(typename ExtraCache::key_type key, Build &&build) {
        return planOnce(cache.extras, key, std::forward<Build>(build));
    }

    // Only the host determines which starts remain alive. Freeze the rejected
    // policy once per map before erasing; exactly 2048 retains null results.
    // Keep family/key order and notify before each value's destruction.
    template <class LiveHandles, class Retired> void retire(LiveHandles const &live, Retired &&retired) {
        auto prune = [&](auto &plans) {
            bool pruneRejected = plans.size() > RejectedRetentionLimit;
            std::erase_if(plans, [&](auto const &entry) {
                auto *start = entry.second.start;
                bool remove = start ? !live.contains(start) : pruneRejected;
                if (remove)
                    std::invoke(retired);
                return remove;
            });
        };
        prune(cache.villages);
        prune(cache.scattered);
        prune(cache.extras);
    }

    // Normal close drains work before these phases. The exclusive memory audit
    // uses the same plan-before-delegate rule for its swapped temporary plans.
    // Callbacks preserve cleanup interleaved between families in the old host.
    template <class ReleaseDelegates> void clearExtrasBeforeDelegates(ReleaseDelegates &&release) {
        cache.extras.clear();
        std::invoke(std::forward<ReleaseDelegates>(release));
    }
    template <class AfterVillage> void clearSurfacePlans(AfterVillage &&afterVillage) {
        cache.villages.clear();
        std::invoke(std::forward<AfterVillage>(afterVillage));
        cache.scattered.clear();
    }
    void clearSurfacePlans() {
        clearSurfacePlans([] {});
    }
    template <class AfterScattered, class ReleaseDelegates>
    void clearAuditPlans(AfterScattered &&afterScattered, ReleaseDelegates &&release) {
        cache.scattered.clear();
        std::invoke(std::forward<AfterScattered>(afterScattered));
        cache.villages.clear();
        clearExtrasBeforeDelegates(std::forward<ReleaseDelegates>(release));
    }

    // The host calls exchange at its original swap point, after preparing any
    // potentially throwing inputs. Explicit restore preserves the old relative
    // order of Field/delegate/city-cache swaps. The destructor is an exception
    // fallback, not a native cleanup operation. Saved temporary values are
    // destroyed at this scope member's original lifetime boundary.
    class ScopedExchange {
        StructurePlanState &owner;
        Snapshot saved;
        bool exchanged = false;

      public:
        explicit ScopedExchange(StructurePlanState &value) : owner(value) {}
        ScopedExchange(ScopedExchange const &) = delete;
        ScopedExchange &operator=(ScopedExchange const &) = delete;
        void exchange() noexcept {
            owner.cache.swap(saved);
            exchanged = !exchanged;
        }
        void restore() noexcept {
            if (exchanged)
                exchange();
        }
        ~ScopedExchange() {
            restore();
        }
    };
};
}
