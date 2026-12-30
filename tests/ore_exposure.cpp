#undef NDEBUG
#include "native/features/OreExposure.h"
#include "native/features/SurfaceFinish.h"
#include <cassert>
#include <iostream>

using namespace nativegen;
namespace exposure = nativegen::features;

namespace nativegen {
// Compile the production adapter, without constructing a Field or Engine.
// These probes establish material/planner order and coordinate conventions.
struct OreExposureAdapter {
    struct Material {
        int block = 2, calls = 0;
        std::array<int, 3> last{};
        int material(Surface const &, int x, int y, int z) {
            ++calls;
            last = {x, y, z};
            return block;
        }
    } field;
    struct Noise {
        double value = 0;
        mutable std::vector<std::pair<double, double>> positions;
        double at(double x, double z) const {
            positions.push_back({x, z});
            return value;
        }
    } fractureNoise, landscapeNoise;
    using ClosedRiftColumn = exposure::ClosedRiftColumn;
    using DetailSite = exposure::DetailSite;
    using GrottoRun = exposure::GrottoRun;
    exposure::GrottoColumns grottoRuns;
    exposure::GrottoColumns const *grottoColumns() const {
        return grottoRuns.empty() ? nullptr : &grottoRuns;
    }
    struct Rift {
        double cut = 0;
    } selectedRift;
    ClosedRiftColumn plannedRift{};
    DetailSite selectedDetail{};
    std::vector<std::pair<int, int>> riftQueries, detailQueries;
    int lifts = 0, geometries = 0, lastTop = 0;
    double lift = 5;
    int Height = 576;
    Rift riftAt(int x, int z) {
        riftQueries.push_back({x, z});
        return selectedRift;
    }
    double snowBodyLift(double, double, Rift) {
        ++lifts;
        return lift;
    }
    ClosedRiftColumn closedRiftGeometry(int, int, int top, Rift, double, double) {
        ++geometries;
        lastTop = top;
        return plannedRift;
    }
    DetailSite detailSite(int gx, int gz) {
        detailQueries.push_back({gx, gz});
        return selectedDetail;
    }
#include "native/FinalTerrainOres.inc"
};
}

