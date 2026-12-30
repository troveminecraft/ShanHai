#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace terrain_runtime::dimension_factory {
struct Site {
    uint32_t branch, nativeTerrain;
};
struct Image {
    uint32_t timestamp, size;
    bool inlineGenerator;
    std::array<Site, 2> sites;
    // Other accepted SizeOfImage values of the same build (LeviLauncher may
    // append .nimp and .levildr sections; code RVAs do not move).
    std::array<uint32_t, 2> otherSizes{};
};
inline constexpr Image bds2620{
    0x69ea69fb, 0xa4cd000, false, {{{0x19231c2, 0x19232d3}, {0x192d662, 0x192d753}}}};
inline constexpr Image windows2620{
    0x69e8f5a1, 0xea9f000, false, {{{0x567bc42, 0x567bd53}, {0x56862e2, 0x56863d3}}}};
inline constexpr Image windows2651{
    0x6aa482fd, 0x12c0d000, true, {{{0xc9d7053, 0xc9d7173}, {0x695bbe7, 0x695bcf3}}}};
// Windows 1.26.60.5, aligned with the 26.51 factories; RBX still holds LevelData*.
// The client no longer exports Nether/TheEndDimension::createGenerator; these
// are the entries of the functions containing sites[0] and sites[1].
inline constexpr uint32_t windows2660NetherCreate = 0x7161b80, windows2660EndCreate = 0x7171200;
inline constexpr Image windows2660{0x6ad79ee4,
                                   0x13846000,
                                   true,
                                   {{{0x7161dba, 0x7161ee3}, {0x71713b9, 0x71714c3}}},
                                   {0x1383b000, 0x13847000}};

inline int32_t relative(uintptr_t next, uintptr_t target) {
    auto d = static_cast<int64_t>(target) - static_cast<int64_t>(next);
    if (d < INT32_MIN || d > INT32_MAX)
        throw std::runtime_error("Dimension branch target out of range");
    return static_cast<int32_t>(d);
}
inline auto original(Site site) {
    std::array<uint8_t, 6> bytes{0x0f, 0x85}; // jne nativeTerrain after comparing with GeneratorType::Void
    auto displacement = relative(site.branch + bytes.size(), site.nativeTerrain);
    std::memcpy(bytes.data() + 2, &displacement, 4);
    return bytes;
}
template <class Read> bool matches(Image const &image, Read read) {
    uint16_t mz{};
    uint32_t nt{}, signature{}, timestamp{}, size{};
    if (!read(0, &mz, 2) || mz != 0x5a4d || !read(0x3c, &nt, 4) || nt < 0x40 || nt > 0x1000 ||
        !read(nt, &signature, 4) || signature != 0x4550 || !read(nt + 8, &timestamp, 4) ||
        !read(nt + 24 + 56, &size, 4) || timestamp != image.timestamp ||
        (size != image.size && (!size || (size != image.otherSizes[0] && size != image.otherSizes[1]))))
        return false;
    for (auto site : image.sites) {
        std::array<uint8_t, 3> cmp{}, voidArm{};
        std::array<uint8_t, 6> jump{};
        std::array<uint8_t, 7> terrain{};
        if (!read(site.branch - 3, cmp.data(), 3) || !read(site.branch, jump.data(), 6) ||
            !read(site.branch + 6, voidArm.data(), 3) || !read(site.nativeTerrain, terrain.data(), 7))
            return false;
        if (cmp != std::array<uint8_t, 3>{0x83, static_cast<uint8_t>(image.inlineGenerator ? 0x38 : 0xf8),
                                          0x05} ||
            jump != original(site) ||
            voidArm != (image.inlineGenerator ? std::array<uint8_t, 3>{0x48, 0x8b, 0x0d}
                                              : std::array<uint8_t, 3>{0xb9, 0xc0, 0x01}) ||
            terrain != std::array<uint8_t, 7>{0x48, 0x8b, 0x8f, 0xc0, 0, 0, 0})
            return false;
    }
    return true;
}
// Both factories keep their LevelData* in RBX. This leaf has no calls, stack
// frame or register writes. An unscoped Void selection gets its original flags.
inline auto relay(uintptr_t code, uintptr_t ownerSlot, uintptr_t nativeTerrain, uintptr_t nativeVoid) {
    std::array<uint8_t, 27> b{0x0f, 0x85, 0, 0, 0, 0,    0x48, 0x3b, 0x1d, 0, 0, 0, 0, 0x0f,
                              0x84, 0,    0, 0, 0, 0x48, 0x39, 0xdb, 0xe9, 0, 0, 0, 0};
    auto put = [&](size_t at, uintptr_t addr) {
        auto offset = relative(code + at + 4, addr);
        std::memcpy(b.data() + at, &offset, 4);
    };
    put(2, nativeTerrain);
    put(9, ownerSlot);
    put(15, nativeTerrain);
    put(23, nativeVoid);
    return b;
}
}
