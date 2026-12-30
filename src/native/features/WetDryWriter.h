#pragma once
#include "WetDrySites.h"
#include "TreePoint.h"
#include "ForestHabitat.h"
#include "../NativeReservations.h"

namespace nativegen::features {
// Preserve the two global passes and derive vines from complete crowns before
// chunk clipping. Ground decoration observes the caller's live reservations.
template <class Query>
void drawWetDryEcology(int x0, int z0, int Height, uint32_t terrainSeed, bool forestDesign,
                       std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                       NativeReservations const &reservations, WetDrySites &sites, Query const &query) {
    auto put = [&](int X, int y, int Z, uint16_t id, bool wood = false) {
        int x = X - x0, z = Z - z0;
        if (x < 0 || x >= 16 || z < 0 || z >= 16 || y < -60 || y > Height - 65)
            return;
        auto const &s = surfaces[z * 16 + x];
        if (y <= std::max({s.height, s.water, s.lava}))
            return;
        auto &v = raw[(z * 16 + x) * Height + y + 64];
        if (v == 0 || (wood && (v == 11 || v == 17)))
            v = id;
    };
    std::vector<WetDryTree> trees;
    std::vector<std::array<int, 5>> vines;
    for (int gz = int(std::floor((z0 - 12) / 16.)); gz <= int(std::floor((z0 + 27) / 16.)); gz++)
        for (int gx = int(std::floor((x0 - 12) / 16.)); gx <= int(std::floor((x0 + 27) / 16.)); gx++) {
            auto a = sites.candidate(gx, gz, query);
            if (sites.accepted(gx, gz, a, query))
                trees.push_back(a);
        }
    // Skeletons first, then leaf crowns. No whole-world decoration pass.
    for (int pass = 0; pass < 2; pass++)
        for (auto const &a : trees) {
            if (reservations.contains(a.x, a.z) ||
                (a.swamp && !forestTreeKept(a.x, a.z, terrainSeed, forestDesign)))
                continue;
            uint16_t wood = a.swamp ? 69 : AcaciaWood, leaf = a.swamp ? 11 : 17;
            int vineAttempts = 0;
            auto line = [&](TreePoint p, TreePoint q) {
                if (pass)
                    return;
                put(p.x, p.y, p.z, wood, true);
                while (p.x != q.x || p.y != q.y || p.z != q.z) {
                    if (p.x != q.x) {
                        p.x += p.x < q.x ? 1 : -1;
                        put(p.x, p.y, p.z, wood, true);
                    }
                    if (p.z != q.z) {
                        p.z += p.z < q.z ? 1 : -1;
                        put(p.x, p.y, p.z, wood, true);
                    }
                    if (p.y != q.y) {
                        p.y += p.y < q.y ? 1 : -1;
                        put(p.x, p.y, p.z, wood, true);
                    }
                }
            };
            auto crown = [&](TreePoint p, double radius, int salt) {
                if (!pass)
                    return;
                for (int dz = -6; dz <= 6; dz++)
                    for (int dx = -6; dx <= 6; dx++) {
                        double angle = std::atan2(double(dz), double(dx)),
                               rim = radius * (1 + .13 * std::sin(3 * angle + a.phase) +
                                               .07 * std::cos(5 * angle - salt));
                        double q = (dx * dx + dz * dz) / (rim * rim);
                        if (q > 1)
                            continue;
                        int low = p.y - (q < .6 ? 1 : 0), high = p.y + 1 + (q < .40);
                        for (int y = low; y <= high; y++)
                            put(p.x + dx, y, p.z + dz, leaf);
                        if (a.swamp && (!forestDesign || hash01(a.x, a.z, terrainSeed ^ 52605) < .62) &&
                            q > .65 && vineAttempts < 5 &&
                            hash01(p.x + dx, p.z + dz, terrainSeed ^ (15201 + salt)) < .065) {
                            int side = std::abs(dx) > std::abs(dz) ? (dx > 0 ? 1 : 3) : (dz > 0 ? 2 : 0);
                            auto d =
                                std::array<std::array<int, 2>, 4>{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}}[side];
                            vines.push_back({p.x + dx + d[0], low, p.z + dz + d[1], 76 + side,
                                             2 + int(hash01(p.x + dx, p.z + dz, terrainSeed ^ 15202) * 3)});
                            ++vineAttempts;
                        }
                    }
            };
            TreePoint root{a.x, a.g + 1, a.z}, fork{a.x, a.g + int(a.h * .52), a.z};
            line(root, fork);
            int branches = a.swamp ? 3 : 2 + int(hash01(a.x, a.z, terrainSeed ^ 15110) < .4);
            for (int k = 0; k < branches; k++) {
                double angle = a.phase + k * (a.swamp ? 2.15 : 2.65),
                       reach = (a.swamp ? 2.2 : 3.0) + hash01(a.x, a.z, terrainSeed ^ (15111 + k)) * 2.0;
                TreePoint p{a.x + roundJS(std::cos(angle) * reach), a.g + a.h - 2 - k % 2,
                            a.z + roundJS(std::sin(angle) * reach)};
                line(fork, p);
                crown(p, (a.swamp ? 3.2 : 3.5) + hash01(a.x, a.z, terrainSeed ^ (15121 + k)), k);
            }
            if (!pass)
                for (auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    auto s = query.surface(a.x + dx, a.z + dz, false);
                    if (s.height <= a.g && s.water < s.height)
                        for (int y = s.height + 1; y <= a.g + 1; y++)
                            put(a.x + dx, y, a.z + dz, wood, true);
                }
        }
    // The first vine has a side support; a leaf only above it is insufficient
    // in Bedrock. Candidate positions are derived before chunk clipping.
    for (auto v : vines) {
        int x = v[0] - x0, z = v[2] - z0, y = v[1];
        if (x < 0 || x >= 16 || z < 0 || z >= 16)
            continue;
        auto col = raw.data() + (z * 16 + x) * Height;
        auto const &s = surfaces[z * 16 + x];
        for (int n = 0; n < v[4] && y - n > std::max({s.height + 3, s.water, s.lava}) && !col[y - n + 64];
             n++)
            col[y - n + 64] = uint16_t(v[3]);
    }
    auto soil = [](int b) { return b == 3 || b == 4 || b == 32 || b == 33 || b == SwampMud; };
    bool wetMargin = query.interior(x0 + 8, z0 + 8, 5) > 0, dryMargin = query.interior(x0 + 8, z0 + 8, 6) > 0;
    for (int z = 0; z < 16; z++)
        for (int x = 0; x < 16; x++) {
            auto const &s = surfaces[z * 16 + x];
            if (!glacierVegetationKept(s, x0 + x, z0 + z, terrainSeed))
                continue;
            int X = x0 + x, Z = z0 + z, h = s.height;
            // Dry drainage deposits remain exposed, including their soil/rock reaches.
            // A neighbouring savanna must not repaint these as grassy ecotone columns.
            if (s.aridType)
                continue;
            double wet = (wetMargin || s.biome == 10) ? query.interior(X, Z, 5) : 0,
                   dry = (dryMargin || s.biome == 12) ? query.interior(X, Z, 6) : 0;
            bool swamp = s.biome == 10 || wet > dry;
            double intensity = swamp ? wet : dry;
            bool water = s.water > h && s.water - h <= 3 && !s.lakeFrozen && s.lava < h &&
                         (s.wetland > 0 || s.lake || s.river > 0);
            bool fringe = false;
            if (s.biome == 3 && h == query.seaLevel() && s.water < h &&
                hash01(X, Z, terrainSeed ^ 15211) < .13)
                for (int d : {8, 16})
                    for (auto [dx, dz] : {std::pair{d, 0}, {-d, 0}, {0, d}, {0, -d}})
                        if (query.surface(X + dx, Z + dz, false).biome == 10)
                            fringe = true;
            bool margin = intensity > 0 && !s.kind && !s.lake && !s.river && s.stone < .01 && s.giant < .01 &&
                          s.barren < .01 && s.height >= 32 && query.ecologyHeight(s) < 180 &&
                          s.cliffLow == -32768 && query.ecologyWeight(s) > 0;
            if (!query.habitat(s) && !water && !fringe && !margin)
                continue;
            auto col = raw.data() + (z * 16 + x) * Height;
            double pick = hash01(X, Z, terrainSeed ^ 15211);
            if (water) {
                if (pick > .065)
                    continue;
                bool nearby = s.wetland > .45;
                for (auto [dx, dz] : {std::pair{8, 0}, {-8, 0}, {0, 8}, {0, -8}})
                    if (query.surface(X + dx, Z + dz, false).biome == 10) {
                        nearby = true;
                        break;
                    }
                if (nearby && s.water < Height - 66 && col[s.water + 64] == 8 && !col[s.water + 65])
                    col[s.water + 65] = SwampLily;
                continue;
            }
            if (s.rock || query.ecologyHeight(s) > 300 || h > Height - 69 || s.water >= h || s.lava >= h ||
                (!soil(col[h + 64]) && !((swamp || fringe) && col[h + 64] == 5)) || col[h + 65] ||
                query.blocked(X, Z))
                continue;
            bool nearTrunk = false;
            for (auto const &t : trees)
                if (std::hypot(X - t.x, Z - t.z) < 2.6) {
                    nearTrunk = true;
                    break;
                }
            if (nearTrunk)
                continue;
            double patch = clamp(.5 + query.understoryNoise(X / 27., Z / 27.), 0., 1.);
            if (swamp || fringe) {
                if (swamp && intensity * (.45 + .55 * patch) > .62)
                    col[h + 64] = SwampMud;
                bool bank = false;
                if (pick < .13)
                    for (auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                        auto b = query.surface(X + dx, Z + dz, false);
                        if (b.water == h && b.water > b.height && b.lava < h) {
                            bank = true;
                            break;
                        }
                    }
                if (bank) {
                    int n = 2 + int(hash01(X, Z, terrainSeed ^ 15212) * 2);
                    bool free = true;
                    for (int dy = 1; dy <= n; dy++)
                        free &= col[h + 64 + dy] == 0;
                    if (free) {
                        for (int dy = 1; dy <= n; dy++)
                            col[h + 64 + dy] = SwampReeds;
                        continue;
                    }
                }
                if (fringe)
                    continue;
                if (patch > .55 && pick < .05 * intensity)
                    col[h + 65] = pick < .037 * intensity ? 67 : 68;
                else if (pick < (.14 + .20 * patch) * intensity) {
                    if (pick < .07 * intensity && col[h + 66] == 0) {
                        col[h + 65] = 40;
                        col[h + 66] = 41;
                    } else
                        col[h + 65] = 37;
                }
            } else {
                bool drySoil = patch < .26 * intensity;
                if (drySoil)
                    col[h + 64] = 33;
                if (drySoil && pick < .018 * intensity)
                    col[h + 65] = DryBush;
                else if (pick < (.12 + .38 * patch) * intensity) {
                    if (patch > .6 && pick < .10 * intensity && col[h + 66] == 0) {
                        col[h + 65] = 38;
                        col[h + 66] = 39;
                    } else
                        col[h + 65] = 36;
                }
            }
        }
}
}
