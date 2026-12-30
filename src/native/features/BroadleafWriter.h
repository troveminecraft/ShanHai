#pragma once
#include "BroadleafGeometry.h"
#include "ForestHabitat.h"
#include "../NativeReservations.h"
#include <span>

namespace nativegen::features {
// The caller supplies accepted descriptors and immutable sampled columns.
// Historical anchor-only reservations and forest-design thinning remain live.
template <class Habitat, class UnderstoryNoise>
void drawBroadleafForest(int x0, int z0, int Height, uint32_t terrainSeed, bool forestDesign,
                         std::span<Broadleaf const> trees, NativeReservations const &reservations,
                         std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                         Habitat const &habitat, UnderstoryNoise const &understoryNoise) {
    auto put = [&](int x, int y, int z, int id, bool wood = false) {
        int X = x - x0, Z = z - z0;
        if (X < 0 || X >= 16 || Z < 0 || Z >= 16 || y < -60 || y > Height - 65)
            return;
        auto const &s = surfaces[Z * 16 + X];
        if (y <= s.height || y <= s.water || y <= s.lava)
            return;
        auto &v = raw[(Z * 16 + X) * Height + y + 64];
        if (v == 0 || (wood && (v == 11 || v == 13 || v == 15 || v == 17 || v == 66)))
            v = uint8_t(id);
    };
    for (auto const &a : trees) {
        if (reservations.contains(a.x, a.z) || !forestTreeKept(a.x, a.z, terrainSeed, forestDesign))
            continue;
        auto spine = broadleafSpine(a, terrainSeed);
        auto crown = [&](double cx, double cy, double cz, double r, double ry) {
            int xa = std::max(x0, int(std::floor(cx - r * 1.2))),
                xb = std::min(x0 + 15, int(std::ceil(cx + r * 1.2)));
            int za = std::max(z0, int(std::floor(cz - r * 1.2))),
                zb = std::min(z0 + 15, int(std::ceil(cz + r * 1.2)));
            for (int z = za; z <= zb; z++)
                for (int x = xa; x <= xb; x++) {
                    double dx = x - cx, dz = z - cz, angle = std::atan2(dz, dx),
                           R = r * (1 + .13 * std::sin(3 * angle + a.phase) +
                                    .06 * std::cos(5 * angle - a.phase));
                    double radial = (dx * dx + dz * dz) / (R * R);
                    for (int y = int(std::floor(cy - ry));
                         y <= std::min(a.ground + a.h, int(std::ceil(cy + ry))); y++) {
                        double dy = (y - cy) / ry;
                        if (radial + dy * dy <= 1)
                            put(x, y, z, 11);
                    }
                }
        };
        auto wood = [&](TreePoint p, double thick) {
            put(p.x, p.y, p.z, 69, true);
            if (thick > 0)
                for (int dz = -1; dz <= 1; dz++)
                    for (int dx = -1; dx <= 1; dx++) {
                        double angle = std::atan2(double(dz), double(dx));
                        double radius =
                            thick + .16 * std::sin(angle * 2 + a.phase) + .10 * std::cos(angle * 3 - a.phase);
                        if (dx * dx + dz * dz <= radius * radius)
                            put(p.x + dx, p.y, p.z + dz, 69, true);
                    }
        };
        auto connect = [&](TreePoint from, TreePoint to, double thick) {
            wood(from, thick);
            while (from.x != to.x || from.y != to.y || from.z != to.z) {
                if (from.x != to.x) {
                    from.x += from.x < to.x ? 1 : -1;
                    wood(from, thick);
                }
                if (from.z != to.z) {
                    from.z += from.z < to.z ? 1 : -1;
                    wood(from, thick);
                }
                if (from.y != to.y) {
                    from.y += from.y < to.y ? 1 : -1;
                    wood(from, thick);
                }
            }
        };
        auto top = spine.back();
        crown(top.x, top.y, top.z, a.radius * .8, std::max(3, a.h / 8));
        int branches = 3 + (a.h >= 26 ? 2 : 0) + int(hash01(a.x, a.z, terrainSeed ^ 2473) * 4);
        std::vector<std::pair<TreePoint, TreePoint>> limbs;
        for (int k = 0; k < branches; k++) {
            double pick = hash01(a.x, a.z, terrainSeed ^ (2480 + k)),
                   angle = a.phase + k * 2.39996323 + pick * .6;
            auto from = spine[std::min(spine.size() - 1, size_t(spine.size() * (.38 + .40 * pick)))];
            double reach = a.radius * (.65 + .6 * hash01(a.x, a.z, terrainSeed ^ (2490 + k)));
            TreePoint end{top.x + roundJS(std::cos(angle) * reach),
                          a.ground + a.h - std::max(3, a.h / 8) - int(pick * std::min(12, a.h / 3)),
                          top.z + roundJS(std::sin(angle) * reach)};
            crown(end.x, end.y + 1, end.z,
                  a.radius * (.56 + .33 * hash01(a.x, a.z, terrainSeed ^ (2500 + k))),
                  1.5 + pick * 1.5 + std::max(0, a.h - 20) * .06);
            limbs.emplace_back(from, end);
        }
        for (auto [from, end] : limbs) {
            // Bow each limb with a sampled curve, then voxelize each short section.
            // This avoids long straight staircases and a hard elbow halfway out.
            double mx = (from.x + end.x) * .5 + (end.z - from.z) * .16;
            double mz = (from.z + end.z) * .5 - (end.x - from.x) * .16;
            double my = from.y + (end.y - from.y) * .25;
            int steps =
                std::max({std::abs(end.x - from.x), std::abs(end.z - from.z), std::abs(end.y - from.y)}) * 3 +
                1;
            TreePoint previous = from;
            for (int k = 1; k <= steps; k++) {
                double t = double(k) / steps, u = 1 - t;
                TreePoint q{roundJS(u * u * from.x + 2 * u * t * mx + t * t * end.x),
                            roundJS(u * u * from.y + 2 * u * t * my + t * t * end.y),
                            roundJS(u * u * from.z + 2 * u * t * mz + t * t * end.z)};
                connect(previous, q, a.h >= 24 ? 1.15 - .65 * t : 0.);
                previous = q;
                // A small off-centre leafy twig joins outer boughs to their main crown.
                if (k == steps * 3 / 4) {
                    double angle = a.phase + end.x * .7 + end.z * .3;
                    TreePoint twig{q.x + roundJS(std::cos(angle) * 1.8), q.y + 1,
                                   q.z + roundJS(std::sin(angle) * 1.8)};
                    crown(twig.x, twig.y + 1, twig.z, a.radius * .43, 1.4);
                    connect(q, twig, 0);
                }
            }
        }
        // Continuous asymmetric taper: side ribs end at different heights rather
        // than all four sides ending on the same horizontal plane.
        for (size_t i = 0; i < spine.size(); i++) {
            double t = double(i) / std::max(size_t(1), spine.size() - 1);
            connect(i ? spine[i - 1] : spine[i], spine[i], a.h >= 14 ? 1.45 - .90 * t : .50);
        }

        if (forestDesign && hash01(a.x, a.z, terrainSeed ^ 52601) < .16) {
            int side = int(hash01(a.x, a.z, terrainSeed ^ 52602) * 4);
            auto d = std::array<std::array<int, 2>, 4>{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}}[side];
            int height = std::min(8, int(spine.size()) - 1);
            for (int j = 2; j <= height; ++j) {
                auto p = spine[j];
                auto next = spine[j - 1];
                // Only a straight stem section has continuous side support.
                if (p.x != next.x || p.z != next.z)
                    continue;
                double t = double(j) / std::max(size_t(1), spine.size() - 1),
                       thick = a.h >= 14 ? 1.45 - .90 * t : .50;
                double angle = std::atan2(double(d[1]), double(d[0])),
                       radius =
                           thick + .16 * std::sin(angle * 2 + a.phase) + .10 * std::cos(angle * 3 - a.phase);
                int outside = radius >= 1 ? 2 : 1;
                put(p.x + d[0] * outside, p.y, p.z + d[1] * outside, 76 + side);
            }
        }
    }

