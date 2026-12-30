#pragma once
#include "NativeNearMemory.h"
#include "runtime/DimensionFactoryBranches.h"
#include "ll/api/thread/GlobalThreadPauser.h"
#include <atomic>
#include <mutex>

namespace bedrock_compat {
class DimensionFactoryBranch {
    using Owner = std::atomic<void const *>;
    static_assert(Owner::is_always_lock_free);
    std::recursive_mutex mutex;
    uint8_t *site{};
    uint8_t *code{};
    Owner *owner{};
    std::array<uint8_t, 6> saved{}, replacement{};
    bool installed = false;

    void write(std::array<uint8_t, 6> const &bytes) {
        DWORD old{}, unused{};
        if (!VirtualProtect(site, bytes.size(), PAGE_EXECUTE_READWRITE, &old))
            throw std::runtime_error("Cannot write dimension factory branch");
        std::memcpy(site, bytes.data(), bytes.size());
        FlushInstructionCache(GetCurrentProcess(), site, bytes.size());
        if (!VirtualProtect(site, bytes.size(), old, &unused))
            throw std::runtime_error("Cannot restore dimension factory protection");
    }

  public:
    void install(uint8_t *base, terrain_runtime::dimension_factory::Site where) {
        using namespace terrain_runtime::dimension_factory;
        std::lock_guard lock(mutex);
        ll::thread::GlobalThreadPauser pause;
        site = base + where.branch;
        saved = original(where);
        if (installed || std::memcmp(site, saved.data(), saved.size()))
            throw std::runtime_error("Dimension factory branch already modified");
        if (!code) {
            SYSTEM_INFO info{};
            GetSystemInfo(&info);
            auto *memory = allocateNearCode(reinterpret_cast<uintptr_t>(site), 2 * info.dwPageSize);
            try {
                auto slot = reinterpret_cast<uintptr_t>(memory + info.dwPageSize);
                auto body = relay(reinterpret_cast<uintptr_t>(memory), slot,
                                  reinterpret_cast<uintptr_t>(base + where.nativeTerrain),
                                  reinterpret_cast<uintptr_t>(site + saved.size()));
                std::memcpy(memory, body.data(), body.size());
                DWORD old{};
                if (!VirtualProtect(memory, info.dwPageSize, PAGE_EXECUTE_READ, &old))
                    throw std::runtime_error("Cannot protect dimension factory relay");
                FlushInstructionCache(GetCurrentProcess(), memory, body.size());
                owner = std::construct_at(reinterpret_cast<Owner *>(slot), nullptr);
                code = memory;
            } catch (...) {
                VirtualFree(memory, 0, MEM_RELEASE);
                throw;
            }
        }
        replacement = {0xe9, 0, 0, 0, 0, 0x90};
        auto offset = relative(reinterpret_cast<uintptr_t>(site + 5), reinterpret_cast<uintptr_t>(code));
        std::memcpy(replacement.data() + 1, &offset, 4);
        installed = true;
        write(replacement);
    }
    void remove() {
        std::lock_guard lock(mutex);
        if (!installed)
            return;
        ll::thread::GlobalThreadPauser pause;
        owner->store(nullptr);
        if (!std::memcmp(site, replacement.data(), replacement.size()))
            write(saved);
        else if (std::memcmp(site, saved.data(), saved.size()))
            throw std::runtime_error("Dimension factory branch changed during teardown");
        installed = false;
        // A suspended thread can still resume in this leaf. It only references
        // its own cleared data page and the executable, never the unloaded DLL.
    }
    template <class Make> auto create(void const *data, Make &&make) {
        std::lock_guard lock(mutex);
        if (!installed)
            return make();
        struct Restore {
            Owner &slot;
            void const *prior;
            ~Restore() {
                slot.store(prior);
            }
        };
        Restore restore{*owner, owner->exchange(data)};
        return make();
    }
};
}
