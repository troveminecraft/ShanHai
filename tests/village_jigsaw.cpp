#include "runtime/VillageJigsawScope.h"
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

namespace {
using Factory = std::function<int()>;
using Jigsaw = terrain_runtime::VillageJigsawScope<Factory>;
using Budget = worldgen_rules::VillageGrowthBudget;
struct Injected {};

void check(bool ok, char const *message) {
    if (!ok)
        throw std::runtime_error(message);
}
Factory factory(int identity) {
    return [identity] { return identity; };
}

struct Trace {
    int depth{};
    std::vector<unsigned> classified;
    std::vector<int> draws;
    std::vector<bool> allowed;
    bool operator==(Trace const &) const = default;
};
// Drive the same append-only piece sequence and RNG through the old and new
// hook decisions. The native origin consumes a draw only if placement runs.
template <class Depth, class Allow> Trace drive(unsigned seed, int nativeDepth, Depth depth, Allow allow) {
    Trace trace;
    trace.depth = depth(nativeDepth);
    worldgen_rules::StructureRandom random(seed);
    std::vector<unsigned> pieces;
    for (int step = 0; step < trace.depth * 8; ++step) {
        bool ok = allow(pieces, [&](unsigned piece) {
            trace.classified.push_back(piece);
            return piece % 4 == 0;
        });
        trace.allowed.push_back(ok);
        if (!ok)
            break;
        int draw = random.nextInt(10000);
        trace.draws.push_back(draw);
        pieces.push_back(static_cast<unsigned>(draw));
    }
    return trace;
}
Trace previous(unsigned seed, int depth, Budget const *budget) {
    std::size_t scanned = 0;
    int buildings = 0;
    return drive(
        seed, depth, [&](int input) { return budget ? std::max(input, budget->depth) : input; },
        [&](auto const &pieces, auto classify) {
            if (budget) {
                for (; scanned < pieces.size(); ++scanned)
                    buildings += classify(pieces[scanned]);
                if (buildings >= budget->buildings ||
                    pieces.size() >= static_cast<std::size_t>(budget->pieces))
                    return false;
            }
            return true;
        });
}
auto create(unsigned seed, int depth, bool ordered, Budget const *budget, int id) {
    return Jigsaw::create(ordered, budget, [&] {
        return drive(
            seed, depth, [&](int input) { return Jigsaw::builderDepth(input, factory(id)); },
            [](auto const &pieces, auto classify) { return Jigsaw::allowsPiece(pieces, classify); });
    });
}

void recipesAndNativeSequence() {
    std::array<bool, 3> scales{};
    for (int x = -20; x <= 20; ++x) {
        auto seed = worldgen_rules::placementSeed(x, -3, worldgen_rules::VillageSalt, 42);
        auto budget = worldgen_rules::villageGrowthBudget({x, -3}, 42, 4, 45);
        scales[budget.scale / 3 - 1] = true;
        for (bool ordered : {false, true}) {
            // A recipe predating size classes creates only this native baseline.
            auto baseline = create(seed, 6, ordered, nullptr, 1);
            check(baseline.start == previous(seed, 6, nullptr), "baseline changed depth, traversal or draws");
            check(bool(baseline.factory) == ordered && (!ordered || baseline.factory() == 1),
                  "plain village captured a factory or ordered village missed its own");
            // The expanded native RNG restarts with the same baseline seed.
            auto expanded = create(seed, 6, ordered, &budget, 2);
            check(expanded.start == previous(seed, 6, &budget),
                  "expansion changed depth, checked suffix, cutoff or draws");
            check(bool(expanded.factory) == ordered && (!ordered || expanded.factory() == 2),
                  "expanded factory belonged to the baseline");
            check(!expanded.start.draws.empty() &&
                      baseline.start.draws.front() == expanded.start.draws.front(),
                  "expansion observed an advanced baseline RNG");
        }
    }
    check(scales == std::array<bool, 3>{true, true, true}, "fixture missed a growth class");
    for (Budget limit : {Budget{3, 200, 5, 12}, Budget{3, 1, 400, 12}}) {
        auto expanded = create(19, 30, true, &limit, 7);
        check(expanded.start == previous(19, 30, &limit) && expanded.start.depth == 30 &&
                  !expanded.start.allowed.back(),
              "native depth, equality cutoff or piece/building cap changed");
    }
}

void nestedCallsAndFallback() {
    Budget outerBudget{3, 1, 8, 16}, innerBudget{6, 10, 20, 22};
    std::vector<unsigned> oneBuilding{4};
    auto house = [](unsigned n) { return n == 4; };
    auto noScan = [](unsigned) -> bool { throw std::runtime_error("plain native call scanned growth"); };
    auto outer = Jigsaw::create(true, &outerBudget, [&] {
        check(Jigsaw::builderDepth(6, factory(11)) == 16 && !Jigsaw::allowsPiece(oneBuilding, house),
              "outer budget was not applied");
        auto plain = Jigsaw::create(false, nullptr, [&] {
            check(Jigsaw::builderDepth(6, factory(22)) == 6 && Jigsaw::allowsPiece(oneBuilding, noScan),
                  "ordinary nested call inherited a growth budget");
            return 22;
        });
        check(!plain.factory, "plain nested call captured its caller's factory");
        try {
            Jigsaw::create(true, &innerBudget, [&]() -> int {
                check(Jigsaw::builderDepth(6, factory(33)) == 22 && Jigsaw::allowsPiece(oneBuilding, house),
                      "nested expansion inherited outer state");
                throw Injected{};
            });
        } catch (Injected const &) {
        }
        check(!Jigsaw::allowsPiece(oneBuilding, noScan),
              "exception lost the outer count or rescanned old pieces");
        return 11;
    });
    check(outer.start == 11 && outer.factory() == 11 && Jigsaw::builderDepth(5, factory(4)) == 5 &&
              Jigsaw::allowsPiece(oneBuilding, noScan),
          "nested or failed creation replaced the outer factory");

    auto baseline = Jigsaw::create(true, nullptr, [] {
        Jigsaw::builderDepth(6, factory(1));
        return 1;
    });
    {
        auto rejected = Jigsaw::create(true, &innerBudget, [] {
            Jigsaw::builderDepth(6, factory(2));
            return 2;
        });
        check(rejected.factory() == 2 && baseline.factory() == 1,
              "a rejected expansion replaced baseline factory");
    }
    auto accepted = Jigsaw::create(true, &innerBudget, [] {
        Jigsaw::builderDepth(6, factory(8));
        Jigsaw::builderDepth(6, factory(9));
        return 9;
    });
    baseline.replaceWith(std::move(accepted));
    check(baseline.start == 9 && baseline.factory() == 9,
          "accepted start and last factory were not selected together");
    auto missing = Jigsaw::create(true, nullptr, [] { return 42; });
    check(!missing.factory, "a candidate without a native constructor borrowed an earlier factory");
}

void threadIsolation() {
    Budget budget{3, 1, 4, 20};
    auto result = Jigsaw::create(true, &budget, [&] {
        Jigsaw::builderDepth(5, factory(1));
        std::exception_ptr failure;
        std::thread worker([&] {
            try {
                check(Jigsaw::builderDepth(5, factory(2)) == 5, "worker inherited caller's budget");
                auto own = Jigsaw::create(true, nullptr, [] {
                    check(Jigsaw::builderDepth(5, factory(3)) == 5, "worker did not get its own budget");
                    return 3;
                });
                check(own.factory() == 3, "worker did not capture its own factory");
            } catch (...) {
                failure = std::current_exception();
            }
        });
        worker.join();
        if (failure)
            std::rethrow_exception(failure);
        return 1;
    });
    check(result.start == 1 && result.factory() == 1, "worker changed caller's capture");
}

struct Piece {
    int &live;
    int value;
    Piece(int &count, int v) : live(count), value(v) {
        ++live;
    }
    ~Piece() {
        --live;
    }
};
struct Lot {
    unsigned prototype;
    int shift;
    bool populate;
};
enum class Fault { Null, Clone, Move, Bounds, None };
void cloneBatch(Fault fault) {
    int live = 0;
    std::vector<std::unique_ptr<Piece>> pieces;
    pieces.push_back(std::make_unique<Piece>(live, 10));
    pieces.push_back(std::make_unique<Piece>(live, 20));
    auto *first = pieces[0].get();
    auto *second = pieces[1].get();
    int box = 20;
    std::vector<bool> population{false, true};
    std::vector<Lot> lots{{0, 1, true}, {1, 2, true}, {0, 3, false}, {1, 4, false}};
    unsigned attempts = 0, moves = 0, bounds = 0;
    bool failed = false;
    try {
        terrain_runtime::replaceVillageLots(
            pieces, box, population, lots,
            [&](Lot lot) -> std::unique_ptr<Piece> {
                check(pieces.size() == 2 && pieces[0].get() == first && pieces[1].get() == second &&
                          population == std::vector<bool>{false, true},
                      "clone saw a partial publication");
                ++attempts;
                if (attempts == 3 && fault == Fault::Null)
                    return {};
                if (attempts == 3 && fault == Fault::Clone)
                    throw Injected{};
                return std::make_unique<Piece>(live, pieces[lot.prototype]->value);
            },
            [&](Piece &clone, Lot lot) {
                if (++moves == 3 && fault == Fault::Move)
                    throw Injected{};
                clone.value += lot.shift;
            },
            [&] {
                ++bounds;
                check(pieces.size() == 4 && population == std::vector<bool>{false, true},
                      "native bounds ran against the originals or saw partial population");
                box = pieces.back()->value;
                if (fault == Fault::Bounds)
                    throw Injected{};
            });
    } catch (Injected const &) {
        failed = true;
    } catch (std::runtime_error const &error) {
        if (fault != Fault::Null ||
            std::string_view(error.what()) != "Native village piece factory returned null")
            throw;
        failed = true;
    }
    check(failed == (fault != Fault::None), "a native failure was swallowed or converted to a shape change");
    if (failed) {
        check(live == 2 && pieces.size() == 2 && pieces[0].get() == first && pieces[1].get() == second &&
                  box == 20 && population == std::vector<bool>{false, true},
              "failed clone, move or bounds changed originals, markers, bounds or live count");
        check(attempts == (fault == Fault::Bounds ? 4u : 3u) && bounds == (fault == Fault::Bounds ? 1u : 0u),
              "failed candidate consumed later clones or skipped bounds rollback");
    } else {
        check(live == 4 && attempts == 4 && moves == 4 && bounds == 1 && box == 24 &&
                  population == std::vector<bool>{true, true, false, false} && pieces[0]->value == 11 &&
                  pieces[1]->value == 22 && pieces[2]->value == 13 && pieces[3]->value == 24,
              "complete clone batch changed lot order, resident markers or bounds");
    }
}
} // namespace

int main() {
    try {
        recipesAndNativeSequence();
        nestedCallsAndFallback();
        threadIsolation();
        for (auto fault : {Fault::Null, Fault::Clone, Fault::Move, Fault::Bounds, Fault::None})
            cloneBatch(fault);
        std::cout
            << "village jigsaw recipe traces, growth caps, scoped factories, nested and failed clone batches passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
