#include "TerrainKernel.h"
#include "native/features/LavaFlows.h"
#include "native/features/OreExposure.h"
#include <fstream>
#include <future>
#include <iostream>
#include <stdexcept>

namespace {
using namespace nativegen;
using namespace nativegen::features;
void require(bool value, char const *message) {
    if (!value)
        throw std::runtime_error(message);
}
template <class Call> void reject(Call call) {
    try {
        call();
    } catch (std::exception const &) {
        return;
    }
    throw std::runtime_error("Invalid recipe accepted");
}
J grotto(uint32_t seed, int top = 75, int block = 142) {
    return {{"algorithm", "stone-forest-falls-v1"},
            {"seed", seed},
            {"features", {{{"runs", {{-17, -1, -55, top, 0}, {-16, -1, 60, 70, 2}}}}}},
            {"lushPools", {{{"runs", {{-17, -1, 60, 64, 8}}}}}},
            {"entrances", {{{"runs", {{-17, -1, 64, 65, block}}}}}}};
}
int offset(int height, int y) {
    return 255 * height + y + 64;
} // (-17,-1) in chunk (-2,-1)
void grottoOrderAndLifetime() {
    J data = grotto(17);
    std::shared_ptr<StoneGrotto const> retained;
    {
        StoneGrottoCache cache(data);
        std::vector<std::future<std::shared_ptr<StoneGrotto const>>> workers;
        for (int i = 0; i < 6; ++i)
            workers.push_back(std::async(std::launch::async, [&] { return cache.get(17, 576); }));
        retained = workers.front().get();
        for (size_t i = 1; i < workers.size(); ++i)
            require(workers[i].get() == retained, "duplicate grotto index");
        require(cache.get(17, 384) != retained, "height-specific index reused");
        reject([&] { cache.get(12, 576); });
    }
    std::vector<uint16_t> blocks(256 * 576, 11);
    retained->write(-1, -2, blocks);
    require(std::all_of(blocks.begin(), blocks.end(), [](int v) { return v == 11; }),
            "touched unrelated chunk");
    retained->write(-2, -1, blocks);
    require(blocks[offset(576, -56)] == 11 && blocks[offset(576, -55)] == 0 && blocks[offset(576, 60)] == 8 &&
                blocks[offset(576, 63)] == 8 && blocks[offset(576, 64)] == 142 &&
                blocks[offset(576, 65)] == 142 && blocks[offset(576, 66)] == 0 &&
                blocks[offset(576, 76)] == 11,
            "grotto overlay or signed origin");
    struct Noise {
        double at(double, double) const {
            return 0;
        }
    } noise;
    OreExposureView view(retained->columns(), noise);
    require(view.grottoAir(-17, 64, -1) && !view.grottoAir(-16, 64, -1), "ore lost original air interval");
    J high = grotto(17, 511);
    StoneGrottoCache heights(high);
    reject([&] { heights.get(17, 384); });
    heights.get(17, 576)->write(-2, -1, blocks);
    require(blocks[offset(576, 511)] == 0, "extended-height index not installed");
    reject([&] { heights.get(17, 384); });
}
void lavaFormats() {
    for (int height : {384, 576})
        for (int format : {1, 2, 3, 4}) {
            J row = {-17, -1, 99, 102, 105};
            if (format > 1)
                row.push_back(101);
            J flow = {{"columns", J::array({row})}};
            if (format == 2)
                flow["reservoir"] = {-17., -1., 3., 102};
            if (format == 3)
                flow["source"] = {-17, -1};
            if (format == 4) {
                flow["poolAnchor"] = {-18, -1, 102};
                flow["path"] = {{-17, -1}};
            }
            J pkg = {{"algorithm", "volcanic-overflows-v" + std::to_string(format)},
                     {"seed", 11},
                     {"flows", {flow}}};
            int samples = 0;
            LavaFlows plan(pkg, 11, height, [&](int x, int z) {
                ++samples;
                require(x == 32768 - 18 && z == 32767, "pool validation used the wrong coordinates");
                Surface s;
                s.height = 98;
                s.lava = 102;
                return s;
            });
            std::array<Surface, 256> surfaces{};
            for (auto &surface : surfaces) {
                surface.volcanic = 1;
                surface.height = 98;
                surface.lava = 99;
            }
            std::vector<uint16_t> blocks(256 * height, 11);
            plan.write(0, 1, blocks, surfaces);
            require(std::all_of(blocks.begin(), blocks.end(), [](int v) { return v == 11; }),
                    "lava touched another chunk");
            blocks[254 * height + 164] = 0; // Y100 in the neighbouring reservoir column
            plan.write(-2, -1, blocks, surfaces);
            require(samples == (format == 4) && blocks[offset(height, 99)] == 45 &&
                        blocks[offset(height, 100)] == (format == 3 ? 43 : 145) &&
                        blocks[offset(height, 102)] == 145 && blocks[offset(height, 103)] == 0 &&
                        blocks[offset(height, 105)] == 0 && blocks[offset(height, 106)] == 11 &&
                        blocks[254 * height + 164] == (format == 2 ? 43 : 0),
                    "lava format/write order");
            if (format == 4) {
                reject([&] { LavaFlows bad(pkg, 11, height, [](int, int) { return Surface{}; }); });
                pkg["flows"][0]["path"][0] = {-16, -1};
                int distantSamples = 0;
                reject([&] {
                    LavaFlows bad(pkg, 11, height, [&](int, int) {
                        ++distantSamples;
                        return Surface{};
                    });
                });
                require(distantSamples == 0, "distant inlet sampled terrain before rejection");
            }
        }
}
void kernelRecipeIsolation(char const *input) {
    J first;
    std::ifstream(input) >> first;
    auto seed = first.at("config").at("seed").get<uint32_t>();
    first["stoneForestGrotto"] = grotto(seed, 75, 142);
    J other = first;
    other["stoneForestGrotto"] = grotto(seed, 75, 127);
    auto shared = std::make_shared<terrain_kernel::Context>();
    auto chunk = [&](J const &recipe, terrain_kernel::ContextPtr context) {
        terrain_kernel::Generator generator(recipe, {}, false, nullptr, nullptr, std::move(context));
        return generator.chunk(-2, -1);
    };
    auto a = chunk(first, shared), b = chunk(other, shared);
    require(a != b && a == chunk(first, shared) &&
                b == chunk(other, std::make_shared<terrain_kernel::Context>()),
            "different same-seed recipes shared grotto values");
    first["lavaFlows"] = nullptr;
    first["stoneForestGrotto"] = nullptr;
    terrain_kernel::Generator vegetation(first, {}, true, nullptr, nullptr, shared);
    require(!vegetation.vegetationChunk(-2, -1).empty(), "vegetation should skip frozen geometry packages");
    reject([&] { terrain_kernel::Generator full(first, {}, false, nullptr, nullptr, shared); });
}
}
int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("Expected a frozen terrain recipe");
        grottoOrderAndLifetime();
        lavaFormats();
        kernelRecipeIsolation(argv[1]);
        std::cout
            << "PASS sparse geometry: four lava formats, signed overlaps, high/low sharing and world isolation\n";
    } catch (std::exception const &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
