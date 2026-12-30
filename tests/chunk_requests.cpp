#include "runtime/ChunkRequests.h"
#include "ChunkCache.h"
#include "WorldTasks.h"
#include <array>
#include <barrier>
#include <chrono>
#include <future>
#include <iostream>
#include <latch>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace std::chrono_literals;
using Value = std::shared_ptr<int const>;
void check(bool value, char const *why) {
    if (!value)
        throw std::runtime_error(why);
}
template <class Predicate> bool eventually(Predicate predicate) {
    auto deadline = std::chrono::steady_clock::now() + 5s;
    do {
        if (predicate())
            return true;
        std::this_thread::yield();
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}
struct Release {
    std::latch gate{1};
    bool released = false;
    void open() {
        if (!released) {
            released = true;
            gate.count_down();
        }
    }
    ~Release() {
        open();
    }
};
struct Failure : std::runtime_error {
    Value identity;
    explicit Failure(Value value)
        : std::runtime_error("injected producer failure"), identity(std::move(value)) {}
};
struct WaitObservation {
    std::atomic_uint joins = 0, capacities = 0, completedJoins = 0, completedCapacities = 0,
                     exceptionalJoins = 0;
};
struct ObservedWait {
    WaitObservation &observed;
    terrain_runtime::ChunkRequestWait kind;
    int exceptions = std::uncaught_exceptions();
    ObservedWait(WaitObservation &value, terrain_runtime::ChunkRequestWait wait) noexcept
        : observed(value), kind(wait) {
        if (kind == terrain_runtime::ChunkRequestWait::Join)
            ++observed.joins;
        else
            ++observed.capacities;
    }
    ~ObservedWait() noexcept {
        if (kind == terrain_runtime::ChunkRequestWait::Join) {
            ++observed.completedJoins;
            if (std::uncaught_exceptions() > exceptions)
                ++observed.exceptionalJoins;
        } else
            ++observed.completedCapacities;
    }
    ObservedWait(ObservedWait const &) = delete;
    ObservedWait(ObservedWait &&) = delete;
    ObservedWait &operator=(ObservedWait const &) = delete;
};

void coalescedRequests() {
    terrain_runtime::ChunkRequests<int, 2> requests;
    std::latch entered{1};
    Release release;
    auto expected = std::make_shared<int const>(73);
    std::atomic_uint computed = 0;
    auto owner = std::async(std::launch::async, [&] {
        return requests.compute(9, [&] {
            ++computed;
            entered.count_down();
            release.gate.wait();
            return expected;
        });
    });
    entered.wait();
    constexpr int Count = 6;
    std::barrier begin(Count + 1);
    std::vector<std::future<Value>> joining;
    for (int i = 0; i < Count; ++i)
        joining.push_back(std::async(std::launch::async, [&] {
            begin.arrive_and_wait();
            return requests.compute(9, [&] {
                ++computed;
                return std::make_shared<int const>(-1);
            });
        }));
    begin.arrive_and_wait();
    bool joined = eventually([&] { return requests.snapshot().joins == Count; });
    release.open();
    check(owner.get() == expected, "owner changed the chunk result");
    for (auto &result : joining)
        check(result.get() == expected, "same-key waiter did not reuse owner's result");
    auto state = requests.snapshot();
    check(joined && computed == 1 && state.owners == 1 && state.joins == Count && state.active == 0 &&
              state.callers == 0,
          "same key had more than one producer or leaked an in-flight request");
}

std::pair<uint64_t, uint64_t> oldShardCollision() {
    std::array<std::optional<uint64_t>, 4096> seen{};
    for (uint64_t key = 0; key <= seen.size(); ++key) {
        auto bucket = terrain_cache::MixedShard{}(key) % seen.size();
        if (seen[bucket])
            return {*seen[bucket], key};
        seen[bucket] = key;
    }
    throw std::runtime_error("pigeonhole collision setup failed");
}

void independentRequests() {
    terrain_runtime::ChunkRequests<int, 2> requests;
    auto [firstKey, secondKey] = oldShardCollision();
    check(firstKey != secondKey, "collision keys were identical");
    std::latch entered{1};
    Release release;
    auto first = std::async(std::launch::async, [&] {
        return requests.compute(firstKey, [&] {
            entered.count_down();
            release.gate.wait();
            return std::make_shared<int const>(1);
        });
    });
    entered.wait();
    auto second = std::async(std::launch::async, [&] {
        return requests.compute(secondKey, [] { return std::make_shared<int const>(2); });
    });
    bool independent = second.wait_for(5s) == std::future_status::ready;
    release.open();
    check(*first.get() == 1 && *second.get() == 2 && independent,
          "different keys in the old same mutex shard serialized their producers");
    check(requests.snapshot().peak == 2, "independent producers never overlapped");
}

void failedRequestsAndCapacity() {
    terrain_runtime::ChunkRequests<int, 1> requests;
    WaitObservation observation;
    auto observe = [&](terrain_runtime::ChunkRequestWait kind) noexcept {
        return ObservedWait(observation, kind);
    };
    std::latch entered{1};
    Release release;
    auto marker = std::make_shared<int const>(55);
    auto receiveFailure = [&](auto producer) -> Value {
        try {
            requests.compute(7, producer, observe);
        } catch (Failure const &error) {
            return error.identity;
        }
        throw std::runtime_error("expected producer exception missing");
    };
    auto owner = std::async(std::launch::async, [&] {
        return receiveFailure([&]() -> Value {
            entered.count_down();
            release.gate.wait();
            throw Failure(marker);
        });
    });
    entered.wait();
    auto waitingForCapacity = std::async(std::launch::async, [&] {
        return requests.compute(8, [] { return std::make_shared<int const>(8); }, observe);
    });
    bool waited = eventually([&] { return requests.snapshot().capacityWaits == 1; });
    auto joined = std::async(std::launch::async,
                             [&] { return receiveFailure([] { return std::make_shared<int const>(-1); }); });
    bool coalescedWhileFull = eventually([&] { return requests.snapshot().joins == 1; });
    auto full = requests.snapshot();
    bool rejectedClear = false;
    try {
        requests.clearAfterDrain();
    } catch (std::logic_error const &) {
        rejectedClear = true;
    }
    release.open();
    check(owner.get() == marker && joined.get() == marker, "waiters received a different producer exception");
    check(*waitingForCapacity.get() == 8, "failed owner did not release capacity");
    check(waited && coalescedWhileFull && rejectedClear && full.active == 1 && full.peak == 1,
          "capacity bound, full-capacity coalescing or drain guard failed");
    check(*requests.compute(
              7, [] { return std::make_shared<int const>(99); }, observe) == 99,
          "failed request prevented a later retry");
    auto final = requests.snapshot();
    check(final.active == 0 && final.callers == 0 && final.owners == 3 && final.joins == 1 && final.peak == 1,
          "exception cleanup retained entries or exceeded capacity");
    check(observation.joins == 1 && observation.completedJoins == 1 && observation.exceptionalJoins == 1 &&
              observation.capacities >= 1 && observation.completedCapacities == observation.capacities,
          "wait observation missed an exception, leaked a scope or measured an owner as a join");
    requests.clearAfterDrain();
    auto cleared = requests.snapshot();
    check(cleared.owners == 0 && cleared.joins == 0 && cleared.capacityWaits == 0 && cleared.peak == 0,
          "drained registry kept the prior world's statistics");
}

void uncontendedObservation() {
    terrain_runtime::ChunkRequests<int> requests;
    WaitObservation observation;
    auto value = requests.compute(
        1, [] { return std::make_shared<int const>(4); },
        [&](terrain_runtime::ChunkRequestWait kind) noexcept { return ObservedWait(observation, kind); });
    check(*value == 4 && observation.joins == 0 && observation.capacities == 0,
          "producer execution was recorded as waiting");
}

void shutdownWhileWaiting() {
    terrain_runtime::WorldTasks tasks;
    terrain_runtime::ChunkRequests<int, 1> requests;
    tasks.open();
    Release release;
    std::latch entered{1};
    auto owner = std::async(std::launch::async, [&] {
        auto admitted = tasks.enter();
        return requests.compute(1, [&] {
            entered.count_down();
            release.gate.wait();
            return std::make_shared<int const>(11);
        });
    });
    entered.wait();
    auto joined = std::async(std::launch::async, [&] {
        auto admitted = tasks.enter();
        return requests.compute(1, [] { return std::make_shared<int const>(-1); });
    });
    auto capacity = std::async(std::launch::async, [&] {
        auto admitted = tasks.enter();
        return requests.compute(2, [] { return std::make_shared<int const>(22); });
    });
    bool waiting = eventually([&] {
        auto s = requests.snapshot();
        return s.joins == 1 && s.capacityWaits == 1;
    });
    auto closing = std::async(std::launch::async, [&] {
        tasks.closeAndWait();
        requests.clearAfterDrain();
    });
    bool closed = eventually([&] { return !tasks.snapshot().accepting; });
    bool blocked = closing.wait_for(0ms) == std::future_status::timeout;
    bool rejected = !tasks.tryEnter();
    release.open();
    auto result = owner.get();
    check(joined.get() == result && *result == 11 && *capacity.get() == 22,
          "shutdown discarded admitted producer/join/capacity work");
    closing.get();
    check(waiting && closed && blocked && rejected && tasks.snapshot().running == 0 &&
              requests.snapshot().callers == 0 && requests.snapshot().active == 0,
          "world barrier did not drain all request roles before clearing");
}

void separateWorldsAndRecursion() {
    terrain_runtime::ChunkRequests<int, 1> firstWorld, secondWorld;
    std::latch entered{1};
    Release release;
    auto first = std::async(std::launch::async, [&] {
        return firstWorld.compute(3, [&] {
            entered.count_down();
            release.gate.wait();
            return std::make_shared<int const>(10);
        });
    });
    entered.wait();
    auto second = std::async(std::launch::async, [&] {
        return secondWorld.compute(3, [] { return std::make_shared<int const>(20); });
    });
    bool independent = second.wait_for(5s) == std::future_status::ready;
    release.open();
    check(independent && *first.get() == 10 && *second.get() == 20,
          "worlds shared a pending result or capacity");
    for (uint64_t nested : {4u, 5u}) {
        bool rejected = false;
        try {
            firstWorld.compute(4, [&] {
                return firstWorld.compute(nested, [] { return std::make_shared<int const>(-1); });
            });
        } catch (std::logic_error const &) {
            rejected = true;
        }
        check(rejected && firstWorld.snapshot().active == 0 && firstWorld.snapshot().callers == 0,
              "recursive producer did not fail safely before waiting");
    }
    check(*firstWorld.compute(4, [] { return std::make_shared<int const>(30); }) == 30,
          "recursion failure poisoned a later request");
    firstWorld.clearAfterDrain();
    check(secondWorld.snapshot().owners == 1, "clearing one world changed another world's registry");
}
}

int main() {
    try {
        coalescedRequests();
        independentRequests();
        failedRequestsAndCapacity();
        shutdownWhileWaiting();
        uncontendedObservation();
        separateWorldsAndRecursion();
        std::cout
            << "same-key coalescing, collision independence, exception retry, capacity, world isolation and recursion passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
