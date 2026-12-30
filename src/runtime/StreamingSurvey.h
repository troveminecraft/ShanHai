#pragma once
#include "../ViewGapRecovery.h"
#include <vector>

namespace terrain_runtime {
// Carry only coordinates and canonical states between ticks. Never pin native
// chunks, views or level pointers. A partial sweep cannot age or erase holes.
class StreamingSurvey {
    struct Span {
        int first = 129, last = -1;
        void add(int i) {
            first = std::min(first, i);
            last = std::max(last, i);
        }
        bool brackets(int i) const { return first < i && i < last; }
    };
    struct Pending { int x, z, state; };
    std::vector<Pending> pending;
    std::vector<Span> rows, columns;
    int x0 = 0, z0 = 0, radius = 0, cursor = 0;
    double next = 0;

  public:
    static constexpr int slice = 2048;
    void reset() {
        cursor = 0;
        next = 0;
        pending.clear();
    }

    template <class Read>
    bool sample(int cx, int cz, int requested, double now, int budget, Read read) {
        int r = recoveryViewRadius(requested), side = r * 2 + 1;
        if (r != radius || std::abs(cx - x0) > r || std::abs(cz - z0) > r)
            reset();
        if (!cursor) {
            if (now < next) return false;
            x0 = cx;
            z0 = cz;
            radius = r;
            next = now + 2.;
            rows.assign(side, {});
            columns.assign(side, {});
            pending.clear();
        }
        int stop = std::min(side * side, cursor + budget);
        for (; cursor < stop; ++cursor) {
            int x = cursor % side, z = cursor / side;
            int dx = x - r, dz = z - r;
            if (dx * dx + dz * dz > r * r) continue;
            int state = read(x0 + dx, z0 + dz);
            if (state == 13) {
                rows[z].add(x);
                columns[x].add(z);
            } else if (state != -2)
                pending.push_back({x, z, state});
        }
        if (cursor < side * side) return false;
        cursor = 0;
        return true;
    }

    unsigned publish(ViewGapRecovery &gaps, int cx, int cz, double now) const {
        unsigned frontier = 0;
        gaps.begin();
        for (auto [x, z, state] : pending) {
            int wx = x0 + x - radius, wz = z0 + z - radius;
            int dx = wx - cx, dz = wz - cz;
            if (dx * dx + dz * dz > radius * radius) continue;
            bool enclosed = rows[z].brackets(x) && columns[x].brackets(z);
            bool interior = interiorDependencyChunk(dx, dz, radius, enclosed);
            if (!interior && state >= 0 && state < 13) ++frontier;
            gaps.observe(wx, wz, state, enclosed, now, interior);
        }
        gaps.end();
        return frontier;
    }
};
}
