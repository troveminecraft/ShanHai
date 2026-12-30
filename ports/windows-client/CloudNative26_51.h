#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <type_traits>
namespace client::clouds::native26 {
// Windows 1.26.51.01. Instructions measured from all three installed PE layouts.
inline constexpr uint32_t ImageLimit = 0x12c0d000;
inline constexpr uint32_t MeshCallRva = 0x46a5e12, ExtractCallRva = 0x46afdab;
// mov rdx,r13: both call sites keep the LevelRendererPlayer* in R13.
inline constexpr std::array<unsigned char, 3> MeshCameraMove{0x4c, 0x89, 0xea};
inline constexpr std::array<unsigned char, 3> ExtractCameraMove{0x4c, 0x89, 0xea};
inline constexpr std::array<unsigned char, 6> MeshCallBytes{0xff, 0x15, 0x90, 0x5c, 0xa5, 0x0a};
inline constexpr std::array<unsigned char, 6> ExtractCallBytes{0xff, 0x15, 0xf7, 0xbc, 0xa4, 0x0a};
inline constexpr uint32_t SideRva = 0x46a5dff;
inline constexpr std::array<unsigned char, 39> SideBytes{
    0xf3, 0x45, 0x0f, 0x10, 0x85, 0x58, 0x06, 0x00, 0x00, 0x48, 0x8b, 0x01, 0x48,
    0x8b, 0x80, 0xc0, 0x00, 0x00, 0x00, 0xff, 0x15, 0x90, 0x5c, 0xa5, 0x0a, 0x98,
    0xff, 0xc0, 0x0f, 0x57, 0xc0, 0xf3, 0x0f, 0x2a, 0xc0, 0x41, 0x0f, 0x2e, 0xc0};
inline constexpr uint32_t TranslationRva = 0x46afd9a;
inline constexpr std::array<unsigned char, 60> TranslationBytes{
    0x49, 0x8b, 0x8d, 0x90, 0x09, 0x00, 0x00, 0x48, 0x8b, 0x01, 0x48, 0x8b, 0x80, 0xc0, 0x00,
    0x00, 0x00, 0xff, 0x15, 0xf7, 0xbc, 0xa4, 0x0a, 0x98, 0x0f, 0x57, 0xc0, 0xf3, 0x0f, 0x2a,
    0xc0, 0xf3, 0x41, 0x0f, 0x10, 0x8d, 0x64, 0x06, 0x00, 0x00, 0xf3, 0x0f, 0x5c, 0xc1, 0xf3,
    0x0f, 0x58, 0x05, 0x96, 0x9a, 0x0c, 0x0a, 0xf3, 0x0f, 0x11, 0x85, 0xa0, 0x39, 0x00, 0x00};
inline constexpr uint32_t OutputRva = 0x46b0235;
inline constexpr std::array<unsigned char, 11> OutputBytes{0x0f, 0x10, 0x40, 0x30, 0x0f, 0x11,
                                                           0x82, 0xd0, 0x00, 0x00, 0x00};
inline constexpr uint32_t FogRva = 0x46affce;
inline constexpr std::array<unsigned char, 17> FogBytes{0x41, 0x0f, 0xbf, 0x8d, 0x98, 0x09, 0x00, 0x00, 0x39,
                                                        0xc8, 0x0f, 0x9d, 0x85, 0x4c, 0x39, 0x00, 0x00};
template <class Reader> bool inspect(Reader read) {
    auto u16 = [&](uint32_t rva) {
        uint16_t v = 0;
        read(rva, &v, 2);
        return v;
    };
    auto u32 = [&](uint32_t rva) {
        uint32_t v = 0;
        read(rva, &v, 4);
        return v;
    };
    if (u16(0) != 0x5a4d)
        return false;
    auto nt = u32(0x3c);
    if (nt < 0x40 || nt > 0x1000 || u32(nt) != 0x4550 || u16(nt + 4) != 0x8664 || u16(nt + 24) != 0x20b)
        return false;
    if (u32(nt + 8) != 0x6aa482fd)
        return false;
    auto size = u32(nt + 24 + 56);
    if (size != 0x12c01000 && size != 0x12c0c000 && size != 0x12c0d000)
        return false;
    auto count = u16(nt + 6);
    if (count < 8 || count > 10 || u16(nt + 20) != 0xf0)
        return false;
    bool text = false;
    for (unsigned i = 0; i < count; ++i) {
        auto s = nt + 24 + 0xf0 + 40 * i;
        std::array<char, 8> name{};
        if (!read(s, name.data(), 8))
            return false;
        if (name != std::array<char, 8>{'.', 't', 'e', 'x', 't', 0, 0, 0})
            continue;
        text = u32(s + 8) == 0xe5a5ab6 && u32(s + 12) == 0x1000 && u32(s + 16) == 0xe5a5c00 &&
               (u32(s + 36) & 0x60000020) == 0x60000020;
    }
    if (!text)
        return false;
    auto matches = [&](uint32_t rva, auto const &expected) {
        std::remove_cvref_t<decltype(expected)> actual{};
        return read(rva, actual.data(), actual.size()) && actual == expected;
    };
    return matches(MeshCallRva, MeshCallBytes) && matches(ExtractCallRva, ExtractCallBytes) &&
           matches(SideRva, SideBytes) && matches(TranslationRva, TranslationBytes) &&
           matches(OutputRva, OutputBytes) && matches(FogRva, FogBytes);
}
}
