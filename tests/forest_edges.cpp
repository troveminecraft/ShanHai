#undef NDEBUG
#include "native/features/ForestEdges.h"
#include "native/features/BroadleafSites.h"
#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {
using namespace nativegen;
using namespace nativegen::features;
struct Terrain {
    int calls = 0;
    bool fail = false;
    std::vector<std::pair<int, int>> sampled;
    Surface surface(int x, int z, bool rock) {
        assert(!rock);
        ++calls;
        if (fail) {
            fail = false;
            throw std::runtime_error("surface failed");
        }
        sampled.emplace_back(x, z);
        Surface s;
        s.biome = x < 0 ? 10 : 12;
        return s;
    }
    double ecologyTreeWeight(Surface const &) const {
        return 1.;
    }
    double ecologyHeight(Surface const &) const {
        return 100.;
    }
};
void priority() {
    Terrain terrain;
    std::vector<int> calls;
    bool coniferValue = false, birchValue = false, jungleValue = false;
    auto conifer = [&](Surface const &) {
        calls.push_back(1);
        return coniferValue;
    };
    auto broadleaf = [&](Surface const &s) {
        calls.push_back(2);
        return broadleafHabitat(s, terrain, conifer);
    };
    auto birch = [&](Surface const &) {
        calls.push_back(3);
        return birchValue;
    };
    auto jungle = [&](Surface const &) {
        calls.push_back(4);
        return jungleValue;
    };
    ForestEdgeView view{terrain, conifer, broadleaf, birch, jungle};
    Surface s;
    s.biome = 9;
    assert(forestFamily(s, view) == 2);
    assert((calls == std::vector<int>{1, 2, 1})); // Broadleaf still performs its own conifer exclusion.
    calls.clear();
    coniferValue = true;
    assert(forestFamily(s, view) == 1 && (calls == std::vector<int>{1}));
    coniferValue = false;
    s.biome = 12;
    s.wetland = .3;
    calls.clear();
    assert(forestFamily(s, view) == 5 && (calls == std::vector<int>{1, 2, 3, 4}));
    s.wetland = 0;
    assert(forestFamily(s, view) == 6);
    birchValue = true;
    jungleValue = true;
    assert(forestFamily(s, view) == 3);
}
void nodes() {
    Terrain terrain;
    auto no = [](Surface const &) { return false; };
    ForestEdgeView view{terrain, no, no, no, no};
    ForestEdges edges;
    assert(edges.interior(-8, -8, 5, view) == .5 && terrain.calls == 4);
    auto first = terrain.sampled;
    assert((first == std::vector<std::pair<int, int>>{{-16, -16}, {0, -16}, {-16, 0}, {0, 0}}));
    assert(edges.interior(-8, -8, 6, view) == .5 && terrain.calls == 4);
    for (int i = 1; i <= 1023; ++i)
        edges.interior(i * 64, 64, 5, view);
    assert(terrain.calls == 4096);
    edges.interior(-8, -8, 5, view);
    assert(terrain.calls == 4096);
    edges.interior(1024 * 64, 64, 5, view);
    int before = terrain.calls;
    assert(edges.interior(-8, -8, 5, view) == .5 && terrain.calls == before + 4);
    // A failed miss never becomes a cached family; the next request retries it.
    Terrain failed;
    failed.fail = true;
    ForestEdgeView retryView{failed, no, no, no, no};
    ForestEdges retry;
    bool threw = false;
    try {
        retry.interior(-8, -8, 5, retryView);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw && retry.interior(-8, -8, 5, retryView) == .5 && failed.calls == 5);
    int sampled = failed.calls;
    retry.interior(-8, -8, 5, retryView);
    assert(failed.calls == sampled);
}
}
int main() {
    priority();
    nodes();
    std::cout << "forest family priority, node order, FIFO and retry passed\n";
}
