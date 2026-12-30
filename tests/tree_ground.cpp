#undef NDEBUG
#include "native/features/TreeGround.h"
#include "native/NativeReservations.h"
#include "recipe/GenerationProfile.h"
#include <cassert>
#include <iostream>

namespace {
using nativegen::Surface;
using nativegen::features::TreeGround;
using nativegen::features::TreeGroundOptions;
using nativegen::features::TreeGroundView;

enum class Query { Reservation, Rock, Material };
struct Call {
    Query query;
    int x, y, z, rock;
    bool operator==(Call const &) const = default;
};
struct Terrain {
    std::vector<Call> &trace;
    int top = 4, below = 3, resolvedRock = 1;
    void surfaceRock(Surface &s, int x, int z) {
        trace.push_back({Query::Rock, x, s.height, z, s.rock});
        s.rock = resolvedRock;
    }
    int material(Surface const &s, int x, int y, int z) {
        trace.push_back({Query::Material, x, y, z, s.rock});
        return y == s.height ? top : below;
    }
};
struct Reservations {
    std::vector<Call> &trace;
    bool hit = false;
    bool contains(int x, int z) const {
        trace.push_back({Query::Reservation, x, 0, z, 0});
        return hit;
    }
};
struct Fixture {
    TreeGround ground;
    std::vector<Call> trace;
    Terrain terrain{trace};
    Reservations areas{trace};
    TreeGroundOptions options{11, false, true, true};
    bool allowed(Surface const &s, int x = -51, int z = -33, bool checkReservations = false) {
        trace.clear();
        return ground.allowed(s, x, z, checkReservations, options, TreeGroundView{terrain, areas});
    }
};
Surface lowland(int height = 127) {
    Surface s;
    s.height = height;
    return s;
}

void reservationsAndHabitats() {
    Fixture f;
    auto s = lowland();
    s.fluvialType = 1;
    f.areas.hit = true;
    assert(!f.allowed(s, -51, -33, true));
    assert((f.trace == std::vector<Call>{{Query::Reservation, -51, 0, -33, 0}}));
    assert(!f.allowed(s) && f.trace.empty());
    s.fluvialType = 0;
    assert(f.allowed(s) && f.trace.size() == 1); // Footprints bypass the reservation.
    assert(!f.allowed(s, -51, -33, true) &&
           f.trace.size() == 1); // A cached soil decision cannot override it.

    for (int veto = 0; veto < 6; ++veto) {
        s = lowland();
        if (veto == 0)
            s.river = .0001;
        if (veto == 1)
            s.riverDeposit = true;
        if (veto == 2)
            s.kind = 2;
        if (veto == 3)
            s.kind = 3;
        if (veto == 4)
            s.water = s.height;
        if (veto == 5)
            s.lava = s.height;
        f.options.treeSubstrates = true;
        assert(!f.allowed(s) && f.trace.empty());
        f.options.treeSubstrates = false;
        assert(f.allowed(s) && f.trace.empty());
    }
    s = lowland();
    s.fluvialType = 1;
    assert(!f.allowed(s) && f.trace.empty()); // Always checked, even for oldest recipes.

    // Exercise the real indexed reservations, including inclusive signed cell edges.
    std::vector<std::array<int, 4>> regions{{-65, -65, -64, -64}, {63, 63, 64, 64}};
    for (int n = 0; n < 8; ++n)
        regions.push_back({500 + n, 500, 500 + n, 501});
    nativegen::NativeReservations areas(std::move(regions));
    TreeGroundView view(f.terrain, areas);
    for (int p : {-66, -65, -64, -63, 62, 63, 64, 65}) {
        bool reserved = p == -65 || p == -64 || p == 63 || p == 64;
        assert(f.ground.allowed(lowland(), p, p, true, f.options, view) == !reserved);
        assert(f.ground.allowed(lowland(), p, p, false, f.options, view));
    }
}

void iceEcotones() {
    Fixture f;
    f.options.treeSubstrates = false;
    auto s = lowland();
    s.iceHabitat = .05;
    // Historical lottery at seed 11 passes (-17,-33) and rejects (-51,-33).
    assert(f.allowed(s, -17, -33) && !f.allowed(s, -51, -33));
    s.iceHabitat = .005;
    assert(f.allowed(s, -51, -33));
    s.iceHabitat = .10;
    assert(!f.allowed(s, -17, -33));
    f.options.gradualIceEcotone = true;
    assert(f.allowed(s, -51, -33));
    s.iceHabitat = std::nextafter(.60, 0.);
    assert(f.allowed(s));
    s.iceHabitat = .60;
    assert(!f.allowed(s));
    for (int ice : {2, 42, 143, 9}) {
        s.iceGround = ice;
        s.iceHabitat = .01;
        assert(f.allowed(s) == (ice == 9));
        s.iceHabitat = 0;
        assert(f.allowed(s));
    }
    assert(f.trace.empty());
}

void substrateMaterials() {
    Fixture f;
    auto s = lowland();
    s.rock = 1;
    s.rockCap = 1;
    f.options.rootedTreeSoil = false;
    for (int block : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 32, 33, 42, 43, 48, 80, 85, 189}) {
        f.terrain.top = block;
        bool allowed = block != 5 && block != 6 && block != 42 && block != 8 && block != 9 && block != 43;
        assert(f.allowed(s) == allowed);
        assert((f.trace == std::vector<Call>{{Query::Material, -51, 127, -33, 1}}));
    }
    f.options.rootedTreeSoil = true;
    s.rockCap = 0;
    int x = -800;
    for (int block :
         {0, 1, 2, 3, 4, 5, 6, 8, 9, 32, 33, 42, 43, 48, 80, 85, nativegen::forest_palette::PaleMoss}) {
        f.terrain.top = block;
        bool rooted = block == 3 || block == 4 || block == 32 || block == 33 || block == 80 || block == 85 ||
                      block == nativegen::forest_palette::PaleMoss;
        assert(f.allowed(s, x, 33) == rooted);
        assert((f.trace == std::vector<Call>{{Query::Material, x, 127, 33, 0}}));
        ++x;
    }
    assert(s.rock == 1); // The caller's Surface remains available to later tree passes.
    f.terrain.top = 7;
    for (int height : {-64, 319, 511})
        for (int support : {2, 3, 7, 85, nativegen::forest_palette::PaleMoss}) {
            f.terrain.below = support;
            s.height = height;
            assert(f.allowed(s, x, 33) ==
                   (support == 3 || support == 85 || support == nativegen::forest_palette::PaleMoss));
            assert((f.trace == std::vector<Call>{{Query::Material, x, height, 33, 0},
                                                 {Query::Material, x, height - 1, 33, 0}}));
            ++x;
        }
}

