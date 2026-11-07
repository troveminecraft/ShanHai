#pragma once

namespace nativegen {
struct Structure {
    int x = 0, z = 0, type = -1;
    double e = 0;
};

struct SmallTree {
    int x, z, h, type;
    double radius, ground;
};
}