    for (int z = 0; z < 16; z++)
        for (int x = 0; x < 16; x++) {
            auto const &s = surfaces[z * 16 + x];
            if (!glacierVegetationKept(s, x0 + x, z0 + z, terrainSeed))
                continue;
            if (!habitat(s) || s.rock)
                continue;
            int h = s.height, X = x0 + x, Z = z0 + z;
            auto col = raw.data() + (z * 16 + x) * Height;
            if (col[h + 64] != 4 || col[h + 65])
                continue;
            double patch = clamp(.5 + understoryNoise.at(X / 27., Z / 27.), 0, 1),
                   pick = hash01(X, Z, terrainSeed ^ 2451);
            bool shade = false;
            for (int y = h + 3; y <= std::min(h + 18, Height - 65); y++)
                if (col[y + 64] == 11 || col[y + 64] == 66) {
                    shade = true;
                    break;
                }
            if (shade && patch > .58)
                col[h + 64] = 33;
            int gx = int(std::floor(X / 16.)), gz = int(std::floor(Z / 16.));
            int ax = gx * 16 + 2 + int(hash01(gx, gz, terrainSeed ^ 2461) * 12),
                az = gz * 16 + 2 + int(hash01(gx, gz, terrainSeed ^ 2462) * 12);
            bool nearTree = false;
            for (auto const &a : trees)
                if (std::hypot(X - a.x, Z - a.z) < 2.5) {
                    nearTree = true;
                    break;
                }
            if (!nearTree && patch > .5 && std::abs(X - ax) <= 1 && std::abs(Z - az) <= 1) {
                col[h + 65] = 11;
                if (X == ax && Z == az && !col[h + 66])
                    col[h + 66] = 11;
                continue;
            }
            if (shade && pick < .035) {
                col[h + 65] = hash01(X, Z, terrainSeed ^ 2452) < .75 ? 67 : 68;
                continue;
            }
            if (pick > .12 + .24 * patch)
                continue;
            if (patch > .65 && pick < .09 && !col[h + 66]) {
                col[h + 65] = 40;
                col[h + 66] = 41;
            } else
                col[h + 65] = shade ? 37 : 36;
        }
}
}
