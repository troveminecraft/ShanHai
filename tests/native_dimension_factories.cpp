#undef NDEBUG
#include "runtime/DimensionFactoryBranches.h"
#include <Windows.h>
#include <cassert>
#include <iostream>

namespace factory = terrain_runtime::dimension_factory;

static void executeBranch() {
    auto *page =
        static_cast<uint8_t *>(VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    assert(page);
    // Windows x64 arguments: RCX = LevelData*, EDX = effective GeneratorType.
    uint8_t entry[]{0x53, 0x48, 0x89, 0xcb, 0x83,
                    0xfa, 0x05, 0xeb, 0x17}; // push rbx; mov rbx,rcx; cmp edx,5; jmp +32
    uint8_t normal[]{0xb8, 1, 0, 0, 0, 0x5b, 0xc3}, empty[]{0xb8, 5, 0, 0, 0, 0x5b, 0xc3};
    std::memcpy(page, entry, sizeof(entry));
    std::memcpy(page + 80, normal, sizeof(normal));
    std::memcpy(page + 96, empty, sizeof(empty));
    auto base = reinterpret_cast<uintptr_t>(page);
    auto code = factory::relay(base + 32, base + 4096, base + 80, base + 96);
    std::memcpy(page + 32, code.data(), code.size());
    DWORD old{};
    assert(VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old));
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    auto run = reinterpret_cast<int (*)(void const *, int)>(page);
    int owned{}, unrelated{};
    for (void const *scope : {static_cast<void const *>(nullptr), static_cast<void const *>(&owned)}) {
        std::memcpy(page + 4096, &scope, sizeof(scope));
        for (int generator = 0; generator <= 6; ++generator) {
            assert(run(&owned, generator) == (generator == 5 && scope != &owned ? 5 : 1));
            assert(run(&unrelated, generator) == (generator == 5 ? 5 : 1));
        }
    }
    assert(VirtualFree(page, 0, MEM_RELEASE));
}
static void verifyImage(wchar_t const *name, factory::Image const &layout) {
    HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(f != INVALID_HANDLE_VALUE);
    HANDLE map = CreateFileMappingW(f, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    assert(map);
    auto *base = static_cast<uint8_t const *>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0));
    assert(base);
    auto read = [&](uint32_t at, void *out, size_t n) {
        if (at > layout.size || n > layout.size - at)
            return false;
        std::memcpy(out, base + at, n);
        return true;
    };
    assert(factory::matches(layout, read));
    auto wrong = layout;
    wrong.timestamp ^= 1;
    assert(!factory::matches(wrong, read));
    assert(UnmapViewOfFile(base));
    CloseHandle(map);
    CloseHandle(f);
}
int wmain(int argc, wchar_t **argv) {
    assert(argc == 1 || argc == 4);
    executeBranch();
    if (argc == 4) {
        verifyImage(argv[1], factory::bds2620);
        verifyImage(argv[2], factory::windows2620);
        verifyImage(argv[3], factory::windows2651);
    }
    std::cout << "Native generator branch scope and flags passed; game images checked: " << argc - 1 << "\n";
}
