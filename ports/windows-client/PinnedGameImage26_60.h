#pragma once
#include "CloudNative26_60.h"
#include "../../src/runtime/ClientSites2660.h"
#include <string>
namespace client::image {
// Windows 1.26.60.5. Each site covers the same instructions as the 26.51 pin
// (aligned function by function in temp/port-2660). The create-world state
// machine keeps its provider (+0x1f8) and status (+0x29) fields; the provider
// object's later fields moved by +0x10.
inline constexpr uint32_t MaxRva = clouds::native26::ImageLimit;
inline constexpr auto CloudSideRva = clouds::native26::SideRva,
                      CloudTranslationRva = clouds::native26::TranslationRva,
                      CloudDrawRva = clouds::native26::OutputRva;
struct Result {
    bool supported = false;
    uint32_t timestamp = 0, imageSize = 0;
    std::string reason;
};
inline constexpr uint32_t FacetRva = 0xc1021d0;
inline constexpr std::array<unsigned char, 19> FacetBytes{0x44, 0x0f, 0xb6, 0x69, 0x29, 0x48, 0x8b,
                                                          0x81, 0xf8, 0x01, 0x00, 0x00, 0x0f, 0xb6,
                                                          0x88, 0x07, 0x1e, 0x00, 0x00};
inline constexpr uint32_t DispatchRva = 0xc102522;
inline constexpr std::array<unsigned char, 30> DispatchBytes{
    0x0f, 0xb6, 0x46, 0x29, 0x48, 0x83, 0xf8, 0x11, 0x0f, 0x87, 0xbf, 0x1c, 0x00, 0x00, 0x48,
    0x8d, 0x0d, 0xe5, 0x85, 0x36, 0x03, 0x48, 0x63, 0x04, 0x81, 0x48, 0x01, 0xc8, 0xff, 0xe0};
inline constexpr uint32_t StartStageRva = 0xc102611;
inline constexpr std::array<unsigned char, 24> StartStageBytes{0x48, 0x8b, 0xbe, 0xf8, 0x01, 0x00, 0x00, 0x0f,
                                                               0xb6, 0x8f, 0x58, 0x1d, 0x00, 0x00, 0x89, 0x8f,
                                                               0xf0, 0x1b, 0x00, 0x00, 0x48, 0x8b, 0x57, 0x10};
inline constexpr uint32_t ServerStageRva = 0xc1025c7;
inline constexpr std::array<unsigned char, 48> ServerStageBytes{
    0x48, 0x8b, 0x9e, 0xf8, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x8b, 0xb0, 0x0d, 0x00, 0x00, 0x48, 0x8b,
    0x01, 0x48, 0x8b, 0x40, 0x08, 0xff, 0x15, 0x8e, 0xc9, 0x89, 0x03, 0x84, 0xc0, 0x0f, 0x84, 0xad,
    0x13, 0x00, 0x00, 0x80, 0xbb, 0xfc, 0x0d, 0x00, 0x00, 0x01, 0x0f, 0x85, 0x29, 0x0b, 0x00, 0x00};
inline constexpr uint32_t CreatorRva = 0xc1026d4;
inline constexpr std::array<unsigned char, 7> CreatorBytes{0x48, 0x03, 0x8e, 0xf8, 0x01, 0x00, 0x00};
inline constexpr uint32_t DestructorRva = 0xc133a40, DestructorCheckRva = 0xc133a79;
inline constexpr std::array<unsigned char, 32> DestructorBytes{
    0x48, 0x8b, 0x81, 0x90, 0x05, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x46, 0xc6, 0x00, 0x00, 0x0f,
    0x57, 0xc0, 0x4c, 0x8b, 0xb6, 0x98, 0x05, 0x00, 0x00, 0x0f, 0x11, 0x86, 0x90, 0x05, 0x00, 0x00};
inline constexpr uint32_t LifeRva = 0xc100262;
inline constexpr std::array<unsigned char, 16> LifeBytes{0x4d, 0x85, 0xc0, 0x4c, 0x89, 0x45, 0x18, 0x74,
                                                         0x37, 0x48, 0x8b, 0x86, 0x90, 0x05, 0x00, 0x00};
// VoidGenerator still consumes a scalar biome ID in R8. Pin the callee entry
// and the zero-ID caller (mov rcx,rsi; mov rdx,r14; xor r8d,r8d; call).
inline constexpr uint32_t VoidConstructorInputRva = 0x2946c17, VoidConstructorCallRva = 0x71634c5;
inline constexpr std::array<unsigned char, 9> VoidConstructorInputBytes{0x44, 0x89, 0xc7, 0x48, 0x89,
                                                                        0xd6, 0x48, 0x89, 0xcb};
inline constexpr std::array<unsigned char, 18> VoidConstructorCallBytes{
    0x48, 0x89, 0xf1, 0x4c, 0x89, 0xf2, 0x45, 0x31, 0xc0, 0x48, 0x89, 0x75, 0x68, 0xe8, 0x19, 0x37, 0x7e, 0xfb};
template <class Reader> Result inspect(Reader read) {
    Result result;
    uint32_t nt = 0;
    read(0x3c, &nt, 4);
    if (nt >= 0x40 && nt <= 0x1000) {
        read(nt + 8, &result.timestamp, 4);
        read(nt + 24 + 56, &result.imageSize, 4);
    }
    if (!clouds::native26::inspect(read)) {
        result.reason = "Different Windows 1.26.60.5 image or cloud instructions";
        return result;
    }
    auto matches = [&](uint32_t rva, auto const &expected) {
        std::remove_cvref_t<decltype(expected)> actual{};
        return read(rva, actual.data(), actual.size()) && actual == expected;
    };
    if (!(matches(VoidConstructorInputRva, VoidConstructorInputBytes) &&
          matches(VoidConstructorCallRva, VoidConstructorCallBytes))) {
        result.reason = "Void generator constructor calling convention mismatch";
        return result;
    }
    if (!(matches(FacetRva, FacetBytes) && matches(DispatchRva, DispatchBytes) &&
          matches(StartStageRva, StartStageBytes) && matches(ServerStageRva, ServerStageBytes) &&
          matches(CreatorRva, CreatorBytes) && matches(LifeRva, LifeBytes) &&
          matches(DestructorCheckRva, DestructorBytes))) {
        result.reason = "Create-world state machine instruction mismatch";
        return result;
    }
    if (!terrain_runtime::sites2660::matches(read)) {
        result.reason = "Command or structure adapter mismatch";
        return result;
    }
    result.supported = true;
    result.reason = "Pinned 1.26.60.5 creation state machine and cloud call sites verified";
    return result;
}
}
