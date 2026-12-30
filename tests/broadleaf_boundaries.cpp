#undef NDEBUG
#include "native/features/BroadleafSites.h"
#include "native/features/BroadleafWriter.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <tuple>

namespace {
using namespace nativegen;
using namespace nativegen::features;
struct Query {
    mutable int calls = 0, surfaces = 0;
    mutable bool fail = false;
    double forestNoise(double, double) const {
        ++calls;
        return 0.;
    }
    Surface surface(int, int) const {
        ++calls;
        ++surfaces;
        if (fail) {
            fail = false;
            throw std::runtime_error("sample failed");
        }
        Surface s;
        s.height = 140;
        s.biome = 9;
        return s;
    }
    bool habitat(Surface const &) const {
        ++calls;
        return true;
    }
    bool structureBlocked(int, int) const {
        ++calls;
        return false;
    }
    double interior(int, int) const {
        ++calls;
        return 1.;
    }
    double ecologyWeight(Surface const &) const {
        ++calls;
        return 1.;
    }
    bool plantingGround(Surface const &, int, int) const {
        ++calls;
        return true;
    }
    bool competitionClear(int, int) const {
        ++calls;
        return true;
    }
};
auto descriptor(Broadleaf const &a) {
    return std::tuple{a.x, a.z, a.h, a.ground, a.species, a.radius, a.phase, a.priority};
}
void cacheOwnership() {
    BroadleafSites sites(48173);
    Query query;
    int accepted = -1, rejected = -1;
    Broadleaf held;
    for (int x = 0; x < 100 && (accepted < 0 || rejected < 0); ++x) {
        int calls = query.calls, surfaces = query.surfaces;
        auto a = sites.candidate(x, 0, query);
        if (a.h && accepted < 0) {
            accepted = x;
            held = a;
            assert(query.surfaces - surfaces == 10);
        }
        if (!a.h && rejected < 0) {
            rejected = x;
            assert(query.surfaces == surfaces && query.calls == calls + 1);
        }
        calls = query.calls;
        assert(descriptor(sites.candidate(x, 0, query)) == descriptor(a));
        assert(query.calls == calls);
    }
    assert(accepted >= 0 && rejected >= 0);
    for (int x = 10000; x < 12049; ++x)
        sites.candidate(x, 0, query);
    int calls = query.calls;
    assert(descriptor(sites.candidate(accepted, 0, query)) == descriptor(held));
    assert(query.calls > calls);
    BroadleafSites retry(48173);
    Query failing;
    failing.fail = true;
    bool threw = false;
    try {
        retry.candidate(accepted, 0, failing);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw && descriptor(retry.candidate(accepted, 0, failing)) == descriptor(held));
    BroadleafSites first(48173), second(48173);
    Query q1, q2;
    for (auto [x, z] : {std::pair{-32, -16}, {0, 0}, {16, 0}})
        first.local(x, z, 16, q1);
    for (auto [x, z] : {std::pair{16, 0}, {0, 0}, {-32, -16}})
        second.local(x, z, 16, q2);
    auto a = first.local(-16, -16, 32, q1), b = second.local(-16, -16, 32, q2);
    assert(!a.empty() && a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i)
        assert(descriptor(a[i]) == descriptor(b[i]));
}
struct Noise {
    double at(double, double) const {
        return .4;
    }
};
std::vector<uint16_t> draw(int height, int ground, Broadleaf const &tree, int x0, int z0, uint32_t seed,
                           bool design, NativeReservations const &reservations, bool flora = false,
                           double glacier = 1., bool wet = false) {
    std::array<Surface, 256> surfaces;
    std::vector<uint16_t> raw(256 * height);
    for (int i = 0; i < 256; ++i) {
        auto &s = surfaces[i];
        s.height = ground;
        s.biome = 9;
        s.glacierVegetation = glacier;
        if (wet) {
            s.water = ground + 3;
            s.lava = ground + 1;
        }
        raw[i * height + ground + 64] = 4;
    }
    std::array trees{tree};
    std::span<Broadleaf const> list =
        tree.h ? std::span<Broadleaf const>(trees) : std::span<Broadleaf const>{};
    drawBroadleafForest(
        x0, z0, height, seed, design, list, reservations, raw, surfaces,
        [flora](Surface const &) { return flora; }, Noise{});
    return raw;
}
void writerBoundaries() {
    constexpr uint32_t seed = 48173;
    NativeReservations clear;
    for (int height : {384, 576})
        for (int ground : {-64, 140, height - 78}) {
            Broadleaf a;
            a.x = -1;
            a.z = 0;
            a.ground = ground;
            a.h = 32;
            a.radius = 4.8;
            a.phase = .7;
            auto spine = broadleafSpine(a, seed);
            assert(!spine.empty());
            NativeReservations anchor({{a.x, a.z, a.x, a.z}}), beside({{a.x + 2, a.z, a.x + 2, a.z}});
            size_t total = 0;
            for (int z0 : {-16, 0})
                for (int x0 : {-16, 0}) {
                    auto normal = draw(height, ground, a, x0, z0, seed, false, clear);
                    auto reserved = draw(height, ground, a, x0, z0, seed, false, anchor);
                    auto neighbour = draw(height, ground, a, x0, z0, seed, false, beside);
                    auto restored = draw(height, ground, a, x0, z0, seed, false, clear);
                    auto wet = draw(height, ground, a, x0, z0, seed, false, clear, false, 1., true);
                    assert(normal == restored && normal == neighbour);
                    for (int i = 0; i < 256; ++i)
                        for (int y = -64; y < height - 64; ++y) {
                            int index = i * height + y + 64;
                            assert(reserved[index] == (y == ground ? 4 : 0));
                            if (normal[index] && y != ground) {
                                ++total;
                                assert(y >= -60 && y > ground && y <= height - 65);
                            }
                            if (wet[index] && y != ground)
                                assert(y > ground + 3);
                        }
                }
            assert(total > 0);
            uint32_t thinSeed = seed;
            while (hash01(a.x, a.z, thinSeed ^ 51971) < .75)
                ++thinSeed;
            assert(draw(height, ground, a, -16, 0, thinSeed, true, clear) ==
                   draw(height, ground, a, -16, 0, thinSeed, false, anchor));
        }
    Broadleaf empty;
    auto plants = draw(576, 140, empty, 0, 0, seed, false, clear, true, 1.);
    auto ice = draw(576, 140, empty, 0, 0, seed, false, clear, true, 0.);
    assert(plants != ice);
    assert(plants == draw(576, 140, empty, 0, 0, seed, true, clear, true, 1.));
    for (int i = 0; i < 256; ++i)
        for (int y = -64; y < 512; ++y)
            assert(ice[i * 576 + y + 64] == (y == 140 ? 4 : 0));
}
}
int main() {
    cacheOwnership();
    writerBoundaries();
    std::cout << "broadleaf FIFO, retry, traversal, live reservations and writer boundaries passed\n";
}
