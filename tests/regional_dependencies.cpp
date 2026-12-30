#undef NDEBUG
#include "native/hydrology/WaterRegionPlanner.h"
#include "native/regions/DesertRegions.h"
#include <cassert>
#include <iostream>

using namespace nativegen;
using namespace nativegen::regional;

static void desertCandidates() {
    int rejected = 0, accepted = 0;
    for (int z = -5; z <= 5; ++z)
        for (int x = -5; x <= 5; ++x) {
            std::vector<std::pair<int, int>> center, survey;
            constexpr uint32_t seed = 29;
            auto plan = DesertRegions::build(
                x, z, seed,
                [&](int cx, int cz) {
                    center.emplace_back(cx, cz);
                    return true;
                },
                [&](int cx, int cz) {
                    survey.emplace_back(cx, cz);
                    return true;
                });
            double cx = (x + .40 + .20 * hash01(x, z, seed ^ 63201)) * 6144.,
                   cz = (z + .40 + .20 * hash01(x, z, seed ^ 63203)) * 6144.;
            bool valid = hash01(x, z, seed ^ 63205) < .45;
            J expected{{"valid", valid}, {"x", cx}, {"z", cz}, {"rx", 1900.}, {"rz", 1850.}};
            assert(plan.dump() == expected.dump());
            if (!valid) {
                ++rejected;
                assert(center.empty() && survey.empty());
                continue;
            }
            ++accepted;
            assert(center.size() == 1 &&
                   center.front() == std::make_pair(roundJS(cx) + 32768, roundJS(cz) + 32768));
            assert(survey.size() == 49);
            for (int i = 0; i < 49; ++i)
                assert(survey[i] == std::make_pair(roundJS(cx + (i % 7 - 3) * 880) + 32768,
                                                   roundJS(cz + (i / 7 - 3) * 880) + 32768));
            int calls = 0;
            auto blocked = DesertRegions::build(
                x, z, seed, [](int, int) { return true; }, [&](int, int) { return ++calls < 3; });
            assert(blocked["valid"] == false && calls == 3);
        }
    assert(rejected > 0 && accepted > 0);
}

static void desertInfluence() {
    int coast = 0, interior = 0, absent = 0;
    for (uint32_t seed : {0u, 11u, 30u, 0xffffffffu}) {
        DesertRegions regions;
        Perlin perlin(seedHash(seed, 19001));
        std::map<std::pair<int, int>, std::shared_ptr<J const>> sites;
        auto get = [&](int x, int z) {
            auto &site = sites[{x, z}];
            if (!site)
                site = std::make_shared<J>(DesertRegions::build(
                    x, z, seed, [](int, int) { return true; }, [](int, int) { return true; }));
            return site;
        };
        for (int z = -14520; z < 14520; z += 433)
            for (int x = -13882; x < 14520; x += 371) {
                double expected = 0;
                int gx = int(std::floor(x / 6144.)), gz = int(std::floor(z / 6144.));
                for (int b = gz - 1; b <= gz + 1; ++b)
                    for (int a = gx - 1; a <= gx + 1; ++a) {
                        auto p = get(a, b);
                        if (!p->at("valid").get<bool>())
                            continue;
                        double dx = (x - p->at("x").get<double>()) / 1900.,
                               dz = (z - p->at("z").get<double>()) / 1850.;
                        double distance = std::hypot(dx, dz) + .055 * perlin.at(x / 450., z / 450.);
                        expected = std::max(expected, 1 - smooth(.72, 1.25, distance));
                    }
                int resolves = 0, samples = 0;
                auto result = regions.weight(
                    x, z,
                    [&](int a, int b) {
                        ++resolves;
                        return get(a, b);
                    },
                    [&](double nx, double nz) {
                        ++samples;
                        return perlin.at(nx, nz);
                    });
                assert(result == expected && resolves <= 4 && samples <= 1);
                if (result == 1)
                    ++interior;
                else if (result > 0)
                    ++coast;
                else
                    ++absent;
            }
    }
    assert(coast && interior && absent);
    // At the exact boundary an owner on the other side of zero can reach the
    // point under the maximum permitted negative noise displacement.
    DesertRegions adjacent;
    auto result = adjacent.weight(
        0, -3072,
        [](int a, int b) {
            return std::make_shared<J>(J{{"valid", a == -1 && b == -1},
                                         {"x", (a + .6) * 6144.},
                                         {"z", (b + .5) * 6144.},
                                         {"rx", 1900.},
                                         {"rz", 1850.}});
        },
        [](double, double) { return -2.; });
    assert(result == 1 - smooth(.72, 1.25, (.4 * 6144.) / 1900. - .11) && result > 0);
}

static void neighbouringLakes() {
    auto lake = [](int cx, int cz, int z, int x0, int x1) {
        return J{{"center", {cx, cz}}, {"rows", {{z, x0, x1}}}};
    };
    J east = lake(2, -951, -951, 0, 7), north = lake(-800, 2, 0, -806, -796);
    std::vector<std::pair<int, int>> queries;
    J nearby = J::array();
    int builds = 0;
    auto plan = routeWithNeighbours(
        -1, -1, nearby,
        [&] {
            ++builds;
            J segments = J::array({{-200, -950, -64, -950}});
            if (!nearby.empty())
                segments.push_back({-800, -200, -800, -64});
            return J{{"segments", segments}};
        },
        [&](int a, int b) {
            queries.emplace_back(a, b);
            if (a == 0 && b == -1)
                return std::make_shared<J>(J{{"lakes", {east, east, lake(1800, -901, -901, 1790, 1810)}}});
            assert(a == -1 && b == 0);
            return std::make_shared<J>(J{{"lakes", {north}}});
        });
    std::vector<std::pair<int, int>> expected{{0, -1}, {-1, 0}};
    assert(queries == expected && builds == 3 && nearby == J::array({east, north}) &&
           plan.at("segments").size() == 2);
    int noOwners = 0;
    auto dry = routeWithNeighbours(
        0, 0, nearby, [] { return J{{"segments", J::array()}}; },
        [&](int, int) {
            ++noOwners;
            return std::make_shared<J>();
        });
    assert(noOwners == 0 && dry.at("segments").empty());
}

static void savedPlans(std::filesystem::path const &root) {
    auto dir = root / ("plan-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto file = dir / "water-v4--1-0.json";
    std::string identity = "test-\"owner";
    J plan{
        {"segments", {{-70, -4, 10, 0, 0.25}}}, {"description", "escaped \"text\""}, {"lakes", J::array()}};
    auto oldEnvelope = J{{"identity", identity},
                         {"algorithm", Algorithm},
                         {"checksum", std::to_string(digest(plan.dump()))},
                         {"plan", plan}};
    writePlanFile(file, identity, plan);
    std::ifstream input(file, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    assert(bytes == oldEnvelope.dump());
    input.close();
    assert(readPlanFile(file, identity) == plan && !readPlanFile(file, "other"));
    oldEnvelope["checksum"] = "corrupt";
    {
        std::ofstream out(file);
        out << oldEnvelope.dump();
    }
    assert(!readPlanFile(file, identity));
    writePlanFile(file, identity, plan);
    assert(readPlanFile(file, identity) == plan &&
           std::distance(std::filesystem::directory_iterator(dir), {}) == 1);
}

int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    desertCandidates();
    desertInfluence();
    neighbouringLakes();
    savedPlans(argv[1]);
    std::cout << "Regional candidate bounds, lake dependencies and persisted plan compatibility passed\n";
}
