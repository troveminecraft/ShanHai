#pragma once
#include "rules/VillageGrowth.h"
#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace terrain_runtime {

// The two native hooks apply only during the synchronous createStructureStart
// that requested them. Every call, including a plain one, masks its caller.
// Return the captured callable together with the start created by that call.
template <class Factory> class VillageJigsawScope {
    using Budget = worldgen_rules::VillageGrowthBudget;
    inline static thread_local VillageJigsawScope *current = nullptr;
    VillageJigsawScope *previous = current;
    Factory *capture;
    Budget const *growth;
    std::size_t scanned = 0;
    int buildings = 0;

    VillageJigsawScope(Factory *destination, Budget const *budget) noexcept
        : capture(destination), growth(budget) {
        current = this;
    }
    ~VillageJigsawScope() {
        current = previous;
    }
    VillageJigsawScope(VillageJigsawScope const &) = delete;
    VillageJigsawScope &operator=(VillageJigsawScope const &) = delete;

  public:
    template <class Owner> struct Candidate {
        // Keep the callable alive until the start has been destroyed.
        Factory factory;
        Owner start;
        void replaceWith(Candidate &&next) {
            start = std::move(next.start);
            factory = std::move(next.factory);
        }
    };

    template <class Create>
    static auto create(bool captureFactory, Budget const *budget, Create &&nativeCreate) {
        Factory factory{};
        auto start = [&] {
            VillageJigsawScope scope(captureFactory ? &factory : nullptr, budget);
            return std::invoke(std::forward<Create>(nativeCreate));
        }();
        return Candidate<decltype(start)>{std::move(factory), std::move(start)};
    }

    static int builderDepth(int nativeDepth, Factory const &factory) {
        if (!current)
            return nativeDepth;
        if (current->capture)
            *current->capture = factory;
        return current->growth ? std::max(nativeDepth, current->growth->depth) : nativeDepth;
    }

    template <class Pieces, class IsBuilding>
    static bool allowsPiece(Pieces const &pieces, IsBuilding &&isBuilding) {
        auto *scope = current;
        if (!scope || !scope->growth)
            return true;
        // The builder appends to its piece list. Inspect its new suffix in
        // native order before each placement and apply the original two caps.
        for (; scope->scanned < pieces.size(); ++scope->scanned)
            scope->buildings += std::invoke(isBuilding, pieces[scope->scanned]);
        return scope->buildings < scope->growth->buildings &&
               pieces.size() < static_cast<std::size_t>(scope->growth->pieces);
    }
};

// Clone and move every lot into private ownership before publishing any
// pieces or population flags. The native bounds pass must see the replacement
// list, so retain the original pieces and bounds until that pass succeeds.
template <class Pieces, class Box, class Lots, class Clone, class Move, class UpdateBounds>
void replaceVillageLots(Pieces &pieces, Box &box, std::vector<bool> &population, Lots const &lots,
                        Clone &&clone, Move &&move, UpdateBounds &&updateBounds) {
    Pieces nextPieces;
    std::vector<bool> nextPopulation;
    nextPieces.reserve(lots.size());
    nextPopulation.reserve(lots.size());
    for (auto const &lot : lots) {
        auto piece = std::invoke(clone, lot);
        if (!piece)
            throw std::runtime_error("Native village piece factory returned null");
        std::invoke(move, *piece, lot);
        nextPieces.push_back(std::move(piece));
        nextPopulation.push_back(lot.populate);
    }
    auto originalBox = box;
    pieces.swap(nextPieces);
    try {
        std::invoke(std::forward<UpdateBounds>(updateBounds));
    } catch (...) {
        pieces.swap(nextPieces);
        box = originalBox;
        throw;
    }
    population.swap(nextPopulation);
}

} // namespace terrain_runtime
