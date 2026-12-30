#pragma once

namespace nativegen::features {
// Value-only voxel position shared by independent tree shape builders.
struct TreePoint {
    int x, y, z;
};
}
