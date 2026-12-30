#undef NDEBUG
#include "native/features/WetDryWriter.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <tuple>

namespace {
using namespace nativegen;
using namespace nativegen::features;
struct Query {
    int ground = 120, biome = 10;
    bool fail = false, trees = true, frozen = false, water = false, arid = false;
    double vegetation = 1.;
    mutable int calls = 0;
    mutable std::vector<bool> rockRequests, reservationRequests;
    NativeReservations const *reserved = nullptr;
    Surface sample() const {
        Surface s;
        s.height = ground;
        s.biome = biome;
        s.glacierVegetation = vegetation;
        if (water) {
            s.water = ground + 2;
            s.lake = true;
            s.wetland = 1.;
            s.lakeFrozen = frozen;
        }
        s.aridType = arid ? 1 : 0;
        return s;
    }
    Surface surface(int, int, bool rock = false) const {
        ++calls;
        rockRequests.push_back(rock);
        if (fail) {
            const_cast<Query *>(this)->fail = false;
            throw std::runtime_error("surface failed");
        }
        return sample();
    }
    bool habitat(Surface const &) const {
        return trees && !water;
    }
    double forestNoise(double, double) const {
        return .5;
    }
    double understoryNoise(double x, double z) const {
        return .5 * std::sin(x + z);
    }
    double interior(int, int, int family) const {
        return family == (biome == 10 ? 5 : 6) ? 1. : 0.;
    }
    double ecologyWeight(Surface const &) const {
        return 1.;
    }
    double ecologyHeight(Surface const &) const {
        return 100.;
    }
    bool blocked(int x, int z, bool reservations = true) const {
        reservationRequests.push_back(reservations);
        return reservations && reserved && reserved->contains(x, z);
    }
    bool plantingGround(Surface const &, int, int) const {
        return true;
    }
    int material(Surface const &, int, int, int) const {
        return 4;
    }
    int seaLevel() const {
        return 100;
    }
};
auto description(WetDryTree const &a) {
    return std::tuple{a.x, a.z, a.g, a.h, a.swamp, a.phase, a.priority};
}
void candidateOwnership() {
    Query query;
    WetDrySites sites(48173);
    int chosen = -1;
    WetDryTree held;
    for (int x = 0; x < 100 && chosen < 0; ++x) {
        query.rockRequests.clear();
        auto a = sites.candidate(x, 0, query);
        if (a.h) {
            chosen = x;
            held = a;
            assert((query.rockRequests == std::vector<bool>{false, true, false, false, false, false}));
        }
        int before = query.calls;
        assert(description(sites.candidate(x, 0, query)) == description(a) && query.calls == before);
    }
    assert(chosen >= 0);
    for (bool reservations : query.reservationRequests)
        assert(!reservations);
    for (int x = 10000; x < 11025; ++x)
        sites.candidate(x, 0, query);
    int before = query.calls;
    assert(description(sites.candidate(chosen, 0, query)) == description(held) && query.calls > before);
    Query bad;
    bad.fail = true;
    WetDrySites retry(48173);
    bool threw = false;
    try {
        retry.candidate(chosen, 0, bad);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw && description(retry.candidate(chosen, 0, bad)) == description(held));
    Query dry;
    dry.biome = 12;
    WetDrySites drySites(48173);
    bool gotDry = false;
    for (int x = -20; x < 20; ++x) {
        auto a = drySites.candidate(x, -1, dry);
        gotDry |= a.h && !a.swamp;
    }
    assert(gotDry);
}
std::vector<uint16_t> render(int height, int x0, int z0, uint32_t seed, bool design, WetDrySites &sites,
                             Query &query, NativeReservations const &reservations) {
    std::vector<uint16_t> raw(256 * height);
    std::array<Surface, 256> surfaces;
    for (int i = 0; i < 256; ++i) {
        surfaces[i] = query.sample();
        raw[i * height + query.ground + 64] = 4;
        if (query.water)
            for (int y = query.ground + 1; y <= query.ground + 2; ++y)
                raw[i * height + y + 64] = 8;
    }
    query.reserved = &reservations;
    drawWetDryEcology(x0, z0, height, seed, design, raw, surfaces, reservations, sites, query);
    return raw;
}
void writing() {
    NativeReservations clear, all({{-1000, -1000, 1000, 1000}});
    for (int height : {384, 576})
        for (int biome : {10, 12}) {
            Query query;
            query.biome = biome;
            query.ground = biome == 12 ? height - 70 : 120;
            WetDrySites sites(48173);
            size_t wood = 0, leaves = 0;
            WetDryTree anchor;
            for (int gz = -3; gz <= 3 && !anchor.h; ++gz)
                for (int gx = -3; gx <= 3 && !anchor.h; ++gx) {
                    auto a = sites.candidate(gx, gz, query);
                    if (sites.accepted(gx, gz, a, query))
                        anchor = a;
                }
            assert(anchor.h);
            int x0 = int(std::floor(anchor.x / 16.)) * 16, z0 = int(std::floor(anchor.z / 16.)) * 16;
            for (int z : {z0 - 16, z0})
                for (int x : {x0 - 16, x0}) {
                    auto open = render(height, x, z, 48173, false, sites, query, clear);
                    auto denied = render(height, x, z, 48173, false, sites, query, all);
                    assert(open == render(height, x, z, 48173, false, sites, query, clear));
                    wood += std::count(open.begin(), open.end(), biome == 10 ? 69 : 89);
                    leaves += std::count(open.begin(), open.end(), biome == 10 ? 11 : 17);
                    for (int i = 0; i < 256; ++i)
                        for (int y = -64; y < height - 64; ++y) {
                            assert(denied[i * height + y + 64] == (y == query.ground ? 4 : 0));
                            if (open[i * height + y + 64] && y != query.ground)
                                assert(y > query.ground && y <= height - 65);
                        }
                }
            assert(wood > 0);
            if (biome == 10)
                assert(leaves > 0);
        }
    Query water;
    water.trees = false;
    water.water = true;
    WetDrySites sites(48173);
    auto lilies = render(576, -16, 0, 48173, false, sites, water, clear);
    assert(std::count(lilies.begin(), lilies.end(), SwampLily) > 0);
    water.frozen = true;
    auto frozen = render(576, -16, 0, 48173, false, sites, water, clear);
    assert(std::count(frozen.begin(), frozen.end(), SwampLily) == 0);
    water.frozen = false;
    water.vegetation = 0;
    assert(render(576, -16, 0, 48173, false, sites, water, clear) == frozen);
    Query drainage;
    drainage.trees = false;
    drainage.arid = true;
    WetDrySites empty(48173);
    auto raw = render(576, -16, 0, 48173, false, empty, drainage, clear);
    for (int i = 0; i < 256; ++i)
        for (int y = -64; y < 512; ++y)
            assert(raw[i * 576 + y + 64] == (y == 120 ? 4 : 0));
}
}
int main() {
    candidateOwnership();
    writing();
    std::cout << "wet/dry FIFO, query order, live reservations, clipping and water boundaries passed\n";
}
