#include "runtime/NativeStructureRegistryState.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace {
void check(bool value, char const *message) {
    if (!value)
        throw std::runtime_error(message);
}
struct Feature {
    std::function<void(Feature *)> destroyed;
    virtual ~Feature() {
        if (destroyed)
            destroyed(this);
    }
};
struct Scattered : Feature {};
struct Village : Feature {};
struct Extra : Feature {};
using State = terrain_runtime::NativeStructureRegistryState<Feature, Scattered, Village, Extra>;
using Registry = std::vector<std::unique_ptr<Feature>>;
static_assert(!std::is_copy_constructible_v<State> && !std::is_move_constructible_v<State>);

template <class T>
T *registerFeature(State &state, Registry &registry, std::function<void(Feature *)> onDestroy = {}) {
    auto feature = std::make_unique<T>();
    auto *handle = feature.get();
    feature->destroyed = std::move(onDestroy);
    state.ownership.insert(handle);
    registry.push_back(std::move(feature));
    return handle;
}
template <class Ownership> void removeOwned(Registry &registry, Ownership const &owned) {
    std::erase_if(registry, [&](auto const &feature) { return owned.contains(feature.get()); });
}

void orderedReleaseAndForeignOwners() {
    std::vector<std::string> events;
    bool validDestruction = true;
    unsigned nativeDestroyed = 0, delegateDestroyed = 0, foreignDestroyed = 0;
    auto caller = std::this_thread::get_id();
    std::vector<Feature *> extraPlanReferences;
    State state;
    Registry registry;
    auto registeredDestruction = [&](Feature *feature) {
        validDestruction &= !state.scattered && !state.village && state.extras.empty();
        validDestruction &= state.ownership.contains(feature);
        validDestruction &= !state.ownership.permitNativeCollection(feature);
        validDestruction &= std::this_thread::get_id() == caller;
        ++nativeDestroyed;
        events.push_back("registered");
    };
    state.scattered = registerFeature<Scattered>(state, registry, registeredDestruction);
    state.village = registerFeature<Village>(state, registry, registeredDestruction);
    state.extras.emplace(7, registerFeature<Extra>(state, registry, registeredDestruction));
    auto foreign = std::make_unique<Feature>();
    auto *foreignHandle = foreign.get();
    foreign->destroyed = [&](Feature *) { ++foreignDestroyed; };
    registry.insert(registry.begin() + 1, std::move(foreign));

    auto delegate = std::make_unique<Feature>();
    delegate->destroyed = [&](Feature *feature) {
        validDestruction &= extraPlanReferences.empty();
        validDestruction &= !state.ownership.contains(feature);
        validDestruction &= state.scattered && state.village && !state.extras.empty();
        validDestruction &= std::this_thread::get_id() == caller;
        ++delegateDestroyed;
        events.push_back("delegate");
    };
    extraPlanReferences.push_back(delegate.get());
    state.delegates.emplace(7, std::move(delegate));

    // These are the host's two existing release phases, with other plan/prefill
    // cleanup remaining between them. Native owners outlive every borrowed ref.
    extraPlanReferences.clear();
    events.push_back("extra plans");
    state.clearDelegatesAfterPlans();
    events.push_back("prefill and ordinary plans");
    state.releaseRegistrationsAfterDrain([&](auto const &owned) {
        check(!state.scattered && !state.village && state.extras.empty(),
              "native owners were released before borrowed bindings");
        check(owned.snapshot().size() == 3, "tracking cleared before native release");
        removeOwned(registry, owned);
        events.push_back("registry detached");
    });
    check(validDestruction && nativeDestroyed == 3 && delegateDestroyed == 1,
          "native ownership, release thread or destruction phase changed");
    check(events.size() == 7 && events[0] == "extra plans" && events[1] == "delegate" &&
              events[2] == "prefill and ordinary plans" && events.back() == "registry detached",
          "delegate and registry release phases were reordered");
    check(registry.size() == 1 && registry.front().get() == foreignHandle && foreignDestroyed == 0,
          "foreign registry owner was removed");
    check(state.ownership.snapshot().empty() && state.delegates.empty(),
          "world close retained registry tracking or delegate ownership");

    state.clearDelegatesAfterPlans();
    state.releaseRegistrationsAfterDrain([&](auto const &owned) { removeOwned(registry, owned); });
    check(nativeDestroyed == 3 && delegateDestroyed == 1 && registry.size() == 1,
          "repeated close destroyed an owner twice");
    registry.clear();
    check(foreignDestroyed == 1, "foreign registry owner lost its own lifetime");
}

void interruptedReleaseCanRetry() {
    bool validDestruction = true;
    unsigned destroyed = 0;
    State state;
    Registry registry;
    auto onDestroy = [&](Feature *feature) {
        validDestruction &= !state.scattered && !state.village && state.extras.empty();
        validDestruction &= state.ownership.contains(feature);
        ++destroyed;
    };
    state.scattered = registerFeature<Scattered>(state, registry, onDestroy);
    state.village = registerFeature<Village>(state, registry, onDestroy);
    auto *remaining = state.village;
    bool failed = false;
    try {
        state.releaseRegistrationsAfterDrain([&](auto const &) {
            // Emulate a host/native removal failure after a partial retirement.
            registry.erase(registry.begin());
            throw std::runtime_error("injected native registry failure");
        });
    } catch (std::runtime_error const &) {
        failed = true;
    }
    check(failed && destroyed == 1 && registry.size() == 1 && validDestruction,
          "partial native release did not propagate its failure");
    check(!state.scattered && !state.village && state.extras.empty() &&
              state.ownership.snapshot().size() == 2 && state.ownership.contains(remaining),
          "failed release restored borrowed pointers or prematurely discarded tracking");
    state.releaseRegistrationsAfterDrain([&](auto const &owned) { removeOwned(registry, owned); });
    check(validDestruction && destroyed == 2 && registry.empty() && state.ownership.snapshot().empty(),
          "retry leaked a native owner or tracking entry");
}

