#pragma once
#include <Windows.h>
#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace bedrock_compat {
inline unsigned char *allocateNearCode(uintptr_t target, size_t bytes) {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    auto gran = uintptr_t(info.dwAllocationGranularity);
    auto low = target > 0x7fff0000 ? target - 0x7fff0000 : gran;
    auto high = (std::min)(target + 0x7fff0000, uintptr_t(info.lpMaximumApplicationAddress));
    for (auto address = (low + gran - 1) & ~(gran - 1); address < high;) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<void *>(address), &region, sizeof(region)))
            break;
        auto next = uintptr_t(region.BaseAddress) + region.RegionSize;
        if (region.State == MEM_FREE && address + bytes <= next && address + bytes < high)
            if (auto p = VirtualAlloc(reinterpret_cast<void *>(address), bytes, MEM_RESERVE | MEM_COMMIT,
                                      PAGE_READWRITE))
                return static_cast<unsigned char *>(p);
        if (next <= address)
            break;
        address = (next + gran - 1) & ~(gran - 1);
    }
    throw std::runtime_error("Cannot allocate nearby native code");
}
}
