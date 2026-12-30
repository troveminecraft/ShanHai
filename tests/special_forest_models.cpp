#undef NDEBUG
#include "native/features/SpecialForestModels.h"
#include "native/NativeReservations.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <tuple>

namespace {
using namespace nativegen;
using namespace nativegen::features;

// One fixed scene has wet mangroves west of X=1000 and dry pale forest east
// of it. Ordinary and dense candidates at the same grid key sample different
// world coordinates, so both namespaces can contain an accepted model.
struct Query {
    mutable int calls = 0;
    mutable bool failSurface = false;
    Surface surface(int x, int, bool) const {
        ++calls;
        if (failSurface) {
            failSurface = false;
            throw std::runtime_error("injected surface failure");
        }
        Surface s;
        s.height = 140;
        s.H = .8;
        s.biome = x < 1000 ? forest_capabilities::Mangrove : forest_capabilities::Pale;
        if (x < 1000) {
            s.water = 143;
            s.basinWater = 143;
            s.closedBasin = true;
            s.basinWeight = .9;
        }
        return s;
    }
    bool mangroveBasinAt(int x, int) const {
        ++calls;
        return x < 1000;
    }
    bool mangroveBasinArea(int x, int, int) const {
        ++calls;
        return x < 1000;
    }
    int material(Surface const &s, int, int, int) const {
        ++calls;
        return s.biome == forest_capabilities::Mangrove ? 85 : 4;
    }
    bool plantingGround(Surface const &, int, int) const {
        ++calls;
        return true;
    }
    bool plantKept(Surface const &, int, int) const {
        ++calls;
        return true;
    }
    bool structureBlocked(int, int) const {
        ++calls;
        return false;
    }
    double ecologyWeight(Surface const &) const {
        ++calls;
        return 1.;
    }
    ForestCherryExclusion centralCherryGrove(int, int) const {
        ++calls;
        return {};
    }
    double forestNoise(double, double) const {
        ++calls;
        return 0.;
    }
};

auto orderedCells(ForestModel const &model) {
    std::vector<std::tuple<int, int, int, uint16_t, uint8_t>> result;
    for (auto const &c : model.cells)
        result.emplace_back(c.x, c.y, c.z, c.block, c.phase);
    return result;
}

void ownership() {
    constexpr uint32_t seed = 0x915ef58;
    SpecialForestOptions const options{true, true, false, true, true, 576};
    SpecialForestSites sites(seed);
    SpecialForestModels models(seed);
    Query query;
    std::shared_ptr<ForestModel> ordinary, dense;
    int key = 0;
    for (int gx = 100; gx < 124; ++gx) {
        auto a = models.model(gx, 100, false, options, sites, query);
        auto b = models.model(gx, 100, true, options, sites, query);
        if (a->tree.height && b->tree.height) {
            ordinary = a;
            dense = b;
            key = gx;
            break;
        }
    }
    assert(ordinary && dense && ordinary != dense);
    assert(ordinary->tree.biome == forest_capabilities::Pale);
    assert(dense->tree.biome == forest_capabilities::Mangrove);
    auto ordinaryCells = orderedCells(*ordinary), denseCells = orderedCells(*dense);
    assert(!ordinaryCells.empty() && !denseCells.empty());
    int calls = query.calls;
    assert(models.model(key, 100, false, options, sites, query) == ordinary);
    assert(models.model(key, 100, true, options, sites, query) == dense);
    assert(query.calls == calls);

    for (int n = 0; n < 200; ++n)
        models.model(300 + n, 100, false, options, sites, query);
    assert(orderedCells(*ordinary) == ordinaryCells);
    calls = query.calls;
    assert(models.model(key, 100, true, options, sites, query) == dense);
    assert(query.calls == calls);
    auto rebuilt = models.model(key, 100, false, options, sites, query);
    assert(rebuilt != ordinary && orderedCells(*rebuilt) == ordinaryCells);

    for (int n = 0; n < 200; ++n)
        models.model(300 + n, 100, true, options, sites, query);
    assert(orderedCells(*dense) == denseCells);
    calls = query.calls;
    assert(models.model(key, 100, false, options, sites, query) == rebuilt);
    assert(query.calls == calls);
    auto rebuiltDense = models.model(key, 100, true, options, sites, query);
    assert(rebuiltDense != dense && orderedCells(*rebuiltDense) == denseCells);

    // A failed candidate must leave both the candidate and model caches empty
    // for that key. The second request must execute the sampler and recover.
    SpecialForestSites retrySites(seed);
    SpecialForestModels retryModels(seed);
    Query retry;
    retry.failSurface = true;
    bool threw = false;
    try {
        retryModels.model(key, 100, false, options, retrySites, retry);
    } catch (std::runtime_error const &e) {
        threw = std::string(e.what()) == "injected surface failure";
    }
    assert(threw);
    calls = retry.calls;
    auto recovered = retryModels.model(key, 100, false, options, retrySites, retry);
    assert(retry.calls > calls && recovered->tree.height && orderedCells(*recovered) == ordinaryCells);
    calls = retry.calls;
    assert(retryModels.model(key, 100, false, options, retrySites, retry) == recovered);
    assert(retry.calls == calls);
}

void liveReservations() {
    constexpr uint32_t seed = 0x915ef58;
    SpecialForestOptions const options{true, true, false, true, true, 576};
    SpecialForestSites sites(seed);
    SpecialForestModels models(seed);
    Query query;
    NativeReservations clear;
    auto first = models.local(1200, 1200, 16, options, sites, query, clear);
    assert(!first.empty());
    int x = first.front()->tree.x, z = first.front()->tree.z;
    NativeReservations atAnchor({{x, z, x, z}});
    auto blocked = models.local(1200, 1200, 16, options, sites, query, atAnchor);
    assert(blocked.size() + 1 == first.size());
    for (auto const &model : blocked)
        assert(model->tree.x != x || model->tree.z != z);
    auto restored = models.local(1200, 1200, 16, options, sites, query, clear);
    assert(restored == first);
    // These smaller forests historically reserve by anchor. A nearby reserved
    // column is handled by the writer and must not discard the whole model.
    NativeReservations besideAnchor({{x + 1, z, x + 1, z}});
    auto beside = models.local(1200, 1200, 16, options, sites, query, besideAnchor);
    assert(beside == first);
    auto disabled = options;
    disabled.enabled = false;
    int calls = query.calls;
    assert(models.local(1200, 1200, 16, disabled, sites, query, clear).empty());
    assert(query.calls == calls);
}
}

int main() {
    ownership();
    liveReservations();
    std::cout << "special forest model ownership, cache isolation, retry and live reservations passed\n";
}
