#pragma once
#include "CanopySites.h"
#include "CanopyGeometry.h"
#include <span>

namespace nativegen::features {
struct CanopyColumn {
    double distance, roots, forward, side;
};
inline CanopyColumn naturalCanopyColumn(CanopyTree const &a, int x, int z) {
    double dx = x - a.x, dz = z - a.z, angle = std::atan2(dz, dx), c = std::cos(a.doorAngle),
           s = std::sin(a.doorAngle);
    double lobes = 4 + int(a.phase * 10) % 3;
    double roots = std::pow(std::max(0., std::cos(angle * lobes + a.phase + .25 * std::sin(angle * 3))), 3);
    double distortion = 1 + .07 * std::sin(angle * 3 + a.phase) + .04 * std::cos(angle * 5 - a.phase);
    return {std::hypot(dx, dz) / distortion, roots, dx * c + dz * s, -dx * s + dz * c};
}
inline bool naturalCanopyHollow(CanopyTree const &a, CanopyColumn const &p, int y) {
    double dy = y - a.ground;
    if (!a.hollow || dy >= a.holeHeight)
        return false;
    double t = std::max(0., (dy - 1) / double(a.holeHeight - 1));
    double width = a.radius * (.51 + .05 * std::sin(a.phase)) * std::sqrt(std::max(0., 1 - t * t));
    double bend = .55 * std::sin(dy * .37 + a.phase) + .25 * std::sin(p.forward * .65 + a.phase);
    double rim = .25 * std::sin(dy * 1.1 + p.forward * .7 + a.phase);
    return p.forward > -a.radius * .55 + .45 * std::sin(dy * .4 + a.phase) &&
           std::abs(p.side - bend) < width + rim;
}
inline bool naturalCanopyWood(CanopyTree const &a, CanopyColumn const &p, int y) {
    double dy = y - a.ground;
    if (dy <= -9 || dy > a.height - 5)
        return false;
    double radius = a.radius * (1 - .32 * smooth(6., a.height - 6., dy));
    radius += (1 - smooth(0., 8., dy)) * a.radius * .4 * p.roots;
    return p.distance <= radius && !naturalCanopyHollow(a, p, y);
}
inline bool canopyHollow(CanopyTree const &a, int x, int y, int z, bool natural) {
    if (natural)
        return naturalCanopyHollow(a, naturalCanopyColumn(a, x, z), y);
    if (!a.hollow || y <= a.ground || y >= a.ground + a.holeHeight)
        return false;
    constexpr int dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};
    double forward = (x - a.x) * dx[a.door] + (z - a.z) * dz[a.door];
    double side = -(x - a.x) * dz[a.door] + (z - a.z) * dx[a.door], t = (y - a.ground) / double(a.holeHeight);
    double width = a.radius * .54 * std::sqrt(std::max(0., 1 - t * t));
    return forward > -a.radius * .52 && std::abs(side) < width;
}
inline bool canopyWood(CanopyTree const &a, int x, int y, int z, bool natural) {
    if (natural)
        return naturalCanopyWood(a, naturalCanopyColumn(a, x, z), y);
    double dy = y - a.ground;
    if (dy <= -9 || dy > a.height - 5)
        return false;
    double dx = x - a.x, dz = z - a.z, angle = std::atan2(dz, dx);
    double radius = a.radius * (1 - .32 * smooth(6., a.height - 6., dy));
    radius +=
        (1 - smooth(0., 7., dy)) * a.radius * .5 * std::pow(std::max(0., std::cos(angle * 6 + a.phase)), 3);
    return dx * dx + dz * dz <= radius * radius && !canopyHollow(a, x, y, z, natural);
}

