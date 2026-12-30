#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <utility>

namespace terrain_runtime {

enum class TemplateGroup { Village, Mansion, Fossil };

// Readiness belongs to the bound world's native structure manager. Only the
// result is shared with readers. The level thread executes the loader while
// holding the host's existing stage lock.
class StructureTemplateWarmup {
    std::array<std::atomic_bool, 3> readyGroups{};

  public:
    bool ready(TemplateGroup group) const noexcept {
        return readyGroups[static_cast<std::size_t>(group)].load(std::memory_order_acquire);
    }

    // A mansion candidate can become available after its templates warm.
    // Both planning and publishing an empty reservation use this decision.
    bool extraPlanReady(int type, bool mansionHabitatAvailable) const noexcept {
        constexpr int mansionType = 7;
        return type != mansionType || (mansionHabitatAvailable && ready(TemplateGroup::Mansion));
    }

    template <class Mutex, class Eligible, class Load, class Report>
    void warm(TemplateGroup group, Mutex &stage, Eligible &&eligible, Load &&load, Report &&report) {
        if (ready(group) || !std::invoke(std::forward<Eligible>(eligible)))
            return;
        std::lock_guard lock(stage);
        if (ready(group))
            return;
        auto batch = std::invoke(std::forward<Load>(load));
        // A failed load propagates with the group still cold. Once loading has
        // succeeded a diagnostic failure must not undo it or reload templates.
        readyGroups[static_cast<std::size_t>(group)].store(true, std::memory_order_release);
        std::invoke(std::forward<Report>(report), batch);
    }

    // The host has drained its jobs and disabled warming before this phase.
    // Clearing by group retains the original order of journal/registry cleanup.
    void clearAfterDrain(TemplateGroup group) noexcept {
        readyGroups[static_cast<std::size_t>(group)].store(false, std::memory_order_release);
    }
};

} // namespace terrain_runtime
