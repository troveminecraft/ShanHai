#pragma once
#include "BirchSites.h"
#include "TreePoint.h"
#include <unordered_set>

namespace nativegen::features {
// Shared model ownership lets callers finish a chunk after FIFO eviction.
// Shape construction stores world-space cells in the historical sorted order.
class BirchModels {
    uint32_t const seed;
    Cache<uint64_t, std::shared_ptr<BirchTree>> birchCache{1024};
    Cache<uint64_t, std::shared_ptr<BirchOak>> birchOakCache{256};

  public:
    explicit BirchModels(uint32_t terrainSeed) : seed(terrainSeed) {}
    template <class Query>
    std::shared_ptr<BirchTree> birch(int gx, int gz, BirchSites &sites, Query const &query) {
        return birchCache.get(key2(gx, gz), [&] {
            auto tree = std::make_shared<BirchTree>();
            auto site = sites.site(gx, gz, query);
            if (site.oak || !sites.accepted(gx, gz, site, query))
                return tree;
            int x = site.x, z = site.z, h = site.height, g = site.ground;
            tree->x = x;
            tree->z = z;
            tree->ground = g;
            tree->height = h;
            auto neighbors = sites.neighbors(x, z, query);
            auto r = [&](int salt) { return hash01(gx, gz, seed ^ salt); };
            std::unordered_map<int, BirchCell> cells;
            std::array<int, 121> floors;
            floors.fill(-32768);
            auto key = [&](int X, int Y, int Z) { return ((Y - g) * 16 + Z - z + 7) * 16 + X - x + 7; };
            auto put = [&](int X, int Y, int Z, uint16_t block) {
                int dx = X - x, dz = Z - z, dy = Y - g;
                if (std::abs(dx) > 5 || std::abs(dz) > 5 || dy < 1 || dy > h)
                    return;
                auto &floor = floors[(dz + 5) * 11 + dx + 5];
                if (floor == -32768) {
                    auto s = query.surface(X, Z, false);
                    floor = std::max({s.height, s.water, s.lava});
                }
                if (Y <= floor)
                    return;
                if (block != 66)
                    for (auto const &n : neighbors)
                        if (std::hypot(X - n.x, Z - n.z) < 1.5 && Y > n.ground && Y < n.ground + n.height)
                            return;
                int k = key(X, Y, Z);
                if (block != 66 || !cells.contains(k))
                    cells.insert_or_assign(k, BirchCell{X, Y, Z, block});
            };
            double phase = r(5110) * 6.283185307;
            auto crown = [&](double X, double Y, double Z, double rx, double ry, double rz, int salt) {
                for (int dz = -int(std::ceil(rz * 1.15)); dz <= int(std::ceil(rz * 1.15)); dz++)
                    for (int dx = -int(std::ceil(rx * 1.15)); dx <= int(std::ceil(rx * 1.15)); dx++)
                        for (int dy = -int(std::ceil(ry)); dy <= int(std::ceil(ry)); dy++) {
                            double angle = std::atan2(double(dz), double(dx));
                            double edge = 1 + .09 * std::sin(3 * angle + phase + salt) +
                                          .04 * std::cos(5 * angle - phase);
                            double d = (dx * dx / (rx * rx) + dz * dz / (rz * rz)) / (edge * edge) +
                                       dy * dy / (ry * ry);
                            if (d <= 1)
                                put(roundJS(X) + dx, roundJS(Y) + dy, roundJS(Z) + dz, 66);
                        }
            };
            // A connected, narrow upper crown with uneven side lobes and hanging lower
            // tips. Leaves cap the trunk; no exposed pole or single flat crown underside.
            crown(x, g + h - 4, z, 2.1 + r(5111) * .5, 4., 2.0 + r(5112) * .6, 0);
            int count = 6 + int(r(5113) * 4), first = std::max(6, roundJS(h * .43));
            for (int i = 0; i < count; i++) {
                double t = double(i) / std::max(1, count - 1), angle = phase + i * 2.39996323;
                int base = first + roundJS(t * (h - first - 5)), rise = 1 + int(r(5120 + i) * 2);
                double reach = (2.8 - t * 1.2) + r(5140 + i) * .7;
                TreePoint a{x, g + base, z}, b{x + roundJS(std::cos(angle) * reach), g + base + rise,
                                               z + roundJS(std::sin(angle) * reach)};
                std::vector<TreePoint> branch{a};
                bool clear = true;
                while (a.x != b.x || a.y != b.y || a.z != b.z) {
                    if (a.x != b.x) {
                        a.x += a.x < b.x ? 1 : -1;
                        branch.push_back(a);
                    }
                    if (a.z != b.z) {
                        a.z += a.z < b.z ? 1 : -1;
                        branch.push_back(a);
                    }
                    if (a.y != b.y) {
                        a.y += a.y < b.y ? 1 : -1;
                        branch.push_back(a);
                    }
                }
                for (auto q : branch)
                    for (auto const &n : neighbors)
                        if (std::hypot(q.x - n.x, q.z - n.z) < 1.5 && q.y > n.ground &&
                            q.y < n.ground + n.height)
                            clear = false;
                if (!clear)
                    continue;
                crown(b.x, b.y, b.z, 1.7 + r(5160 + i) * .5, 1.6 + r(5180 + i) * .9, 1.7 + r(5200 + i) * .5,
                      i + 1);
                for (auto q : branch)
                    put(q.x, q.y, q.z, 70);
            }
            for (int y = 1; y <= h - 2; y++)
                put(x, g + y, z, 65);
            put(x, g + h - 1, z, 66);
            put(x, g + h, z, 66);
            // Keep only the component attached to the root, including on hillside edges.
            std::unordered_set<int> connected;
            std::vector<BirchCell> queue;
            int root = key(x, g + 1, z);
            if (!cells.contains(root)) {
                tree->height = 0;
                return tree;
            }
            connected.insert(root);
            queue.push_back(cells.at(root));
            for (size_t i = 0; i < queue.size(); i++) {
                auto p = queue[i];
                for (auto d : {std::array<int, 3>{1, 0, 0},
                               {-1, 0, 0},
                               {0, 1, 0},
                               {0, -1, 0},
                               {0, 0, 1},
                               {0, 0, -1}}) {
                    int k = key(p.x + d[0], p.y + d[1], p.z + d[2]);
                    auto it = cells.find(k);
                    if (it != cells.end() && connected.insert(k).second)
                        queue.push_back(it->second);
                }
            }
            std::vector<int> ordered(connected.begin(), connected.end());
            std::sort(ordered.begin(), ordered.end());
            for (int k : ordered) {
                auto p = cells.at(k);
                tree->cells.push_back(p);
                if (p.block == 66)
                    for (int dz = -2; dz <= 2; dz++)
                        for (int dx = -2; dx <= 2; dx++) {
                            int X = p.x - x + dx, Z = p.z - z + dz;
                            double w = std::max(0., 1 - (dx * dx + dz * dz) / 7.5625);
                            tree->litter[(Z + 8) * 17 + X + 8] += float(.055 * w * w);
                        }
            }
            return tree;
        });
    }
    template <class Query>
    std::vector<std::shared_ptr<BirchTree>> birches(int x0, int z0, int size, BirchSites &sites,
                                                    Query const &query) {
        std::vector<std::shared_ptr<BirchTree>> out;
        for (int gz = int(std::floor((z0 - 9) / 5.)); gz <= int(std::floor((z0 + size + 9) / 5.)); gz++)
            for (int gx = int(std::floor((x0 - 9) / 5.)); gx <= int(std::floor((x0 + size + 9) / 5.)); gx++) {
                auto a = sites.site(gx, gz, query);
                if (a.oak || !sites.accepted(gx, gz, a, query))
                    continue;
                auto t = birch(gx, gz, sites, query);
                if (!t->cells.empty())
                    out.push_back(t);
            }
        return out;
    }
    template <class Query>
    std::shared_ptr<BirchOak> oak(int gx, int gz, BirchSites &sites, Query const &query) {
        return birchOakCache.get(key2(gx, gz), [&] {
            auto tree = std::make_shared<BirchOak>();
            auto a = sites.site(gx, gz, query);
            tree->site = a;
            if (!a.oak || !sites.accepted(gx, gz, a, query))
                return tree;
            auto neighbors = sites.neighbors(a.x, a.z, query);
            auto r = [&](int k) { return hash01(a.x, a.z, seed ^ k); };
            std::unordered_map<int, BirchOakCell> cells;
            std::array<int, 361> floors;
            floors.fill(-32768);
            auto put = [&](int x, int y, int z, int block) {
                int dx = x - a.x, dz = z - a.z, dy = y - a.ground;
                if (std::abs(dx) > 9 || std::abs(dz) > 9 || dy < 1 || dy > a.height)
                    return;
                if (block != 11)
                    for (auto const &n : neighbors)
                        if (std::hypot(x - n.x, z - n.z) < 1.5 && y > n.ground && y < n.ground + n.height)
                            return;
                auto &floor = floors[(dz + 9) * 19 + dx + 9];
                if (floor == -32768) {
                    auto s = query.surface(x, z, false);
                    floor = std::max({s.height, s.water, s.lava});
                }
                if (y <= floor)
                    return;
                int key = (dy * 32 + dz + 16) * 32 + dx + 16;
                auto it = cells.find(key);
                if (it == cells.end() || block != 11)
                    cells.insert_or_assign(key, BirchOakCell{x, y, z, uint16_t(block)});
            };
            double phase = r(11301) * 6.283185307;
            int top = a.ground + a.height - 4;
            auto crown = [&](double cx, double cy, double cz, double rx, double ry, double rz) {
                for (int z = int(std::floor(cz - rz * 1.14)); z <= int(std::ceil(cz + rz * 1.14)); z++)
                    for (int x = int(std::floor(cx - rx * 1.14)); x <= int(std::ceil(cx + rx * 1.14)); x++)
                        for (int y = int(std::floor(cy - ry)); y <= int(std::ceil(cy + ry)); y++) {
                            double dx = x - cx, dz = z - cz, dy = (y - cy) / ry, angle = std::atan2(dz, dx);
                            double edge =
                                1 + .09 * std::sin(angle * 3 + phase) + .04 * std::cos(angle * 5 - phase);
                            double d = (dx * dx / (rx * rx) + dz * dz / (rz * rz)) / (edge * edge) + dy * dy;
                            if (d <= 1 && (d < .84 || hash01(x, z, seed ^ (11303 + y * 37)) > .18))
                                put(x, y, z, 11);
                        }
            };
            auto line = [&](TreePoint from, TreePoint to) {
                put(from.x, from.y, from.z, 69);
                while (from.x != to.x || from.y != to.y || from.z != to.z) {
                    if (from.x != to.x) {
                        from.x += from.x < to.x ? 1 : -1;
                        put(from.x, from.y, from.z, 69);
                    }
                    if (from.z != to.z) {
                        from.z += from.z < to.z ? 1 : -1;
                        put(from.x, from.y, from.z, 69);
                    }
                    if (from.y != to.y) {
                        from.y += from.y < to.y ? 1 : -1;
                        put(from.x, from.y, from.z, 69);
                    }
                }
            };
            auto clearLine = [&](TreePoint from, TreePoint to) {
                auto clear = [&](TreePoint q) {
                    for (auto const &n : neighbors)
                        if (std::hypot(q.x - n.x, q.z - n.z) < 1.5 && q.y > n.ground &&
                            q.y < n.ground + n.height)
                            return false;
                    return true;
                };
                if (!clear(from))
                    return false;
                while (from.x != to.x || from.y != to.y || from.z != to.z) {
                    if (from.x != to.x) {
                        from.x += from.x < to.x ? 1 : -1;
                        if (!clear(from))
                            return false;
                    }
                    if (from.z != to.z) {
                        from.z += from.z < to.z ? 1 : -1;
                        if (!clear(from))
                            return false;
                    }
                    if (from.y != to.y) {
                        from.y += from.y < to.y ? 1 : -1;
                        if (!clear(from))
                            return false;
                    }
                }
                return true;
            };
            crown(a.x, top, a.z, 2.6 + r(11304), 4., 2.8 + r(11305));
            put(a.x, a.ground + a.height, a.z, 11); // Keep the declared 28-36 block crown tip.
            int branches = 4 + int(r(11306) * 3);
            for (int k = 0; k < branches; k++) {
                double angle = phase + k * 2.39996323, reach = 3.2 + r(11310 + k) * 2.1;
                int start = a.ground + int(a.height * (.64 + .12 * r(11320 + k)));
                TreePoint from{a.x, start, a.z},
                    end{a.x + roundJS(std::cos(angle) * reach), top - 1 - int(r(11330 + k) * 4),
                        a.z + roundJS(std::sin(angle) * reach)};
                TreePoint mid{roundJS((from.x + end.x) * .5), start + 1, roundJS((from.z + end.z) * .5)};
                if (!clearLine(from, mid) || !clearLine(mid, end))
                    continue;
                crown(end.x, end.y + 1, end.z, 2.3 + r(11340 + k) * 1.2, 2.1 + r(11350 + k) * 1.1,
                      2.2 + r(11360 + k) * 1.2);
                line(from, mid);
                line(mid, end);
            }
            for (int y = a.ground + 1; y <= top; y++) {
                put(a.x, y, a.z, 10);
                // Small asymmetric root flare; high clear bole instead of a low spreading oak.
                int rise = y - a.ground;
                for (int k = 0; k < 4; k++)
                    if (rise <= 2 + int(r(11370 + k) * 4)) {
                        auto v = birchRotate(1, 0, 0, k);
                        put(a.x + v[0], y, a.z + v[2], 69);
                    }
            }
            std::vector<int> keys;
            for (auto const &[key, c] : cells)
                keys.push_back(key);
            std::sort(keys.begin(), keys.end());
            for (auto key : keys) {
                auto c = cells.at(key);
                tree->cells.push_back(c);
                if (c.block == 11)
                    for (int dz = -2; dz <= 2; dz++)
                        for (int dx = -2; dx <= 2; dx++) {
                            double w = std::max(0., 1 - (dx * dx + dz * dz) / 7.5625);
                            tree->litter[(c.z - a.z + dz + 11) * 23 + c.x - a.x + dx + 11] +=
                                float(.055 * w * w);
                        }
            }
            return tree;
        });
    }
    template <class Query>
    std::vector<std::shared_ptr<BirchOak>> oaks(int x0, int z0, int size, BirchSites &sites,
                                                Query const &query) {
        std::vector<std::shared_ptr<BirchOak>> out;
        for (int gz = int(std::floor((z0 - 11) / 5.)); gz <= int(std::floor((z0 + size + 11) / 5.)); gz++)
            for (int gx = int(std::floor((x0 - 11) / 5.)); gx <= int(std::floor((x0 + size + 11) / 5.));
                 gx++) {
                auto site = sites.site(gx, gz, query);
                if (!site.oak || !sites.accepted(gx, gz, site, query))
                    continue;
                auto a = oak(gx, gz, sites, query);
                if (!a->cells.empty())
                    out.push_back(a);
            }
        return out;
    }
};
}
