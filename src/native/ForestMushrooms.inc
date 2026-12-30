using ForestMushroom = features::ForestMushroom;
features::ForestMushrooms mushroomSites{terrainSeed};

// The candidate planner borrows existing ecology and structure queries. Tree
// models stay behind the separate canopy check below.
class MushroomSiteView {
    Engine &owner;

  public:
    explicit MushroomSiteView(Engine &engine) : owner(engine) {}
    Surface surface(int x, int z) const {
        return owner.field.surface(x, z, false);
    }
    bool plantKept(Surface const &s, int x, int z) const {
        return owner.glacierPlantKept(s, x, z);
    }
    bool coniferHabitat(Surface const &s) const {
        return owner.coniferHabitat(s);
    }
    bool plantingGround(Surface const &s, int x, int z) const {
        return owner.treeGroundAllowed(s, x, z, false);
    }
    bool structureBlocked(int x, int z) const {
        return owner.blocked(x, z, false);
    }
    bool reserved(int x, int z) const {
        return owner.nativeReserved(x, z);
    }
};

// Each tree family keeps its own analytic/cached representation. Reject the
// whole mushroom in the same order for every chunk touching its footprint.
bool mushroomCanopyCollision(ForestMushroom const &a) {
    bool collision = false;
    for (auto const &t : broadleaves(a.x, a.z, 0))
        if (forestTreeKept(t.x, t.z)) {
            double distance = std::hypot(t.x - a.x, t.z - a.z);
            if (distance > a.r + 5 + 2.4 * t.radius)
                continue;
            auto spine = oakSpine(t);
            auto top = spine.back();
            for (auto p : spine)
                if (p.y <= a.g + a.h && p.y >= a.g && std::abs(p.x - a.x) <= a.r + 1 &&
                    std::abs(p.z - a.z) <= a.r + 1) {
                    collision = true;
                    break;
                }
            auto crownHits = [&](double x, double y, double z, double radius, double ry) {
                double dy = std::max({0., y - (a.g + a.h), a.g + 1 - y});
                if (dy > ry)
                    return false;
                double extent = radius * 1.2 * std::sqrt(std::max(0., 1 - dy * dy / (ry * ry)));
                double dx = std::max(0., std::abs(x - a.x) - a.r), dz = std::max(0., std::abs(z - a.z) - a.r);
                return dx * dx + dz * dz < extent * extent;
            };
            if (crownHits(top.x, top.y, top.z, t.radius * .8, std::max(3, t.h / 8)))
                collision = true;
            int branches = 3 + (t.h >= 26 ? 2 : 0) + int(hash01(t.x, t.z, terrainSeed ^ 2473) * 4);
            for (int k = 0; k < branches; ++k) {
                double pick = hash01(t.x, t.z, terrainSeed ^ (2480 + k)),
                       angle = t.phase + k * 2.39996323 + pick * .6;
                double reach = t.radius * (.65 + .6 * hash01(t.x, t.z, terrainSeed ^ (2490 + k)));
                int y = t.ground + t.h - std::max(3, t.h / 8) - int(pick * std::min(12, t.h / 3));
                if (crownHits(top.x + roundJS(std::cos(angle) * reach), y + 1,
                              top.z + roundJS(std::sin(angle) * reach),
                              t.radius * (.56 + .33 * hash01(t.x, t.z, terrainSeed ^ (2500 + k))),
                              1.5 + pick * 1.5 + std::max(0, t.h - 20) * .06))
                    collision = true;
            }
        }
    for (auto const &t : conifers(a.x, a.z, 0))
        if (forestTreeKept(t.x, t.z) && std::hypot(t.x - a.x, t.z - a.z) < a.r + 2)
            collision = true;
    auto habitat = field.surface(a.x, a.z, false);
    if (habitat.biome == forest_capabilities::Dark && field.canopyForestsEnabled() &&
        canopyTrunkNear(a.x, a.z, a.r + 1))
        collision = true;
    if (habitat.biome == forest_capabilities::Dark)
        for (auto const &t : specialForestModels(a.x, a.z, 0))
            if (std::hypot(t->tree.x - a.x, t->tree.z - a.z) < a.r + t->tree.crown + 4) {
                collision = true;
                break;
            }
    if (habitat.biome == 10)
        for (int gz = (a.z - 12) / 16; gz <= (a.z + 12) / 16; ++gz)
            for (int gx = (a.x - 12) / 16; gx <= (a.x + 12) / 16; ++gx) {
                auto t = wetDrySite(gx, gz);
                if (wetDryAccepted(gx, gz, t) && forestTreeKept(t.x, t.z) &&
                    std::hypot(t.x - a.x, t.z - a.z) < a.r + 8)
                    collision = true;
            }
    if (habitat.biome == 23) {
        // Test the cached full crown, not only the trunk distance. Expand the
        // descriptor query by the mushroom footprint so adjacent chunks agree.
        auto hits = [&](auto const &cells) {
            for (auto const &p : cells) {
                if (p.y < a.g + 1 || p.y > a.g + a.h)
                    continue;
                if (p.x == a.x && p.z == a.z)
                    return true;
                int capLow = a.g + (a.red ? a.h - 3 : a.h);
                if (p.y >= capLow && std::abs(p.x - a.x) <= a.r && std::abs(p.z - a.z) <= a.r)
                    return true;
            }
            return false;
        };
        for (auto const &t : birches(a.x - a.r, a.z - a.r, a.r * 2))
            if (forestTreeKept(t->x, t->z) && hits(t->cells)) {
                collision = true;
                break;
            }
        if (!collision)
            for (auto const &t : birchOaks(a.x - a.r, a.z - a.r, a.r * 2))
                if (forestTreeKept(t->site.x, t->site.z) && hits(t->cells)) {
                    collision = true;
                    break;
                }
    }
    if (habitat.biome == 13)
        for (auto const &t : jungles(a.x, a.z, 0))
            if (forestTreeKept(t->site.x, t->site.z) &&
                std::hypot(t->site.x - a.x, t->site.z - a.z) < a.r + t->site.width + 2)
                collision = true;
    if (habitat.giant > .1)
        for (auto const &t : giants(a.x, a.z, 1))
            if (forestTreeKept(t->x, t->z) && std::hypot(t->x - a.x, t->z - a.z) < a.r + t->radius + 2)
                collision = true;
    return collision;
}

void forestMushrooms(int x0, int z0, std::vector<uint16_t> &raw, std::array<Surface, 256> const &surfaces) {
    mushroomSites.write(x0, z0, Height, forestDesign, raw, surfaces, MushroomSiteView{*this},
                        [&](ForestMushroom const &site) { return mushroomCanopyCollision(site); });
}
