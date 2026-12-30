#pragma once
#include "SpecialForestSites.h"
#include <map>

namespace nativegen::features {
// Ordered cells retain all overlaps. Placement resolves them in three global
// phases, so deduplicating or sorting a model would change frozen recipes.
inline std::shared_ptr<ForestModel> buildSpecialForestModel(ForestTree const &a, uint32_t terrainSeed,
                                                            int Height, bool dappledEnabled,
                                                            bool branchingCherry) {
    struct Point {
        int x, y, z;
    };
    auto out = std::make_shared<ForestModel>();
    out->tree = a;
    if (!a.height || (a.biome == forest_capabilities::Dappled && !dappledEnabled))
        return out;
    using namespace forest_palette;
    bool pale = a.biome == forest_capabilities::Pale, cherry = a.biome == forest_capabilities::Cherry,
         mangrove = a.biome == forest_capabilities::Mangrove,
         dappled = a.biome == forest_capabilities::Dappled;
    int log = pale       ? PaleLog
              : cherry   ? CherryLog
              : mangrove ? MangroveLog
              : dappled  ? PoplarLog
                         : DarkLog,
        wood = pale       ? PaleWood
               : cherry   ? CherryWood
               : mangrove ? MangroveWood
               : dappled  ? PoplarWood
                          : DarkWood,
        leaf = pale       ? PaleLeaves
               : cherry   ? CherryLeaves
               : mangrove ? MangroveLeaves
               : dappled  ? RedPoplarLeaves + a.leafColor
                          : DarkLeaves;
    auto add = [&](int x, int y, int z, int b, int phase) {
        if (y >= -59 && y <= Height - 65)
            out->cells.push_back({x, y, z, uint16_t(b), uint8_t(phase)});
    };
    auto crown = [&](double cx, double cy, double cz, double radius, double ry) {
        for (int z = int(std::floor(cz - radius * 1.13)); z <= int(std::ceil(cz + radius * 1.13)); ++z)
            for (int x = int(std::floor(cx - radius * 1.13)); x <= int(std::ceil(cx + radius * 1.13)); ++x) {
                double dx = x - cx, dz = z - cz, angle = std::atan2(dz, dx);
                double r =
                    radius * (1 + .09 * std::sin(angle * 3 + a.angle) + .035 * std::cos(angle * 5 - a.angle));
                double radial = (dx * dx + dz * dz) / (r * r);
                for (int y = int(std::floor(cy - ry)); y <= int(std::ceil(cy + ry)); ++y)
                    if (radial + (y - cy) * (y - cy) / (ry * ry) <= 1)
                        add(x, y, z, leaf, 0);
            }
    };
    auto limb = [&](Point from, Point to) {
        add(from.x, from.y, from.z, wood, 1);
        while (from.x != to.x || from.y != to.y || from.z != to.z) {
            if (from.x != to.x) {
                from.x += from.x < to.x ? 1 : -1;
                add(from.x, from.y, from.z, wood, 1);
            }
            if (from.z != to.z) {
                from.z += from.z < to.z ? 1 : -1;
                add(from.x, from.y, from.z, wood, 1);
            }
            if (from.y != to.y) {
                from.y += from.y < to.y ? 1 : -1;
                add(from.x, from.y, from.z, wood, 1);
            }
        }
    };
    auto shelf = [&](int x, int y, int z, int direction, int size) {
        constexpr int dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};
        add(x + dx[direction], y, z + dz[direction], Shelf0North + size * 4 + direction, 2);
    };
    if (dappled) {
        if (a.fallenLength) {
            for (int n = 0; n < a.fallenLength; ++n) {
                int x = a.x + (a.fallenAxis == 0 ? n : 0), z = a.z + (a.fallenAxis == 1 ? n : 0);
                add(x, a.ground + 1, z, a.fallenAxis == 0 ? PoplarLogX : PoplarLogZ, 1);
                if (n % 3 == 1)
                    shelf(x, a.ground + 1, z, a.fallenAxis == 0 ? 0 : 1, n % 2);
            }
            return out;
        }
        int top = a.ground + a.height - 2;
        crown(a.x, a.ground + a.height * .64, a.z, a.crown, a.height * .29);
        crown(a.x, a.ground + a.height * .86, a.z, a.crown * .70, a.height * .15);
        for (int k = 0; k < 3; ++k) {
            double angle = a.angle + k * 2.094395102;
            int y = a.ground + int(a.height * (.52 + k * .09));
            Point end{a.x + roundJS(std::cos(angle) * 2), y + 2, a.z + roundJS(std::sin(angle) * 2)};
            crown(end.x, end.y + 1, end.z, a.crown * .72, 2.2);
            limb({a.x, y, a.z}, end);
        }
        for (int y = a.feet[0] + 1; y <= top; ++y)
            add(a.x, y, a.z, PoplarLog, 1);
        if (hash01(a.x, a.z, terrainSeed ^ 88501) < .28) {
            int direction = int(hash01(a.x, a.z, terrainSeed ^ 88503) * 4);
            shelf(a.x, a.ground + 2, a.z, direction, 0);
            if (hash01(a.x, a.z, terrainSeed ^ 88505) < .45)
                shelf(a.x, a.ground + 4, a.z, (direction + 1) % 4, 1);
        }
        return out;
    }
    int top = a.ground + a.height - 3;
    bool branchedCherry = cherry && branchingCherry;
    crown(a.x + .5, top + 1, a.z + .5, a.crown * (branchedCherry ? .72 : 1),
          branchedCherry ? 3.
          : cherry       ? 1.8
                         : 2.5);
    for (int k = 0; k < (cherry ? 3 : 4); ++k) {
        double angle = a.angle + k * (cherry ? 2.094395102 : 1.570796327);
        double reach = 3. + hash01(a.x + k, a.z, terrainSeed ^ 88251) * 3.;
        Point start{a.x, top - 3 - int(k % 2), a.z};
        Point end{a.x + roundJS(std::cos(angle) * reach), top - 1 + int(k % 2) - (branchedCherry ? k * 2 : 0),
                  a.z + roundJS(std::sin(angle) * reach)};
        crown(end.x, end.y + 1, end.z,
              a.crown * (branchedCherry ? .68
                         : cherry       ? .95
                                        : .78),
              branchedCherry ? 2.6
              : cherry       ? 1.65
                             : 2.1);
        limb(start, end);
    }
    for (int z = 0; z < a.width; ++z)
        for (int x = 0; x < a.width; ++x)
            for (int y = mangrove ? a.stemBottom : a.feet[z * 2 + x] + 1; y <= top; ++y)
                add(a.x + x, y, a.z + z, log, 1);
    if (mangrove) {
        for (auto end : a.rootFeet) {
            Point previous{a.x, a.stemBottom, a.z};
            // Bowed stilt roots remain face connected while curving into shallow mud.
            for (int step = 1; step <= 12; ++step) {
                double t = step / 12.;
                Point next{roundJS(a.x + (end[0] - a.x) * std::sin(t * 1.570796327)),
                           roundJS(a.stemBottom + (end[1] - a.stemBottom) * t * t),
                           roundJS(a.z + (end[2] - a.z) * std::sin(t * 1.570796327))};
                while (previous.x != next.x || previous.y != next.y || previous.z != next.z) {
                    if (previous.x != next.x) {
                        previous.x += previous.x < next.x ? 1 : -1;
                        add(previous.x, previous.y, previous.z, Roots, 1);
                    }
                    if (previous.z != next.z) {
                        previous.z += previous.z < next.z ? 1 : -1;
                        add(previous.x, previous.y, previous.z, Roots, 1);
                    }
                    if (previous.y != next.y) {
                        previous.y += previous.y < next.y ? 1 : -1;
                        add(previous.x, previous.y, previous.z, Roots, 1);
                    }
                }
            }
        }
    }
    // Natural hearts are enclosed on all six faces by matching-axis pale logs.
    // The adapter creates their native block actors after applying the volume.
    if (a.heart) {
        int y = top - 5;
        for (auto p : {Point{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}})
            add(a.x + p.x, y + p.y, a.z + p.z, PaleLog, 1);
        add(a.x, y, a.z, Heart, 1);
    }
    if (pale || mangrove) {
        // Each hanging chain belongs to one leaf column and ends in a native tip.
        std::map<std::pair<int, int>, int> bottoms;
        for (auto const &c : out->cells)
            if (c.block == leaf) {
                auto key = std::pair{c.x, c.z};
                auto it = bottoms.find(key);
                if (it == bottoms.end() || c.y < it->second)
                    bottoms[key] = c.y;
            }
        for (auto const &[p, y] : bottoms)
            if (hash01(p.first, p.second, terrainSeed ^ 88301) < .085) {
                if (mangrove) {
                    add(p.first, y - 1, p.second,
                        Propagule0 + int(hash01(p.first, p.second, terrainSeed ^ 88304) * 5), 2);
                    continue;
                }
                int length = 1 + int(hash01(p.first, p.second, terrainSeed ^ 88302) * 4);
                if (y - length <= a.ground + 2)
                    continue;
                for (int n = 1; n <= length; ++n)
                    add(p.first, y - n, p.second, n == length ? HangingMossTip : HangingMoss, 2);
            }
    }
    return out;
}

