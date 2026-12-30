#undef NDEBUG
#include "native/features/ConiferSites.h"
#include "native/features/ConiferWriter.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <tuple>

namespace {
using namespace nativegen;
using namespace nativegen::features;
struct CandidateQuery {
    mutable int calls = 0, surfaces = 0, patches = 0;
    mutable bool fail = false;
    Surface surface(int, int) const {
        ++calls;
        ++surfaces;
        if (fail) {
            fail = false;
            throw std::runtime_error("surface failed");
        }
        Surface s;
        s.height = 140;
        return s;
    }
    bool habitat(Surface const &) const {
        ++calls;
        return true;
    }
    double patch(int, int) const {
        ++calls;
        ++patches;
        return 1.;
    }
    bool structureBlocked(int, int) const {
        ++calls;
        return false;
    }
    double interior(int, int) const {
        ++calls;
        return 1.;
    }
    double iceVegetation(Surface const &) const {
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
    bool giantClear(int, int) const {
        ++calls;
        return true;
    }
};
auto descriptor(Conifer const &a) {
    return std::tuple{a.x, a.z, a.h, a.ground, a.shape, a.radius, a.phase, a.priority};
}
void candidates() {
    ConiferSites sites(48173);
    CandidateQuery query;
    int accepted = -1;
    Conifer held;
    for (int x = 0; x < 100 && accepted < 0; ++x) {
        int surface = query.surfaces, patch = query.patches;
        auto a = sites.candidate(x, 0, query);
        if (a.h) {
            accepted = x;
            held = a;
            assert(query.surfaces - surface == 26 && query.patches - patch == 2);
        }
        int calls = query.calls;
        assert(descriptor(sites.candidate(x, 0, query)) == descriptor(a) && query.calls == calls);
    }
    assert(accepted >= 0);
    for (int x = 10000; x < 12049; ++x)
        sites.candidate(x, 0, query);
    int calls = query.calls;
    assert(descriptor(sites.candidate(accepted, 0, query)) == descriptor(held) && query.calls > calls);
    ConiferSites retry(48173);
    CandidateQuery bad;
    bad.fail = true;
    bool threw = false;
    try {
        retry.candidate(accepted, 0, bad);
    } catch (std::runtime_error const &) {
        threw = true;
    }
    assert(threw && descriptor(retry.candidate(accepted, 0, bad)) == descriptor(held));
    ConiferSites forward(48173), reverse(48173);
    CandidateQuery q1, q2;
    for (int x : {-32, 0, 32})
        forward.local(x, -16, 16, q1);
    for (int x : {32, 0, -32})
        reverse.local(x, -16, 16, q2);
    auto a = forward.local(-16, -16, 32, q1), b = reverse.local(-16, -16, 32, q2);
    assert(!a.empty() && a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i)
        assert(descriptor(a[i]) == descriptor(b[i]));
}
struct Position {
    int x, z;
};
struct WriterQuery {
    int ground = 140;
    bool allow = false;
    double glacier = 1.;
    mutable std::pair<int, int> lastSurface{};
    Surface sample() const {
        Surface s;
        s.height = ground;
        s.biome = 6;
        s.parentBiome = 5;
        s.glacierVegetation = glacier;
        return s;
    }
    Surface surface(int x, int z) const {
        lastSurface = {x, z};
        return sample();
    }
    bool habitat(Surface const &) const {
        return allow;
    }
    double patch(int, int) const {
        return 1.;
    }
    double iceVegetation(Surface const &) const {
        return 1.;
    }
    int material(Surface const &, int, int, int) const {
        return 4;
    }
};
struct Render {
    std::vector<uint16_t> raw;
    int featureQueries = 0;
};
Render render(int height, int x0, int z0, uint32_t seed, bool design, bool groundFeatures,
              std::vector<Conifer> const &trees, NativeReservations const &reserved, WriterQuery query) {
    std::array<Surface, 256> surface;
    Render out{std::vector<uint16_t>(height * 256)};
    for (int i = 0; i < 256; ++i) {
        surface[i] = query.sample();
        out.raw[i * height + query.ground + 64] = 4;
    }
    std::tuple<int, int, int> last{};
    bool first = true;
    auto nearby = [&](int x, int z, int size) {
        if (first) {
            assert(x == x0 && z == z0 && size == 16);
            first = false;
            last = {x, z, size};
            return trees;
        }
        assert(size == 12 && x == query.lastSurface.first - 2 && z == query.lastSurface.second - 2);
        last = {x, z, size};
        return std::vector<Conifer>{};
    };
    auto neighbours = [&](int x, int z, int size) {
        assert(last == std::tuple(x, z, size));
        ++out.featureQueries;
        return std::pair{std::vector<Position>{}, std::vector<Position>{}};
    };
    std::vector<Position> empty;
    drawConiferEcology(x0, z0, height, seed, design, groundFeatures, out.raw, surface, empty, empty, reserved,
                       query, nearby, neighbours);
    assert(!first);
    return out;
}
void writing() {
    NativeReservations clear;
    for (int height : {384, 576})
        for (int ground : {-64, 140, height - 78})
            for (int shape = 0; shape < 3; ++shape) {
                Conifer a;
                a.x = -1;
                a.z = 0;
                a.ground = ground;
                a.h = 22;
                a.radius = 4.1;
                a.phase = .7;
                a.shape = shape;
                std::vector<Conifer> trees{a};
                WriterQuery q;
                q.ground = ground;
                NativeReservations anchor({{a.x, a.z, a.x, a.z}}), side({{a.x + 2, a.z, a.x + 2, a.z}});
                size_t placed = 0;
                for (int z : {-16, 0})
                    for (int x : {-16, 0}) {
                        auto normal = render(height, x, z, 48173, false, false, trees, clear, q).raw;
                        auto blocked = render(height, x, z, 48173, false, false, trees, anchor, q).raw;
                        assert(normal == render(height, x, z, 48173, false, false, trees, side, q).raw);
                        for (int i = 0; i < 256; ++i)
                            for (int y = -64; y < height - 64; ++y) {
                                int index = i * height + y + 64;
                                assert(blocked[index] == (y == ground ? 4 : 0));
                                if (normal[index] && y != ground) {
                                    ++placed;
                                    assert(y >= -60 && y > ground && y <= height - 65);
                                }
                            }
                    }
                assert(placed > 0);
                uint32_t seed = 48173;
                while (hash01(a.x, a.z, seed ^ 51971) < .75)
                    ++seed;
                assert(render(height, -16, 0, seed, true, false, trees, clear, q).raw ==
                       render(height, -16, 0, seed, false, false, trees, anchor, q).raw);
            }
    WriterQuery q;
    q.allow = true;
    std::vector<Conifer> empty;
    size_t unfiltered = 0, filtered = 0;
    int requests = 0;
    for (int x : {-32, -16, 0, 16, 32})
        for (int z : {-16, 0, 16}) {
            auto before = render(576, x, z, 48173, false, false, empty, clear, q);
            auto after = render(576, x, z, 48173, false, true, empty, clear, q);
            requests += before.featureQueries;
            unfiltered += std::count(before.raw.begin(), before.raw.end(), 61);
            filtered += std::count(after.raw.begin(), after.raw.end(), 61);
        }
    assert(requests > 0 && unfiltered > filtered);
    auto plants = render(576, 0, 0, 48173, false, false, empty, clear, q).raw;
    q.glacier = 0.;
    auto ice = render(576, 0, 0, 48173, false, false, empty, clear, q).raw;
    assert(plants != ice);
    for (int i = 0; i < 256; ++i)
        for (int y = -64; y < 512; ++y)
            assert(ice[i * 576 + y + 64] == (y == 140 ? 4 : 0));
    q.glacier = 1.;
    NativeReservations all({{-64, -64, 64, 64}});
    assert(ice == render(576, 0, 0, 48173, false, false, empty, all, q).raw);
}
}
int main() {
    candidates();
    writing();
    std::cout << "conifer FIFO, retry, reservations, clipping and feature-anchor boundaries passed\n";
}
