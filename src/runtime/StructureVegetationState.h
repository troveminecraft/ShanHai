#pragma once
#include "../TerrainKernel.h"
#include "../RuntimeMetrics.h"
#include "../rules/StructureReservationCache.h"
#include "../rules/StructureStage.h"
#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <utility>

namespace terrain_runtime {

// One world's value-only structure/vegetation boundary. Native starts, pieces,
// registries and block writers remain in the host. A call runs synchronously on
// its caller's existing generation thread; this does not schedule native writes.
// The host must drain WorldTasks before resetting this object or its recipe.
class StructureVegetationState {
  public:
    using Areas = terrain_kernel::Reservations;
    using ReservationCache = worldgen_rules::StructureReservationCache;

    struct Metrics {
        std::atomic_uint64_t snapshotHits = 0, snapshotMisses = 0, decorationSkips = 0;
        std::atomic_uint64_t jobs = 0, computeNanos = 0, regionalWarmJobs = 0;
        std::atomic_uint64_t completionHintMisses = 0, prefillDiagnosticFailures = 0;
        Latency regionalWarmLatency;

        void reset() {
            snapshotHits = 0;
            snapshotMisses = 0;
            decorationSkips = 0;
            jobs = 0;
            computeNanos = 0;
            regionalWarmJobs = 0;
            completionHintMisses = 0;
            prefillDiagnosticFailures = 0;
            regionalWarmLatency.reset();
        }
    } metrics;

  private:
    struct Worker {
        std::mutex mutex;
        std::unique_ptr<terrain_kernel::Field> field;
        std::unique_ptr<terrain_kernel::Generator> normal, reserved;
        Areas areas;

        void ensureField(terrain_kernel::J const &recipe, terrain_kernel::ContextPtr const &context) {
            if (!field)
                field = std::make_unique<terrain_kernel::Field>(recipe, context);
        }
        void prepare(terrain_kernel::J const &recipe, terrain_kernel::ContextPtr const &context,
                     Areas const &next) {
            ensureField(recipe, context);
            if (!normal)
                normal = std::make_unique<terrain_kernel::Generator>(recipe, Areas{}, true, field.get());
            if (!reserved || areas != next) {
                auto generator = std::make_unique<terrain_kernel::Generator>(recipe, next, true, field.get(),
                                                                             normal.get());
                // Copying a larger reservation list can allocate. Keep the
                // previous generator paired with its key until that succeeds.
                areas = next;
                reserved = std::move(generator);
            }
        }
        void clear() {
            // Generators retain the Field. Release the consumers first.
            reserved.reset();
            normal.reset();
            field.reset();
            areas.clear();
        }
    };
    std::array<Worker, 2> workers;
    ReservationCache reservations;
    std::mutex filteredMutex;
    worldgen_rules::BoundedHints<std::pair<int, int>, 4096> filtered;

  public:
    StructureVegetationState() = default;
    StructureVegetationState(StructureVegetationState const &) = delete;
    StructureVegetationState &operator=(StructureVegetationState const &) = delete;

    ReservationCache &reservationCache() {
        return reservations;
    }

    // Called after the native volume was accepted. A missing hint takes the
    // existing decoration fallback, and a diagnostic failure only loses a log.
    template <class Diagnostic> void markFiltered(int x, int z, Diagnostic diagnostic) {
        std::lock_guard guard(filteredMutex);
        if (!filtered.tryInsert({x, z}))
            ++metrics.completionHintMisses;
        try {
            diagnostic();
        } catch (...) {
            ++metrics.prefillDiagnosticFailures;
        }
    }
    void markFiltered(int x, int z) {
        markFiltered(x, z, [] {});
    }
    bool consumeFiltered(int x, int z) {
        std::lock_guard guard(filteredMutex);
        return filtered.erase({x, z}) != 0;
    }

    template <class Points>
    void warmRegions(terrain_kernel::J const &recipe, terrain_kernel::ContextPtr const &context,
                     Points const &points) {
        auto &worker = workers[metrics.regionalWarmJobs.fetch_add(1) % workers.size()];
        Timer timer(metrics.regionalWarmLatency);
        std::lock_guard lock(worker.mutex);
        worker.ensureField(recipe, context);
        for (auto const &cp : points)
            for (int dz : {-192, 0, 192})
                for (int dx : {-192, 0, 192})
                    worker.field->prepareRegions(cp.x * 16 + 32768 + dx, cp.z * 16 + 32768 + dz);
    }

    // apply receives borrowed buffers valid for this invocation only. The host
    // owns the target volume and its exact existing replacement rules. Preserve
    // group order and compare every reserved result against the same normal one.
    template <class Apply>
    unsigned filterChunk(terrain_kernel::J const &recipe, terrain_kernel::ContextPtr const &context, int x,
                         int z, std::vector<Areas> const &groups, Apply apply) {
        if (groups.empty())
            return 0;
        auto &worker = workers[metrics.jobs.fetch_add(1) % workers.size()];
        std::lock_guard lock(worker.mutex);
        auto began = std::chrono::steady_clock::now();
        worker.prepare(recipe, context, groups.front());
        auto before = worker.normal->vegetationChunk(x, z);
        unsigned count = 0;
        for (auto const &areas : groups) {
            worker.prepare(recipe, context, areas);
            auto after = worker.reserved->vegetationChunk(x, z);
            count += apply(before, after);
        }
        metrics.computeNanos +=
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - began)
                .count();
        return count;
    }

    // Call after world task admission has closed and all accepted tasks drained.
    // No native registry/stage lock is acquired here, and no saved data is erased.
    // Metrics reset remains separate to preserve the host's activation lifecycle.
    void clearAfterDrain() {
        reservations.clear();
        {
            std::lock_guard guard(filteredMutex);
            filtered.clear();
        }
        for (auto &worker : workers) {
            std::lock_guard lock(worker.mutex);
            worker.clear();
        }
        metrics.snapshotHits = 0;
        metrics.snapshotMisses = 0;
        metrics.decorationSkips = 0;
    }
};
}
