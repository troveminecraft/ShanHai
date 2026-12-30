#pragma once
#include "JungleModel.h"
#include "JungleView.h"
#include "ForestHabitat.h"

namespace nativegen::features {
// Preserve global pass order across all models, with current reservations and
// support checks applied while writing the requested chunk only.
template <class Query, class Reservations>
void drawJungleEcology(int x0, int z0, uint32_t terrainSeed, JungleOptions options, bool forestDesign,
                       std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                       JungleSites &sites, JungleShapes &shapes, Query const &query,
                       Reservations const &reservations) {
    int Height = options.height;
    auto trees = jungleModels(x0, z0, 16, terrainSeed, options, sites, shapes, query);
    auto put = [&](int x, int y, int z, uint16_t id, bool wood = false) {
        int X = x - x0, Z = z - z0;
        if (X < 0 || X >= 16 || Z < 0 || Z >= 16 || y < -60 || y > Height - 65)
            return;
        auto const &s = surfaces[Z * 16 + X];
        if (y <= s.height || y <= s.water || y <= s.lava)
            return;
        auto offset = (Z * 16 + X) * Height + y + 64;
        auto &b = raw[offset];
        if (id == JungleMoss || id == 37) {
            auto below = raw[offset - 1];
            if (id == 37 ? below != JungleMoss : (below != 14 && below != JungleWood))
                return;
            if (b == 0 || b == 15)
                b = id;
            return;
        }
        if (b == 0 || (wood && (b == 11 || b == 13 || b == 15 || b == 17 || b == 66)))
            b = id;
    };
    // All woody skeletons precede foliage across the entire overlapping stand.
    for (int pass = 0; pass < 6; pass++)
        for (auto const &t : trees) {
            if (reservations.contains(t->site.x, t->site.z) ||
                !forestTreeKept(t->site.x, t->site.z, terrainSeed, forestDesign))
                continue;
            int X = x0 / 16 - t->site.x / 16 + 2, Z = z0 / 16 - t->site.z / 16 + 2;
            if (X < 0 || X >= 5 || Z < 0 || Z >= 5)
                continue;
            int bucket = (Z * 5 + X) * 6 + pass;
            for (uint32_t i = t->tileBegin[bucket]; i < t->tileBegin[bucket + 1]; i++) {
                auto p = t->cells[t->tileCells[i]];
                put(p.x, p.y, p.z, p.block, pass < 2);
            }
        }
    // Crown spill across biome borders was already applied above. Ground details
    // cannot place anything when this chunk has no eligible jungle surface.
    if (std::none_of(surfaces.begin(), surfaces.end(),
                     [&](auto const &s) { return jungleHabitat(s, query); }))
        return;
    auto soil = [](int b) { return b == 3 || b == 4 || b == 32 || b == 33 || b == JungleMoss; };
    auto nearStem = [&](int x, int z) {
        for (auto const &t : trees) {
            auto const &a = t->site;
            if (x >= a.x - 2 && x <= a.x + a.width + 1 && z >= a.z - 2 && z <= a.z + a.width + 1)
                return true;
        }
        return false;
    };
    // Rare grounded deadwood, selected per world anchor. Validate its whole path
    // independently of the requested chunk so seams cannot split a fallen log.
    std::vector<std::pair<int, int>> debris;
    for (int gz = int(std::floor((z0 - 9) / 24.)); gz <= int(std::floor((z0 + 24) / 24.)); gz++)
        for (int gx = int(std::floor((x0 - 9) / 24.)); gx <= int(std::floor((x0 + 24) / 24.)); gx++) {
            auto r = [&](int k) { return hash01(gx, gz, terrainSeed ^ k); };
            int x = gx * 24 + int(r(14601) * 24), z = gz * 24 + int(r(14602) * 24);
            if (r(14603) > .22 + .18 * junglePatch(x, z, query))
                continue;
            auto s = query.surface(x, z, true);
            if (!glacierVegetationKept(s, x, z, terrainSeed) || !jungleHabitat(s, query) || s.rock ||
                query.blocked(x, z, true))
                continue;
            bool stump = r(14604) < .28;
            double angle = r(14605) * 6.283185307;
            int len = stump ? 0 : 3 + int(r(14606) * 5);
            std::vector<std::pair<int, int>> path{{x, z}};
            int px = x, pz = z;
            for (int i = 1; i <= len; i++) {
                int X = x + roundJS(std::cos(angle) * i), Z = z + roundJS(std::sin(angle) * i);
                while (px != X || pz != Z) {
                    if (px != X) {
                        px += px < X ? 1 : -1;
                        path.emplace_back(px, pz);
                    }
                    if (pz != Z) {
                        pz += pz < Z ? 1 : -1;
                        path.emplace_back(px, pz);
                    }
                }
            }
            bool valid = true;
            std::vector<int> heights;
            for (auto [X, Z] : path) {
                auto b = query.surface(X, Z, true);
                int mat = query.material(b, X, b.height, Z);
                heights.push_back(b.height);
                if (!jungleHabitat(b, query) || b.rock || b.water >= b.height || !soil(mat) ||
                    std::abs(b.height - s.height) > 1) {
                    valid = false;
                    break;
                }
                // Query a bounded local stand, not a chunk-relative tree list.
                int siteX = int(std::floor(X / 7.)), siteZ = int(std::floor(Z / 7.));
                for (int dz = -2; dz <= 2 && valid; dz++)
                    for (int dx = -2; dx <= 2 && valid; dx++) {
                        auto a = sites.site(siteX + dx, siteZ + dz, options, query);
                        if (a.h && std::hypot(X - a.x, Z - a.z) < a.width + 3 &&
                            sites.accepted(siteX + dx, siteZ + dz, a, options, query))
                            valid = false;
                    }
                if (!valid)
                    break;
            }
            if (!valid)
                continue;
            for (size_t i = 0; i < path.size(); i++) {
                auto [X, Z] = path[i];
                int h = heights[i];
                int high = stump ? h + 2 : h + 1;
                // Adjacent columns share a face on one-block changes in ground level.
                if (!stump) {
                    if (i)
                        high = std::max(high, heights[i - 1] + 1);
                    if (i + 1 < heights.size())
                        high = std::max(high, heights[i + 1] + 1);
                }
                for (int y = h + 1; y <= high; y++)
                    put(X, y, Z, JungleWood);
                debris.emplace_back(X, Z);
            }
        }
    // Low shrubs are clustered, with wide gaps between patches. The ground layer
    // is never a uniform carpet of collision blocks under the dense upper canopy.
    for (int gz = int(std::floor((z0 - 3) / 9.)); gz <= int(std::floor((z0 + 18) / 9.)); gz++)
        for (int gx = int(std::floor((x0 - 3) / 9.)); gx <= int(std::floor((x0 + 18) / 9.)); gx++) {
            auto r = [&](int k) { return hash01(gx, gz, terrainSeed ^ k); };
            int x = gx * 9 + int(r(12501) * 9), z = gz * 9 + int(r(12502) * 9);
            auto s = query.surface(x, z, true);
            if (!glacierVegetationKept(s, x, z, terrainSeed) || !jungleHabitat(s, query) || s.rock ||
                query.blocked(x, z, true) || nearStem(x, z) ||
                r(12503) > .12 + .52 * junglePatch(x, z, query))
                continue;
            double radius = 1.3 + r(12504), phase = r(12505) * 6.283185307;
            for (int dz = -2; dz <= 2; dz++)
                for (int dx = -2; dx <= 2; dx++) {
                    double rim =
                               radius * (1 + .13 * std::sin(3 * std::atan2(double(dz), double(dx)) + phase)),
                           q = (dx * dx + dz * dz) / (rim * rim);
                    if (q > 1 || nearStem(x + dx, z + dz))
                        continue;
                    int X = x + dx - x0, Z = z + dz - z0;
                    if (X < 0 || X >= 16 || Z < 0 || Z >= 16)
                        continue;
                    auto const &local = surfaces[Z * 16 + X];
                    int h = local.height;
                    if (!jungleHabitat(local, query) || local.rock || std::abs(h - s.height) > 1)
                        continue;
                    auto col = raw.data() + (Z * 16 + X) * Height;
                    int n = q < .25 ? 2 + (r(12506) < .25) : 1;
                    if (!soil(col[h + 64]))
                        continue;
                    bool free = true;
                    for (int dy = 1; dy <= n; dy++)
                        free &= col[h + 64 + dy] == 0;
                    if (!free)
                        continue;
                    for (int dy = 1; dy <= n; dy++)
                        col[h + 64 + dy] = (dx == 0 && dz == 0 && dy == 1) ? JungleWood : 15;
                }
        }
    for (int z = 0; z < 16; z++)
        for (int x = 0; x < 16; x++) {
            auto const &s = surfaces[z * 16 + x];
            if (!glacierVegetationKept(s, x0 + x, z0 + z, terrainSeed))
                continue;
            if (!jungleHabitat(s, query) || s.rock || query.blocked(x0 + x, z0 + z, true))
                continue;
            int h = s.height, X = x0 + x, Z = z0 + z;
            auto col = raw.data() + (z * 16 + x) * Height;
            if (!soil(col[h + 64]) || col[h + 65])
                continue;
            bool shade = false;
            for (int y = h + 4; y <= std::min(Height - 65, h + 60); y++)
                if (col[y + 64] == 15) {
                    shade = true;
                    break;
                }
            double patch = clamp(.5 + .8 * query.understoryNoise(X / 19., Z / 19.), 0., 1.);
            if (shade && patch > .58)
                col[h + 64] = patch > .73 ? JungleMoss : 33;
            if (nearStem(X, Z))
                continue;
            double pick = hash01(X, Z, terrainSeed ^ 12601);
            bool nearDebris = std::any_of(debris.begin(), debris.end(), [&](auto p) {
                return std::abs(p.first - X) + std::abs(p.second - Z) <= 3;
            });
            double litter = nearDebris ? .32 : shade ? .08 + .13 * patch : 0.;
            if (pick < litter) {
                col[h + 65] = 71 + int(hash01(X, Z, terrainSeed ^ 12602) * 4);
                continue;
            }
            if (pick > .12 + .40 * patch)
                continue;
            if (patch > .5 && pick < .18 && !col[h + 66]) {
                col[h + 65] = 40;
                col[h + 66] = 41;
            } else
                col[h + 65] = shade ? 37 : 36;
        }
    // Sparse food/bamboo patches: world anchors, no extra terrain/noise samples.
    // Include the four-block spill halo; reject off-chunk candidates before all
    // surface work. Tree geometry and the existing ground layer stay untouched.
    auto softPlant = [](int b) {
        return b == 0 || b == 36 || b == 37 || b == 40 || b == 41 || (b >= 71 && b <= 74);
    };
    for (int gz = int(std::floor((z0 - 4) / 32.)); gz <= int(std::floor((z0 + 19) / 32.)); gz++)
        for (int gx = int(std::floor((x0 - 4) / 32.)); gx <= int(std::floor((x0 + 19) / 32.)); gx++) {
            auto r = [&](int k) { return hash01(gx, gz, terrainSeed ^ k); };
            double kind = r(14701);
            if (kind >= .50)
                continue;
            bool bamboo = kind >= .24;
            int radius = bamboo ? 4 : 2, count = bamboo ? 3 + int(r(14702) * 4) : 1 + int(r(14702) * 3);
            int ax = gx * 32 + int(r(14703) * 32), az = gz * 32 + int(r(14704) * 32);
            for (int i = 0; i < count; i++) {
                int X = ax + int(r(14710 + i * 3) * (2 * radius + 1)) - radius,
                    Z = az + int(r(14711 + i * 3) * (2 * radius + 1)) - radius;
                int x = X - x0, z = Z - z0;
                if (x < 0 || x >= 16 || z < 0 || z >= 16)
                    continue;
                auto const &s = surfaces[z * 16 + x];
                int h = s.height;
                if (!glacierVegetationKept(s, X, Z, terrainSeed))
                    continue;
                if (!jungleHabitat(s, query) || s.rock || s.water >= h || s.lava >= h || nearStem(X, Z) ||
                    query.blocked(X, Z, true))
                    continue;
                auto col = raw.data() + (z * 16 + x) * Height;
                int n = bamboo ? 4 + int(r(14712 + i * 3) * 6) : 1;
                if (h + n + 1 > Height - 65 || !soil(col[h + 64]))
                    continue;
                bool free = true;
                for (int dy = 1; dy <= std::max(2, n + 1); dy++)
                    if (!softPlant(col[h + 64 + dy])) {
                        free = false;
                        break;
                    }
                if (!free)
                    continue;
                // Replacing a fern base must also remove its upper half.
                if (col[h + 65] == 40 && col[h + 66] == 41)
                    col[h + 66] = 0;
                if (!bamboo) {
                    col[h + 65] = JungleMelon;
                    continue;
                }
                for (int dy = 1; dy <= n; dy++)
                    col[h + 64 + dy] = JungleBamboo + (dy >= n - 1 ? 2 : dy == n - 2 ? 1 : 0);
            }
        }
}
}
