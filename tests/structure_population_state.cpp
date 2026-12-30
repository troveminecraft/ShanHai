#include "runtime/StructurePopulationState.h"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, char const *why) {
    if (!value)
        throw std::runtime_error(why);
}
}

int main() {
    try {
        using namespace worldgen_rules;
        using State = terrain_runtime::StructurePopulationState<int>;
        using J = nlohmann::json;
        State first, second;
        StructureBox clip{{-16, -64, 0}, {-1, 511, 15}};
        ChunkPosition anchor{-4, 7};
        first.installLedger({{"structureEntries", J::object()}, {"world", "first"}}, true);
        second.installLedger({{"structureEntries", J::object()}, {"world", "second"}}, true);
        check(first.entities.enqueue(first.ledger, 11, clip, "village", anchor, 42), "first job lost");
        check(second.entities.enqueue(second.ledger, 21, clip, "village", anchor, 42),
              "other world reused pending key");
        J durable;
        auto claimed = first.entities.claimReady(
            first.ledger, [](auto const &) { return true; }, [&](J const &ledger) { durable = ledger; });
        check(claimed.size() == 1 && durable == first.ledger, "claim was not persisted before exposure");
        auto key = claimed.front().key;
        completeStructureEntityClaim(first.ledger, key, J::array({{{"id", 101}}}));
        durable = first.ledger;
        first.entityTicks = first.iglooTicks = 19;
        first.villageCursor = first.iglooCursor = 3;
        first.recovery.enqueue(true, 100, -100);
        first.recovery.deferredCursor = "first-world-owner";
        first.clearAfterDrain();
        check(!first.ready && first.entities.pending.empty() && first.entities.queued.empty() &&
                  first.ledger.empty(),
              "world close retained pending handles or enabled an empty ledger");
        check(first.recovery.pending.empty() && first.recovery.queued.empty() &&
                  first.recovery.deferredCursor.empty() && first.entityTicks == 0 && first.iglooTicks == 0 &&
                  first.villageCursor == 0 && first.iglooCursor == 0,
              "world-local scheduling state crossed a close boundary");
        check(second.ready && second.entities.pending.size() == 1 &&
                  second.entities.pending.front().start == 21 && second.ledger.at("world") == "second",
              "closing another world changed this world's population");

        // A new native handle after reload must obey the durable ownership claim.
        first.installLedger(durable, true);
        check(!first.entities.enqueue(first.ledger, 99, clip, "village", anchor, 42),
              "reloaded completed population was scheduled again");
        check(first.entities.enqueue(first.ledger, 31, clip, "outpost", {0, 0}, 42),
              "retirement setup failed");
        check(first.entities.enqueue(first.ledger, 32, clip, "outpost", {1, 0}, 42),
              "retirement setup failed");
        first.entities.discardRetiredHandles([](int handle) { return handle == 32; });
        check(first.entities.pending.size() == 1 && first.entities.pending.front().start == 32 &&
                  first.ledger.at("structureEntries").at(key).at("state") == "completed",
              "handle retirement retained a stale pointer or erased a durable claim");

        auto &recovery = first.recovery;
        for (int i = 0; i < 64; ++i)
            check(recovery.enqueue(true, i, -i), "recovery capacity shrank");
        check(!recovery.enqueue(true, 100, 100) && !recovery.enqueue(true, 2, -2),
              "recovery bound or dedup changed");
        check(recovery.pop() == std::optional{std::tuple{true, 0, 0}}, "recovery FIFO order changed");
        check(recovery.enqueue(true, 0, 0), "retired recovery key remained blocked");
        for (int i = 1; i < 64; ++i)
            check(recovery.pop() == std::optional{std::tuple{true, i, -i}}, "recovery sequence changed");
        check(recovery.pop() == std::optional{std::tuple{true, 0, 0}} && !recovery.pop(),
              "recovery drain inconsistent");
        first.installLedger({{"invalid", true}}, false);
        check(!first.ready, "disabled ledger was enabled by state ownership");
        first.clearAfterDrain();
        first.clearAfterDrain();
        std::cout << "population ownership, durable claims, retirement and bounded recovery passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
