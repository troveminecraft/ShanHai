#pragma once
#include <Windows.h>
#include "NativeNearMemory.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace client::clouds {
// The pinned call sites already have a normal x64 call frame: RCX=Dimension*,
// a nonvolatile register holds LevelRendererPlayer* (R13 on 26.51; RSI or R14
// on 26.60), RAX=native getter. Only volatile argument registers change. The
// leaf relay does not alter the stack or nonvolatile registers.
class NativeCloudCallsite {
    unsigned char *site{};
    unsigned char *relay{};
    std::array<unsigned char, 6> original{}, replacement{};
    bool installed = false;
    void write(std::array<unsigned char, 6> const &bytes) {
        DWORD protection{};
        if (!VirtualProtect(site, bytes.size(), PAGE_EXECUTE_READWRITE, &protection))
            throw std::runtime_error("Cannot write the pinned cloud call site");
        std::memcpy(site, bytes.data(), bytes.size());
        FlushInstructionCache(GetCurrentProcess(), site, bytes.size());
        DWORD ignored{};
        if (!VirtualProtect(site, bytes.size(), protection, &ignored))
            throw std::runtime_error("Cannot restore cloud code protection");
    }

  public:
    NativeCloudCallsite() = default;
    NativeCloudCallsite(NativeCloudCallsite const &) = delete;
    // cameraMove is the 3-byte `mov rdx,<camera register>` for this call site.
    void install(void *address, std::array<unsigned char, 6> expected, void *callback, unsigned stage,
                 std::array<unsigned char, 3> cameraMove) {
        if (installed)
            throw std::runtime_error("Cloud call site already installed");
        site = static_cast<unsigned char *>(address);
        original = expected;
        if (std::memcmp(site, original.data(), original.size()) != 0)
            throw std::runtime_error("Cloud call site was changed by another module");
        if (cameraMove[1] != 0x89 || (cameraMove[0] != 0x48 && cameraMove[0] != 0x4c) ||
            (cameraMove[2] & 0xc7) != 0xc2)
            throw std::runtime_error("Cloud relay camera move must be mov rdx,<register>");
        relay = bedrock_compat::allocateNearCode(uintptr_t(site), 4096);
        // mov rdx,<camera>; mov r8d,stage; mov rax,callback; jmp rax.
        std::array<unsigned char, 21> code{0x4c, 0x89, 0xea, 0x41, 0xb8, 0, 0, 0, 0,    0x48, 0xb8,
                                           0,    0,    0,    0,    0,    0, 0, 0, 0xff, 0xe0};
        std::memcpy(code.data(), cameraMove.data(), cameraMove.size());
        std::memcpy(code.data() + 5, &stage, 4);
        std::memcpy(code.data() + 11, &callback, 8);
        std::memcpy(relay, code.data(), code.size());
        std::memcpy(relay + 32, &relay, 8);
        DWORD ignored{};
        if (!VirtualProtect(relay, 4096, PAGE_EXECUTE_READ, &ignored)) {
            VirtualFree(relay, 0, MEM_RELEASE);
            relay = nullptr;
            throw std::runtime_error("Cannot protect the cloud relay");
        }
        FlushInstructionCache(GetCurrentProcess(), relay, code.size());
        auto delta = int64_t(uintptr_t(relay + 32)) - int64_t(uintptr_t(site + 6));
        if (delta < std::numeric_limits<int32_t>::min() || delta > std::numeric_limits<int32_t>::max()) {
            VirtualFree(relay, 0, MEM_RELEASE);
            relay = nullptr;
            throw std::runtime_error("Cloud relay exceeds relative call range");
        }
        replacement = {0xff, 0x15, 0, 0, 0, 0};
        auto displacement = int32_t(delta);
        std::memcpy(replacement.data() + 2, &displacement, 4);
        installed = true; // Removal can roll back even if protection restoration fails.
        try {
            write(replacement);
        } catch (...) {
            if (std::memcmp(site, replacement.data(), replacement.size()) == 0)
                remove();
            else {
                VirtualFree(relay, 0, MEM_RELEASE);
                relay = nullptr;
                installed = false;
            }
            throw;
        }
    }
    void remove() {
        if (!installed)
            return;
        if (std::memcmp(site, replacement.data(), replacement.size()) != 0)
            throw std::runtime_error("Cloud call site changed while installed; refusing to overwrite it");
        write(original);
        installed = false;
        // Called only after the world has closed, with render threads paused.
        // Keep the relay mapped until process exit and remove its module pointer.
        DWORD protection{}, ignored{};
        if (!VirtualProtect(relay, 4096, PAGE_READWRITE, &protection))
            throw std::runtime_error("Cannot retire cloud relay");
        relay[0] = 0xff;
        relay[1] = 0xe0; // jmp original getter still in RAX
        std::memset(relay + 2, 0xcc, 30);
        if (!VirtualProtect(relay, 4096, protection, &ignored))
            throw std::runtime_error("Cannot protect retired cloud relay");
        FlushInstructionCache(GetCurrentProcess(), relay, 32);
    }
};
}
