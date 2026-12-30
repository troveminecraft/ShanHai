#pragma once
#ifdef SHANHAI_MC_26_60
#include "runtime/NativeGenerationImage26_60.h"
#include "runtime/ClientSites2660.h"
#define SHANHAI_NATIVE_TASK_LINE "26.60"
#else
#include "runtime/NativeGenerationImage26_51.h"
#define SHANHAI_NATIVE_TASK_LINE "26.51"
#endif
#include <Windows.h>
#include <stdexcept>
namespace bedrock_compat {
inline uintptr_t generationTaskEntry(unsigned stage) {
#ifdef KARMA_CLIENT
    constexpr auto platform = terrain_runtime::native26::Platform::Client;
#else
    constexpr auto platform = terrain_runtime::native26::Platform::Server;
#endif
    // Upper bound for reads from the mapped game image (largest pinned layout).
    constexpr uint32_t limit = 0x14000000;
    auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    auto read = [&](uint32_t rva, void *out, size_t size) {
        SIZE_T count{};
        return rva < limit && size <= limit - rva &&
               ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void const *>(base + rva), out, size,
                                 &count) &&
               count == size;
    };
    if (stage >= 4 || !terrain_runtime::native26::inspect(platform, read))
        throw std::runtime_error("Unsupported native chunk task image/layout (expected " SHANHAI_NATIVE_TASK_LINE ")");
    return base + terrain_runtime::native26::tasks(platform)[stage].rva;
}
}
