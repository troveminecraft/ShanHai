#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <type_traits>
namespace client::clouds::native26 {
// Windows 1.26.60.5. Sites were aligned instruction by instruction with the
// 1.26.51.01 functions (temp/port-2660). LevelRendererCamera fields moved by
// -8 and Dimension::getCloudHeight moved to vtable slot 0xc8. The camera
// pointer is RSI at the mesh call and R14 at the extracted-view call.
inline constexpr uint32_t ImageLimit = 0x13847000;
inline constexpr uint32_t MeshCallRva = 0x53570ae, ExtractCallRva = 0x5394763;
inline constexpr std::array<unsigned char, 6> MeshCallBytes{0xff, 0x15, 0xbc, 0x7e, 0x64, 0x0a};
inline constexpr std::array<unsigned char, 6> ExtractCallBytes{0xff, 0x15, 0x07, 0xa8, 0x60, 0x0a};
// mov rdx,rsi and mov rdx,r14: load the LevelRendererPlayer* for the relay.
inline constexpr std::array<unsigned char, 3> MeshCameraMove{0x48, 0x89, 0xf2};
inline constexpr std::array<unsigned char, 3> ExtractCameraMove{0x4c, 0x89, 0xf2};
inline constexpr uint32_t SideRva = 0x535709b;
inline constexpr std::array<unsigned char, 36> SideBytes{
    0xf3, 0x44, 0x0f, 0x10, 0x86, 0x50, 0x06, 0x00, 0x00, 0x48, 0x8b, 0x01, 0x48, 0x8b, 0x80, 0xc8, 0x00, 0x00,
    0x00, 0xff, 0x15, 0xbc, 0x7e, 0x64, 0x0a, 0x90, 0x98, 0xff, 0xc0, 0x0f, 0x57, 0xc0, 0xf3, 0x0f, 0x2a, 0xc0};
inline constexpr uint32_t TranslationRva = 0x5394752;
inline constexpr std::array<unsigned char, 32> TranslationBytes{
    0x49, 0x8b, 0x8e, 0x88, 0x09, 0x00, 0x00, 0x48, 0x8b, 0x01, 0x48, 0x8b, 0x80, 0xc8, 0x00, 0x00,
    0x00, 0xff, 0x15, 0x07, 0xa8, 0x60, 0x0a, 0x90, 0x98, 0x0f, 0x57, 0xc0, 0xf3, 0x0f, 0x2a, 0xc0};
inline constexpr uint32_t OutputRva = 0x5394ad9;
inline constexpr std::array<unsigned char, 11> OutputBytes{0x0f, 0x10, 0x40, 0x30, 0x0f, 0x11,
                                                           0x87, 0xd0, 0x00, 0x00, 0x00};
inline constexpr uint32_t FogRva = 0x53948e4;
inline constexpr std::array<unsigned char, 16> FogBytes{0x0f, 0xbf, 0x8f, 0x90, 0x09, 0x00, 0x00, 0x39,
                                                        0xc8, 0x0f, 0x9d, 0x85, 0xdc, 0x2d, 0x00, 0x00};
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
    if (u32(nt + 8) != 0x6ad79ee4)
        return false;
    // Original, LeviLauncher .nimp, and .nimp plus .levildr layouts.
    auto size = u32(nt + 24 + 56);
    if (size != 0x1383b000 && size != 0x13846000 && size != 0x13847000)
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
        text = u32(s + 8) == 0xeec59d6 && u32(s + 12) == 0x1000 && u32(s + 16) == 0xeec5a00 &&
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
