#undef NDEBUG
#include "native/Engine.h"
#include <cassert>
#include <fstream>
#include <iostream>

namespace nativegen {
struct HeadwardWaterfallRegression {
    static void headwall() {
        for (int drop : {60, 100, 180}) {
            WaterfallLandform f{-32, -64, .8, .6, 210. + drop, 210., 9., 23., 70.};
            auto section = [&](double u, double w) {
                return erodedWaterfallSection(f, f.x + f.nx * u - f.nz * w, f.z + f.nz * u + f.nx * w, 100);
            };
            auto lip = section(0, 0);
            assert(lip.cutLow == 212 && lip.cutHigh == int(f.upper) - 7);
            double depth = std::min(f.radius + 8., 6. + drop * .085);
            int low = lip.cutLow, high = lip.cutHigh;
            for (int i = 1; i <= 100; ++i) {
                auto wall = section(-depth * i / 100., 0);
                if (wall.cutLow == -32768) {
                    assert(i == 100);
                    break;
                }
                assert(wall.cutLow >= low && wall.cutHigh <= high);
                low = wall.cutLow;
                high = wall.cutHigh;
            }
            auto deepest = section(-depth + .00001, 0);
            assert(deepest.cutLow == -32768 || deepest.cutHigh - deepest.cutLow <= 1);
            assert(section(-depth - 1, 0).cutLow == -32768);
            assert(section(3, 0).poolDepth > 6 && !section(3, 20).rock);
            int crests = 0, best = 0;
            bool inside = false;
            std::set<int> lengths;
            for (double w = -f.radius; w <= f.radius; w += .05) {
                int length = section(-1, w).icicleDepth;
                if (length) {
                    if (!inside)
                        ++crests;
                    best = std::max(best, length);
                } else if (inside) {
                    lengths.insert(best);
                    best = 0;
                }
                inside = length > 0;
            }
            assert(crests >= 3 && crests <= 4 && lengths.size() >= 2);
        }
    }
    static void coldWater(Field &old, Field &next) {
        // Deep upper spill crossing an oblique chunk boundary and its rock-sided cut bank.
        Surface s;
        s.height = 150;
        s.water = 240;
        s.river = 1;
        s.glacier = .85;
        s.waterfallToe = 152;
        s.waterfallIcicle = 12;
        int x = 32768 - 17, z = 32768 - 31;
        auto check = [&](Surface const &value, int top) {
            std::array<uint16_t, 576> dense{};
            next.materialColumn(value, x, z, top, dense.data());
            for (int y = -60; y <= top; ++y)
                assert(dense[y + 64] == next.material(value, x, y, z));
        };
        check(s, 240);
        assert(next.material(s, x, 240, z) == 9 && next.material(s, x, 227, z) == 143);
        assert(next.material(s, x, 226, z) == 0 && next.material(s, x, 153, z) == 0);
        assert(next.material(s, x, 152, z) == 143);
        Surface historical = s;
        historical.waterfallToe = -32768;
        historical.waterfallIcicle = 0;
        assert(old.material(historical, x, 238, z) == 8 && old.material(historical, x, 153, z) == 8);
        s.glacier = 0;
        s.glacierSnow = .82;
        s.snowCover = .89;
        check(s, 240);
        assert(next.material(s, x, 154, z) == 0 && next.material(s, x, 229, z) == 143);
        s.glacierSnow = .1;
        assert(next.material(s, x, 180, z) == 8);
        s.glacierSnow = .88;
        s.glacier = .7;
        s.river = 0;
        s.water = -32768;
        s.height = 260;
        s.waterfallCutLow = 171;
        s.waterfallCutHigh = 242;
        s.waterfallIcicle = 9;
        check(s, 260);
        assert(next.material(s, x, 242, z) == 143 && next.material(s, x, 234, z) == 143);
        assert(next.material(s, x, 233, z) == 0 && next.material(s, x, 243, z) != 0);
        s.waterfallCutLow = -32768;
        s.riverCutLow = 180;
        s.riverCutHigh = 185;
        s.riverCutWater = 183;
        check(s, 260);
        assert(next.material(s, x, 182, z) == 143 && next.material(s, x, 185, z) == 0);
        s.lake = 1;
        s.riverCutLow = -32768;
        s.height = 102;
        s.water = 111;
        s.lakeFrozen = true;
        s.openLowlandLake = true;
        check(s, 111);
        assert(next.material(s, x, 111, z) == 8);
        std::array<Surface, 256> surfaces{};
        surfaces[0] = s;
        surfaces[0].snowCover = 1;
        std::vector<uint16_t> raw(576 * 256);
        raw[111 + 64] = 8;
        std::vector<terrain_snow::Plant> plants;
        features::variantSnowCover(0, 0, 576, {true, true, true, true}, Perlin(1), raw, surfaces, plants);
        assert(raw[111 + 64] == 8);
        Surface wall;
        wall.height = 230;
        wall.glacier = .8;
        auto buried = [&](int, int) { return wall; };
        assert(!features::opensOnFrozenCliff(wall, 145, buried));
        auto mouth = [&](int dx, int dz) {
            auto n = wall;
            if (dx == 0 && dz == 1) {
                n.cliffLow = 130;
                n.cliffHigh = 153;
            }
            return n;
        };
        assert(features::opensOnFrozenCliff(wall, 145, mouth));
        wall.glacier = 0;
        assert(!features::opensOnFrozenCliff(wall, 145, mouth));
    }
    static void feedbackRiverClimate(J world) {
        if (!world.contains("regionalGeneration") || world.at("config").at("seed") != 725795763u)
            return;
        world["version"] = "karma-terrain-2.226.0-native-agent-a";
        Field field(world);
        Engine engine(world, {}, false, &field);
        std::map<std::pair<int, int>, std::vector<uint8_t>> chunks;
        auto surface = [&](int x, int z, int expectedBiome, int expectedBlock) {
            auto s = field.surface(x + 32768, z + 32768);
            assert(s.water > s.height);
            int cx = int(std::floor(x / 16.)), cz = int(std::floor(z / 16.)),
                index = (z - cz * 16) * 16 + x - cx * 16;
            auto [it, inserted] = chunks.try_emplace(std::pair{cx, cz});
            if (inserted)
                it->second = engine.chunk(cx, cz);
            auto const &bytes = it->second;
            assert(bytes.at(4 + index) == expectedBiome);
            size_t pos = 260;
            int top = -1;
            for (int i = 0; i <= index; ++i) {
                int count = bytes.at(pos) | (bytes.at(pos + 1) << 8);
                pos += 2;
                if (i != index) {
                    pos += 4 * count;
                    continue;
                }
                int y = -64;
                for (int k = 0; k < count; ++k) {
                    int length = bytes.at(pos) | (bytes.at(pos + 1) << 8),
                        block = bytes.at(pos + 2) | (bytes.at(pos + 3) << 8);
                    pos += 4;
                    if (y <= s.water && s.water < y + length)
                        top = block;
                    y += length;
                }
            }
            assert(top == expectedBlock);
            return s;
        };
        auto thin = surface(3006, -4864, 18, 8);
        assert(thin.river > 0 && !thin.lake && thin.glacierSnow > 0 && thin.glacierSnow < .65);
        surface(2902, -5091, 18, 8);
        auto thick = surface(2986, -4866, 47, 9);
        assert(thick.river > 0 && !thick.lake && glacialWaterClimate(thick));
        surface(1176, -4517, 48, 9);
        surface(2446, -6008, 18, 8);
        auto inlet = surface(2928, -3840, 47, 9), lake = surface(2928, -3847, 47, 9);
        assert(inlet.river > 0 && inlet.lake == 1 && lake.river == 0 && lake.lake == 1 &&
               inlet.water == lake.water);
    }
    static void narrowCrossing(Field &field) {
        // A one-block channel halfway between old axis probes and beyond the root.
        int X = -96, Z = -64;
        std::array<double, 4> nx{1., 0., -1., 0.}, nz{0., 1., 0., -1.}, edge{8., 5., 8., 5.};
        auto overlaps = [&] { return field.waterCrossesIceSpire(X, Z, 80., 0., 8., 5., nx, nz, edge); };
        field.riverBins.clear();
        field.riverSegments.clear();
        assert(!overlaps());
        auto segment = [&](int x, int z0, int z1) {
            field.riverSegments = {{double(x), double(z0), double(x), double(z1), 180, 180, 1, 1}};
            for (int gz = int(std::floor((z0 - 4) / 64.)); gz <= int(std::floor((z1 + 4) / 64.)); ++gz)
                field.riverBins[key2(int(std::floor(x / 64.)), gz)] = {0};
        };
        segment(X + 31, Z - 9, Z + 9);
        assert(overlaps());
        field.riverBins.clear();
        segment(X + 31, Z + 12, Z + 18);
        assert(!overlaps());
        field.riverBins.clear();
        field.lakeMasks.append(Z, {X + 30, X + 32, {180, true, true, true}}, false);
        field.lakeMasks.sort();
        assert(overlaps());
    }
};
}

int main(int argc, char **argv) {
    using namespace nativegen;
    try {
        if (argc != 2)
            return 2;
        J old;
        std::ifstream(argv[1]) >> old;
        regional::Store store;
        regional::StoreScope scope(store);
        HeadwardWaterfallRegression::feedbackRiverClimate(old);
        old.erase("regionalGeneration");
        old["version"] = "karma-terrain-2.225.0-native-agent-a";
        J next = old;
        next["version"] = "karma-terrain-2.226.0-native-agent-a";
        Field before(old), after(next);
        HeadwardWaterfallRegression::headwall();
        HeadwardWaterfallRegression::coldWater(before, after);
        HeadwardWaterfallRegression::narrowCrossing(after);
        std::cout << "Glacial water, headwall cross-sections, dense columns and spire crossings passed.\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
