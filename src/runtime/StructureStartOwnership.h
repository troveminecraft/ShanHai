#pragma once
#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace terrain_runtime {

// Called under the host's stage lock. A plan borrows a start only after
// the audit or native owner successfully accepts it.
template <class Plan, class Owner, class AuditStarts, class PublishLive>
void publishPlannedStart(Plan &plan, Owner &start, AuditStarts *audit, PublishLive &&publishLive) {
    auto *borrowed = start.get();
    if (audit)
        audit->push_back(std::move(start));
    else
        std::forward<PublishLive>(publishLive)(start);
    plan.start = borrowed;
}

// The feature has its own mutex inside the stage lock. A collision leaves
// the original native owner in place.
template <class Feature, class Position, class Owner>
void storeNativeStart(Feature &feature, Position const &position, Owner &start) {
    std::unique_lock lock(*feature.mCacheMutex);
    if (!feature.mCachedStructures->try_emplace(position, std::move(start)).second)
        throw std::runtime_error("Native structure cache owner collision");
}

// Population anchors are appended at their historical planning stage.
// Roll back this specific insertion if a later checkpoint or transfer fails.
class PopulationAnchorAppend {
    using Anchors = std::vector<std::pair<int, int>>;
    Anchors *anchors;
    Anchors::difference_type position;

  public:
    PopulationAnchorAppend(Anchors &index, Anchors::value_type anchor)
        : anchors(&index), position(static_cast<Anchors::difference_type>(index.size())) {
        index.push_back(anchor);
    }
    PopulationAnchorAppend(PopulationAnchorAppend const &) = delete;
    PopulationAnchorAppend &operator=(PopulationAnchorAppend const &) = delete;
    void commit() noexcept {
        anchors = nullptr;
    }
    ~PopulationAnchorAppend() {
        if (anchors)
            anchors->erase(anchors->begin() + position);
    }
};

} // namespace terrain_runtime
