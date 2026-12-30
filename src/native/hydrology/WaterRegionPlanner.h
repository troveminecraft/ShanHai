#pragma once
#include "../RegionalPlans.h"
#include <set>

namespace nativegen::regional {
struct WaterRegionSettings {
    uint32_t seed;
    int seaLevel, maxY;
    bool curved, meanders, bankSurvey, refresh, upland, contained, headward, branches;
    char const *cacheFamily() const noexcept {
        return headward ? "water-v4" : contained ? "water-v3" : refresh ? "water-v2" : "water";
    }
};

struct WaterBounds {
    double x0, z0, x1, z1;
    bool touches(WaterBounds const &other) const {
        return x0 <= other.x1 && x1 >= other.x0 && z0 <= other.z1 && z1 >= other.z0;
    }
};

inline std::vector<WaterBounds> riverCorridors(J const &segments) {
    std::vector<WaterBounds> result;
    result.reserve(segments.size());
    for (auto const &s : segments) {
        double x = s.at(0), z = s.at(1), endX = s.at(2), endZ = s.at(3);
        result.push_back(
            {std::min(x, endX) - 64, std::min(z, endZ) - 64, std::max(x, endX) + 64, std::max(z, endZ) + 64});
    }
    return result;
}
inline WaterBounds lakeFootprint(J const &rows) {
    WaterBounds b{INT_MAX, INT_MAX, INT_MIN, INT_MIN};
    for (auto const &row : rows) {
        int z = row.at(0), x0 = row.at(1), x1 = row.at(2);
        b.x0 = std::min(b.x0, double(x0));
        b.x1 = std::max(b.x1, double(x1));
        b.z0 = std::min(b.z0, double(z));
        b.z1 = std::max(b.z1, double(z));
    }
    return b;
}

// Resolve only lake owners reached by the wet corridor. Keep the historical
// z/x and catalog visitation order when adding receiving lakes to the route.
template <class Build, class LakeAt>
J routeWithNeighbours(int gx, int gz, J &nearby, Build &&build, LakeAt &&lakeAt) {
    std::array<std::shared_ptr<J const>, 9> neighbours;
    std::set<std::pair<int, int>> included;
    J plan = build();
    for (int pass = 0; pass < 65; ++pass) {
        auto corridors = riverCorridors(plan.at("segments"));
        if (corridors.empty())
            return plan;
        auto touches = [&](WaterBounds const &b) {
            return std::any_of(corridors.begin(), corridors.end(),
                               [&](auto const &s) { return s.touches(b); });
        };
        bool added = false;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dz)
                    continue;
                int x = gx + dx, z = gz + dz;
                if (!touches(
                        {double(x * Core), double(z * Core), double((x + 1) * Core), double((z + 1) * Core)}))
                    continue;
                auto &catalog = neighbours[(dz + 1) * 3 + dx + 1];
                if (!catalog)
                    catalog = lakeAt(x, z);
                for (auto const &lake : catalog->at("lakes")) {
                    std::pair<int, int> center{lake.at("center").at(0), lake.at("center").at(1)};
                    if (included.contains(center) || !touches(lakeFootprint(lake.at("rows"))))
                        continue;
                    included.insert(center);
                    nearby.push_back(lake);
                    added = true;
                }
            }
        if (!added)
            return plan;
        plan = build();
    }
    return plan;
}

template <class Sample, class LakeAt, class Falls>
J buildWaterRegion(int gx, int gz, WaterRegionSettings const &cfg, Sample &&sample, LakeAt &&lakeAt,
                   Falls &&fallsAt) {
    auto route = [&](auto &&terrain, LakeRoutingInputs const *lakes) {
        return drainage(gx, gz, cfg.seed, terrain, cfg.curved, cfg.seaLevel, cfg.maxY, cfg.meanders,
                        cfg.bankSurvey, cfg.refresh, cfg.upland, lakes, false, cfg.headward, cfg.branches);
    };
    if (!cfg.contained)
        return route(sample, nullptr);
    auto owner = lakeAt(gx, gz);
    auto const &owned = owner->at("lakes");
    J nearby = owned;
    J falls = fallsAt();
    std::vector<Ground> survey;
    if (auto it = owner->find("ground"); it != owner->end()) {
        survey.reserve(Count * Count);
        for (int i = 0; i < Count * Count; ++i) {
            auto const &g = it->at(i);
            survey.push_back({g.at(0), g.at(1), g.at(2), g.at(3), g.at(4), g.at(5), g.at(6)});
        }
    }
    LakeRoutingInputs lakes{owned, nearby, survey, falls};
    std::unordered_map<uint64_t, Ground> routeSamples;
    auto cachedSample = [&](int x, int z) {
        auto key = key2(x, z);
        if (auto p = routeSamples.find(key); p != routeSamples.end())
            return p->second;
        auto value = sample(x, z);
        if (routeSamples.size() < 262144)
            routeSamples.emplace(key, value);
        return value;
    };
    return routeWithNeighbours(gx, gz, nearby, [&] { return route(cachedSample, &lakes); }, lakeAt);
}
} // namespace nativegen::regional
