#include "rules/ScatteredExecution.h"
#include "runtime/StructurePlanState.h"
#include "runtime/StructureStartOwnership.h"
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace {
void require(bool ok, char const *detail) {
    if (!ok)
        throw std::runtime_error(detail);
}
template <class Fn> void expectError(std::string_view message, Fn run) {
    try {
        run();
    } catch (std::runtime_error const &error) {
        require(error.what() == message, error.what());
        return;
    }
    throw std::runtime_error("Expected planning failure");
}

struct Start {
    virtual ~Start() = default;
};
struct ScatteredStart : Start {};
template <class Handle> struct Plan {
    Handle *start = nullptr;
    int floor = -1;
};
using State = terrain_runtime::StructurePlanState<Plan<Start>, Plan<ScatteredStart>, Plan<Start>>;
using Audit = std::vector<std::unique_ptr<Start>>;
struct Feature {
    std::mutex lock;
    std::unordered_map<int, std::unique_ptr<Start>> owned;
    std::mutex *mCacheMutex = &lock;
    decltype(owned) *mCachedStructures = &owned;
};

void recursivePlansAndRejections() {
    State state;
    int calls = 0;
    State::Anchor key{-3, 7};
    auto &parent = state.planExtra({0, -3, 7}, [&](auto &extra) {
        ++calls;
        auto &village = state.planVillage(key, [&](auto &current) {
            ++calls;
            current.floor = 90;
            auto &nested =
                state.planVillage(key, [](auto &) { throw std::runtime_error("rebuilt village"); });
            require(&nested == &current && nested.floor == 90, "reentry did not reuse the published node");
        });
        extra.floor = village.floor;
    });
    require(calls == 2 && parent.floor == 90, "nested family planning failed");
    auto &rejected =
        state.planExtra({0, -3, 7}, [](auto &) { throw std::runtime_error("rebuilt rejection"); });
    require(&rejected == &parent && !rejected.start, "rejected plan or its diagnostic state was lost");
}

void fragmentFailureRetainsSafeRejection() {
    State state;
    Audit audit;
    std::vector<State::Anchor> anchors{{-2, 3}};
    expectError("Invalid scattered fragment recipe", [&] {
        state.planScattered({-2, 3}, [&](auto &plan) {
            auto start = std::make_unique<ScatteredStart>();
            terrain_runtime::PopulationAnchorAppend pending(anchors, {-2, 3});
            plan.floor = 92;
            // The top exceeds the supported Y511 bound.
            worldgen_rules::planScatteredFragments(13, {-2, 3}, 11, {{-32, 92, 48}, {-30, 513, 60}}, 92, 511);
            terrain_runtime::publishPlannedStart(plan, start, &audit, [](auto &) {});
            pending.commit();
        });
    });
    auto &rejected =
        state.planScattered({-2, 3}, [](auto &) { throw std::runtime_error("retried bad fragment"); });
    require(!rejected.start && rejected.floor == 92 && audit.empty() && anchors.size() == 1,
            "interrupted plan retained a start or a population anchor");
}

void nativeAndAuditOwners() {
    Feature feature;
    Audit audit;
    Audit *live = nullptr;
    Plan<ScatteredStart> accepted;
    auto start = std::make_unique<ScatteredStart>();
    auto *original = start.get();
    terrain_runtime::publishPlannedStart(accepted, start, live, [&](auto &owner) {
        require(!accepted.start, "borrow visible before registration");
        terrain_runtime::storeNativeStart(feature, 4, owner);
        require(!accepted.start && feature.owned.at(4).get() == original, "native transfer ordering");
    });
    require(accepted.start == original && !start && audit.empty(),
            "accepted start did not reach native cache");

    Plan<Start> collision;
    auto occupied = std::make_unique<Start>();
    std::vector<State::Anchor> anchors{{-3, 7}};
    expectError("Native structure cache owner collision", [&] {
        terrain_runtime::publishPlannedStart(collision, occupied, live, [&](auto &owner) {
            terrain_runtime::PopulationAnchorAppend pending(anchors, {-3, 7});
            terrain_runtime::storeNativeStart(feature, 4, owner);
            pending.commit();
        });
    });
    require(!collision.start && occupied && anchors.size() == 1 && feature.owned.at(4).get() == original,
            "collision replaced an existing owner or leaked a new reference");

    Plan<Start> audited;
    terrain_runtime::publishPlannedStart(
        audited, occupied, &audit, [](auto &) { throw std::runtime_error("audit touched native registry"); });
    require(audited.start == audit.front().get() && !occupied && feature.owned.size() == 1,
            "audit ownership");
    struct FailingAudit {
        void push_back(std::unique_ptr<Start>) {
            throw std::runtime_error("audit allocation failed");
        }
    } failing;
    auto doomed = std::make_unique<Start>();
    Plan<Start> failed;
    expectError("audit allocation failed",
                [&] { terrain_runtime::publishPlannedStart(failed, doomed, &failing, [](auto &) {}); });
    require(!failed.start && !doomed, "failed allocation left a borrowed pointer to a destroyed object");
}

void villageSurvey() {
    struct Ground {
        int height = 100, water = 90, biome = 8;
        double lake = 0, river = 0, volcanic = 0, stone = 0, iceHabitat = 0;
    };
    worldgen_rules::ChunkPosition anchor{-3, 2};
    for (int rise : {10, 11}) {
        std::vector<State::Anchor> seen;
        int style = worldgen_rules::villageSiteStyle(anchor, [&](int x, int z) {
            seen.emplace_back(x, z);
            Ground surface;
            if (x == -48 && z == 0)
                surface.height += rise;
            return surface;
        });
        require(seen[0] == State::Anchor{-48, 32} && seen[1] == State::Anchor{-80, 0} &&
                    seen[2] == State::Anchor{-48, 0},
                "survey order changed at negative chunk coordinates");
        if (rise == 10)
            require(style == 2 && seen.size() == 10 && seen.back() == State::Anchor{-16, 64},
                    "ten-block relief");
        else
            require(style == -1 && seen.size() == 3, "eleven-block relief should stop survey early");
    }
    State::Anchor center{-48, 32};
    for (int biome : {7, 8}) {
        std::vector<State::Anchor> seen;
        auto selected = worldgen_rules::villageTemplateBiome(anchor, [&](int x, int z) {
            seen.emplace_back(x, z);
            Ground ground;
            ground.biome = seen.back() == center ? biome : 7;
            return ground;
        });
        require(selected == biome && seen.size() == 10 && seen[0] == center &&
                    seen[1] == State::Anchor{-80, 0} && seen[5] == center,
                "template survey lost the exact biome within a shared style or skipped the center resample");
    }
    std::vector<State::Anchor> seen;
    auto wetCenter = [&](int x, int z) {
        seen.emplace_back(x, z);
        Ground ground;
        if (seen.back() == center)
            ground.water = ground.height;
        return ground;
    };
    require(!worldgen_rules::villageTemplateBiome(anchor, wetCenter) &&
                seen == std::vector<State::Anchor>{center},
            "native template site sampled past an unsuitable center");
    seen.clear();
    require(worldgen_rules::villageSiteStyle(anchor, wetCenter) == -1 && seen.size() == 6 &&
                seen[1] == State::Anchor{-80, 0} && seen.back() == center,
            "layout survey skipped its original corner checks");
}
} // namespace

int main() {
    try {
        recursivePlansAndRejections();
        fragmentFailureRetainsSafeRejection();
        nativeAndAuditOwners();
        villageSurvey();
        std::cout << "PASS plan reentry, fragment failure, owner transfer, collision and village survey\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
