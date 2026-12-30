#pragma once

#include "../ForestCapabilities.h"
#include "../TerrainKernel.h"
#include "../WorldTasks.h"
#include "../rules/StructureRules.h"
#include <atomic>
#include <cassert>
#include <optional>
#include <string>
#include <utility>

namespace terrain_runtime {

// The host serializes the shared planning Field under its stage lock. Prefill
// workers borrow the live recipe and context throughout their admitted task.
class StructurePlanningTerrain {
    using Field = terrain_kernel::Field;
    using ContextPtr = terrain_kernel::ContextPtr;
    using Json = terrain_kernel::J;

    struct VillageSettings {
        int spacing, reach;

        static VillageSettings from(Json const &recipe) {
            auto const &config = recipe.at("config");
            return {worldgen_rules::configuredVillageSpacing(config.value("villageSpacing", 32)),
                    config.value("orderedVillages", 0) >= 1 ? worldgen_rules::OrderedVillageReach
                                                            : worldgen_rules::VillageReach};
        }
    };

    struct World {
        Json recipe;
        std::vector<std::string> biomeNames;
        ContextPtr context;
        std::unique_ptr<Field> field;

        void swap(World &other) noexcept {
            recipe.swap(other.recipe);
            biomeNames.swap(other.biomeNames);
            context.swap(other.context);
            field.swap(other.field);
        }
    } live;

    std::atomic_int liveSpacing{32}, liveReach{worldgen_rules::VillageReach};
    std::atomic_bool liveUnbounded{false};

    struct Binding {
        StructurePlanningTerrain const *owner;
        Field *field;
        Json const *recipe;
        ContextPtr context;
        VillageSettings village;
        Binding const *previous;
    };
    // Trivial TLS. The frames and their borrowed objects live on the native
    // caller's stack. No thread-exit cleanup refers to a closed world.
    inline static thread_local Binding const *current = nullptr;
    Binding const *binding() const noexcept {
        auto *value = current;
        while (value && value->owner != this)
            value = value->previous;
        return value;
    }

  public:
    StructurePlanningTerrain() = default;
    StructurePlanningTerrain(StructurePlanningTerrain const &) = delete;
    StructurePlanningTerrain &operator=(StructurePlanningTerrain const &) = delete;

    Field *field() const noexcept {
        auto active = binding();
        return active ? active->field : live.field.get();
    }
    Json const &recipe() const noexcept {
        auto active = binding();
        return active ? *active->recipe : live.recipe;
    }
    ContextPtr const &context() const noexcept {
        auto active = binding();
        return active ? active->context : live.context;
    }
    std::vector<std::string> const &biomeNames() const noexcept {
        return live.biomeNames;
    }
    // The chunk admission predicate runs before acquiring a WorldTasks lease.
    // Its live path can read this flag even while the Field is being released.
    bool unbounded() const {
        auto active = binding();
        return active ? active->field->unbounded() : liveUnbounded.load();
    }
    int villageSpacing() const noexcept {
        auto active = binding();
        return active ? active->village.spacing : liveSpacing.load();
    }
    int villageReach() const noexcept {
        auto active = binding();
        return active ? active->village.reach : liveReach.load();
    }

    // Build in locals and publish the completed state before opening admission.
    // The Field and its cache identity see the historical rule snapshot, before
    // the adapter records effective village spacing and reach in its recipe.
    template <class Report>
    void open(Json nextRecipe, Json const &metadata, bool modern, std::filesystem::path const &regionalCache,
              WorldTasks &tasks, Report &&report, ContextPtr const &regionalOwner = {}) {
        if (live.field)
            return;
        World next;
        next.recipe = std::move(nextRecipe);
        forest_capabilities::requireMatch(next.recipe, metadata);
        forest_capabilities::requireHost(metadata, modern);
        next.biomeNames = metadata.at("biomeNames").get<std::vector<std::string>>();
        auto &rules = next.recipe["config"]["sharedRules"];
        auto savedRevision = rules.value("revision", std::string{});
        rules["source"] = "llbds";
        rules["revision"] = worldgen_rules::StructurePlanRevision;
        rules["villageSizeClasses"] = true;
        next.context = std::make_shared<terrain_kernel::Context>(regionalOwner);
        next.context->storage(next.recipe, regionalCache);
        next.field = std::make_unique<Field>(next.recipe, next.context);
        bool unboundedWorld = next.field->unbounded();
        auto village = VillageSettings::from(next.recipe);
        rules["villageSpacing"] = village.spacing;
        rules["villageReach"] = village.reach;
        std::forward<Report>(report)(savedRevision, std::as_const(rules));

        tasks.open([&]() noexcept {
            live.swap(next);
            liveSpacing.store(village.spacing);
            liveReach.store(village.reach);
            liveUnbounded.store(unboundedWorld);
        });
    }

    // Preserve the host's two release phases and native delegate lifetimes.
    void releaseFieldAfterDrain() noexcept {
        liveUnbounded.store(false);
        live.field.reset();
        live.context.reset();
    }
    void clearMetadataAfterDrain() {
        live.recipe = Json::object();
        live.biomeNames.clear();
    }

    class ScopedUse {
        std::optional<Json> auditRecipe;
        Binding frame;
        bool active = true;

      public:
        // Catalogs own their mutable Field across ticks. Bind it without moving
        // ownership or changing the effective recipe of an enclosing scope.
        ScopedUse(StructurePlanningTerrain const &owner, Field &catalogField) noexcept
            : frame{&owner,
                    &catalogField,
                    &owner.recipe(),
                    owner.context(),
                    {owner.villageSpacing(), owner.villageReach()},
                    current} {
            current = &frame;
        }

        // The audit may supply the live recipe or one borrowed from an outer
        // audit. Copy and validate it before linking this frame.
        ScopedUse(StructurePlanningTerrain const &owner, Field &auditField, Json const &recipe,
                  ContextPtr const &auditContext)
            : auditRecipe(recipe),
              frame{&owner, &auditField, &*auditRecipe, auditContext, VillageSettings::from(*auditRecipe),
                    current} {
            current = &frame;
        }
        ScopedUse(ScopedUse const &) = delete;
        ScopedUse &operator=(ScopedUse const &) = delete;
        void restore() noexcept {
            if (active) {
                assert(current == &frame);
                current = frame.previous;
                active = false;
            }
        }
        ~ScopedUse() {
            restore();
        }
    };
};
} // namespace terrain_runtime
