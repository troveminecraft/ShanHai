#undef NDEBUG
#include "runtime/SurfaceWatch.h"
#include <cassert>
#include <iostream>
#include <set>
using Watch = terrain_runtime::SurfaceWatch;
using Result = Watch::Evidence;
int main() {
    using Face = Watch::Face;
    for (auto kind : {Face::Air, Face::Solid, Face::Other})
        assert(!Watch::hasFace(-4, true, [=](int, int) { return kind; }));
    assert(!Watch::hasFace(0, false, [](int, int y) { assert(y <= 15); return Face::Solid; }));
    assert(Watch::hasFace(0, true, [](int, int y) { return y == 16 ? Face::Air : Face::Solid; }));
    assert(Watch::hasFace(7, false, [](int k, int y) { return k == 12 && y == 117 ? Face::Solid : Face::Air; }));
    assert(!Watch::hasFace(7, true, [](int, int y) { return y < 117 ? Face::Other : Face::Air; }));
    Watch w;
    Watch::Section key{-147, 6, 221};
    int calls = 0, probes = 0;
    auto check = [&](double now, Result result) {
        w.confirm(-145, 217, 12, now,
                  [&](auto p) { assert(p == key); ++probes; return result; },
                  [&](auto p) { assert(p == key); ++calls; });
    };
    for (auto r : {Result::Unavailable, Result::Hidden, Result::Building, Result::NoSurface, Result::Renderable}) {
        w.suspect(key, 0);
        check(1.99, Result::Missing);
        check(2, r);
        check(3, Result::Missing);
        assert(!calls);
    }
    assert(probes == 5);
    w.suspect(key, 0);
    w.suspect(key, 1);
    check(2, Result::Missing);
    check(5, Result::Building);
    check(10, Result::Missing);
    check(29, Result::Missing);
    assert(calls == 1);
    check(32, Result::Missing);
    check(67, Result::Missing);
    assert(calls == 2);
    check(70, Result::Renderable);
    assert(w.recovered == 1 && w.requests == 2);
    w.suspect(key, 72);
    w.confirm(1200, 500, 12, 74, [](auto) { assert(false); return Result::Missing; }, [](auto){ assert(false); });
    check(75, Result::Missing);
    assert(calls == 2);
    Watch anotherWorld;
    anotherWorld.confirm(-145, 217, 12, 75, [](auto) { assert(false); return Result::Missing; }, [](auto){ assert(false); });
    for (int i = 0; i < 300; ++i) anotherWorld.suspect({i%16, i/16, 0}, 10);
    assert(anotherWorld.suspects == 128);
    auto tick = [&](double now){
        int reads = 0;
        anotherWorld.confirm(0, 0, 64, now, [&](auto){ ++reads; return Result::Missing; }, [](auto){});
        assert(reads <= 4);
    };
    tick(12); tick(12.1); tick(12.2);
    assert(anotherWorld.requests == 1);
    tick(12.25);
    assert(anotherWorld.requests == 2);
    for (int r : {2, 12, 24, 48, 64}) {
        std::set<std::pair<int,int>> seen;
        Watch walk;
        while (walk.columns == 0 || walk.cursor != 0) {
            unsigned before = unsigned(walk.columns);
            walk.walk(-30, 101, r, [&](int x,int z) {
                assert(Watch::inside(x+30, z-101, r));
                seen.emplace(x,z);
            });
            assert(walk.columns - before <= 80);
            if (walk.columns > 17000) break;
        }
        int count = 0;
        for (int x = -r; x <= r; ++x)
            for (int z = -r; z <= r; ++z)
                count += x*x+z*z <= r*r;
        assert(seen.size() == count);
    }
    std::cout << "PASS surface confirmation, build/occlusion guards, rate and session boundaries, radius 2-64\n";
}
