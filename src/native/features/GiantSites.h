#pragma once
#include "GiantTypes.h"
#include "../Noise.h"

namespace nativegen::features {
// Legacy giant layout and worker-local candidate FIFO. A cached null or model
// deliberately retains the first candidate's reservation decision.
class GiantSites {
    uint32_t const terrainSeed;
    std::unordered_map<uint64_t, std::vector<GiantSite>> sites;
    Cache<int, std::shared_ptr<Giant>> giantCache{128};
    static constexpr int Halo = GiantHalo;
    static double num(J const &j, char const *k) {
        return j.at(k).get<double>();
    }
    double rand(int id, int k) const {
        return hash01(id, 0, terrainSeed ^ (503 + k));
    }

  public:
    explicit GiantSites(uint32_t seed) : terrainSeed(seed) {}
    GiantSites(GiantSites const &) = delete;
    GiantSites &operator=(GiantSites const &) = delete;

    // Call only on the original non-vegetation constructor path. Candidate
    // fields are read lazily through its recipe provider on a cache miss.
    void plan(J const &q) {
        double reach = num(q, "outerRadius") + 24, cx = 32768 + num(q, "centerX"),
               cz = 32768 + num(q, "centerZ"), grid = num(q, "grid");
        for (int i = 0; i < num(q, "layoutAttempts"); i++) {
            double angle = rand(i, 1) * 6.283185307179586, d = std::sqrt(rand(i, 2)) * reach,
                   r = num(q, "radiusMin") + rand(i, 5) * (num(q, "radiusMax") - num(q, "radiusMin"));
            int x = int(std::floor(cx + std::cos(angle) * d)), z = int(std::floor(cz + std::sin(angle) * d)),
                gx = int(std::floor(x / grid)), gz = int(std::floor(z / grid));
            bool clear = true;
            for (int dz = -1; dz <= 1 && clear; dz++)
                for (int dx = -1; dx <= 1 && clear; dx++) {
                    auto it = sites.find(key2(gx + dx, gz + dz));
                    if (it != sites.end())
                        for (auto const &b : it->second)
                            if (std::hypot(x - b.x, z - b.z) < r + b.radius + num(q, "minGap")) {
                                clear = false;
                                break;
                            }
                }
            if (clear)
                sites[key2(gx, gz)].push_back({i, x, z, r});
        }
    }
    // A new worker receives anchors only, never another worker's mutable models.
    // Reinitialization also discards its own stale candidate decisions.
    void copyLayoutFrom(GiantSites const &source) {
        sites = source.sites;
        giantCache.m.clear();
        giantCache.order.clear();
        giantCache.cursor = 0;
    }
    std::vector<GiantSite> orderedSites() const {
        std::vector<GiantSite> ordered;
        for (auto const &[key, list] : sites)
            ordered.insert(ordered.end(), list.begin(), list.end());
        std::sort(ordered.begin(), ordered.end(), [](auto const &a, auto const &b) { return a.id < b.id; });
        return ordered;
    }
    template <class Recipe, class Query>
    std::shared_ptr<Giant> candidate(GiantSite const &site, int Height, Recipe const &recipe,
                                     Query const &query) {
        return giantCache.get(site.id, [&]() -> std::shared_ptr<Giant> {
            auto const &q = recipe();
            auto s = query.surface(site.x, site.z, false);
            auto r = [&](int k) { return rand(site.id, k); };
            double weight = query.giantWeight(site.x, site.z, s) * s.glacierVegetation;
            int height = std::min(int(num(q, "minHeight")) +
                                      int(r(3) * (num(q, "maxHeight") - num(q, "minHeight") + 1)),
                                  Height - 68 - s.height);
            if (r(4) >= num(q, "chance") * weight || s.cliffLow != -32768 || height < num(q, "minHeight") ||
                s.height <= 36 || query.blocked(site.x, site.z))
                return nullptr;
            // Check the whole trunk footprint, not just nine points. Ground range may
            // be large on a hillside; the trunk is rooted separately in every column.
            int radius = int(std::ceil(site.radius)), lo = s.height, hi = s.height;
            for (int dz = -radius; dz <= radius; dz++)
                for (int dx = -radius; dx <= radius; dx++)
                    if (dx * dx + dz * dz <= site.radius * site.radius + .5) {
                        auto b = query.surface(site.x + dx, site.z + dz, false);
                        if (!query.plantingGround(b, site.x + dx, site.z + dz))
                            return nullptr;
                        int y = b.height;
                        lo = std::min(lo, y);
                        hi = std::max(hi, y);
                    }
            if (hi - lo > num(q, "maxGroundRange"))
                return nullptr;
            auto a = std::make_shared<Giant>();
            a->id = site.id;
            a->x = site.x;
            a->z = site.z;
            a->base = s.height;
            a->h = height;
            a->footLo = lo;
            a->footHi = hi;
            a->radius = site.radius;
            a->angle = r(6) * 6.283185307179586;
            a->lean = .4 + r(7) * .8;
            a->shape = int(r(20) * 4);
            a->aspect = .93 + r(21) * .12;
            // Tall spire, broad mature crown, wind-shaped crown and sparse layered crown.
            static constexpr double widths[4] = {11., 14.5, 12., 13.};
            static constexpr double bases[4] = {.55, .46, .52, .49};
            static constexpr int layers[4] = {8, 5, 6, 5};
            a->crownRadius = widths[a->shape] + r(8) * (a->shape == 1 ? 2.5 : 2.);
            a->crownBase = height * (bases[a->shape] + r(9) * .11);
            if (a->shape == 2)
                a->aspect = .83 + r(21) * .1;
            int tiers = layers[a->shape] + int(r(10) * 3);
            double span = height - a->crownBase, falloff = .65 + r(11) * .4;
            // Unequal spacing, differing overlap and a consistent off-centre axis give
            // each conifer a silhouette, rather than random holes cut into one cone.
            for (int j = 0; j < tiers; j++) {
                double t = (j + (j ? r(100 + j) * .34 - .17 : 0)) / tiers;
                double bulge = a->shape == 1 ? 1 + .16 * std::sin(t * 3.141592653589793) : 1;
                double rr = std::min(a->shape == 2 ? 14. : 17., a->crownRadius * std::pow(1 - t, falloff) *
                                                                    bulge * (.87 + r(130 + j) * .22));
                double y = a->crownBase + span * t,
                       top = std::min(double(height),
                                      y + span * ((a->shape == 3 ? .17 : .23) + r(160 + j) * .10));
                double drift = a->shape == 2 ? 2.7 * t : 2. * std::sin(t * 2.4 + r(22) * 6.283185307179586);
                a->tiers.push_back({y, top, rr, std::cos(a->angle + .8) * drift,
                                    std::sin(a->angle + .8) * drift, r(190 + j) * 6.283185307179586});
            }
            // Selected low limbs are deliberately bare. They sit below the foliage;
            // higher living boughs retain needle sleeves near their tips.
            int bare = 2 + int(r(23) * 3);
            for (int j = 0; j < bare; j++)
                a->limbs.push_back({a->angle + j * 2.39996323 + (r(230 + j) - .5) * .6,
                                    std::max(hi - s.height + 9., a->crownBase - 14 + j * 3.2),
                                    a->radius + 4 + r(260 + j) * 5, -1 + r(290 + j) * 3, true});
            for (int j = 0; j < tiers - 2; j++)
                for (int k = 0; k < 3; k++) {
                    auto const &t = a->tiers[j];
                    a->limbs.push_back({a->angle + j * 1.27 + k * 2.0943951 + (r(320 + j * 3 + k) - .5) * .6,
                                        t.base + 1, t.radius * (.63 + r(360 + j * 3 + k) * .17),
                                        2 + r(400 + j * 3 + k) * 3, false});
                }
            // Conservative bound covers every crown, branch sleeve and root. All
            // feature queries use the same halo, including single-column exclusions.
            a->extent = Halo;
            return a;
        });
    }
    template <class Recipe, class Query>
    std::vector<std::shared_ptr<Giant>> local(int x, int z, int size, int Height, Recipe const &recipe,
                                              Query const &query) {
        std::vector<std::shared_ptr<Giant>> out;
        double grid = num(recipe(), "grid");
        for (int gz = int(std::floor((z - Halo) / grid)); gz <= int(std::floor((z + size + Halo) / grid));
             gz++)
            for (int gx = int(std::floor((x - Halo) / grid)); gx <= int(std::floor((x + size + Halo) / grid));
                 gx++) {
                auto it = sites.find(key2(gx, gz));
                if (it == sites.end())
                    continue;
                for (auto const &site : it->second) {
                    auto a = candidate(site, Height, recipe, query);
                    if (a && a->x + a->extent >= x && a->z + a->extent >= z && a->x - a->extent < x + size &&
                        a->z - a->extent < z + size)
                        out.push_back(a);
                }
            }
        std::sort(out.begin(), out.end(), [](auto &a, auto &b) { return a->id < b->id; });
        return out;
    }
};
}
