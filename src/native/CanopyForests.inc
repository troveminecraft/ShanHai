// Candidate and roof caches belong to this generator's canopy planner.
using CanopyTree = features::CanopyTree;
features::CanopySites canopySites{terrainSeed};
static constexpr int CanopyGrid = features::CanopySites::Grid, CanopyReach = features::CanopySites::Reach;
features::CanopyOptions canopyOptions() const {
    return {field.canopyForestsEnabled(), field.naturalForestsEnabled(), Height};
}
double canopyRoof(int x, int z) {
    return canopySites.roof(x, z, [&terrain = field](int X, int Z) { return terrain.base(X, Z).height; });
}
CanopyTree canopyTree(int gx, int gz) {
    auto blockedByLegacy = [this](int x, int z) { return blocked(x, z, false); };
    features::CanopyTerrainView query{
        field, treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        blockedByLegacy};
    return canopySites.tree(gx, gz, canopyOptions(), query);
}
std::vector<CanopyTree> localCanopyTrees(int x0, int z0, int size) {
    auto blockedByLegacy = [this](int x, int z) { return blocked(x, z, false); };
    features::CanopyTerrainView query{
        field, treeGround,
        features::TreeGroundOptions{terrainSeed, gradualIceEcotone, treeSubstrates, rootedTreeSoil},
        blockedByLegacy};
    return canopySites.local(x0, z0, size, canopyOptions(), query, nativeReservations);
}
bool canopyHollow(CanopyTree const &tree, int x, int y, int z) const {
    return features::canopyHollow(tree, x, y, z, field.naturalForestsEnabled());
}
bool canopyTrunkNear(int x, int z, double radius) {
    for (auto const &tree : localCanopyTrees(x, z, 0))
        if (std::hypot(tree.x - x, tree.z - z) < tree.radius * 1.5 + radius)
            return true;
    return false;
}
bool canopyReplaceable(int b) const {
    return features::canopyReplaceable(b);
}
void canopyLimb(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                double ax, double ay, double az, double bx, double by, double bz, double radius0,
                double radius1, int block) {
    features::canopyLimb(x0, z0, Height, nativeReservations, raw, surfaces, ax, ay, az, bx, by, bz, radius0,
                         radius1, block);
}
void joinedCanopyForest(int x0, int z0, std::vector<uint16_t> &raw,
                        std::array<Surface, 256> const &surfaces) {
    if (!field.canopyForestsEnabled())
        return;
    auto trees = localCanopyTrees(x0, z0, 16);
    auto roof = [&sites = canopySites, &terrain = field](int x, int z) {
        return sites.roof(x, z, [&terrain](int px, int pz) { return terrain.base(px, pz).height; });
    };
    auto ground = [&terrain = field](int x, int z) { return terrain.surface(x, z, false).height; };
    features::drawJoinedCanopy(x0, z0, Height, terrainSeed, field.naturalForestsEnabled(), trees,
                               nativeReservations, raw, surfaces, roof, ground);
}
#include "BranchingCherry.inc"
features::NaturalCherryWriter naturalCherryWriter{terrainSeed, profile.forest.raisedCherryCenter()};
void naturalCherryTree(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces,
                       int ax, int az, int ground, int trunk, double phase) {
    naturalCherryWriter.draw(x0, z0, Height, nativeReservations, raw, surfaces, ax, az, ground, trunk, phase);
}
void centralCherryTree(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    if (!field.canopyForestsEnabled())
        return;
    using namespace forest_palette;
    auto a = field.centralCherrySite(x0 + 8, z0 + 8);
    if (!a.valid || nativeReserved(a.x, a.z))
        return;
    if (nativeReservations.intersects(a.x, a.z, int(std::ceil(a.trunkRadius * 1.8))))
        return;
    if (profile.forest.branchingCherry()) {
        if (x0 > a.x + 80 || x0 + 15 < a.x - 80 || z0 > a.z + 80 || z0 + 15 < a.z - 80)
            return;
        if (profile.forest.naturalCherry()) {
            naturalCherryTree(x0, z0, raw, surfaces, a.x, a.z, a.ground, a.trunkRadius, a.phase);
            return;
        }
        branchingCherryTree(x0, z0, raw, surfaces, a.x, a.z, a.ground, a.trunkRadius, a.phase);
        return;
    }
    double crown = 50. + a.trunkRadius * 1.3;
    if (x0 > a.x + crown * 1.12 || x0 + 15 < a.x - crown * 1.12 || z0 > a.z + crown * 1.12 ||
        z0 + 15 < a.z - crown * 1.12)
        return;
    // Broad irregular crown, fluted buttress roots and substantial rising limbs.
    for (int i = 0; i < 256; ++i) {
        int x = x0 + i % 16, z = z0 + i / 16;
        if (nativeReserved(x, z))
            continue;
        auto const &s = surfaces[i];
        auto col = raw.data() + i * Height;
        double dx = x - a.x, dz = z - a.z, d = std::hypot(dx, dz), angle = std::atan2(dz, dx);
        double r = crown * (1 + .055 * std::sin(angle * 3 + a.phase) + .035 * std::cos(angle * 5 - a.phase)),
               q = d / r;
        if (q < 1) {
            double half = 12 * std::sqrt(1 - q * q),
                   mid = a.ground + 58 + 1.5 * std::sin(angle * 3 + a.phase) * q;
            for (int y = std::max({int(std::ceil(mid - half)), s.height + 1, s.water + 1, s.lava + 1});
                 y <= std::min(Height - 65, int(std::floor(mid + half))); ++y)
                if (canopyReplaceable(col[y + 64]))
                    col[y + 64] = CanopyCherryLeaves;
        }
        if (d > a.trunkRadius * 1.8)
            continue;
        for (int y = std::max({s.height, s.water, s.lava}) + 1; y <= std::min(Height - 65, a.ground + 51);
             ++y) {
            double h = y - a.ground;
            double radius = a.trunkRadius * (1 - .48 * smooth(8., 52., h));
            radius += (1 - smooth(0., 14., h)) * a.trunkRadius * .65 *
                      std::pow(std::max(0., std::cos(angle * 7 + a.phase)), 4);
            radius *= 1 + .055 * std::sin(angle * 9 + a.phase + h * .04);
            if (d <= radius && canopyReplaceable(col[y + 64]))
                col[y + 64] = CherryLog;
        }
    }
    for (int k = 0; k < 7; ++k) {
        double angle = a.phase + k * .897597901, reach = crown * (.60 + .07 * (k % 3));
        canopyLimb(x0, z0, raw, surfaces, a.x, a.ground + 31 + (k % 3) * 4, a.z,
                   a.x + std::cos(angle) * reach, a.ground + 55 + (k % 2) * 3, a.z + std::sin(angle) * reach,
                   4.5, 2., CherryWood);
    }
}

