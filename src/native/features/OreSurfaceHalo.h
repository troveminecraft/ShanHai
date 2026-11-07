#pragma once
#include "../Surface.h"
#include <array>
#include <cassert>
#include <optional>

namespace nativegen::features {
// The six ore exposure neighbours reach one column beyond each cardinal
// edge. A sampled column is private to this pass and contains its full Surface.
class OreSurfaceHalo {
    std::array<std::optional<Surface>, 64> columns;
public:
    template<class Sample>
    Surface const& get(int x, int z, Sample&& sample) {
        assert(((x == -1 || x == 16) && z >= 0 && z < 16) ||
               ((z == -1 || z == 16) && x >= 0 && x < 16));
        auto& column = columns[x < 0 ? z : x == 16 ? 16 + z : z < 0 ? 32 + x : 48 + x];
        if (!column) column.emplace(sample());
        return *column;
    }
};
}
