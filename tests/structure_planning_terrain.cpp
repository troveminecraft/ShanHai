#include "../src/runtime/StructurePlanningTerrain.h"
#include <fstream>
#include <future>
#include <iostream>
#include <tuple>

using State = terrain_runtime::StructurePlanningTerrain;
using Gate = terrain_runtime::WorldTasks;
using Field = terrain_kernel::Field;
using Json = terrain_kernel::J;

static void check(bool value, char const *message) {
    if (!value)
        throw std::runtime_error(message);
}
template <class Operation> static void expectFailure(Operation &&run, char const *message) {
    try {
        run();
    } catch (std::exception const &) {
        return;
    }
    throw std::runtime_error(message);
}
static auto sample(Field &terrain) {
    auto s = terrain.surface(32768, 32768, false);
    return std::tuple(s.height, s.water, s.biome, s.kind, s.cliffLow);
}

int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    Json source;
    std::ifstream(argv[1]) >> source;
    source["config"]["villageSpacing"] = 20;
    source["config"]["orderedVillages"] = 1;
    source["config"]["sharedRules"]["revision"] = "saved-revision";
    Json metadata{{"biomeNames", {"plains", "forest"}}};
    if (source.contains("capabilityProfile"))
        metadata["capabilityProfile"] = source.at("capabilityProfile");
    auto originalMetadata = metadata;
    std::filesystem::path cache = argv[2];

    State world;
    Gate tasks;
    auto silent = [](auto const &, auto const &) {};
    auto fresh = [&] {
        check(!world.field() && !world.context() && world.recipe().is_null() && world.biomeNames().empty() &&
                  !world.unbounded() && world.villageSpacing() == 32 &&
                  world.villageReach() == worldgen_rules::VillageReach,
              "failed initialization published a partial world");
    };
    auto unknownNames = metadata;
    unknownNames.erase("biomeNames");
    expectFailure([&] { world.open(source, unknownNames, true, cache, tasks, silent); },
                  "missing biome list accepted");
    auto wrongProfile = metadata;
    wrongProfile["capabilityProfile"] = "invalid-world";
    expectFailure([&] { world.open(source, wrongProfile, true, cache, tasks, silent); },
                  "invalid profile accepted");
    auto wrongOption = source;
    wrongOption["config"]["villageSpacing"] = "twenty";
    expectFailure([&] { world.open(wrongOption, metadata, true, cache, tasks, silent); },
                  "invalid spacing accepted");
    expectFailure(
        [&] {
            world.open(source, metadata, true, cache, tasks,
                       [](auto const &, auto const &) { throw std::runtime_error("report"); });
        },
        "report failure swallowed");
    fresh();
    check(!tasks.snapshot().accepting && tasks.snapshot().epoch == 0, "failed setup admitted tasks");
    tasks.open();
    {
        auto admitted = tasks.enter();
        expectFailure([&] { world.open(source, metadata, true, cache, tasks, silent); },
                      "open gate accepted replacement");
        fresh();
        check(tasks.snapshot().epoch == 1 && tasks.snapshot().running == 1,
              "existing admitted task disturbed");
    }
    tasks.closeAndWait();

    // Reconstruct the 0.4.11 effective recipe in its original order.
    auto fieldInput = source;
    auto &rules = fieldInput["config"]["sharedRules"];
    rules["source"] = "llbds";
    rules["revision"] = worldgen_rules::StructurePlanRevision;
    rules["villageSizeClasses"] = true;
    auto effective = fieldInput;
    auto &expectedRules = effective["config"]["sharedRules"];
    expectedRules["villageSpacing"] = 20;
    expectedRules["villageReach"] = worldgen_rules::OrderedVillageReach;
    bool reported = false;
    world.open(source, metadata, true, cache, tasks, [&](auto const &previous, Json const &actualRules) {
        fresh();
        check(previous == "saved-revision" && actualRules == expectedRules, "effective rule report differs");
        reported = true;
    });
    check(reported && tasks.snapshot().accepting && world.recipe() == effective, "world failed to publish");
    metadata["biomeNames"][0] = "changed";
    check(world.biomeNames() == std::vector<std::string>{"plains", "forest"},
          "biome names borrowed from metadata");
    auto liveField = world.field();
    auto liveContext = world.context();
    auto const *liveRecipe = &world.recipe();
    Field expectedField(fieldInput);
    check(sample(*liveField) == sample(expectedField), "different live terrain from original Field snapshot");
    bool liveBounds = expectedField.unbounded();
    check(world.unbounded() == liveBounds, "live admission bounds differ");
    world.open(Json{}, Json{}, false, cache, tasks,
               [](auto const &, auto const &) { throw std::runtime_error("reopened"); });
    check(world.field() == liveField && tasks.snapshot().epoch == 2, "double open replaced live field");

    {
        auto auditInput = effective;
        auditInput["config"]["villageSpacing"] = 16;
        auditInput["config"]["orderedVillages"] = 0;
        if (auditInput.contains("regionalGeneration"))
            auditInput["regionalGeneration"]["boundsMode"] = liveBounds ? "finite" : "infinite";
        auto auditContext = std::make_shared<terrain_kernel::Context>();
        Field audited(auditInput, auditContext);
        State other;
        Gate otherGate;
        other.open(source, originalMetadata, true, cache / "other", otherGate, silent);
        auto otherField = other.field();
        auto otherContext = other.context();
        Field catalog(other.recipe(), otherContext);
        auto const *otherRecipe = &other.recipe();
        State::ScopedUse outer(world, audited, auditInput, auditContext);
        auto const *auditRecipe = &world.recipe();
        auditInput["config"]["villageSpacing"] = 32;
        check(auditRecipe->at("config").at("villageSpacing") == 16 && world.field() == &audited &&
                  world.context() == auditContext && world.villageSpacing() == 16 &&
                  world.villageReach() == worldgen_rules::VillageReach &&
                  world.unbounded() == audited.unbounded(),
              "audit recipe, bounds, or Field binding differs");
        {
            State::ScopedUse otherCatalog(other, catalog);
            check(world.field() == &audited && &world.recipe() == auditRecipe,
                  "different owner masked outer audit");
            check(other.field() == &catalog && &other.recipe() == otherRecipe &&
                      other.context() == otherContext,
                  "catalog changed its owner's recipe or context");
            Field auditCatalog(world.recipe(), world.context());
            State::ScopedUse inner(world, auditCatalog);
            check(world.field() == &auditCatalog && &world.recipe() == auditRecipe &&
                      world.context() == auditContext,
                  "nested catalog failed to inherit audit configuration");
            expectFailure([&] { State::ScopedUse rejected(world, audited, wrongOption, auditContext); },
                          "invalid nested override accepted");
            check(world.field() == &auditCatalog, "failed override replaced outer scope");
            struct PlannerFailure {};
            try {
                State::ScopedUse aliased(world, audited, world.recipe(), world.context());
                check(world.field() == &audited && world.recipe() == *auditRecipe &&
                          &world.recipe() != auditRecipe,
                      "aliased audit recipe lost");
                throw PlannerFailure{};
            } catch (PlannerFailure const &) {
            }
            check(world.field() == &auditCatalog && &world.recipe() == auditRecipe,
                  "exception lost enclosing catalog");
            auto reader = std::async(std::launch::async, [&] {
                auto work = tasks.enter();
                if (world.field() != liveField || &world.recipe() != liveRecipe ||
                    world.context() != liveContext || world.villageSpacing() != 20 ||
                    world.villageReach() != worldgen_rules::OrderedVillageReach ||
                    world.unbounded() != liveBounds || other.field() != otherField)
                    return false;
                Field prefill(world.recipe(), world.context());
                return prefill.generationHeight() == expectedField.generationHeight();
            });
            check(reader.get(), "parallel prefill observed the temporary binding");
        }
        check(world.field() == &audited && other.field() == otherField, "nested owners did not restore");
        outer.restore();
        check(world.field() == liveField && &world.recipe() == liveRecipe && world.context() == liveContext,
              "live field or recipe lost");
        otherGate.closeAndWait();
        other.releaseFieldAfterDrain();
    }
    std::weak_ptr<terrain_kernel::Context> previous = liveContext;
    liveContext.reset();
    tasks.closeAndWait();
    world.releaseFieldAfterDrain();
    check(!world.field() && !world.context() && previous.expired() && !world.unbounded() &&
              world.recipe() == effective,
          "runtime release did not preserve metadata phase");
    world.clearMetadataAfterDrain();
    check(world.biomeNames().empty() && world.recipe() == Json::object(), "metadata release failed");
    originalMetadata["biomeNames"] = {"ocean"};
    source["config"]["orderedVillages"] = 0;
    source["config"]["villageSpacing"] = 17;
    world.open(source, originalMetadata, true, cache / "reopen", tasks, silent);
    check(world.biomeNames() == std::vector<std::string>{"ocean"} && world.villageSpacing() == 32 &&
              world.villageReach() == worldgen_rules::VillageReach &&
              world.unbounded() == world.field()->unbounded(),
          "world reopen retained old settings");
    tasks.closeAndWait();
    world.releaseFieldAfterDrain();
    world.clearMetadataAfterDrain();
    std::cout
        << "structure planning terrain ownership, admitted publication, scoped queries, and reload passed\n";
}