void unavailableRegistryAndWorldIsolation() {
    unsigned destroyed = 0;
    auto nativeOwner = std::make_unique<Scattered>();
    nativeOwner->destroyed = [&](Feature *) { ++destroyed; };
    State first, second;
    auto otherOwner = std::make_unique<Village>();
    first.scattered = nativeOwner.get();
    first.ownership.insert(nativeOwner.get());
    second.village = otherOwner.get();
    second.ownership.insert(otherOwner.get());
    first.releaseRegistrationsAfterDrain([](auto const &) {});
    check(destroyed == 0 && nativeOwner && !first.scattered && first.ownership.snapshot().empty(),
          "unavailable registry path deleted a borrowed feature");
    check(second.village == otherOwner.get() && second.ownership.contains(otherOwner.get()),
          "one world's release changed another world's bindings");

    // A native GC worker must still be denied collection of adapter-owned
    // features. Explicit collection permission is confined to its caller.
    bool workerPermitted = true;
    bool collectorPermitted = false;
    bool propagated = false;
    try {
        second.ownership.collect(otherOwner.get(), [&] {
            collectorPermitted = second.ownership.permitNativeCollection(otherOwner.get());
            std::thread worker(
                [&] { workerPermitted = second.ownership.permitNativeCollection(otherOwner.get()); });
            worker.join();
            throw std::runtime_error("injected collection failure");
        });
    } catch (std::runtime_error const &) {
        propagated = true;
    }
    check(propagated && collectorPermitted && !workerPermitted &&
              !second.ownership.permitNativeCollection(otherOwner.get()),
          "collection permission escaped its thread or exception scope");
    check(second.ownership.permitNativeCollection(nativeOwner.get()),
          "foreign native collection was blocked");
    second.releaseRegistrationsAfterDrain([](auto const &) {});
    nativeOwner.reset();
    check(destroyed == 1, "native owner no longer controls its own destruction");
}

void registrationFailureRestoresBindings() {
    State state;
    struct RefusingRegistry {
        void push_back(std::unique_ptr<Feature> &&) {
            throw std::bad_alloc();
        }
    } refusing;
    try {
        state.registerFeature(refusing, state.village, std::make_unique<Village>());
        throw std::runtime_error("registry accepted a refused insertion");
    } catch (std::bad_alloc const &) {
    }
    check(!state.village && state.ownership.snapshot().empty(),
          "failed registration left a borrowed binding");

    try {
        state.registerExtra(7, refusing, std::make_unique<Extra>());
        throw std::runtime_error("extra registry accepted a refused insertion");
    } catch (std::bad_alloc const &) {
    }
    check(state.extras.empty() && state.ownership.snapshot().empty(),
          "failed extra registration kept a slot");
    Registry registry;
    auto &registered = state.registerExtra(7, registry, std::make_unique<Extra>());
    check(registry.size() == 1 && registry.front().get() == &registered &&
              state.extras.at(7) == &registered && state.ownership.contains(&registered),
          "failed registration could not be retried");
    state.releaseRegistrationsAfterDrain([&](auto const &owned) { removeOwned(registry, owned); });
}

void temporaryPlanningContextRestoresOwners() {
    unsigned liveDestroyed = 0, temporaryDestroyed = 0;
    State state;
    auto live = std::make_unique<Feature>();
    auto *liveHandle = live.get();
    live->destroyed = [&](Feature *) { ++liveDestroyed; };
    state.delegates.emplace(1, std::move(live));
    auto &alias = state.delegates;
    // Diagnostics borrow the live map under the stage lock. The backup must be
    // an independent map value even though the adapter exposes a reference alias.
    struct Context {
        State &state;
        State::DelegateMap backup;
        explicit Context(State &value) : state(value) {
            backup.swap(state.delegates);
        }
        ~Context() {
            backup.swap(state.delegates);
        }
    };
    static_assert(!std::is_reference_v<decltype(Context::backup)>);
    bool failed = false;
    try {
        Context context(state);
        check(alias.empty() && context.backup.at(1).get() == liveHandle,
              "temporary context borrowed its backup instead of owning it");
        auto temporary = std::make_unique<Feature>();
        temporary->destroyed = [&](Feature *) { ++temporaryDestroyed; };
        alias.emplace(1, std::move(temporary));
        throw std::runtime_error("injected planner failure");
    } catch (std::runtime_error const &) {
        failed = true;
    }
    check(failed && alias.at(1).get() == liveHandle && liveDestroyed == 0 && temporaryDestroyed == 1,
          "planning failure lost the live delegate or retained a temporary owner");
    state.clearDelegatesAfterPlans();
    check(liveDestroyed == 1, "restored live delegate did not retain its ownership");
}
}

int main() {
    try {
        orderedReleaseAndForeignOwners();
        interruptedReleaseCanRetry();
        unavailableRegistryAndWorldIsolation();
        registrationFailureRestoresBindings();
        temporaryPlanningContextRestoresOwners();
        std::cout
            << "native registry ownership, release phases, foreign owners, failure retry and GC scope passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
