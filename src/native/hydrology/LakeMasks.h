#pragma once
#include "../../WorldBounds.h"
#include <algorithm>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace nativegen::hydrology {
struct LakeCell {
    int level;
    bool flooded, frozen, sealAlcoves;
};
struct LakeSpan {
    int x0, x1;
    LakeCell cell;
};

// Worker-owned spatial index. Coordinates here are game coordinates; conversion
// from the historical +32768 kernel coordinates stays at the Field boundary.
// Borrowed rows/cells are valid only until the next plan insertion/reset.
class LakeMasks {
    std::vector<std::vector<LakeSpan>> bounded{terrain_bounds::Chunks * 16};
    std::unordered_map<int, std::vector<LakeSpan>> streamed;

  public:
    std::vector<LakeSpan> const *row(int z, bool infinite) const {
        if (infinite) {
            auto it = streamed.find(z);
            return it == streamed.end() ? nullptr : &it->second;
        }
        int index = z - terrain_bounds::MinBlock;
        return index < 0 || index >= int(bounded.size()) ? nullptr : &bounded[index];
    }
    LakeCell const *at(int x, int z, bool infinite) const {
        auto spans = row(z, infinite);
        if (!spans)
            return nullptr;
        auto it = std::lower_bound(spans->begin(), spans->end(), x,
                                   [](LakeSpan const &a, int value) { return a.x1 < value; });
        return it != spans->end() && it->x0 <= x ? &it->cell : nullptr;
    }
    void append(int z, LakeSpan span, bool infinite) {
        if (infinite)
            streamed[z].push_back(span);
        else
            bounded.at(size_t(z - terrain_bounds::MinBlock)).push_back(span);
    }
    void resetStreamed() {
        streamed.clear();
    }
    void sort(bool rejectOverlap = false) {
        auto order = [rejectOverlap](auto &spans) {
            if (spans.size() > 1)
                std::sort(spans.begin(), spans.end(),
                          [](auto const &a, auto const &b) { return a.x0 < b.x0; });
            if (rejectOverlap)
                for (size_t i = 1; i < spans.size(); ++i)
                    if (spans[i - 1].x1 >= spans[i].x0)
                        throw std::runtime_error("Overlapping lake masks");
        };
        for (auto &spans : bounded)
            order(spans);
        for (auto &[z, spans] : streamed)
            order(spans);
    }
};
}
