#undef NDEBUG
#include "native/features/CaveWaterfalls.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <vector>

namespace {
constexpr int X0 = 32736, Z0 = 32784; // negative game chunk X
struct Volume {
    int height;
    std::vector<uint16_t> storage;
    explicit Volume(int h) : height(h), storage(256 * h + 128, 65535) {
        std::fill(raw().begin(), raw().end(), 0);
    }
    std::span<uint16_t> raw() {
        return {storage.data() + 64, size_t(256 * height)};
    }
    uint16_t &at(int x, int y, int z) {
        assert(x >= 0 && x < 16 && z >= 0 && z < 16 && y >= -64 && y < height - 64);
        return raw()[(z * 16 + x) * height + y + 64];
    }
    void floor(int y, int block = 2) {
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) {
                at(x, y, z) = uint16_t(block);
                at(x, y - 1, z) = uint16_t(block);
            }
    }
    void guards() {
        assert(std::all_of(storage.begin(), storage.begin() + 64, [](auto b) { return b == 65535; }));
        assert(std::all_of(storage.end() - 64, storage.end(), [](auto b) { return b == 65535; }));
    }
};
using Point = std::array<int, 3>;
Point point(int x, int y, int z) {
    return {X0 + x - 32768, y, Z0 + z - 32768};
}
void run(Volume &volume, std::vector<Point> const &candidates, int external = 0,
         std::vector<Point> *queries = nullptr) {
    nativegen::features::caveWaterfalls(
        X0, Z0, volume.height, volume.raw(), candidates, [&](int x, int y, int z) {
            assert(x >= X0 - 1 && x <= X0 + 16 && z >= Z0 - 1 && z <= Z0 + 16);
            assert(x < X0 || x >= X0 + 16 || z < Z0 || z >= Z0 + 16);
            if (queries)
                queries->push_back({x, y, z});
            return external;
        });
    volume.guards();
}
void sourceAndFloor() {
    for (int height : {384, 576}) {
        Volume source(height);
        source.floor(29);
        source.at(9, 50, 8) = 2;
        auto result = source;
        run(result, {point(8, 50, 8)});
        assert(result.at(8, 50, 8) == 8);
        for (int y = 30; y < 50; ++y)
            assert(result.at(8, y, 8) == 126);
        assert(result.at(8, 29, 8) == 2); // main column precedes splash checks
        for (int z = 7; z <= 9; ++z)
            for (int x = 7; x <= 9; ++x)
                if (x != 8 || z != 8)
                    assert(result.at(x, 29, z) == 8);
        assert(result.at(9, 50, 8) == 2 && result.at(8, 51, 8) == 0);
        for (int y : {37, 38}) {
            Volume v(height);
            v.floor(29);
            v.at(9, y, 8) = 2;
            auto before = v.storage;
            run(v, {point(8, y, 8)});
            if (y == 37)
                assert(v.storage == before);
            else
                assert(v.at(8, y, 8) == 8 && v.at(8, 30, 8) == 126);
        }
        Volume none(height);
        none.floor(29);
        auto before = none.storage;
        run(none, {point(8, 50, 8)});
        assert(none.storage == before);
        for (int block : {2, 48, 94, 95, 96, 97, 98, 99, 1, 8, 9, 43, 100}) {
            Volume v(height);
            v.floor(29, block);
            v.at(9, 50, 8) = 2;
            auto saved = v.storage;
            run(v, {point(8, 50, 8)});
            bool solid = block == 2 || block == 48 || (block >= 94 && block <= 99);
            if (solid)
                assert(v.at(8, 50, 8) == 8);
            else
                assert(v.storage == saved);
        }
        // Existing source blocks survive, including old flow and vegetation.
        for (int block : {8, 126, 36, 146}) {
            auto v = source;
            v.at(8, 50, 8) = uint16_t(block);
            auto saved = v.storage;
            run(v, {point(8, 50, 8)});
            assert(v.storage == saved);
        }
        for (int y : {-46, -45, -43, 200, 201}) {
            Volume v(height);
            v.floor(-52);
            v.at(9, y, 8) = 2;
            auto saved = v.storage;
            run(v, {point(8, y, 8)});
            bool allowed = y == -43 || y == 200;
            if (allowed)
                assert(v.at(8, y, 8) == 8 && v.at(8, -51, 8) == 126);
            else
                assert(v.storage == saved);
        }
        // Reaching the lower scan bound without a supported floor is rejected.
        Volume bottom(height);
        bottom.at(9, 50, 8) = 2;
        auto saved = bottom.storage;
        run(bottom, {point(8, 50, 8)});
        assert(bottom.storage == saved);
    }
}
void borderQueriesAndSplash() {
    for (int x : {0, 1, 2, 13, 14, 15}) {
        Volume v(576);
        v.floor(29);
        v.at(x == 15 ? 14 : x + 1, 50, 8) = 2;
        std::vector<Point> queries;
        run(v, {point(x, 50, 8)}, 0, &queries);
        assert(v.at(x, 50, 8) == 8);
        assert(queries.size() == size_t(x == 0 || x == 15));
        if (!queries.empty())
            assert((queries[0] == Point{x == 0 ? X0 - 1 : X0 + 16, 50, Z0 + 8}));
        assert(v.at(x, 29, 9) == (x > 1 && x < 14 ? 8 : 2));
    }
    Volume corner(384);
    corner.floor(29);
    corner.at(1, 50, 0) = 2;
    std::vector<Point> queries;
    run(corner, {point(0, 50, 0)}, 0, &queries);
    assert((queries == std::vector<Point>{{X0 - 1, 50, Z0}, {X0, 50, Z0 - 1}}));
    assert(corner.at(0, 50, 0) == 8); // queries still run after an earlier true support

    Volume external(576);
    external.floor(29);
    run(external, {point(0, 50, 8)}, 48);
    assert(external.at(0, 50, 8) == 8);
    for (int y : {28, 29, 30}) {
        Volume v(576);
        v.floor(29);
        v.at(9, 50, 8) = 2;
        v.at(7, y, 8) = y == 30 ? 2 : 0;
        run(v, {point(8, 50, 8)});
        assert(v.at(8, 50, 8) == 8 && v.at(9, 29, 8) == 8);
        assert(v.at(7, 29, 8) == (y == 29 ? 0 : 2));
    }
    // Duplicated and overlapping candidates retain sequential write semantics.
    Volume once(576);
    once.floor(29);
    once.at(9, 50, 8) = 2;
    auto twice = once;
    run(once, {point(8, 50, 8)});
    run(twice, {point(8, 50, 8), point(8, 50, 8)});
    assert(once.storage == twice.storage);
    Volume combined(576);
    combined.floor(29);
    combined.at(9, 50, 8) = 2;
    combined.at(7, 55, 8) = 2;
    auto sequential = combined;
    run(combined, {point(8, 50, 8), point(8, 55, 8)});
    run(sequential, {point(8, 50, 8)});
    run(sequential, {point(8, 55, 8)});
    assert(combined.storage == sequential.storage && combined.at(8, 55, 8) == 0);
}
}
int main() {
    sourceAndFloor();
    borderQueriesAndSplash();
    std::cout
        << "PASS cave waterfalls: source support, floor/drop bounds, signed halo, splash containment and candidate order\n";
}
