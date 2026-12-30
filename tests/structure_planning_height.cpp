#include "runtime/PlanningHeightScope.h"
#include <exception>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <type_traits>

namespace {
using terrain_runtime::PlanningHeightMode;
struct Field {
    int base;
};
using Scope = terrain_runtime::PlanningHeightScope<Field>;
static_assert(!std::is_copy_constructible_v<Scope> && !std::is_move_constructible_v<Scope>);
static_assert(!std::is_copy_constructible_v<Scope::SeparateField> &&
              !std::is_move_constructible_v<Scope::SeparateField>);

void check(bool ok, char const *message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Injected {};

void samplingOrderAndCounts() {
    Field field{120};
    Scope heights(&field, PlanningHeightMode::Cache);
    std::vector<std::pair<int, int>> order;
    auto sample = [&](int x, int z) {
        order.emplace_back(x, z);
        return field.base + 2 * (z + 48) + (x - 32) + 1;
    };
    check(Scope::countNativeMap() == &field, "native hook received a different Field");
    auto result = Scope::chunk(&field, 2, -3, sample);
    check(result.size() == 256 && order.size() == 256, "wrong height map dimensions");
    for (int i = 0; i < 256; ++i) {
        check(order[i] == std::pair{32 + i % 16, -48 + i / 16}, "native world-column order changed");
        check(result[i] == field.base + 2 * (i / 16) + (i % 16) + 1, "height value or offset changed");
    }
    result[0] = -100;
    // Flat and Void correction call chunk without recording a native compute.
    auto copy = Scope::chunk(&field, 2, -3, sample);
    check(copy.front() == field.base + 1 && order.size() == 256 && heights.calls() == 1,
          "a correction changed the cached map, sampling order or hook count");
    check(Scope::countNativeMap() == &field, "native hit fell back to the original generator");
    check(Scope::chunk(&field, 2, -3, sample) == copy && heights.calls() == 2 && order.size() == 256,
          "native cache hit was recomputed or not counted");
}

void nestedPlansAndDisabledMode() {
    Field world{12};
    unsigned queries = 0;
    auto read = [&] {
        return Scope::chunk(&world, -1, 0, [&](int, int) {
            ++queries;
            return world.base;
        });
    };
    Scope outer(&world, PlanningHeightMode::Cache);
    check(Scope::countNativeMap() == &world && read().front() == 12, "outer planning failed");
    {
        Scope inner(&world, PlanningHeightMode::Adapt);
        check(Scope::countNativeMap() == &world, "nested adaptation did not inherit the world");
        read();
        check(queries == 256 && inner.calls() == 1 && outer.calls() == 2,
              "adaptation did not reuse the cached map or lost outer diagnostic counts");
        {
            Scope fresh(&world, PlanningHeightMode::Cache);
            Scope::countNativeMap();
            read();
            read();
            check(queries == 512 && fresh.calls() == 1 && inner.calls() == 2 && outer.calls() == 3,
                  "independent plan did not receive its own cache or broke inclusive counters");
        }
        read();
        check(queries == 512, "return from a cached nested plan discarded the outer map");
        {
            Scope native(&world, PlanningHeightMode::Native);
            check(!Scope::adaptedField() && !Scope::countNativeMap(),
                  "native mode overrode the original generator");
            Scope explicitAdaptation(&world, PlanningHeightMode::Adapt);
            Scope::countNativeMap();
            read();
            check(queries == 512 && explicitAdaptation.calls() == 1 && native.calls() == 1,
                  "nested explicitly adapted plan lost its original same-world cache");
        }
    }
    check(Scope::adaptedField() == &world && outer.calls() == 4,
          "return from nested planner lost outer mode");
}

void unwindAndFieldIsolation() {
    Field live{40}, backup{230};
    Scope outer(&live, PlanningHeightMode::Cache);
    unsigned liveQueries = 0, backupQueries = 0;
    auto liveMap = [&] {
        return Scope::chunk(&live, 0, 0, [&](int, int) {
            ++liveQueries;
            return live.base;
        });
    };
    auto backupMap = [&] {
        return Scope::chunk(&backup, 0, 0, [&](int, int) {
            ++backupQueries;
            return backup.base;
        });
    };
    Scope::countNativeMap();
    liveMap();
    {
        Scope foreign(&backup, PlanningHeightMode::Adapt);
        Scope::countNativeMap();
        check(backupMap().front() == 230 && backupMap().front() == 230 && backupQueries == 512,
              "different Field borrowed a live plan cache");
        check(foreign.calls() == 1 && outer.calls() == 1, "different Fields shared a diagnostic counter");
    }
    try {
        Scope::SeparateField audit;
        check(!Scope::adaptedField() && !Scope::countNativeMap(),
              "temporary Field entered with live hooks active");
        Scope temporary(&backup, PlanningHeightMode::Cache);
        Scope::countNativeMap();
        check(backupMap().front() == 230 && backupMap().front() == 230 && backupQueries == 768,
              "temporary plan inherited live heights or discarded its own map");
        {
            // Even an equal Field pointer may not inherit state across an
            // explicit planning context exchange.
            Scope::SeparateField nestedAudit;
            Scope newRequest(&backup, PlanningHeightMode::Adapt);
            Scope::countNativeMap();
            backupMap();
            backupMap();
            check(backupQueries == 1280 && newRequest.calls() == 1 && temporary.calls() == 1,
                  "nested Field exchange retained a temporary plan's map or counter");
        }
        check(Scope::adaptedField() == &backup && backupMap().front() == 230 && backupQueries == 1280,
              "nested Field exchange lost its parent");
        throw Injected{};
    } catch (Injected const &) {
    }
    check(Scope::adaptedField() == &live && liveMap().front() == 40 && liveQueries == 256 &&
              outer.calls() == 1,
          "failed audit did not restore live adaptation, cache and counted calls");

    unsigned tried = 0;
    try {
        Scope child(&live, PlanningHeightMode::Cache);
        check(Scope::countNativeMap() == &live, "child not adapted");
        Scope::chunk(&live, 3, 9, [&](int, int) {
            if (++tried == 9)
                throw Injected{};
            return live.base;
        });
    } catch (Injected const &) {
    }
    check(tried == 9 && outer.calls() == 2 && Scope::adaptedField() == &live,
          "failed nested query lost its caller");

    // A failure in a still-live frame must not publish a partial cached map.
    try {
        Scope::countNativeMap();
        Scope::chunk(&live, 4, 9, [](int, int) -> int { throw Injected{}; });
    } catch (Injected const &) {
    }
    unsigned retried = 0;
    auto retry = [&] {
        return Scope::chunk(&live, 4, 9, [&](int, int) {
            ++retried;
            return 51;
        });
    };
    Scope::countNativeMap();
    check(retry().back() == 51 && retry().front() == 51 && retried == 256 && outer.calls() == 4,
          "failed map was cached or recomputation changed hook counts");
}

void threadIsolation() {
    Field field{9};
    Scope outer(&field, PlanningHeightMode::Cache);
    Scope::countNativeMap();
    Scope::chunk(&field, 7, -1, [](int, int) { return 9; });
    std::exception_ptr failure;
    std::thread worker([&] {
        try {
            check(!Scope::adaptedField() && !Scope::countNativeMap(), "new thread inherited a planner");
            Scope other(&field, PlanningHeightMode::Cache);
            unsigned samples = 0;
            Scope::countNativeMap();
            auto map = Scope::chunk(&field, 7, -1, [&](int, int) {
                ++samples;
                return 102;
            });
            check(map.front() == 102 && samples == 256 && other.calls() == 1,
                  "threads shared a cache or counter");
        } catch (...) {
            failure = std::current_exception();
        }
    });
    worker.join();
    if (failure)
        std::rethrow_exception(failure);
    auto stillLive = Scope::chunk(&field, 7, -1, [](int, int) -> int { throw Injected{}; });
    check(stillLive.front() == 9 && outer.calls() == 1, "worker changed the calling thread's cache");
}

void failedTemporaryContext() {
    Field live{65}, backup{90};
    Scope outer(&live, PlanningHeightMode::Cache);
    struct TemporaryContext {
        Scope::SeparateField boundary;
        struct Owned {
            bool &sawSuspendedFrame;
            ~Owned() {
                sawSuspendedFrame = Scope::adaptedField() == nullptr;
            }
        } owned;
        TemporaryContext(Field &field, bool &sawSuspendedFrame) : owned{sawSuspendedFrame} {
            Scope inner(&field, PlanningHeightMode::Adapt);
            check(Scope::countNativeMap() == &field, "temporary native plan was not bound to its Field");
            throw Injected{};
        }
    };
    bool destroyedDetached = false;
    try {
        TemporaryContext context(backup, destroyedDetached);
    } catch (Injected const &) {
    }
    check(destroyedDetached && Scope::adaptedField() == &live && outer.calls() == 0,
          "failed context exposed live heights to temporary member destruction or lost the outer frame");
}
} // namespace

int main() {
    try {
        samplingOrderAndCounts();
        nestedPlansAndDisabledMode();
        unwindAndFieldIsolation();
        threadIsolation();
        failedTemporaryContext();
        check(!Scope::adaptedField() && !Scope::countNativeMap(), "a finished plan left hooks active");
        std::cout
            << "native height map order, inclusive counts, nested Fields, failure recovery and thread isolation passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
