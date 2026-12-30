#include "runtime/StructurePlanState.h"
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace {
void check(bool value, char const *message) {
    if (!value)
        throw std::runtime_error(message);
}
struct Start {
    virtual ~Start() = default;
};
struct ScatteredStart : Start {};
struct Payload {
    std::vector<std::string> &events;
    std::string label;
    Payload(std::vector<std::string> &out, std::string name) : events(out), label(std::move(name)) {}
    ~Payload() {
        events.push_back(label);
    }
};
template <class Handle> struct Plan {
    Handle *start = nullptr;
    std::unique_ptr<Payload> payload;
    Plan() = default;
    Plan(Handle *handle, std::vector<std::string> &events, std::string label)
        : start(handle), payload(std::make_unique<Payload>(events, std::move(label))) {}
};
using State = terrain_runtime::StructurePlanState<Plan<Start>, Plan<ScatteredStart>, Plan<Start>>;
static_assert(!std::is_copy_constructible_v<State> && !std::is_move_constructible_v<State>);
static_assert(!std::is_copy_constructible_v<State::ScopedExchange>);
static_assert(noexcept(std::declval<State::Snapshot &>().swap(std::declval<State::Snapshot &>())));

void populate(State &state, Start *start, ScatteredStart *scattered, std::vector<std::string> &events,
              std::string prefix) {
    state.villages().try_emplace({1, 1}, start, events, prefix + "V");
    state.scattered().try_emplace({1, 1}, scattered, events, prefix + "S");
    state.extras().try_emplace({1, 1, 1}, start, events, prefix + "E");
}

void retirementOrderAndBorrowedHandles() {
    std::vector<std::string> events;
    auto stale = std::make_unique<Start>(), live = std::make_unique<Start>();
    auto staleScattered = std::make_unique<ScatteredStart>(),
         liveScattered = std::make_unique<ScatteredStart>();
    State state;
    for (int key : {3, 1}) {
        state.villages().try_emplace({key, 0}, stale.get(), events, "V" + std::to_string(key));
        state.scattered().try_emplace({key, 0}, staleScattered.get(), events, "S" + std::to_string(key));
        state.extras().try_emplace({0, key, 0}, stale.get(), events, "E" + std::to_string(key));
    }
    state.villages()[{2, 0}].start = live.get();
    state.scattered()[{2, 0}].start = liveScattered.get();
    state.extras()[{0, 2, 0}].start = live.get();
    state.villages()[{4, 0}];
    state.scattered()[{4, 0}];
    state.extras()[{0, 4, 0}];
    std::set<Start *> alive{live.get(), liveScattered.get()};
    state.retire(alive, [&] { events.push_back("retire"); });
    check(events == std::vector<std::string>{"retire", "V1", "retire", "V3", "retire", "S1", "retire", "S3",
                                             "retire", "E1", "retire", "E3"},
          "retirement changed family/key order or notified after destruction");
    check(state.villages().size() == 2 && state.scattered().size() == 2 && state.extras().size() == 2,
          "live or bounded rejected plans were retired");
    check(state.villages().at({2, 0}).start == live.get() && !state.villages().at({4, 0}).start,
          "retirement changed a surviving plan");
    check(stale && staleScattered && live && liveScattered, "plan state took ownership of a borrowed start");
}

void rejectionThresholdIsPerFamilyAndFrozen() {
    Start live, stale;
    State state;
    // Village: deleting a stale first entry lowers the current size to 2048,
    // but all rejected entries still follow the decision made before pruning.
    state.villages()[{0, 0}].start = &stale;
    for (int i = 1; i <= 2048; ++i)
        state.villages()[{i, 0}];
    for (int i = 0; i < 2048; ++i)
        state.scattered()[{i, 0}];
    state.extras()[{0, 0, 0}].start = &live;
    for (int i = 1; i <= 2048; ++i)
        state.extras()[{0, i, 0}];
    size_t retired = 0;
    state.retire(std::set<Start *>{&live}, [&] { ++retired; });
    check(retired == 4097 && state.villages().empty() && state.scattered().size() == 2048 &&
              state.extras().size() == 1 && state.extras().begin()->second.start == &live,
          "rejected threshold was recomputed mid-prune, applied globally, or changed to >=2048");
    // Exactly 2048, including one stale result, retains every null result.
    ScatteredStart dead;
    state.scattered().begin()->second.start = &dead;
    retired = 0;
    state.retire(std::set<Start *>{&live}, [&] { ++retired; });
    check(retired == 1 && state.scattered().size() == 2047,
          "bounded rejected results were erased alongside a stale start");
}

void exchangeRestoresOnExceptionsAndPreservesIdentity() {
    std::vector<std::string> events;
    Start native;
    ScatteredStart scattered;
    State first, second;
    populate(first, &native, &scattered, events, "live");
    populate(second, &native, &scattered, events, "other");
    auto &alias = first.villages();
    auto *original = &alias.at({1, 1});
    auto *other = &second.villages().at({1, 1});
    bool threw = false;
    try {
        State::ScopedExchange context(first);
        context.exchange();
        check(alias.empty(), "temporary plan set was not isolated");
        populate(first, &native, &scattered, events, "temporary");
        throw std::runtime_error("injected native planning failure");
    } catch (std::runtime_error const &) {
        threw = true;
    }
    check(threw && &alias.at({1, 1}) == original && &second.villages().at({1, 1}) == other,
          "failed planning did not restore live nodes or affected another world");
    check(events == std::vector<std::string>{"temporaryE", "temporaryV", "temporaryS"},
          "temporary snapshot leaked or changed its value destruction order");
    events.clear();
    {
        State::ScopedExchange outer(first);
        outer.exchange();
        populate(first, &native, &scattered, events, "outer");
        auto *outerNode = &alias.at({1, 1});
        {
            State::ScopedExchange inner(first);
            inner.exchange();
            populate(first, &native, &scattered, events, "inner");
            inner.restore();
            inner.restore();
            check(&alias.at({1, 1}) == outerNode && events.empty(),
                  "explicit restore toggled twice or destroyed snapshot values too early");
        }
        check(events == std::vector<std::string>{"innerE", "innerV", "innerS"},
              "nested exchange destroyed the outer plans");
        outer.exchange(); // The host Context::swap() uses this symmetric form.
        check(&alias.at({1, 1}) == original, "symmetric context exchange did not restore live plans");
    }
    check(events == std::vector<std::string>{"innerE", "innerV", "innerS", "outerE", "outerV", "outerS"},
          "nested restoration leaked or double-destroyed plan values");
    first.retire(std::set<Start *>{}, [] {});
    check(second.villages().size() == 1 && &second.villages().at({1, 1}) == other,
          "retirement crossed a world boundary");
}

void constructorFailureRestoresExchange() {
    std::vector<std::string> events;
    Start native;
    ScatteredStart scattered;
    State state;
    populate(state, &native, &scattered, events, "live");
    auto *original = &state.villages().at({1, 1});
    struct Context {
        State::ScopedExchange plans;
        Context(State &state, Start *native, ScatteredStart *scattered, std::vector<std::string> &events)
            : plans(state) {
            plans.exchange();
            populate(state, native, scattered, events, "failed");
            throw std::runtime_error("injected context constructor failure");
        }
    };
    bool threw = false;
    try {
        Context context(state, &native, &scattered, events);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    check(threw && &state.villages().at({1, 1}) == original &&
              events == std::vector<std::string>{"failedE", "failedV", "failedS"},
          "partially constructed context left temporary maps in the world");
}

void releasePhasesAndDelegateLifetime() {
    std::vector<std::string> events;
    Start native;
    ScatteredStart scattered;
    State state;
    populate(state, &native, &scattered, events, "");
    auto delegate = std::make_unique<Payload>(events, "D");
    state.clearExtrasBeforeDelegates([&] {
        check(state.extras().empty() && state.villages().size() == 1 && state.scattered().size() == 1,
              "delegate release moved relative to plan families");
        delegate.reset();
    });
    state.clearSurfacePlans([&] { events.push_back("between"); });
    check(events == std::vector<std::string>{"E", "D", "V", "between", "S"},
          "world release changed its original interleaved cleanup phases");

    events.clear();
    populate(state, &native, &scattered, events, "");
    delegate = std::make_unique<Payload>(events, "D");
    state.clearAuditPlans([&] { events.push_back("igloo list"); }, [&] { delegate.reset(); });
    check(events == std::vector<std::string>{"S", "igloo list", "V", "E", "D"},
          "audit cleanup no longer releases extra plans before delegates");
    state.clearSurfacePlans();
    state.clearExtrasBeforeDelegates([] {});

    events.clear();
    // Mirrors StructureSession's declaration order. Even C++ fallback cleanup
    // destroys borrowed plan values before the owning native delegate resources.
    struct World {
        std::unique_ptr<Payload> delegate;
        State planning;
    };
    {
        World world;
        world.delegate = std::make_unique<Payload>(events, "D");
        populate(world.planning, &native, &scattered, events, "");
    }
    check(events == std::vector<std::string>{"E", "V", "S", "D"},
          "world member destruction released delegates before plan values");
}
}

int main() {
    try {
        retirementOrderAndBorrowedHandles();
        rejectionThresholdIsPerFamilyAndFrozen();
        exchangeRestoresOnExceptionsAndPreservesIdentity();
        constructorFailureRestoresExchange();
        releasePhasesAndDelegateLifetime();
        std::cout
            << "planning ownership, retirement thresholds/order, exception restoration and release phases passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
