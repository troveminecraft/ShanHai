#include "TerrainKernel.h"
#include "native/ClimateBiome.h"
#include "native/Noise.h"
#include <fstream>
#include <iostream>
#include <chrono>
#include <filesystem>
#include <future>
#include "structure_vegetation.inc"
template <class Char> int nativeCli(int argc, Char **argv) {
    try {
        auto recipePath =
            argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("data/native-input.json");
        std::ifstream in(recipePath);
        if (!in)
            throw std::runtime_error("Cannot open terrain recipe");
        nativegen::J data;
        in >> data;
        auto context = std::make_shared<terrain_kernel::Context>();
        if (argc > 1)
            context->storage(data, recipePath.parent_path() / "regional-cache");
        auto option = argc > 2 ? std::filesystem::path(argv[2]).string() : std::string{};
        if (option == "--structure-vegetation")
            return verifyStructureVegetation(data, context);
        if (option == "--concurrency") {
            std::vector<std::pair<int, int>> coords{
                {68, 50},    {69, 50},     {68, 51},    {0, 0},      {-1, -1},    {55, -125},  {120, -48},
                {-128, 127}, {-256, -256}, {255, 255},  {-256, 255}, {255, -256}, {190, -170}, {128, 0},
                {-129, 0},   {168, -194},  {-35, -173}, {164, 159},  {-38, 128},  {53, -239},  {-95, -203},
                {181, -100}, {191, -96},   {173, -112}, {95, 50},    {42, 50},    {68, 77}};
            for (auto p : {std::pair{23, 214},
                           {24, 214},
                           {-123, -234},
                           {-122, -234},
                           {-138, -204},
                           {-137, -204},
                           {-76, -186},
                           {-75, -186}})
                coords.push_back(p);
            for (auto p : {std::pair{213, 236},
                           {214, 236},
                           {196, 244},
                           {195, 244},
                           {194, 244},
                           {88, 137},
                           {89, 137},
                           {76, 123},
                           {223, 234},
                           {224, 234}})
                coords.push_back(p);
            for (int i = 0; i < 64; i++)
                coords.emplace_back((i * 37) % 256 - 128, (i * 71) % 256 - 128);
            if (data.contains("overhangCliffs"))
                for (auto const &c : data.at("overhangCliffs").at("sites"))
                    for (int dz : {-16, 0, 16})
                        for (int dx : {-16, 0, 16})
                            coords.emplace_back(int(std::floor((double(c.at("x")) + dx) / 16)),
                                                int(std::floor((double(c.at("z")) + dz) / 16)));
            if (data.contains("rivers") && data.at("rivers").contains("landforms"))
                for (auto const &f : data.at("rivers").at("landforms").at("features")) {
                    int x = f.at("centre").at(0), z = f.at("centre").at(1);
                    for (int dz : {-16, 0, 16})
                        for (int dx : {-16, 0, 16})
                            coords.emplace_back(int(std::floor((x + dx) / 16.)),
                                                int(std::floor((z + dz) / 16.)));
                }
            if (data.contains("deserts")) {
                int x = data.at("deserts").at("center").at(0), z = data.at("deserts").at("center").at(1);
                for (int dz : {-160, 0, 160})
                    for (int dx : {-160, 0, 160})
                        if (terrain_bounds::containsChunk((x + dx) / 16, (z + dz) / 16))
                            coords.emplace_back((x + dx) / 16, (z + dz) / 16);
            }
            if (data.contains("aridLandforms"))
                for (auto const &f : data.at("aridLandforms").at("features")) {
                    int x = f.at("centre").at(0), z = f.at("centre").at(1);
                    for (int dz : {-16, 0, 16})
                        for (int dx : {-16, 0, 16})
                            coords.emplace_back(int(std::floor((x + dx) / 16.)),
                                                int(std::floor((z + dz) / 16.)));
                }
            std::vector<std::vector<uint8_t>> expected;
            {
                terrain_kernel::Generator reference(data, {}, false, nullptr, nullptr, context);
                for (auto [x, z] : coords)
                    expected.push_back(reference.chunk(x, z));
            }
            std::vector<std::future<size_t>> jobs;
            for (int worker = 0; worker < 4; worker++)
                jobs.push_back(std::async(std::launch::async, [&, worker] {
                    terrain_kernel::Generator local(data, {}, false, nullptr, nullptr, context);
                    size_t checked = 0;
                    for (size_t j = 0; j < coords.size(); j++) {
                        size_t i = (coords.size() - 1 - j + worker * 13) % coords.size();
                        auto [x, z] = coords[i];
                        if (local.chunk(x, z) != expected[i])
                            throw std::runtime_error("Concurrent/reordered chunk mismatch");
                        checked++;
                    }
                    return checked;
                }));
            size_t checked = 0;
            for (auto &j : jobs)
                checked += j.get();
            std::cout << nativegen::J{{"workers", 4}, {"chunksCompared", checked}, {"orderIndependent", true}}
                             .dump()
                      << std::endl;
            return 0;
        }
        terrain_kernel::Generator engine(data, {}, false, nullptr, nullptr, context);
        auto &field = engine.terrain();
        std::string line;
        while (std::getline(std::cin, line)) {
            auto j = nativegen::J::parse(line);
            if (j.is_object() && j.contains("spawnProbe")) {
                auto q = j.at("spawnProbe");
                auto s = field.bootstrapSurface(q.at(0), q.at(1));
                std::cout << nativegen::J{{"height", s.height},     {"biome", s.biome},    {"water", s.water},
                                          {"lava", s.lava},         {"stone", s.stone},    {"giant", s.giant},
                                          {"volcanic", s.volcanic}, {"lake", s.lake},      {"river", s.river},
                                          {"rock", s.rock},         {"wetland", s.wetland}}
                                 .dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("regionalState")) {
                std::cout << field.regionalStatistics().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("smallPools")) {
                std::cout << field.inspectSmallPools(j.value("min", -2048), j.value("max", 2047)).dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("sealedFluidToggle")) {
                engine.setSealedFluidDiagnostics(j.at("sealedFluidToggle"));
                std::cout << engine.inspectFeatureFlags().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("featureFlags")) {
                std::cout << engine.inspectFeatureFlags().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("sealedFluids")) {
                std::cout << engine.inspectSealedFluids(j.value("min", -512), j.value("max", 511)).dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("reservationProbe")) {
                std::vector<std::array<int, 4>> boxes = j.at("boxes").get<std::vector<std::array<int, 4>>>();
                for (auto &b : boxes)
                    for (auto &v : b)
                        v += 32768;
                terrain_kernel::Generator reserved(data, boxes, true, &field), normal(data, {}, true, &field);
                nativegen::J rows = nativegen::J::array();
                for (auto const &q : j.at("points")) {
                    int x = q[0], y = q[1], z = q[2], cx = int(std::floor(x / 16.)),
                        cz = int(std::floor(z / 16.)),
                        i = ((z - cz * 16) * 16 + x - cx * 16) * field.generationHeight() + y + 64;
                    auto a = normal.vegetationChunk(cx, cz), b = reserved.vegetationChunk(cx, cz);
                    rows.push_back({{"pos", q},
                                    {"before", a[i]},
                                    {"after", b[i]},
                                    {"normalTrees", normal.inspectConifers(x - 12, z - 12, 24)},
                                    {"reservedTrees", reserved.inspectConifers(x - 12, z - 12, 24)}});
                }
                std::cout << rows.dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("landscapeSites")) {
                std::cout << engine.landscapeSites(j.value("min", -10000), j.value("max", 9999)).dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("snowRift")) {
                std::cout << engine.inspectSnowRift(j.at("x"), j.at("z")).dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("elevationForms")) {
                std::cout << field.inspectElevationForms(j.value("min", -10000), j.value("max", 9999)).dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("iceRegions")) {
                std::cout << field.inspectIceRegions().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("bakeCavernPlan")) {
                std::cout << field.bakeCavernPlan().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("cavernGroups")) {
                std::cout << field
                                 .inspectCavernGroups(j.value("min", terrain_bounds::MinBlock),
                                                      j.value("max", terrain_bounds::MaxBlock),
                                                      j.value("geometry", false))
                                 .dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("finiteCaves")) {
                std::cout << field
                                 .inspectFiniteCaves(j.value("min", terrain_bounds::MinBlock),
                                                     j.value("max", terrain_bounds::MaxBlock))
                                 .dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && (j.contains("basinScan") || j.contains("waterScan"))) {
                int x0 = j.at("x"), z0 = j.at("z"), w = j.at("width"), h = j.at("height");
                if (w < 1 || h < 1 || w > 1536 || h > 1536 || x0 < terrain_bounds::MinBlock ||
                    z0 < terrain_bounds::MinBlock || x0 + w > terrain_bounds::MaxBlock + 1 ||
                    z0 + h > terrain_bounds::MaxBlock + 1)
                    throw std::runtime_error("Invalid basin bounds");
                std::ofstream out(std::filesystem::u8path(j.at("output").get<std::string>()),
                                  std::ios::binary);
                for (int z = z0; z < z0 + h; ++z)
                    for (int x = x0; x < x0 + w; ++x) {
                        if (j.contains("waterScan")) {
                            auto s = field.surface(x + 32768, z + 32768, false);
                            unsigned char row[10];
                            int values[4] = {s.height, s.water, s.cliffLow, s.cliffHigh};
                            for (int k = 0; k < 4; ++k) {
                                uint16_t v = uint16_t(int16_t(values[k]));
                                row[k * 2] = static_cast<unsigned char>(v & 255);
                                row[k * 2 + 1] = static_cast<unsigned char>(v >> 8);
                            }
                            row[8] = static_cast<unsigned char>(s.lake);
                            row[9] = s.river > 0 ? 1 : 0;
                            out.write(reinterpret_cast<char const *>(row), 10);
                            continue;
                        }
                        auto s = field.base(x + 32768, z + 32768);
                        uint16_t y = uint16_t(int16_t(s.height));
                        unsigned char row[3] = {
                            static_cast<unsigned char>(y & 255), static_cast<unsigned char>(y >> 8),
                            static_cast<unsigned char>(
                                (s.stone > .01 || s.volcanic > 0 ||
                                         field.giantWeight(x + 32768, z + 32768, s) > .01
                                     ? 1
                                     : 0) |
                                (s.cliffLow > -32768 ? 2 : 0) | (s.water >= s.height ? 4 : 0))};
                        out.write(reinterpret_cast<char const *>(row), 3);
                    }
                out.close();
                if (!out)
                    throw std::runtime_error("Basin output failed");
                std::cout << nativegen::J{{"samples", w * h}}.dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("scarpNoiseScan")) {
                int x0 = j.at("x"), z0 = j.at("z"), w = j.at("width"), h = j.at("height");
                if (w < 1 || h < 1 || w > 512 || h > 512 || x0 < terrain_bounds::MinBlock ||
                    z0 < terrain_bounds::MinBlock || x0 + w > terrain_bounds::MaxBlock + 1 ||
                    z0 + h > terrain_bounds::MaxBlock + 1)
                    throw std::runtime_error("Invalid scarp noise scan");
                std::ofstream out(std::filesystem::u8path(j.at("output").get<std::string>()),
                                  std::ios::binary);
                for (int z = z0; z < z0 + h; ++z)
                    for (int x = x0; x < x0 + w; ++x) {
                        auto b = field.base(x + 32768, z + 32768);
                        double v = b.continuous * 123. + 31.;
                        out.write(reinterpret_cast<char const *>(&v), sizeof(v));
                    }
                out.close();
                if (!out)
                    throw std::runtime_error("Noise sample write failed");
                std::cout << nativegen::J{{"samples", w * h}}.dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("scarpCandidates")) {
                std::cout << field.inspectScarpCandidates().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("wetlandScan")) {
                int x0 = j.at("x"), z0 = j.at("z"), n = j.at("size");
                if (n < 1 || n > 512)
                    throw std::runtime_error("Invalid wetland scan size");
                nativegen::J rows = nativegen::J::array();
                for (int z = z0; z < z0 + n; z++)
                    for (int x = x0; x < x0 + n; x++) {
                        auto a = field.surface(x + 32768, z + 32768);
                        auto b = field.base(x + 32768, z + 32768);
                        rows.push_back({x, z, a.height, a.water, a.wetland, a.wetlandLevel, a.biome, a.rock,
                                        field.material(a, x + 32768, a.height, z + 32768), b.height, b.water,
                                        b.river > 0, b.lake, b.stone, b.volcanic});
                    }
                std::ofstream out(std::filesystem::u8path(j.at("output").get<std::string>()));
                out << rows.dump();
                std::cout << nativegen::J{{"samples", rows.size()}}.dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("wetlands")) {
                std::cout << field
                                 .inspectWetlands(j.value("min", terrain_bounds::MinBlock),
                                                  j.value("max", terrain_bounds::MaxBlock))
                                 .dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("wetDry")) {
                std::cout << engine.inspectWetDry(j.at("x"), j.at("z"), j.at("size")).dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("standEdge")) {
                std::cout << engine.inspectStandEdge(j.at("x"), j.at("z")).dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("jungles")) {
                std::cout << engine.inspectJungles(j.at("x"), j.at("z"), j.at("size")).dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("birchOaks")) {
                std::cout << engine.inspectBirchOaks(j.at("x"), j.at("z"), j.at("size")).dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("birches")) {
                std::cout << engine.inspectBirches(j.at("x"), j.at("z"), j.at("size")).dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("cascades")) {
                std::cout << field.inspectCascades().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("broadleaves")) {
                std::cout << engine.inspectBroadleaves(j.at("x"), j.at("z"), j.at("size")).dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("junctions")) {
                std::cout << field.inspectJunctionBeds().dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("smallStoneForests")) {
                std::cout << field
                                 .inspectSmallStoneForests(j.value("min", terrain_bounds::MinBlock),
                                                           j.value("max", terrain_bounds::MaxBlock))
                                 .dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("conifers")) {
                std::cout << engine.inspectConifers(j.at("x"), j.at("z"), j.at("size")).dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("volcanoes")) {
                std::cout << field
                                 .inspectVolcanoes(j.value("min", terrain_bounds::MinBlock),
                                                   j.value("max", terrain_bounds::MaxBlock))
                                 .dump()
                          << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("scan")) {
                int x0 = j.at("x"), z0 = j.at("z"), width = j.at("width"), step = j.at("step");
                if (step <= 0 || width <= 0 || width > terrain_bounds::Chunks * 16 + 4096 ||
                    ((width - 1) / step + 1LL) * ((width - 1) / step + 1LL) > 2000000)
                    throw std::runtime_error("Invalid scan bounds");
                nativegen::J rows = nativegen::J::array();
                for (int z = z0; z < z0 + width; z += step)
                    for (int x = x0; x < x0 + width; x += step) {
                        auto s = field.surface(x + 32768, z + 32768, false);
                        rows.push_back({x, z, s.height, s.water, s.coast, s.lake, s.stone, s.giant,
                                        s.cliffLow, s.volcanic});
                    }
                std::ofstream out(std::filesystem::u8path(j.at("output").get<std::string>()));
                out << rows.dump();
                std::cout << nativegen::J{{"samples", rows.size()}}.dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("forest")) {
                auto rows = engine.inspectForest(j.value("runs", false), j.value("limit", 0),
                                                 j.value("footprintsOnly", false));
                std::ofstream out(std::filesystem::u8path(j.at("output").get<std::string>()));
                out << rows.dump();
                out.close();
                if (!out)
                    throw std::runtime_error("Forest output write failed");
                std::cout << nativegen::J{{"trees", rows.size()}}.dump() << std::endl;
                continue;
            }
            if (j.is_object() && j.contains("noise")) {
                nativegen::Normal n(data.at("noises").at(j.at("noise").get<std::string>()));
                auto t = std::chrono::steady_clock::now();
                double sum = 0;
                for (int i = 0; i < 100000; i++)
                    sum += n.at(i * .13, i * .073, i * .11);
                std::cout << nativegen::J{{"noiseMs", std::chrono::duration<double, std::milli>(
                                                          std::chrono::steady_clock::now() - t)
                                                          .count()},
                                          {"sum", sum}}
                                 .dump()
                          << std::endl;
                continue;
            }
            if (j.is_object()) {
                int x = j.at("cx"), z = j.at("cz");
                auto began = std::chrono::steady_clock::now();
                auto bytes = engine.chunk(x, z);
                double ms =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began)
                        .count();
                std::ofstream out(std::filesystem::u8path(j.at("output").get<std::string>()),
                                  std::ios::binary);
                out.write(reinterpret_cast<char const *>(bytes.data()), bytes.size());
                out.close();
                if (!out)
                    throw std::runtime_error("Chunk output write failed");
                std::cout << nativegen::J{{"bytes", bytes.size()},
                                          {"ms", ms},
                                          {"surfaceMs", engine.metrics().surfaceMs},
                                          {"columnMs", engine.metrics().columnMs},
                                          {"featureMs", engine.metrics().featureMs},
                                          {"undergroundMs", engine.metrics().undergroundMs},
                                          {"columnNoise", engine.metrics().columnNoise},
                                          {"forestMs", engine.metrics().forestMs}}
                                 .dump()
                          << std::endl;
                continue;
            }
            int x = j.at(0), z = j.at(1);
            auto s = field.surface(x, z);
            nativegen::J out = {{"altitudeBand", s.altitudeBand},
                                {"basinWeight", s.basinWeight},
                                {"closedBasin", s.closedBasin},
                                {"riftSize", s.riftSize},
                                {"riftWeight", s.riftWeight},
                                {"snowCover", s.snowCover},
                                {"glacierSnow", s.glacierSnow},
                                {"parentBiome", s.parentBiome},
                                {"x", x},
                                {"z", z},
                                {"iceHabitat", s.iceHabitat},
                                {"iceGround", s.iceGround},
                                {"glacier", s.glacier},
                                {"superGlacier", s.superGlacier},
                                {"aridType", s.aridType},
                                {"aridTop", s.aridTop},
                                {"sandCover", s.sandCover},
                                {"desert", s.desert},
                                {"desertSand", s.desertSand},
                                {"desertCrest", s.desertCrest},
                                {"oasis", s.oasis},
                                {"fluvialType", s.fluvialType},
                                {"wetland", s.wetland},
                                {"wetlandMoisture", s.wetlandMoisture},
                                {"wetlandLevel", s.wetlandLevel},
                                {"height", s.height},
                                {"preRiverHeight", s.preRiverHeight},
                                {"water", s.water},
                                {"coast", s.coast},
                                {"lake", s.lake},
                                {"river", s.river},
                                {"mainRiver", s.mainRiver},
                                {"riverOuter", s.riverOuter},
                                {"scarp", s.scarp},
                                {"scarpWarped", s.scarpWarped},
                                {"seaBank", s.seaBank},
                                {"seaCutLow", s.seaCutLow},
                                {"seaCutHigh", s.seaCutHigh},
                                {"riverCutLow", s.riverCutLow},
                                {"riverCutHigh", s.riverCutHigh},
                                {"riverCutWater", s.riverCutWater},
                                {"riverBankWater", s.riverBankWater},
                                {"riverBankEdge", std::isfinite(s.riverBankEdge) ? s.riverBankEdge : -32768.},
                                {"riverBankCut", s.riverBankCut},
                                {"riverBar", s.riverBar},
                                {"riverDeposit", s.riverDeposit},
                                {"aquifer", s.aquifer},
                                {"cavePoolBed", s.cavePoolBed},
                                {"caveSealFloor", s.caveSealFloor},
                                {"volcanic", s.volcanic},
                                {"barren", s.barren},
                                {"ocean", s.ocean},
                                {"estuary", s.estuary},
                                {"lava", s.lava},
                                {"vent", s.vent},
                                {"lakeFrozen", s.lakeFrozen},
                                {"T", s.T},
                                {"H", s.H},
                                {"biome", s.biome},
                                {"surf", s.surf},
                                {"soilSand", s.soilSand},
                                {"treeK", s.treeK},
                                {"treeD", s.treeD},
                                {"surfaceMaterial", field.material(s, x, s.height, z)},
                                {"rock", s.rock},
                                {"stone", s.stone},
                                {"giant", s.giant},
                                {"drip", s.drip},
                                {"cliffLow", s.cliffLow},
                                {"cliffHigh", s.cliffHigh},
                                {"vcont", field.vcont(x, z)}};
            if (nativegen::terrainRevision(data) >= 226) {
                out["climateBiome"] = s.climateBiome;
                out["encodedBiome"] =
                    nativegen::encodedClimateBiome(s, data.at("config").value("elevationRevision", 0) >= 1);
                out["openLowlandLake"] = s.openLowlandLake;
            }
            if (j.size() > 2) {
                int y = j.at(2);
                out["material"] = field.material(s, x, y, z);
            }
            std::cout << out.dump() << std::endl;
        }
        return 0;
    } catch (std::exception const &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    return nativeCli(argc, argv);
}
#else
int main(int argc, char **argv) {
    return nativeCli(argc, argv);
}
#endif
