// Resolve all owners touching a column before caching it; exploration cannot
// add a new influence to previously evaluated terrain.
bool streamingRegions = data.contains("regionalGeneration");
bool unboundedRegions =
    streamingRegions && data.at("regionalGeneration").value("boundsMode", std::string{}) == "infinite";
std::string streamingIdentity;
std::unique_ptr<J> samplingData;
std::unique_ptr<Field> samplingField;
std::set<uint64_t> preparedRegions, preparedIce;
Field &naturalSamplingField() {
    if (!samplingField) {
        samplingData = std::make_unique<J>(data);
        samplingData->erase("regionalGeneration");
        samplingField = std::make_unique<Field>(*samplingData);
        if (broadBasins)
            samplingField->streamingIdentity = streamingIdentity;
    }
    return *samplingField;
}
Surface regionalClimateSample(int x, int z) {
    auto s = naturalSamplingField().base(x, z);
    double weight = desertWeight(x, z);
    s.height = int(std::floor(desertHeightAtWeight(x, z, s.height, weight)));
    if (!s.closedBasin)
        s.water = s.height < seaLevelValue ? seaLevelValue : -32768;
    desertClimateAtWeight(s, x, z, weight);
    return s;
}
regional::DesertRegions desertRegions;
double streamingDesertWeight(double wx, double wz) {
    if (!streamingRegions || !C.contains("deserts") || !C.at("deserts").value("enabled", false))
        return 0;
    double x = wx - 32768, z = wz - 32768;
    auto resolve = [&](int gx, int gz) {
        return regional::get(streamingIdentity, "desert", gx, gz, [&] {
            auto centerAllowed = [&](int cx, int cz) {
                auto &natural = naturalSamplingField();
                auto center = natural.base(cx, cz);
                double temperature =
                    elevationVariants ? natural.surfaceTemperature(center, cx, cz) : center.T;
                return temperature > .48 && center.H < .66 &&
                       center.height >= (elevationVariants ? seaLevelValue + 8 : 44) &&
                       center.height <= (elevationVariants ? 400 : 140);
            };
            auto inland = [&](int cx, int cz) {
                auto s = naturalSamplingField().base(cx, cz);
                return s.height > (elevationVariants ? seaLevelValue + 4 : 36) && s.stone <= .001 &&
                       s.volcanic <= 0;
            };
            return regional::DesertRegions::build(gx, gz, terrainSeed, centerAllowed, inland);
        });
    };
    double weight =
        desertRegions.weight(x, z, resolve, [&](double nx, double nz) { return desertNoise.at(nx, nz); });
    if (weight > 0)
        for (auto const &r : regionalProtected)
            if (r.radius >= 0)
                weight *= smooth(r.radius + 100, r.radius + 480, std::hypot(x - r.x, z - r.z));
    return weight;
}
Cache<uint64_t, regional::Ground> waterSurveyNodes{16384};
regional::Ground waterSurvey(int x, int z) {
    auto sample = [&] {
        auto s = regionalClimateSample(x + 32768, z + 32768);
        return regional::Ground{
            s.height,   s.H,           s.T,    cherryCoreReserved(x + 32768, z + 32768) ? 1. : s.stone,
            s.volcanic, s.closedBasin, s.water};
    };
    // Adjacent owner grids overlap. Preserve their small coarse descriptors
    // separately from fine shoreline samples, which churn the base-field cache.
    return containedWaterways && x % regional::Pitch == 0 && z % regional::Pitch == 0
               ? waterSurveyNodes.get(key2(x, z), sample)
               : sample();
}
std::shared_ptr<J const> regionalLakePlan(int a, int b) {
    return regional::get(streamingIdentity, "lakes-v1", a, b, [&] {
        return regional::drainage(
            a, b, terrainSeed, [&](int x, int z) { return waterSurvey(x, z); }, true, seaLevelValue,
            generatedMaxYExclusive - 1, true, true, landformRefresh, true, nullptr, true);
    });
}
std::shared_ptr<J const> regionalWaterPlan(int gx, int gz) {
    auto algorithm = data.at("regionalGeneration").value("algorithm", std::string{});
    regional::WaterRegionSettings cfg{terrainSeed,
                                      seaLevelValue,
                                      generatedMaxYExclusive - 1,
                                      algorithm != "regional-drainage-v1",
                                      algorithm == "regional-drainage-v3",
                                      profile.surface.riverBankSurvey,
                                      landformRefresh,
                                      profile.surface.uplandWaterways,
                                      containedWaterways,
                                      profile.terrain.headwardWaterways,
                                      profile.surface.riverBranches};
    return regional::get(streamingIdentity, cfg.cacheFamily(), gx, gz, [&] {
        auto falls = [&] {
            J rows = J::array();
            if (!profile.surface.waterfallSources)
                return rows;
            int grid = int(num(C.at("cliffs"), "grid"));
            for (int z = (gz * regional::Core + 32768) / grid; z < ((gz + 1) * regional::Core + 32768) / grid;
                 ++z)
                for (int x = (gx * regional::Core + 32768) / grid;
                     x < ((gx + 1) * regional::Core + 32768) / grid; ++x) {
                    auto cliff = patch(x, z);
                    if (!cliff.valid)
                        continue;
                    double span = profile.surface.wideWaterfallSources ? cliff.warp + 12 : 56;
                    rows.push_back({roundJS(cliff.x + cliff.nx * span) - 32768,
                                    roundJS(cliff.z + cliff.nz * span) - 32768,
                                    roundJS(cliff.x - cliff.nx * span) - 32768,
                                    roundJS(cliff.z - cliff.nz * span) - 32768});
                }
            return rows;
        };
        return regional::buildWaterRegion(
            gx, gz, cfg, [&](int x, int z) { return waterSurvey(x, z); },
            [&](int x, int z) { return regionalLakePlan(x, z); }, falls);
    });
}
// A worker can reuse the last survey only inside a rectangle with identical
// owner dependencies. Borders are inclusive at exactly Halo + 128.
struct PreparedArea {
    int x0 = 1, x1 = 0, z0 = 1, z1 = 0;
    bool contains(int x, int z) const {
        return x >= x0 && x <= x1 && z >= z0 && z <= z1;
    }
};
PreparedArea lastWaterArea, lastIceArea;
void ensureStreamingRegions(int wx, int wz) {
    if (queryHintsOnly)
        return;
    if (!streamingRegions || lastWaterArea.contains(wx, wz))
        return;
    lastWaterArea = {};
    int gx = int(std::floor((wx - 32768) / double(regional::Core))),
        gz = int(std::floor((wz - 32768) / double(regional::Core)));
    bool changed = false;
    if (unboundedRegions && preparedRegions.size() > 64 && !preparedRegions.contains(key2(gx, gz))) {
        preparedRegions.clear();
        lakeMasks.resetStreamed();
        riverSegments.clear();
        riverBins.clear();
        waterfallForms.clear();
        waterfallBins.clear();
    }
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            int a = gx + dx, b = gz + dz;
            auto owner = key2(a, b);
            if (preparedRegions.contains(owner))
                continue;
            if (localPlanningCulling) {
                // Drainage endpoints stay in Core +/- Halo. Generated widths are <=8;
                // their indexed bank reach is <54, plus at most 64 for bin rounding.
                // Keep a conservative extra 128; omitted owners cannot affect this column.
                constexpr int reach = regional::Halo + 128;
                int64_t x = int64_t(wx) - 32768, z = int64_t(wz) - 32768;
                if (x < int64_t(a) * regional::Core - reach || x > int64_t(a + 1) * regional::Core + reach ||
                    z < int64_t(b) * regional::Core - reach || z > int64_t(b + 1) * regional::Core + reach)
                    continue;
            }
            auto plan = regionalWaterPlan(a, b);
            if (plan->contains("waterfalls"))
                for (auto const &r : plan->at("waterfalls")) {
                    WaterfallLandform f{r.at("lip").at(0),       r.at("lip").at(1), r.at("direction").at(0),
                                        r.at("direction").at(1), r.at("upper"),     r.at("lower"),
                                        r.at("radius"),          r.at("retreat"),   r.at("runout")};
                    size_t id = waterfallForms.size();
                    waterfallForms.push_back(f);
                    double bx = f.x + f.nx * f.runout, bz = f.z + f.nz * f.runout, halo = f.radius + 16;
                    for (int z = int(std::floor((std::min(f.z, bz) - halo) / 64));
                         z <= int(std::floor((std::max(f.z, bz) + halo) / 64)); ++z)
                        for (int x = int(std::floor((std::min(f.x, bx) - halo) / 64));
                             x <= int(std::floor((std::max(f.x, bx) + halo) / 64)); ++x)
                            waterfallBins[key2(x, z)].push_back(id);
                }
            for (auto const &lake : plan->at("lakes"))
                for (auto const &r : lake.at("rows")) {
                    int z = r.at(0), x0 = r.at(1), x1 = r.at(2);
                    if (!unboundedRegions) {
                        if (z < terrain_bounds::MinBlock || z > terrain_bounds::MaxBlock)
                            continue;
                        x0 = std::max(x0, terrain_bounds::MinBlock);
                        x1 = std::min(x1, terrain_bounds::MaxBlock);
                    }
                    if (x0 > x1)
                        continue;
                    lakeMasks.append(z, {x0, x1, {lake.at("level"), true, lake.at("frozen"), true}},
                                     unboundedRegions);
                }
            for (auto const &r : plan->at("segments")) {
                RiverSegment s{r.at(0), r.at(1), r.at(2), r.at(3), r.at(4), r.at(5), r.at(6), r.at(7)};
                s.waterfall = r.size() > 11 && r.at(11).get<double>() > 0;
                s.runA = r.at(8);
                s.runB = r.at(9);
                s.main = r.at(10);
                size_t id = riverSegments.size();
                riverSegments.push_back(s);
                double halo = std::max(s.ar, s.br) * 1.55 + 17 + s.main * 24;
                for (int z = int(std::floor((std::min(s.az, s.bz) - halo) / 64));
                     z <= int(std::floor((std::max(s.az, s.bz) + halo) / 64)); ++z)
                    for (int x = int(std::floor((std::min(s.ax, s.bx) - halo) / 64));
                         x <= int(std::floor((std::max(s.ax, s.bx) + halo) / 64)); ++x)
                        riverBins[key2(x, z)].push_back(id);
            }
            preparedRegions.insert(owner);
            changed = true;
        }
    if (changed) {
        for (auto &[key, ids] : waterfallBins)
            std::sort(ids.begin(), ids.end(), [&](size_t a, size_t b) {
                auto const &A = waterfallForms[a];
                auto const &B = waterfallForms[b];
                return std::tie(A.x, A.z, A.upper, A.lower, A.nx, A.nz, A.radius, A.retreat, A.runout) <
                       std::tie(B.x, B.z, B.upper, B.lower, B.nx, B.nz, B.radius, B.retreat, B.runout);
            });
        lakeMasks.sort();
        for (auto &[key, ids] : riverBins)
            std::sort(ids.begin(), ids.end(), [&](size_t a, size_t b) {
                auto const &A = riverSegments[a];
                auto const &B = riverSegments[b];
                return std::tie(A.ax, A.az, A.bx, A.bz, A.aw, A.bw, A.ar, A.br, A.runA, A.runB, A.main,
                                A.waterfall) < std::tie(B.ax, B.az, B.bx, B.bz, B.aw, B.bw, B.ar, B.br,
                                                        B.runA, B.runB, B.main, B.waterfall);
            });
    }
    auto span = [&](int coordinate, int owner) {
        int start = owner * regional::Core + 32768;
        int end = start + regional::Core;
        constexpr int reach = regional::Halo + 128;
        if (!localPlanningCulling) return std::pair{start, end - 1};
        if (coordinate <= start + reach) return std::pair{start, start + reach};
        if (coordinate >= end - reach) return std::pair{end - reach, end - 1};
        return std::pair{start + reach + 1, end - reach - 1};
    };
    auto [x0,x1] = span(wx,gx);
    auto [z0,z1] = span(wz,gz);
    lastWaterArea = {x0,x1,z0,z1};
}
bool iceAtlasNeedsSort = true;
void ensureStreamingIce(int wx, int wz) {
    if (!streamingRegions || !snowUpdateEnabled || lastIceArea.contains(wx, wz))
        return;
    lastIceArea = {};
    int gx = int(std::floor((wx - 32768) / 4608.)), gz = int(std::floor((wz - 32768) / 4608.));
    if (unboundedRegions && preparedIce.size() > 64 && !preparedIce.contains(key2(gx, gz))) {
        preparedIce.clear();
        iceAtlas.clear();
    }
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            int a = gx + dx, b = gz + dz;
            auto key = key2(a, b);
            if (preparedIce.contains(key))
                continue;
            auto saved = regional::get(streamingIdentity, "ice", a, b, [&] {
                auto r = iceRegion(a, b);
                return J{{"valid", r.valid}, {"x", r.x}, {"z", r.z}, {"rx", r.rx}, {"rz", r.rz}};
            });
            if (saved->at("valid").get<bool>()) {
                IceRegion r;
                r.valid = true;
                r.gx = a;
                r.gz = b;
                r.x = saved->at("x");
                r.z = saved->at("z");
                r.rx = saved->at("rx");
                r.rz = saved->at("rz");
                iceAtlas.push_back(r);
                iceAtlasNeedsSort = true;
            }
            preparedIce.insert(key);
        }
    if (iceAtlasNeedsSort) {
        std::sort(iceAtlas.begin(), iceAtlas.end(),
                  [](auto const &a, auto const &b) { return std::tie(a.gx, a.gz) < std::tie(b.gx, b.gz); });
        iceAtlasNeedsSort = false;
    }
    iceAtlasReady = true;
    int x = gx * 4608 + 32768, z = gz * 4608 + 32768;
    lastIceArea = {x,x+4607,z,z+4607};
}