namespace {
struct Noise {
    double broad = 0, fine = 0;
    mutable int calls = 0;
    double at(double, double) const {
        return (++calls % 2) ? broad : fine;
    }
};
Surface glacier(double value = 1) {
    Surface s;
    s.height = 200;
    s.glacier = value;
    s.superGlacier = .8;
    return s;
}

void adapterOrder() {
    OreExposureAdapter a;
    auto s = glacier();
    a.field.block = 0;
    assert(a.finalOreAir(s, 32767, 42, 32751));
    assert(a.field.calls == 1 && (a.field.last == std::array{32767, 42, 32751}));
    assert(a.riftQueries.empty() && a.detailQueries.empty() && a.fractureNoise.positions.empty() &&
           a.landscapeNoise.positions.empty());
    a.field.block = 2;
    assert(!a.finalOreAir(s, 32767, 42, 32751));
    assert((a.riftQueries == std::vector<std::pair<int, int>>{{-1, -17}}));
    assert((a.detailQueries == std::vector<std::pair<int, int>>{{-1, -1}, {0, -1}, {-1, 0}, {0, 0}}));
    assert(a.fractureNoise.positions.empty()); // cut==0 must avoid noise and lift
    assert(!a.finalOreAir(s, 32767, 43, 32751));
    assert(a.field.calls == 3 && a.riftQueries.size() == 1 && a.detailQueries.size() == 4);

    // The first original-material call also wins over a cached solid result.
    a.field.block = 0;
    assert(a.finalOreAir(s, 32767, 43, 32751));
    assert(a.field.calls == 4);
    OreExposureAdapter cold;
    cold.selectedRift.cut = 1;
    cold.lift = 5.75;
    assert(!cold.finalOreAir(s, 32767, 42, 32751));
    assert(cold.lifts == 1 && cold.geometries == 1 && cold.lastTop == 204);
    assert(cold.fractureNoise.positions.size() == 2);
    assert((cold.fractureNoise.positions[0] == std::pair{-1 / 110., -17 / 110.}));
    assert((cold.fractureNoise.positions[1] == std::pair{-1 / 110. + 37., -17 / 110. - 61.}));
}

void ordinaryAndGrotto() {
    // World (-1,-17) is local column 255 of chunk (-1,-2), not chunk (0,-1).
    OreExposureAdapter a;
    a.grottoRuns[key2(-1, -2)] = {{0, 10, 20, 0}, {255, 30, 40, 8}, {255, -10, -5, 0}, {255, -10, -5, 2}};
    for (double weight : {0., .65}) {
        auto s = glacier(weight);
        for (int y : {-11, -10, -8, -5, -4, 10, 35})
            assert(a.finalOreAir(s, 32767, y, 32751) == (y >= -10 && y <= -5));
    }
    assert(a.riftQueries.empty() && a.detailQueries.empty());
    assert(a.fractureNoise.positions.empty() && a.landscapeNoise.positions.empty());
    auto s = glacier(std::nextafter(.65, 1.));
    assert(a.finalOreAir(s, 32767, -8, 32751));
    assert(a.riftQueries.size() == 1 && a.detailQueries.size() == 4);
    assert(a.landscapeNoise.positions.empty()); // grotto wins before geometry noise
    assert(!a.finalOreAir(s, 32767, -4, 32751));
    assert(a.riftQueries.size() == 1 && a.detailQueries.size() == 4);
    // Neighbor column zero has its own inclusive interval.
    assert(a.finalOreAir(glacier(.65), 32752, 10, 32736));
    assert(a.finalOreAir(glacier(.65), 32752, 20, 32736));
    assert(!a.finalOreAir(glacier(.65), 32752, 21, 32736));
}

void coldPlannerGates() {
    // Closed-rift safety gates remain narrower than detail-site gates. River,
    // lake, wetland, and inundation exclusions disable both kinds of ice planning.
    for (int gate = 0; gate < 9; ++gate) {
        auto s = glacier();
        OreExposureAdapter a;
        a.selectedRift.cut = 1;
        if (gate == 0)
            s.kind = 1;
        if (gate == 1)
            s.river = 1;
        if (gate == 2)
            s.lake = 1;
        if (gate == 3)
            s.fluvialType = 1;
        if (gate == 4)
            s.wetland = .010001;
        if (gate == 5)
            s.water = s.height;
        if (gate == 6)
            s.scarp = .010001;
        if (gate == 7)
            s.cliffLow = -32767;
        if (gate == 8)
            s.superGlacier = .02;
        assert(!a.finalOreAir(s, 32768, 80, 32768));
        assert(a.riftQueries.empty() && a.fractureNoise.positions.empty());
        bool details = gate == 3 || gate == 6 || gate == 7 || gate == 8;
        assert(a.detailQueries.size() == (details ? 4 : 0));
    }
    // Equal safety thresholds qualify, and type/range filtering happens before
    // a planner-produced detail can become a cached tunnel description.
    for (int type : {0, 1, 2, 3})
        for (int offset : {24, 25}) {
            OreExposureAdapter a;
            auto s = glacier();
            s.scarp = s.wetland = .01;
            a.selectedDetail = {offset, 0, 100, type, 24, 3.14159265358979323846};
            bool air = a.finalOreAir(s, 32768, 121, 32768);
            assert(air == (type == 3 && offset == 24));
            assert(a.riftQueries.size() == 1 && a.detailQueries.size() == 4);
        }
}

void cacheOwnership() {
    Noise noise;
    exposure::OreExposureView view(nullptr, noise);
    exposure::OreExposureCache cache;
    std::unordered_map<int, int> builds;
    auto build = [&](exposure::OreHaloCarves &, int x, int z) {
        assert(z == -9);
        ++builds[x];
    };
    auto s = glacier();
    for (int x = 0; x < 1024; ++x)
        assert(!cache.afterMaterialAir(s, x + 32768, 80, 32759, view, build));
    assert(builds.size() == 1024);
    // A hit must not refresh FIFO order; an ordinary lookup must not admit a key.
    assert(!cache.afterMaterialAir(s, 32768, 81, 32759, view, build));
    assert(!cache.afterMaterialAir(glacier(.65), 60000, 80, 32759, view, build));
    assert(!cache.afterMaterialAir(s, 32768 + 1024, 80, 32759, view, build));
    assert(!cache.afterMaterialAir(s, 32769, 80, 32759, view, build));
    assert(builds[1] == 1);
    assert(!cache.afterMaterialAir(s, 32768, 80, 32759, view, build));
    assert(builds[0] == 2);
    assert(!cache.afterMaterialAir(s, 32769, 80, 32759, view, build));
    assert(builds[1] == 2);
    assert(noise.calls == 0);

    // Entries own interval values. Providers, their indices and their closures
    // may disappear after the call; no cached GrottoRun pointer may dangle.
    exposure::OreExposureCache retained;
    {
        exposure::GrottoColumns local;
        local[key2(-1, -2)] = {{255, -10, -5, 0}, {255, 30, 40, 8}};
        assert(retained.afterMaterialAir(s, 32767, -8, 32751, exposure::OreExposureView{&local, noise},
                                         [](exposure::OreHaloCarves &, int, int) {}));
    }
    auto noBuild = [](exposure::OreHaloCarves &, int, int) { assert(false); };
    assert(retained.afterMaterialAir(s, 32767, -8, 32751, view, noBuild));
    assert(!retained.afterMaterialAir(s, 32767, 35, 32751, view, noBuild));
}

void riftIntervals() {
    Noise noise;
    exposure::OreExposureView view(nullptr, noise);
    auto s = glacier();
    s.superGlacier = 0;
    exposure::OreHaloCarves a;
    a.rift = {true, 100, -80, 2, 2, 4};
    for (int y : {-80, -60, -59, -58, 0, 97, 100, 101})
        assert(exposure::oreCarveAir(s, 0, y, 0, a, view) == (y > -59 && y <= 100));
    // Crossing the opening leaves the historical three-block roof intact.
    a.rift.distance = std::nextafter(2., 3.);
    assert(exposure::oreCarveAir(s, 0, 97, 0, a, view));
    assert(!exposure::oreCarveAir(s, 0, 98, 0, a, view));
    a.rift = {true, 100, 0, 8, 2, 4}; // outer lining reaches its floor
    assert(!exposure::oreCarveAir(s, 0, 1, 0, a, view));
    a.rift = {true, 100, 100, 2, 2, 4};
    assert(!exposure::oreCarveAir(s, 0, 100, 0, a, view));
    a.rift = {true, 100, 0, 2, 2, 0};
    assert(exposure::oreCarveAir(s, 0, 100, 0, a, view));
    assert(noise.calls == 0);
}

void lateralAlcoves() {
    Noise noise{.55, 0};
    exposure::OreExposureView view(nullptr, noise);
    auto s = glacier();
    exposure::OreHaloCarves a;
    a.rift = {true, 100, 0, 7, 2, 4};
    for (int y : {83, 84, 88, 92, 93})
        assert(exposure::oreCarveAir(s, 0, y, 0, a, view) == (y >= 84 && y <= 92));
    noise.broad = .20;
    assert(!exposure::oreCarveAir(s, 0, 88, 0, a, view));
    noise.broad = std::nextafter(.20, 1.);
    assert(exposure::oreCarveAir(s, 0, 88, 0, a, view));
    assert(!exposure::oreCarveAir(s, 0, 91, 0, a, view));
    noise.fine = -.49;
    assert(exposure::oreCarveAir(s, 0, 91, 0, a, view));
    assert(!exposure::oreCarveAir(s, 0, 92, 0, a, view));
    s.superGlacier = .5;
    noise.calls = 0;
    assert(!exposure::oreCarveAir(s, 0, 88, 0, a, view));
    assert(noise.calls == 0);
    s.superGlacier = std::nextafter(.5, 1.);
    noise.fine = 0;
    a.rift.distance = 2 + 4 + 1.7;
    noise.calls = 0;
    assert(!exposure::oreCarveAir(s, 0, 88, 0, a, view));
    assert(noise.calls == 0);
    a.rift.distance = std::nextafter(a.rift.distance, 0.);
    assert(exposure::oreCarveAir(s, 0, 88, 0, a, view));
    // Conservative grotto air precedes all lateral noise, even if a later run
    // describes rock over the same interval.
    a.grotto = {{80, 90, 0}, {80, 90, 2}};
    noise.calls = 0;
    assert(exposure::oreCarveAir(s, 0, 88, 0, a, view));
    assert(noise.calls == 0);
}

void detailTunnels() {
    Noise noise;
    exposure::OreExposureView view(nullptr, noise);
    auto s = glacier();
    exposure::OreHaloCarves a;
    a.details.push_back({0, 0, 100, 3, 24, 0});
    for (int y : {97, 98, 100, 102, 103})
        assert(exposure::oreCarveAir(s, 0, y, 0, a, view) == (y >= 98 && y <= 102));
    for (int y : {118, 119, 121, 123, 124})
        assert(exposure::oreCarveAir(s, 24, y, 0, a, view) == (y >= 119 && y <= 123));
    assert(!exposure::oreCarveAir(s, -1, 100, 0, a, view));
    assert(!exposure::oreCarveAir(s, 25, 122, 0, a, view));
    assert(!exposure::oreCarveAir(s, 0, 100, 3, a, view));
    assert(!exposure::oreCarveAir(s, 0, 100, -3, a, view));
    assert(noise.calls == 0);
}
}

int main() {
    adapterOrder();
    ordinaryAndGrotto();
    coldPlannerGates();
    cacheOwnership();
    riftIntervals();
    lateralAlcoves();
    detailTunnels();
    std::cout
        << "PASS ore exposure: material-first, negative coordinates, FIFO capacity, owned intervals, rift/detail boundaries\n";
}
