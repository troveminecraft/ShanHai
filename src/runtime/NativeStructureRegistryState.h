#pragma once
#include "../rules/StructureCacheOwnership.h"
#include <map>
#include <memory>
#include <utility>

namespace terrain_runtime {

// One world's native feature bindings. The game registry owns the registered
// features and their starts; the pointers here are borrowed. Only delegates are
// owned directly by this state, and they are not members of the game registry.
//
// Registration, lookups and release keep the host's existing stage lock and
// calling thread. The ownership tracker retains its own lock/TLS collection
// permission because the native GC hook may read it outside the stage lock.
// This class does not schedule work, dereference a handle or call a native API.
template <class Feature, class ScatteredFeature = Feature, class VillageFeature = Feature,
          class ExtraFeature = Feature>
class NativeStructureRegistryState {
  public:
    using DelegateMap = std::map<int, std::unique_ptr<Feature>>;
    // Declared first so native delegates are destroyed before the tracker even
    // during normal object destruction. Explicit drained release is required
    // before native registry/world teardown, just as in the host adapter.
    worldgen_rules::StructureCacheOwnership<Feature *> ownership;
    ScatteredFeature *scattered = nullptr;
    VillageFeature *village = nullptr;
    std::map<int, ExtraFeature *> extras;
    DelegateMap delegates;

    NativeStructureRegistryState() = default;
    NativeStructureRegistryState(NativeStructureRegistryState const &) = delete;
    NativeStructureRegistryState &operator=(NativeStructureRegistryState const &) = delete;

    template <class Entries, class Concrete>
    Concrete &registerFeature(Entries &registry, Concrete *&binding, std::unique_ptr<Concrete> feature) {
        auto *handle = feature.get();
        std::unique_ptr<Feature> owner = std::move(feature);
        ownership.insert(handle);
        try {
            registry.push_back(std::move(owner));
        } catch (...) {
            ownership.erase(handle);
            throw;
        }
        binding = handle;
        return *handle;
    }

    template <class Entries>
    ExtraFeature &registerExtra(int type, Entries &registry, std::unique_ptr<ExtraFeature> feature) {
        auto [entry, inserted] = extras.try_emplace(type, nullptr);
        if (!inserted)
            return *entry->second;
        try {
            return registerFeature(registry, entry->second, std::move(feature));
        } catch (...) {
            extras.erase(entry);
            throw;
        }
    }

    // Caller holds the stage lock, has excluded users of these delegates and
    // has already cleared extraPlans: their starts/captures can refer to delegate
    // resources. Normal close drains tasks; the exclusive memory audit instead
    // swaps the live delegate map out before creating its temporary plans.
    // Keep this phase before prefill and ordinary plan cleanup, not folded into
    // the later registered-feature release.
    void clearDelegatesAfterPlans() {
        delegates.clear();
    }

    // removeOwned runs synchronously on the caller's original native thread,
    // under its existing stage lock. It may only remove matching registry
    // owners; an unavailable registry is represented by a no-op callback.
    //
    // Preserve the host's release order: invalidate every borrowed binding,
    // destroy native registry owners while GC ownership is still tracked, then
    // clear tracking. If native removal throws, leave the ownership set intact
    // for the host's existing failure/retry path; never clear it via a guard.
    template <class RemoveOwned> void releaseRegistrationsAfterDrain(RemoveOwned &&removeOwned) {
        scattered = nullptr;
        village = nullptr;
        extras.clear();
        std::forward<RemoveOwned>(removeOwned)(std::as_const(ownership));
        ownership.clear();
    }
};
}