void rockThresholds() {
    Fixture f;
    int x = -400;
    auto query = [&](Surface const &s, bool resolve, int rock) {
        assert(f.allowed(s, x, -97));
        if (resolve) {
            assert((f.trace == std::vector<Call>{{Query::Rock, x, s.height, -97, s.rock},
                                                 {Query::Material, x, s.height, -97, rock}}));
        } else {
            assert((f.trace == std::vector<Call>{{Query::Material, x, s.height, -97, rock}}));
        }
        ++x;
    };
    f.terrain.resolvedRock = 0;
    auto s = lowland();
    s.rock = 1;
    s.rockCap = 1;
    s.scarp = .05;
    s.coast = .45;
    s.stone = std::nextafter(.5, 0.);
    s.cliffLow = -32768;
    query(s, true, 0);
    auto forced = s;
    forced.scarp = std::nextafter(.05, 1.);
    query(forced, false, 1);
    forced = s;
    forced.coast = std::nextafter(.45, 1.);
    query(forced, false, 1);
    forced = s;
    forced.stone = .5;
    query(forced, false, 1);
    forced = s;
    forced.cliffLow = -32767;
    forced.rockCap = 0;
    query(forced, false, 1);
    s.rockCap = 0;
    query(s, false, 0);
}

void workerCache() {
    Fixture f;
    auto s = lowland();
    for (int x = -4096; x < 4096; ++x) {
        f.terrain.top = x % 2 == 0 ? 4 : 2;
        assert(f.allowed(s, x, -33) == (x % 2 == 0));
        assert(f.trace.size() == 1);
    }
    assert(f.allowed(s, -4096, -33) && f.trace.empty());
    assert(!f.allowed(s, -4095, -33) && f.trace.empty());
    // A hit does not refresh FIFO order. An early habitat veto does not admit a column.
    s.fluvialType = 1;
    assert(!f.allowed(s, 4096, -33) && f.trace.empty());
    s.fluvialType = 0;
    assert(f.allowed(s, -4096, -33) && f.trace.empty());
    f.terrain.top = 4;
    assert(f.allowed(s, 4096, -33) && f.trace.size() == 1);
    assert(!f.allowed(s, -4095, -33) && f.trace.empty());
    assert(f.allowed(s, -4096, -33) && f.trace.size() == 1);
    assert(f.allowed(s, -4095, -33) && f.trace.size() == 1);
    Fixture other;
    other.terrain.top = 2;
    assert(!other.allowed(s, -4096, -33) && other.trace.size() == 1);
}

void historicalRecipes() {
    for (int revision : {178, 179, 192, 193})
        for (bool substrate : {false, true}) {
            auto data = nativegen::J{{"version", "karma-terrain-2." + std::to_string(revision) + ".0"},
                                     {"config", {{"cave", nativegen::J::object()}}}};
            if (substrate)
                data["rivers"] = {{"treeSubstrates", true}};
            terrain_recipe::GenerationProfile profile(data);
            Fixture f;
            f.options = {11, profile.historical.gradualIceEcotone, profile.river.treeSubstrates,
                         profile.historical.rootedTreeSoil};
            f.terrain.top = 7;
            f.terrain.below = 2;
            auto s = lowland();
            assert(f.allowed(s) == (!substrate || revision < 179));
            assert(f.trace.size() == (!substrate ? 0 : revision < 179 ? 1 : 2));
            f.terrain.top = 4;
            s.iceHabitat = .10;
            assert(f.allowed(s, -17, -33) == (revision >= 193));
        }
}
}

int main() {
    reservationsAndHabitats();
    iceEcotones();
    substrateMaterials();
    rockThresholds();
    workerCache();
    historicalRecipes();
    std::cout
        << "PASS tree ground: recipe gates, reservations, signed anchors, support queries, per-worker 8192 FIFO\n";
}
