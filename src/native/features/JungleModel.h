#pragma once
#include "JungleSites.h"
#include "TreePoint.h"
#include <tuple>
#include <unordered_set>

namespace nativegen::features {
// One bounded world-space tree. No Engine state or persistent terrain borrow.
template <class Query>
std::shared_ptr<JungleTree> buildJungleModel(int gx, int gz, uint32_t terrainSeed, JungleOptions options,
                                             JungleSites &sites, Query const &query) {
    auto tree = std::make_shared<JungleTree>();
    auto a = sites.site(gx, gz, options, query);
    tree->site = a;
    if (!sites.accepted(gx, gz, a, options, query))
        return tree;
    auto r = [&](int salt) { return hash01(gx, gz, terrainSeed ^ salt); };
    std::vector<JungleSite> neighbors;
    for (int dz = -2; dz <= 2; dz++)
        for (int dx = -2; dx <= 2; dx++)
            if (dx || dz) {
                auto b = sites.site(gx + dx, gz + dz, options, query);
                if (sites.accepted(gx + dx, gz + dz, b, options, query))
                    neighbors.push_back(b);
            }
    std::unordered_map<int, JungleCell> cells;
    std::array<int, JungleSpan * JungleSpan> floors;
    floors.fill(-32768);
    auto key = [&](int x, int y, int z) {
        return ((y - a.ground + 4) * JungleKeyStride + z - a.z + JungleHalo + 2) * JungleKeyStride + x - a.x +
               JungleHalo + 2;
    };
    auto floorAt = [&](int x, int z) {
        auto &i = floors[(z - a.z + JungleHalo) * JungleSpan + x - a.x + JungleHalo];
        if (i == -32768) {
            auto s = query.surface(x, z, false);
            i = std::max({s.height, s.water, s.lava});
        }
        return i;
    };
    auto reserved = [&](int x, int y, int z) {
        for (auto const &b : neighbors)
            if (x >= b.x - 1 && x <= b.x + b.width && z >= b.z - 1 && z <= b.z + b.width && y > b.ground &&
                y < b.ground + b.h)
                return true;
        return false;
    };
    auto put = [&](int x, int y, int z, uint16_t block) {
        if (std::abs(x - a.x) > JungleHalo || std::abs(z - a.z) > JungleHalo || y < a.ground - 3 ||
            y > a.ground + a.h || y <= floorAt(x, z))
            return;
        int k = key(x, y, z);
        if (block == 15) {
            if (!cells.contains(k))
                cells.emplace(k, JungleCell{x, y, z, block});
        } else if (!reserved(x, y, z)) {
            auto old = cells.find(k);
            if (block == JungleWood && old != cells.end() && old->second.block == 14)
                return;
            cells.insert_or_assign(k, JungleCell{x, y, z, block});
        }
    };
    // Faceted leaf sprays thin toward their actual polygon boundary. The upper
    // mantle uses the same tapered volume, not a pair of copied horizontal plates.
    auto leafLobe = [&](double cx, double cy, double cz, double length, double width, double depth,
                        double angle, int salt) {
        constexpr int N = 9;
        std::array<std::pair<double, double>, N> rim;
        double c = std::cos(angle), s = std::sin(angle);
        double minX = 1e9, maxX = -1e9, minZ = 1e9, maxZ = -1e9;
        for (int k = 0; k < N; k++) {
            double t = (k + .22 * (r(salt + k) - .5)) * 6.283185307 / N, scale = .70 + .30 * r(salt + 10 + k);
            double u = std::cos(t) * length * scale, v = std::sin(t) * width * scale;
            double X = cx + u * c - v * s, Z = cz + u * s + v * c;
            rim[k] = {X, Z};
            minX = std::min(minX, X);
            maxX = std::max(maxX, X);
            minZ = std::min(minZ, Z);
            maxZ = std::max(maxZ, Z);
        }
        double tiltU = (r(salt + 21) - .5) * 1.7, tiltV = (r(salt + 22) - .5) * 1.4;
        for (int Z = int(std::floor(minZ)); Z <= int(std::ceil(maxZ)); Z++)
            for (int X = int(std::floor(minX)); X <= int(std::ceil(maxX)); X++) {
                bool inside = false;
                double edgeSquared = 1e18;
                for (int i = 0, j = N - 1; i < N; j = i++) {
                    auto [ax, az] = rim[i];
                    auto [bx, bz] = rim[j];
                    double ex = bx - ax, ez = bz - az;
                    if ((az > Z) != (bz > Z) && X < (bx - ax) * (Z - az) / (bz - az) + ax)
                        inside = !inside;
                    double t = clamp(((X - ax) * ex + (Z - az) * ez) / (ex * ex + ez * ez), 0., 1.);
                    double ox = X - ax - t * ex, oz = Z - az - t * ez;
                    edgeSquared = std::min(edgeSquared, ox * ox + oz * oz);
                }
                if (!inside)
                    continue;
                double dx = X - cx, dz = Z - cz, u = dx * c + dz * s, v = -dx * s + dz * c;
                double q = clamp(std::sqrt(edgeSquared) / (std::min(length, width) * .70), 0., 1.);
                double wave = .55 * std::sin(u * .65 + a.phase + salt) + .40 * std::sin(v * .73 - a.phase);
                int roof = roundJS(cy + tiltU * u / length + tiltV * v / width + wave + q * 1.4);
                int thickness = 1 + int(depth * std::pow(q, .78));
                for (int Y = roof - thickness + 1; Y <= roof; Y++)
                    put(X, Y, Z, 15);
            }
    };
    auto crown = [&](double x, double y, double z, double rx, double rz, int lobe, double heading) {
        int salt = 12700 + lobe * 200;
        leafLobe(x, y, z, rx, rz, 3.4, heading, salt);
        int lobes = 2 + int(r(salt + 29) * 2);
        for (int k = 0; k < lobes; k++) {
            double angle = heading + (k - 1) * 1.65 + (r(salt + 31 + k) - .5) * .9,
                   reach = .48 + .22 * r(salt + 41 + k);
            leafLobe(x + std::cos(angle) * rx * reach, y - 1 - int(r(salt + 51 + k) * 2),
                     z + std::sin(angle) * rz * reach, rx * (.45 + .17 * r(salt + 61 + k)),
                     rz * (.40 + .15 * r(salt + 71 + k)), 2.3, angle, salt + 40 + k * 35);
        }
    };
    auto branch = [&](TreePoint from, TreePoint to, bool thick) {
        std::vector<TreePoint> path{from};
        int steps =
            std::max({std::abs(to.x - from.x), std::abs(to.y - from.y), std::abs(to.z - from.z)}) * 2 + 1;
        auto prev = from;
        double mx = (from.x + to.x) * .5 + (to.z - from.z) * .12,
               mz = (from.z + to.z) * .5 - (to.x - from.x) * .12, my = from.y + (to.y - from.y) * .25;
        for (int i = 1; i <= steps; i++) {
            double t = double(i) / steps, u = 1 - t;
            TreePoint q{roundJS(u * u * from.x + 2 * u * t * mx + t * t * to.x),
                        roundJS(u * u * from.y + 2 * u * t * my + t * t * to.y),
                        roundJS(u * u * from.z + 2 * u * t * mz + t * t * to.z)};
            while (prev.x != q.x || prev.y != q.y || prev.z != q.z) {
                if (prev.x != q.x) {
                    prev.x += prev.x < q.x ? 1 : -1;
                    path.push_back(prev);
                }
                if (prev.z != q.z) {
                    prev.z += prev.z < q.z ? 1 : -1;
                    path.push_back(prev);
                }
                if (prev.y != q.y) {
                    prev.y += prev.y < q.y ? 1 : -1;
                    path.push_back(prev);
                }
            }
        }
        int tx = std::abs(to.x - from.x) >= std::abs(to.z - from.z) ? 0 : 1, tz = tx ? 0 : 1;
        std::vector<TreePoint> brush;
        size_t clear = 0;
        for (size_t i = 0; i < path.size(); i++) {
            auto p = path[i];
            std::vector<TreePoint> section{p};
            if (thick && i < path.size() * 55 / 100) {
                section.push_back({p.x, p.y - 1, p.z});
                section.push_back({p.x + tx, p.y, p.z + tz});
                section.push_back({p.x + tx, p.y - 1, p.z + tz});
            }
            if (std::any_of(section.begin(), section.end(), [&](auto q) { return reserved(q.x, q.y, q.z); }))
                break;
            brush.insert(brush.end(), section.begin(), section.end());
            clear = i + 1;
        }
        if (clear < 2 || std::hypot(path[clear - 1].x - from.x, path[clear - 1].z - from.z) < 1.4)
            return std::vector<TreePoint>{};
        path.resize(clear);
        for (auto p : brush)
            put(p.x, p.y, p.z, JungleWood);
        return path;
    };
    // Bounded stem, branches, crown and buttresses use this model builder's local helpers.
    int top = a.ground + a.h - 3;
    double center = (a.width - 1) * .5;
    double lean = a.style == 1 ? 1.4 + r(13001) * .7 : a.style == 2 ? .65 : a.style == 4 ? .45 : 0.;
    int taper2 = roundJS(a.h * (.54 + .05 * r(13002))), taper1 = roundJS(a.h * (.80 + .03 * r(13003)));
    TreePoint prev{a.x + int(center), a.ground, a.z + int(center)};
    for (int y = a.ground + 1; y <= top; y++) {
        double f = clamp((double(y - a.ground) / a.h - .28) / .72, 0., 1.);
        f = f * f * (3 - 2 * f);
        int cx = a.x + int(center) + roundJS(std::cos(a.phase) * lean * f),
            cz = a.z + int(center) + roundJS(std::sin(a.phase) * lean * f);
        int width = a.width == 1 ? 1 : y - a.ground < taper2 ? 3 : y - a.ground < taper1 ? 2 : 1;
        int minX = cx - (width > 1), minZ = cz - (width > 1);
        tree->stem.push_back({minX, y, minZ, width});
        for (int dz = 0; dz < width; dz++)
            for (int dx = 0; dx < width; dx++)
                put(minX + dx, y, minZ + dz, 14);
        // A one-block leaning leader stays face-connected at each voxel step.
        if (y > a.ground + 1)
            for (int z = std::min(prev.z, cz); z <= std::max(prev.z, cz); z++)
                for (int x = std::min(prev.x, cx); x <= std::max(prev.x, cx); x++)
                    put(x, y, z, 14);
        prev = {cx, y, cz};
    }
    for (int dz = 0; dz < a.width; dz++)
        for (int dx = 0; dx < a.width; dx++)
            for (int y = floorAt(a.x + dx, a.z + dz) + 1; y <= a.ground; y++)
                put(a.x + dx, y, a.z + dz, 14);
    auto axis = [&](int y) {
        auto s = tree->stem[clamp(y - a.ground - 1, 0, int(tree->stem.size()) - 1)];
        return TreePoint{s[0] + s[3] / 2, y, s[2] + s[3] / 2};
    };
    int count = (a.style == 4 ? 3 : 3 + a.layer) + int(r(12201) * 3), highestBranch = a.ground;
    for (int i = 0; i < count; i++) {
        double angle = a.phase + i * 2.39996323 + (r(13010 + i) - .5) * 1.65;
        double reach = a.radius * (.93 + .42 * r(12210 + i)) *
                       (a.style == 2   ? 1.14
                        : a.style == 1 ? .84 + .28 * std::cos(angle - a.phase)
                                       : 1.);
        int start = a.ground + roundJS(a.h * ((a.h < 15 ? .43 : .48) + .18 * r(12220 + i)));
        auto from = axis(start);
        int rise = a.h < 15 ? 0 : -1 + int(r(12230 + i) * 6);
        int branchTop = std::min(a.ground + int(a.h * .73), from.y + rise);
        bool broken = a.style == 3 && i == 0;
        if (broken)
            reach *= .45;
        TreePoint to{from.x + roundJS(std::cos(angle) * reach), branchTop,
                     from.z + roundJS(std::sin(angle) * reach)};
        auto path = branch(from, to, a.width == 3);
        for (int attempt = 0; path.empty() && attempt < 2; attempt++) {
            double redirected = angle + (attempt ? -.6 : .6);
            to = {from.x + roundJS(std::cos(redirected) * reach * .80), branchTop,
                  from.z + roundJS(std::sin(redirected) * reach * .80)};
            path = branch(from, to, a.width == 3);
        }
        if (path.empty())
            continue;
        tree->primaryBranches++;
        to = path.back();
        if (broken) {
            tree->brokenBranches++;
            continue;
        }
        highestBranch = std::max(highestBranch, to.y);
        // Foliage follows the outer branch and its forks, with small gaps at crotches.
        auto shoulder = path[path.size() * 7 / 10];
        crown(shoulder.x, shoulder.y + 1, shoulder.z, a.radius * .60, a.radius * .42, 20 + i, angle);
        crown(to.x, to.y + 1, to.z, a.radius * (.67 + .18 * r(12240 + i)),
              a.radius * (.52 + .17 * r(12260 + i)), i + 1, angle);
        int forks = a.layer ? 1 + int(r(13040 + i) < .55) : int(r(13040 + i) < .65);
        for (int k = 0; k < forks; k++) {
            auto joint = path[path.size() * (k ? 6 : 8) / 10];
            double forkAngle = angle + (k ? -.8 : .7) + (r(13060 + i * 3 + k) - .5) * .4;
            double len = 1.8 + r(13080 + i * 3 + k) * (a.layer ? 1.7 : .8);
            TreePoint tip{joint.x + roundJS(std::cos(forkAngle) * len),
                          std::min(a.ground + int(a.h * .73), joint.y - 1 + int(r(13100 + i * 3 + k) * 4)),
                          joint.z + roundJS(std::sin(forkAngle) * len)};
            auto fork = branch(joint, tip, false);
            if (fork.empty())
                continue;
            tree->secondaryBranches++;
            tip = fork.back();
            crown(tip.x, tip.y + 1, tip.z, a.radius * .50, a.radius * .40, 40 + i * 2 + k, forkAngle);
        }
        // Vanilla moss and a fern suggest small epiphytes on supported branch crotches.
        if (a.layer && r(13130 + i) < .38) {
            auto joint = path[path.size() / 2];
            auto base = cells.find(key(joint.x, joint.y, joint.z));
            bool free = base != cells.end() && (base->second.block == 14 || base->second.block == JungleWood);
            for (int dy = 1; dy <= 2; dy++) {
                auto it = cells.find(key(joint.x, joint.y + dy, joint.z));
                if (it != cells.end() && it->second.block != 15)
                    free = false;
            }
            if (free) {
                put(joint.x, joint.y + 1, joint.z, JungleMoss);
                put(joint.x, joint.y + 2, joint.z, 37);
                tree->epiphytes++;
            }
        }
    }
    // One connected broad mantle with unequal off-axis wings. Each wing has its own
    // shape seed and roof; no duplicate upper/lower plate or bare neck between them.
    auto tip = axis(top);
    double spread = a.style == 2 ? 1.16 : a.style == 1 ? .94 : 1.;
    double mantle = a.h < 15 ? 1.35 : a.layer ? 2.35 : 1.85;
    double depth = a.h < 15 ? 2.8 : std::max(a.h * .36, double(a.ground + a.h - highestBranch + 3));
    leafLobe(tip.x, a.ground + a.h - 2, tip.z, a.radius * mantle * spread, a.radius * mantle * .84, depth,
             a.phase, 14000);
    int wings = a.h < 15 ? 3 : a.style == 2 ? 7 : 5 + int(r(14030) * 2);
    for (int i = 0; i < wings; i++) {
        double angle = a.phase + i * 6.283185307 / wings + (r(14040 + i) - .5) * .65;
        double reach = a.radius * (a.h < 15 ? .45 : .65 + .40 * r(14060 + i));
        double side = a.style == 1 ? 1 + .23 * std::cos(angle - a.phase) : 1.;
        double cy = a.ground + a.h - (a.h < 15 ? 2 : 3 + int(r(14080 + i) * 6));
        leafLobe(tip.x + std::cos(angle) * reach * side, cy, tip.z + std::sin(angle) * reach,
                 a.radius * (.86 + .28 * r(14100 + i)) * spread, a.radius * (.63 + .25 * r(14120 + i)),
                 a.h < 15 ? 2. : 4. + r(14140 + i) * 3, angle, 14200 + i * 71);
    }
    for (int y = top + 1; y <= a.ground + a.h; y++)
        put(tip.x, y, tip.z, 15);
    // Unequal radial buttresses, each following soil with a descending ridge.
    int roots = a.width == 3 ? 3 + int(r(13200) * 4) : 2 + int(r(13200) * 2);
    for (int k = 0; k < roots; k++) {
        double angle = a.phase + k * 6.283185307 / roots + (r(13210 + k) - .5) * .8;
        double len = a.width == 3 ? 3.4 + r(13220 + k) * 2.8 : 1.6 + r(13220 + k) * 1.1;
        int lift = a.width == 3 ? 6 + int(r(13230 + k) * 4) : 3;
        std::vector<std::pair<int, int>> path;
        int px = a.x + int(center), pz = a.z + int(center);
        for (int step = 1; step <= int(len * 3); step++) {
            double d = double(step) / int(len * 3) * len;
            int x = a.x + int(center) + roundJS(std::cos(angle) * d),
                z = a.z + int(center) + roundJS(std::sin(angle) * d);
            while (px != x || pz != z) {
                if (px != x) {
                    px += px < x ? 1 : -1;
                    path.emplace_back(px, pz);
                }
                if (pz != z) {
                    pz += pz < z ? 1 : -1;
                    path.emplace_back(px, pz);
                }
            }
        }
        for (auto [x, z] : path) {
            auto s = query.surface(x, z, true);
            int ground = s.height;
            double f = std::hypot(x - a.x - center, z - a.z - center) / len;
            if (!jungleHabitat(s, query) || s.rock || s.water >= ground || std::abs(ground - a.ground) > 3 ||
                reserved(x, ground + 1, z))
                break;
            int high =
                std::max(ground + 1, a.ground + roundJS(1 + lift * std::pow(std::max(0., 1 - f), 1.7)));
            for (int y = ground + 1; y <= high; y++)
                put(x, y, z, JungleWood);
            if (a.width == 3 && f < .48) {
                int X = x + (std::abs(std::cos(angle)) < .7), Z = z + (std::abs(std::cos(angle)) >= .7);
                auto b = query.surface(X, Z, true);
                if (jungleHabitat(b, query) && !b.rock && b.water < b.height &&
                    std::abs(b.height - a.ground) <= 3)
                    for (int y = b.height + 1; y <= high - 1; y++)
                        put(X, y, Z, JungleWood);
            }
        }
    }

    // Wood must connect through wood, never through a leaf bridge over a slope.
    int woodRoot = key(a.x, a.ground + 1, a.z);
    std::unordered_set<int> woodSeen;
    std::vector<JungleCell> woodQueue;
    auto woody = [](uint16_t b) { return b == 14 || b == JungleWood; };
    if (cells.contains(woodRoot)) {
        woodSeen.insert(woodRoot);
        woodQueue.push_back(cells.at(woodRoot));
    }
    for (size_t i = 0; i < woodQueue.size(); i++) {
        auto p = woodQueue[i];
        for (auto d :
             {std::array<int, 3>{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}) {
            int k = key(p.x + d[0], p.y + d[1], p.z + d[2]);
            auto it = cells.find(k);
            if (it != cells.end() && woody(it->second.block) && woodSeen.insert(k).second)
                woodQueue.push_back(it->second);
        }
    }
    for (auto it = cells.begin(); it != cells.end();)
        if (woody(it->second.block) && !woodSeen.contains(it->first))
            it = cells.erase(it);
        else
            ++it;
    for (int block : {int(JungleMoss), 37})
        for (auto it = cells.begin(); it != cells.end();) {
            auto p = it->second;
            auto below = cells.find(key(p.x, p.y - 1, p.z));
            if (p.block == block && (below == cells.end() || (block == 37 ? below->second.block != JungleMoss
                                                                          : !woody(below->second.block))))
                it = cells.erase(it);
            else
                ++it;
        }
    // Prune isolated voxels before adding hanging foliage. Geometry uses local
    // immutable coordinates, so neither order nor chunk borders split a tree.
    int root = key(a.x, a.ground + 1, a.z);
    std::unordered_set<int> seen;
    std::vector<JungleCell> queue;
    if (cells.contains(root)) {
        seen.insert(root);
        queue.push_back(cells.at(root));
    }
    for (size_t i = 0; i < queue.size(); i++) {
        auto p = queue[i];
        for (auto d :
             {std::array<int, 3>{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}) {
            int k = key(p.x + d[0], p.y + d[1], p.z + d[2]);
            auto it = cells.find(k);
            if (it != cells.end() && seen.insert(k).second)
                queue.push_back(it->second);
        }
    }
    for (auto it = cells.begin(); it != cells.end();)
        if (!seen.contains(it->first))
            it = cells.erase(it);
        else
            ++it;
    // Sparse, bounded strands: actual side attachment at the top and clearance
    // over the forest floor. Bits are south/west/north/east support directions.
    constexpr std::array<std::array<int, 3>, 4> sides{{{0, -1, 0}, {1, 0, 1}, {0, 1, 2}, {-1, 0, 3}}};
    int strands = 0;
    double vinePatch = junglePatch(a.x + 149, a.z - 87, query);
    int strandLimit = a.h < 15 ? 1 : 2 + a.layer * 2 + int(vinePatch * 6);
    // Ranking by a stable spatial hash samples middle and upper foliage fairly;
    // sorting by height previously spent the entire budget at the crown's roof.
    auto vineRank = [&](auto p) { return hash01(p.x, p.z, terrainSeed ^ (14501 + p.y * 31)); };
    // Only eligible leaf voxels can start a vine. The old sort hashed every
    // trunk/leaf voxel at each comparison, then discarded over 95% of them.
    // Filtering first preserves the exact total order of all eligible anchors.
    std::erase_if(queue, [&](auto const &p) {
        return p.block != 15 || p.y < a.ground + a.h * .36 || vineRank(p) > .05;
    });
    std::vector<std::pair<double, JungleCell>> ranked;
    ranked.reserve(queue.size());
    for (auto p : queue)
        ranked.emplace_back(vineRank(p), p);
    std::sort(ranked.begin(), ranked.end(), [](auto const &u, auto const &v) {
        return u.first == v.first ? std::tie(u.second.x, u.second.y, u.second.z) <
                                        std::tie(v.second.x, v.second.y, v.second.z)
                                  : u.first < v.first;
    });
    queue.clear();
    for (auto const &[rank, p] : ranked)
        queue.push_back(p);
    std::vector<std::pair<int, int>> hung;
    for (auto p : queue) {
        if (p.block != 15 || p.y < a.ground + a.h * .36 || strands >= strandLimit || vineRank(p) > .05)
            continue;
        for (auto d : sides) {
            int X = p.x + d[0], Z = p.z + d[1];
            if (std::abs(X - a.x) > JungleHalo || std::abs(Z - a.z) > JungleHalo ||
                cells.contains(key(X, p.y, Z)))
                continue;
            if (std::any_of(hung.begin(), hung.end(),
                            [&](auto q) { return std::abs(q.first - X) + std::abs(q.second - Z) < 3; }))
                continue;
            double lengthPick = hash01(X, Z, terrainSeed ^ (12403 + p.y));
            int n = lengthPick < .22 ? 9 + int(lengthPick / .22 * 8) : 3 + int(lengthPick * 6), clear = 0;
            for (int Y = p.y; Y > p.y - n && Y > floorAt(X, Z) + 3; Y--) {
                if (cells.contains(key(X, Y, Z)) || reserved(X, Y, Z))
                    break;
                clear++;
            }
            if (clear < (n >= 9 ? 5 : 3))
                continue;
            for (int i = 0; i < clear; i++)
                cells.emplace(key(X, p.y - i, Z), JungleCell{X, p.y - i, Z, uint16_t(JungleVine + d[2])});
            hung.emplace_back(X, Z);
            strands++;
            break;
        }
    }
    // Broken patches climb actual trunk faces, including the tapered/leaning part.
    int faces = 1 + int(r(13300) * 3);
    for (int k = 0; k < faces; k++) {
        auto d = sides[(int(r(13301) * 4) + k) % 4];
        for (int patch = 0; patch < 3; patch++) {
            int high = a.ground + roundJS(a.h * (.23 + patch * .19 + r(13310 + k * 3 + patch) * .07));
            int length = 4 + int(r(13330 + k * 3 + patch) * 7);
            for (int y = high; y > high - length && y > a.ground + 3; y--) {
                if (hash01(gx, y / 3, terrainSeed ^ (13350 + k * 13 + gz)) < .16)
                    continue;
                auto s = tree->stem[clamp(y - a.ground - 1, 0, int(tree->stem.size()) - 1)];
                int X = s[0] + s[3] / 2, Z = s[2] + s[3] / 2;
                if (d[0])
                    X = s[0] + (d[0] > 0 ? s[3] - 1 : 0);
                if (d[1])
                    Z = s[2] + (d[1] > 0 ? s[3] - 1 : 0);
                auto support = cells.find(key(X, y, Z));
                if (support == cells.end() || support->second.block != 14)
                    continue;
                X += d[0];
                Z += d[1];
                int K = key(X, y, Z);
                if (cells.contains(K) || reserved(X, y, Z) || y <= floorAt(X, Z) + 3)
                    continue;
                cells.emplace(K, JungleCell{X, y, Z, uint16_t(JungleVine + d[2])});
                tree->attachedVines++;
            }
        }
    }
    // A few low cocoa pods on real jungle log faces. IDs encode support direction
    // (+Z,-X,-Z,+X), as verified against vanilla neighbor updates in BDS.
    if (a.h >= 18 && r(14801) < .22)
        for (int i = 0; i < 1 + int(r(14802) * 2); i++) {
            int y = a.ground + 2 + int(r(14803 + i) * 3), direction = int(r(14810 + i) * 4);
            auto s = tree->stem[clamp(y - a.ground - 1, 0, int(tree->stem.size()) - 1)];
            int X = s[0] + s[3] / 2, Z = s[2] + s[3] / 2;
            if (direction == 0)
                Z = s[2];
            if (direction == 1)
                X = s[0] + s[3] - 1;
            if (direction == 2)
                Z = s[2] + s[3] - 1;
            if (direction == 3)
                X = s[0];
            auto support = cells.find(key(X, y, Z));
            if (support == cells.end() || support->second.block != 14)
                continue;
            if (direction == 0)
                --Z;
            if (direction == 1)
                ++X;
            if (direction == 2)
                ++Z;
            if (direction == 3)
                --X;
            if (!cells.contains(key(X, y, Z)) && !reserved(X, y, Z) && y > floorAt(X, Z) + 1)
                cells.emplace(key(X, y, Z), JungleCell{X, y, Z, uint16_t(90 + direction)});
        }
    std::vector<int> keys;
    for (auto const &[k, c] : cells)
        keys.push_back(k);
    std::sort(keys.begin(), keys.end());
    for (int k : keys)
        tree->cells.push_back(cells.at(k));
    auto bucket = [&](JungleCell const &p) {
        int X = p.x / 16 - a.x / 16 + 2, Z = p.z / 16 - a.z / 16 + 2;
        return (Z * 5 + X) * 6 + jungleKind(p.block);
    };
    for (auto const &p : tree->cells)
        ++tree->tileBegin[bucket(p) + 1];
    for (size_t i = 1; i < tree->tileBegin.size(); i++)
        tree->tileBegin[i] += tree->tileBegin[i - 1];
    auto cursor = tree->tileBegin;
    tree->tileCells.resize(tree->cells.size());
    for (uint32_t i = 0; i < tree->cells.size(); i++)
        tree->tileCells[cursor[bucket(tree->cells[i])]++] = i;
    return tree;
}

// The caller retains world ownership. JungleShapes still builds outside its
// mutex, joins pending futures, and publishes immutable values unchanged.
template <class Query>
std::shared_ptr<JungleTree const> jungleModel(int gx, int gz, uint32_t seed, JungleOptions options,
                                              JungleSites &sites, JungleShapes &shapes, Query const &query) {
    return shapes.get(key2(gx, gz), [&] { return buildJungleModel(gx, gz, seed, options, sites, query); });
}
template <class Query>
std::vector<std::shared_ptr<JungleTree const>> jungleModels(int x0, int z0, int size, uint32_t terrainSeed,
                                                            JungleOptions options, JungleSites &sites,
                                                            JungleShapes &shapes, Query const &query) {
    std::vector<std::shared_ptr<JungleTree const>> out;
    for (int gz = int(std::floor((z0 - JungleHalo - 1) / 7.));
         gz <= int(std::floor((z0 + size + JungleHalo + 1) / 7.)); gz++)
        for (int gx = int(std::floor((x0 - JungleHalo - 1) / 7.));
             gx <= int(std::floor((x0 + size + JungleHalo + 1) / 7.)); gx++) {
            // Empty/rejected sites belong in the cheap site cache. They used to allocate
            // an empty tree and evict real shapes even in biomes with no jungle trees.
            auto a = sites.site(gx, gz, options, query);
            if (!sites.accepted(gx, gz, a, options, query))
                continue;
            auto t = jungleModel(gx, gz, terrainSeed, options, sites, shapes, query);
            if (!t->cells.empty())
                out.push_back(t);
        }
    return out;
}
}
