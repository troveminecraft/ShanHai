#pragma once
#include "BirchModels.h"
#include "BirchView.h"
#include "ForestHabitat.h"

namespace nativegen::features {

// Tree anchors consult current reservations. Historical litter intentionally
// uses the tree thinning rule only, without adding a reservation veto.
template <class Query, class Reservations>
void drawBirchCompanions(int x0, int z0, int Height, uint32_t terrainSeed, bool forestDesign,
                         std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                         std::vector<std::shared_ptr<BirchTree>> const &birchTrees,
                         std::array<float, 256> &litter, BirchSites &sites, BirchModels &models,
                         Query const &query, Reservations const &reservations) {
    auto oaks = models.oaks(x0, z0, 16, sites, query);
    for (auto const &t : oaks)
        if (forestTreeKept(t->site.x, t->site.z, terrainSeed, forestDesign))
            for (int z = 0; z < 16; z++)
                for (int x = 0; x < 16; x++) {
                    int dx = x0 + x - t->site.x, dz = z0 + z - t->site.z;
                    if (std::abs(dx) <= 11 && std::abs(dz) <= 11)
                        litter[z * 16 + x] += t->litter[(dz + 11) * 23 + dx + 11];
                }
    for (bool wood : {true, false})
        for (auto const &t : oaks)
            for (auto const &p : t->cells) {
                if (reservations.contains(t->site.x, t->site.z) ||
                    !forestTreeKept(t->site.x, t->site.z, terrainSeed, forestDesign))
                    continue;
                if ((p.block != 11) != wood)
                    continue;
                int x = p.x - x0, z = p.z - z0;
                if (x < 0 || x >= 16 || z < 0 || z >= 16 || p.y < -64 || p.y > Height - 65)
                    continue;
                auto &v = raw[(z * 16 + x) * Height + p.y + 64];
                bool leaves = v == 11 || v == 66;
                if (v == 0 || (wood && leaves))
                    v = p.block;
            }
    if (forestDesign)
        for (auto const &t : oaks) {
            auto const &a = t->site;
            if (!forestTreeKept(a.x, a.z, terrainSeed, forestDesign) || reservations.contains(a.x, a.z) ||
                hash01(a.x, a.z, terrainSeed ^ 52607) > .06)
                continue;
            int side = int(hash01(a.x, a.z, terrainSeed ^ 52608) * 4);
            auto d = std::array<std::array<int, 2>, 4>{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}}[side];
            for (auto p : t->cells)
                if (p.block == 69 && p.y > a.ground + 2 && p.y < a.ground + 9 && p.y >= -64 &&
                    p.y <= Height - 65) {
                    int X = p.x + d[0], Z = p.z + d[1];
                    bool occupied = false;
                    for (auto q : t->cells)
                        if (q.x == X && q.y == p.y && q.z == Z) {
                            occupied = true;
                            break;
                        }
                    if (occupied)
                        continue;
                    int x = X - x0, z = Z - z0;
                    if (x >= 0 && x < 16 && z >= 0 && z < 16) {
                        auto &b = raw[(z * 16 + x) * Height + p.y + 64];
                        if (b == 0)
                            b = 76 + side;
                    }
                }
        }
    auto soil = [](int b) { return b == 3 || b == 4 || b == 32 || b == 33; };
    // Patchy bushes leave open lanes. Every occupied shrub column touches its
    // local soil, including slopes; no hovering model or artificial soil pillar.
    for (int gz = int(std::floor((z0 - 3) / 6.)); gz <= int(std::floor((z0 + 18) / 6.)); gz++)
        for (int gx = int(std::floor((x0 - 3) / 6.)); gx <= int(std::floor((x0 + 18) / 6.)); gx++) {
            auto r = [&](int k) { return hash01(gx, gz, terrainSeed ^ k); };
            int x = gx * 6 + int(r(11401) * 6), z = gz * 6 + int(r(11402) * 6);
            auto s = query.surface(x, z, false);
            if (!glacierVegetationKept(s, x, z, terrainSeed) || !birchHabitat(s, query))
                continue;
            s = query.surface(x, z, true);
            if (s.rock || query.blocked(x, z, true))
                continue;
            double patch = clamp(.52 + .7 * query.understoryNoise(x / 25., z / 25.), .1, .95);
            if (r(11403) > .12 + .42 * patch)
                continue;
            bool nearStem = false;
            for (auto const &t : birchTrees)
                if (std::hypot(x - t->x, z - t->z) < 2.3)
                    nearStem = true;
            for (auto const &t : oaks)
                if (std::hypot(x - t->site.x, z - t->site.z) < 2.7)
                    nearStem = true;
            if (nearStem)
                continue;
            int lo = s.height, hi = s.height;
            for (auto [dx, dz] : {std::pair{-2, 0}, {2, 0}, {0, -2}, {0, 2}}) {
                int y = query.baseHeight(x + dx, z + dz);
                lo = std::min(lo, y);
                hi = std::max(hi, y);
            }
            if (hi - lo > 2)
                continue;
            double radius = 1.25 + r(11404) * .8, phase = r(11405) * 6.283185307;
            int tall = 2 + (r(11406) < .22);
            for (int dz = -2; dz <= 2; dz++)
                for (int dx = -2; dx <= 2; dx++) {
                    double edge =
                        radius * (1 + .14 * std::sin(3 * std::atan2(double(dz), double(dx)) + phase));
                    double d = (dx * dx + dz * dz) / (edge * edge);
                    if (d > 1)
                        continue;
                    int X = x + dx - x0, Z = z + dz - z0;
                    if (X < 0 || X >= 16 || Z < 0 || Z >= 16)
                        continue;
                    auto const &local = surfaces[Z * 16 + X];
                    if (!birchHabitat(local, query) || local.height > Height - 69)
                        continue;
                    auto col = raw.data() + (Z * 16 + X) * Height;
                    int h = local.height;
                    if (!soil(col[h + 64]))
                        continue;
                    int n = d > .57 ? 1 : d > .17 ? 2 : tall;
                    bool free = true;
                    for (int dy = 1; dy <= n; dy++)
                        free &= col[h + 64 + dy] == 0;
                    if (!free)
                        continue;
                    // Original leaf blocks and biome colors; no custom foliage dependency.
                    for (int dy = 1; dy <= n; dy++)
                        col[h + 64 + dy] = (dx == 0 && dz == 0 && dy == 1) ? 65 : 11;
                }
        }
}
inline bool birchLitterGround(uint16_t b) {
    return b == 2 || b == 3 || b == 4 || b == 20 || b == 22 || b == 27 || b == 32 || b == 33 || b == 42;
}
template <class Query, class Reservations>
void drawBirchForest(int x0, int z0, int Height, uint32_t terrainSeed, bool forestDesign,
                     std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces, BirchSites &sites,
                     BirchModels &models, Query const &query, Reservations const &reservations) {
    auto trees = models.birches(x0, z0, 16, sites, query);
    // Crown overlap in denser stands must never replace another tree's trunk.
    for (int pass = 0; pass < 3; pass++)
        for (auto const &t : trees) {
            if (reservations.contains(t->x, t->z) || !forestTreeKept(t->x, t->z, terrainSeed, forestDesign))
                continue;
            for (auto const &p : t->cells) {
                bool solid = p.block != 66;
                int priority = !solid ? 2 : (p.x == t->x && p.z == t->z ? 0 : 1);
                if (priority != pass)
                    continue;
                int x = p.x - x0, z = p.z - z0;
                if (x < 0 || x >= 16 || z < 0 || z >= 16 || p.y > Height - 65)
                    continue;
                auto &b = raw[(z * 16 + x) * Height + p.y + 64];
                bool leaves = b == 11 || b == 13 || b == 15 || b == 17 || b == 66;
                if (b == 0 || (solid && leaves))
                    b = p.block;
            }
        }
    std::array<float, 256> oakLitter{};
    drawBirchCompanions(x0, z0, Height, terrainSeed, forestDesign, raw, surfaces, trees, oakLitter, sites,
                        models, query, reservations);
    for (int z = 0; z < 16; z++)
        for (int x = 0; x < 16; x++) {
            auto const &s = surfaces[z * 16 + x];
            if (!glacierVegetationKept(s, x0 + x, z0 + z, terrainSeed))
                continue;
            if (s.height >= Height - 65 || s.water >= s.height || s.lava >= s.height)
                continue;
            auto col = raw.data() + (z * 16 + x) * Height;
            if (col[s.height + 65] || !birchLitterGround(col[s.height + 64]))
                continue;
            double canopy = oakLitter[z * 16 + x];
            for (auto const &t : trees)
                if (forestTreeKept(t->x, t->z, terrainSeed, forestDesign)) {
                    int dx = x0 + x - t->x, dz = z0 + z - t->z;
                    if (std::abs(dx) <= 8 && std::abs(dz) <= 8)
                        canopy += t->litter[(dz + 8) * 17 + dx + 8];
                }
            if (canopy <= 0)
                continue;
            double patches = clamp(.9 + .18 * query.understoryNoise((x0 + x) / 11., (z0 + z) / 11.), .65, 1.);
            if (hash01(x0 + x, z0 + z, terrainSeed ^ 11001) < (1 - std::exp(-canopy)) * patches) {
                int yaw = int(hash01(x0 + x, z0 + z, terrainSeed ^ 11003) * 4);
                col[s.height + 65] =
                    uint16_t(71 + yaw); // Vanilla leaf litter, including its original color and silhouette.
            }
        }
}
}