// Source descriptors and terrain callbacks belong to the caller's generation
// worker. Only the supplied chunk is written. Reservations are rechecked at
// placement time, including neighbouring supports used for glow lichen.
template <class Roof, class SurfaceHeight>
void drawJoinedCanopy(int x0, int z0, int Height, uint32_t terrainSeed, bool natural,
                      std::span<CanopyTree const> trees, NativeReservations const &reservations,
                      std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces, Roof &&roof,
                      SurfaceHeight &&surfaceHeight) {
    if (trees.empty())
        return;
    using namespace forest_palette;
    // One continuous roof height field, shared by every supporting trunk.
    for (int i = 0; i < 256; ++i) {
        int x = x0 + i % 16, z = z0 + i / 16;
        if (reservations.contains(x, z))
            continue;
        CanopyTree const *owner = nullptr;
        double nearest = INFINITY;
        for (auto const &a : trees) {
            double d = std::hypot(x - a.x, z - a.z);
            if (d < nearest && d < CanopySites::Reach) {
                nearest = d;
                owner = &a;
            }
        }
        if (!owner)
            continue;
        auto const &s = surfaces[i];
        int top = roundJS(roof(x, z));
        if (top - s.height < 30 || top - s.height > 65 || top > Height - 66)
            continue;
        double edge = 1 - smooth(23., double(CanopySites::Reach), nearest);
        int thickness = 1 + int(6 * edge);
        int leaf = owner->biome == forest_capabilities::Pale ? CanopyPaleLeaves : CanopyDarkLeaves;
        auto col = raw.data() + i * Height;
        for (int y = std::max({top - thickness, s.height + 1, s.water + 1, s.lava + 1}); y <= top; ++y)
            if (canopyReplaceable(col[y + 64]))
                col[y + 64] = uint16_t(leaf);
        if (leaf == CanopyPaleLeaves && edge > .5 && hash01(x, z, terrainSeed ^ 89301) < .08) {
            int length = 1 + int(hash01(x, z, terrainSeed ^ 89303) * 4);
            for (int n = 1; n <= length; ++n) {
                int y = top - thickness - n;
                if (y <= s.height || col[y + 64] != 0)
                    break;
                col[y + 64] = n == length ? HangingMossTip : HangingMoss;
            }
        }
    }
    for (auto const &a : trees) {
        bool pale = a.biome == forest_capabilities::Pale;
        int log = pale ? PaleLog : DarkLog, wood = pale ? PaleWood : DarkWood;
        int radius = int(std::ceil(a.radius * (natural ? 1.6 : 1.5)));
        for (int z = std::max(z0, a.z - radius); z <= std::min(z0 + 15, a.z + radius); ++z)
            for (int x = std::max(x0, a.x - radius); x <= std::min(x0 + 15, a.x + radius); ++x) {
                if (reservations.contains(x, z))
                    continue;
                int i = (z - z0) * 16 + x - x0;
                auto const &s = surfaces[i];
                auto col = raw.data() + i * Height;
                auto column = natural ? naturalCanopyColumn(a, x, z) : CanopyColumn{};
                for (int y = std::max({s.height, s.water, s.lava}) + 1; y <= a.ground + a.height - 5; ++y)
                    if ((natural ? naturalCanopyWood(a, column, y) : canopyWood(a, x, y, z, natural)) &&
                        canopyReplaceable(col[y + 64]))
                        col[y + 64] = uint16_t(natural && y <= a.ground + 8 ? wood : log);
            }
        for (int k = 0; k < 5; ++k) {
            double angle = a.phase + k * 1.256637061, reach = 15. + (k % 2) * 3.;
            double x = a.x + std::cos(angle) * reach, z = a.z + std::sin(angle) * reach;
            canopyLimb(x0, z0, Height, reservations, raw, surfaces, a.x, a.ground + a.height - 17, a.z, x,
                       roof(roundJS(x), roundJS(z)) - 4, z, 2.4, 1.3, wood);
        }
        auto place = [&](int x, int y, int z, int block) {
            if (x < x0 || x >= x0 + 16 || z < z0 || z >= z0 + 16 || reservations.contains(x, z))
                return;
            int i = (z - z0) * 16 + x - x0;
            if (y <= surfaces[i].height || y <= surfaces[i].water || y > Height - 65)
                return;
            auto &b = raw[i * Height + y + 64];
            if (canopyReplaceable(b) || b == PaleLog || (natural && b == PaleWood))
                b = uint16_t(block);
        };
        if (a.lamp) {
            int x = a.x, z = a.z, y = a.ground + 1;
            if (natural) {
                x += roundJS(std::cos(a.doorAngle) * a.radius * .48);
                z += roundJS(std::sin(a.doorAngle) * a.radius * .48);
                if (x >= x0 && x < x0 + 16 && z >= z0 && z < z0 + 16)
                    y = surfaces[(z - z0) * 16 + x - x0].height + 1;
            }
            place(x, y, z, HollowLampNorth + a.door);
        }
        if (a.heart) {
            int y = a.ground + (natural ? 3 : a.holeHeight - 3);
            if (natural) {
                // Grounded living wood, with vertical pale logs immediately above and
                // below the heart as required by the native activation rule.
                int floor = a.ground;
                if (a.x >= x0 && a.x < x0 + 16 && a.z >= z0 && a.z < z0 + 16)
                    floor = surfaces[(a.z - z0) * 16 + a.x - x0].height;
                for (int yy = floor + 1; yy < y; ++yy)
                    place(a.x, yy, a.z, PaleLog);
                for (int yy = y + 1; yy <= a.ground + a.holeHeight + 1; ++yy)
                    place(a.x, yy, a.z, PaleLog);
            }
            for (int up = 1; up <= 4; ++up)
                place(a.x, y + up, a.z, PaleLog);
            place(a.x, y - 1, a.z, PaleLog);
            place(a.x, y, a.z, Heart);
        }
        // Only supported faces receive lichen. Neighbour support is read from the
        // same immutable tree, including when the supporting log is another chunk.
        constexpr int dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};
        for (int z = std::max(z0, a.z - radius - 1); z <= std::min(z0 + 15, a.z + radius + 1); ++z)
            for (int x = std::max(x0, a.x - radius - 1); x <= std::min(x0 + 15, a.x + radius + 1); ++x) {
                if (reservations.contains(x, z))
                    continue;
                int i = (z - z0) * 16 + x - x0;
                for (int y = std::max(surfaces[i].height + 1, a.ground + 1); y <= a.ground + 5; ++y) {
                    auto &b = raw[i * Height + y + 64];
                    if (b != 0 || hash01(x + y * 29, z, terrainSeed ^ 89311) > .66)
                        continue;
                    for (int d = 0; d < 4; ++d) {
                        int X = x + dx[d], Z = z + dz[d];
                        if (reservations.contains(X, Z) || !canopyWood(a, X, y, Z, natural))
                            continue;
                        int j = (Z - z0) * 16 + X - x0;
                        int ground = X >= x0 && X < x0 + 16 && Z >= z0 && Z < z0 + 16 ? surfaces[j].height
                                                                                      : surfaceHeight(X, Z);
                        if (y > ground) {
                            b = uint16_t(RootLichenNorth + d);
                            break;
                        }
                    }
                }
            }
    }
}
} // namespace nativegen::features
