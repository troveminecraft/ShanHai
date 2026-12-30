#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace terrain_runtime {
// Value-only state owned by one local world. No engine pointer survives a tick.
struct SurfaceWatch {
    struct Section {
        int x, y, z;
        bool operator==(Section const &) const = default;
    };
    enum class Evidence { Unavailable, Building, Hidden, NoSurface, Missing, Renderable };
    struct Candidate {
        Section pos{};
        double check = 0, expires = 0;
        unsigned requests = 0;
        bool live = false;
        double retry = 0;
    };
    std::array<Candidate, 128> candidates{};
    unsigned cursor = 0, retryCursor = 0;
    double nextTick = 0, nextRequest = 0;
    uint64_t columns = 0, unloaded = 0, waiting = 0, meshes = 0, suspects = 0, requests = 0, recovered = 0;
    bool disabled = false, checkedKeys = false;

    static bool inside(int dx, int dz, int r) {
        return std::abs(dx) <= r && std::abs(dz) <= r && dx*dx + dz*dz <= r*r;
    }
    enum class Face { Air, Solid, Other };
    template<class Read>
    static bool hasFace(int sy, bool aboveReady, Read read) {
        for (int k : {8, 3, 12}) {
            int top = sy * 16 + 15;
            bool air = aboveReady && read(k, top + 1) == Face::Air;
            for (int y = top; y >= sy * 16; --y) {
                auto b = read(k, y);
                if (air && b == Face::Solid) return true;
                air = b == Face::Air;
            }
        }
        return false;
    }
    void suspect(Section pos, double now) {
        Candidate *slot = nullptr;
        for (auto &entry : candidates) {
            if (entry.live && entry.pos == pos) return;
            if (!entry.live && !slot) slot = &entry;
        }
        if (!slot) return;
        ++suspects;
        *slot = Candidate{pos, now + 2., now + 8., 0, true};
    }

    template<class Probe, class Refresh>
    void confirm(int cx, int cz, int radius, double now, Probe probe, Refresh refresh) {
        unsigned budget = 4;
        for (unsigned n = 0; n < candidates.size() && budget; ++n) {
            auto &entry = candidates[retryCursor++ % candidates.size()];
            if (!entry.live) continue;
            auto p = entry.pos;
            if (!inside(p.x - cx, p.z - cz, radius) || now > entry.expires) {
                entry.live = false;
                continue;
            }
            if (now < entry.check) continue;
            --budget;
            auto result = probe(p);
            if (result == Evidence::Renderable) {
                if (entry.requests) ++recovered;
                entry.live = false;
            } else if (!entry.requests && result != Evidence::Missing) {
                entry.live = false;
            } else if (result == Evidence::Missing && now >= nextRequest &&
                       entry.requests < 2 && now >= entry.retry) {
                refresh(p);
                ++requests;
                ++entry.requests;
                nextRequest = now + .25;
                entry.check = now + 2.;
                entry.expires = now + (entry.requests == 1 ? 40. : 120.);
                entry.retry = now + 30.;
            } else {
                entry.check = now + (entry.requests ? 2. : .25);
            }
        }
    }
    template<class Visit>
    void walk(int cx, int cz, int radius, Visit visit) {
        // 128 and every odd square are coprime. Interleave distant rows while
        // touching each position exactly once for a stationary camera.
        unsigned side = unsigned(2 * radius + 1), count = side * side;
        for (unsigned i = 0; i < std::min(80u, count); ++i) {
            auto index = (cursor % count) * 128 % count;
            cursor = (cursor + 1) % count;
            int dx = int(index % side) - radius, dz = int(index / side) - radius;
            if (inside(dx, dz, radius)) {
                ++columns;
                visit(cx + dx, cz + dz);
            }
        }
    }
};
}