void cliffSideTrees(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    using namespace forest_palette;
    for (auto const &a : field.cliffTreeSites(x0, z0, 16)) {
        if (nativeReserved(a.x, a.z))
            continue;
        double ex = a.x - a.nx * a.length, ez = a.z - a.nz * a.length, ey = a.y + 3;
        for (int z = std::max(z0, int(std::floor(ez - 3))); z <= std::min(z0 + 15, int(std::ceil(ez + 3)));
             ++z)
            for (int x = std::max(x0, int(std::floor(ex - 3)));
                 x <= std::min(x0 + 15, int(std::ceil(ex + 3))); ++x) {
                if (nativeReserved(x, z))
                    continue;
                int i = (z - z0) * 16 + x - x0;
                auto const &s = surfaces[i];
                for (int y = std::max({int(ey) - 2, s.height + 1, s.water + 1, s.lava + 1});
                     y <= std::min(int(ey) + 2, Height - 65); ++y) {
                    double d = (x - ex) * (x - ex) + (z - ez) * (z - ez) + (y - ey) * (y - ey) * 1.8;
                    auto &b = raw[i * Height + y + 64];
                    if (d <= 8 && canopyReplaceable(b))
                        b = CanopyDarkLeaves;
                }
            }
        canopyLimb(x0, z0, raw, surfaces, a.x, a.y, a.z, ex, ey, ez, .85, .55, DarkWood);
        canopyLimb(x0, z0, raw, surfaces, ex, ey - 1, ez, ex, ey + 1, ez, .65, .55, DarkWood);
    }
}