// Each worker owns separate ordinary and basin-mangrove FIFOs. Returned shared
// models remain alive while a neighbouring chunk finishes writing its volume.
class SpecialForestModels {
    uint32_t const seed;
    Cache<uint64_t, std::shared_ptr<ForestModel>> ordinaryShapes{192};
    Cache<uint64_t, std::shared_ptr<ForestModel>> mangroveShapes{192};

  public:
    explicit SpecialForestModels(uint32_t terrainSeed) : seed(terrainSeed) {}

    template <class Query>
    std::shared_ptr<ForestModel> model(int gx, int gz, bool dense, SpecialForestOptions options,
                                       SpecialForestSites &sites, Query const &query) {
        return (dense ? mangroveShapes : ordinaryShapes).get(key2(gx, gz), [&] {
            auto candidate = sites.candidate(gx, gz, dense, options, query);
            return buildSpecialForestModel(candidate, seed, options.height, options.dappled,
                                           options.branchingCherry);
        });
    }

    template <class Query, class Reservations>
    std::vector<std::shared_ptr<ForestModel>> local(int x0, int z0, int size, SpecialForestOptions options,
                                                    SpecialForestSites &sites, Query const &query,
                                                    Reservations const &reservations) {
        std::vector<std::shared_ptr<ForestModel>> models;
        if (!options.enabled)
            return models;
        constexpr int Grid = SpecialForestSites::Grid, Halo = SpecialForestSites::Halo,
                      MangroveGrid = SpecialForestSites::MangroveGrid;
        for (int gz = int(std::floor((z0 - Halo) / double(Grid)));
             gz <= int(std::floor((z0 + size + Halo) / double(Grid))); ++gz)
            for (int gx = int(std::floor((x0 - Halo) / double(Grid)));
                 gx <= int(std::floor((x0 + size + Halo) / double(Grid))); ++gx) {
                auto candidate = sites.candidate(gx, gz, false, options, query);
                if (candidate.height && !reservations.contains(candidate.x, candidate.z))
                    models.push_back(model(gx, gz, false, options, sites, query));
            }
        if (query.mangroveBasinArea(x0 - Halo, z0 - Halo, size + 2 * Halo + MangroveGrid))
            for (int gz = int(std::floor((z0 - Halo) / double(MangroveGrid)));
                 gz <= int(std::floor((z0 + size + Halo) / double(MangroveGrid))); ++gz)
                for (int gx = int(std::floor((x0 - Halo) / double(MangroveGrid)));
                     gx <= int(std::floor((x0 + size + Halo) / double(MangroveGrid))); ++gx) {
                    auto candidate = sites.candidate(gx, gz, true, options, query);
                    if (candidate.height && !reservations.contains(candidate.x, candidate.z))
                        models.push_back(model(gx, gz, true, options, sites, query));
                }
        return models;
    }
};
} // namespace nativegen::features
