#pragma once
#include "../Noise.h"
#include "../Surface.h"

namespace nativegen::features {
// Keep family priority, including the broadleaf callback's own conifer query.
template <class Query> int forestFamily(Surface const &s, Query const &query) {
    if (query.treeWeight(s) == 0)
        return 0;
    if (query.coniferHabitat(s))
        return 1;
    if (query.broadleafHabitat(s))
        return 2;
    if (query.birchHabitat(s))
        return 3;
    if (query.jungleHabitat(s))
        return 4;
    if (s.biome == 10 || s.wetland > .2)
        return 5;
    if (s.biome == 12)
        return 6;
    return 0;
}

class ForestEdges {
    Cache<uint64_t, int> nodes{4096};

  public:
    template <class Query> double interior(int x, int z, int family, Query const &query) {
        int gx = int(std::floor(x / 16.)), gz = int(std::floor(z / 16.));
        auto node = [&](int X, int Z) {
            return nodes.get(key2(X, Z),
                             [&] { return forestFamily(query.surface(X * 16, Z * 16), query); }) == family
                       ? 1.
                       : 0.;
        };
        double u = smooth(0, 1, x / 16. - gx), v = smooth(0, 1, z / 16. - gz);
        return (node(gx, gz) * (1 - u) + node(gx + 1, gz) * u) * (1 - v) +
               (node(gx, gz + 1) * (1 - u) + node(gx + 1, gz + 1) * u) * v;
    }
};

template <class Terrain, class Conifer, class Broadleaf, class Birch, class Jungle> class ForestEdgeView {
    Terrain &terrain;
    Conifer const &conifer;
    Broadleaf const &broadleaf;
    Birch const &birch;
    Jungle const &jungle;

  public:
    ForestEdgeView(Terrain &terrain, Conifer const &conifer, Broadleaf const &broadleaf, Birch const &birch,
                   Jungle const &jungle)
        : terrain(terrain), conifer(conifer), broadleaf(broadleaf), birch(birch), jungle(jungle) {}
    Surface surface(int x, int z) const {
        return terrain.surface(x, z, false);
    }
    double treeWeight(Surface const &s) const {
        return terrain.ecologyTreeWeight(s);
    }
    bool coniferHabitat(Surface const &s) const {
        return conifer(s);
    }
    bool broadleafHabitat(Surface const &s) const {
        return broadleaf(s);
    }
    bool birchHabitat(Surface const &s) const {
        return birch(s);
    }
    bool jungleHabitat(Surface const &s) const {
        return jungle(s);
    }
};
}
