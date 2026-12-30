#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace terrain_runtime {

enum class ChunkRequestWait { Join, Capacity };
struct NoChunkRequestWaitScope {
    struct Scope {};
    Scope operator()(ChunkRequestWait) const noexcept {
        return {};
    }
};

// Bounded, world-owned coalescing for synchronous chunk requests. This is an
// in-flight registry, not a result cache: the producer must recheck the world's
// memory cache and publish its result there before returning. Neither waiters
// nor producers hold the registry mutex, and no thread is created here.
//
// Call compute BEFORE acquiring a calculator/worker lease. Producers must be
// leaf operations for this registry: recursive calls are rejected, including
// a different key which could otherwise deadlock behind the capacity bound.
// A producer must not wait for an indirect call on another thread either;
// cross-thread dependency cycles cannot be diagnosed by the reentry guard.
// Native objects and world admission remain the host's responsibility. Drain
// WorldTasks before clearing or destroying this registry and its input data.
template <class T, size_t Capacity = 4096> class ChunkRequests {
    static_assert(Capacity > 0);

  public:
    using Value = std::shared_ptr<T const>;
    struct Snapshot {
        uint64_t owners = 0, joins = 0, capacityWaits = 0;
        size_t active = 0, peak = 0, callers = 0;
    };
    static constexpr size_t capacity() {
        return Capacity;
    }

  private:
    struct Entry {
        std::promise<Value> completed;
        std::shared_future<Value> result = completed.get_future().share();
    };
    mutable std::mutex mutex;
    std::condition_variable available;
    std::unordered_map<uint64_t, std::shared_ptr<Entry>> entries;
    uint64_t owners = 0, joins = 0, capacityWaits = 0;
    size_t peak = 0;
    std::atomic_size_t callers = 0;

    // A trivial TLS head, with stack-owned nodes, has no destruction-order
    // dependency on the registry. The chain also detects A -> B -> A reentry.
    struct Producing {
        ChunkRequests const *owner;
        Producing *previous;
        inline static thread_local Producing *current = nullptr;
        explicit Producing(ChunkRequests const *value) : owner(value), previous(current) {
            current = this;
        }
        ~Producing() {
            current = previous;
        }
        Producing(Producing const &) = delete;
        Producing &operator=(Producing const &) = delete;
        static bool contains(ChunkRequests const *value) {
            for (auto *node = current; node; node = node->previous)
                if (node->owner == value)
                    return true;
            return false;
        }
    };
    struct Call {
        ChunkRequests &owner;
        explicit Call(ChunkRequests &value) : owner(value) {
            owner.callers.fetch_add(1, std::memory_order_relaxed);
        }
        ~Call() {
            owner.callers.fetch_sub(1, std::memory_order_release);
        }
        Call(Call const &) = delete;
        Call &operator=(Call const &) = delete;
    };
    void retire(uint64_t key, std::shared_ptr<Entry> const &entry) {
        {
            std::lock_guard guard(mutex);
            auto found = entries.find(key);
            if (found != entries.end() && found->second == entry)
                entries.erase(found);
        }
        available.notify_all();
    }
    struct Retirement {
        ChunkRequests &owner;
        uint64_t key;
        std::shared_ptr<Entry> entry;
        ~Retirement() {
            owner.retire(key, entry);
        }
        Retirement(Retirement const &) = delete;
        Retirement &operator=(Retirement const &) = delete;
        Retirement(ChunkRequests &value, uint64_t id, std::shared_ptr<Entry> held)
            : owner(value), key(id), entry(std::move(held)) {}
    };

  public:
    ChunkRequests() = default;
    ChunkRequests(ChunkRequests const &) = delete;
    ChunkRequests &operator=(ChunkRequests const &) = delete;

    // The optional factory returns a scope by value, so non-copyable timing
    // scopes work through guaranteed copy elision. Its construction/destruction
    // must not throw. Both happen outside the registry lock, and the scope only
    // covers a join or capacity wait, never producer computation.
    template <class Producer, class WaitScopeFactory = NoChunkRequestWaitScope>
    Value compute(uint64_t key, Producer &&producer, WaitScopeFactory &&waitScopeFactory = {}) {
        if (Producing::contains(this))
            throw std::logic_error("Recursive chunk request producer");
        Call call(*this);
        std::shared_ptr<Entry> owned;
        std::shared_future<Value> joined;
        bool recordedWait = false;
        for (;;) {
            std::unique_lock guard(mutex);
            if (auto found = entries.find(key); found != entries.end()) {
                joined = found->second->result;
                ++joins;
                break;
            }
            if (entries.size() < Capacity) {
                owned = std::make_shared<Entry>();
                entries.emplace(key, owned);
                ++owners;
                peak = std::max(peak, entries.size());
                break;
            }
            if (!recordedWait) {
                ++capacityWaits;
                recordedWait = true;
            }
            guard.unlock();
            // Recheck under waitLock after constructing instrumentation. A slot
            // may have become available during that unlocked interval, so a
            // predicate wait is essential to avoid losing its notification.
            [[maybe_unused]] auto waiting = std::invoke(waitScopeFactory, ChunkRequestWait::Capacity);
            std::unique_lock waitLock(mutex);
            available.wait(waitLock, [&] { return entries.contains(key) || entries.size() < Capacity; });
            // waitLock is destroyed before the waiting scope, also on exception.
        }
        if (!owned) {
            [[maybe_unused]] auto waiting = std::invoke(waitScopeFactory, ChunkRequestWait::Join);
            return joined.get();
        }
        // A capacity waiter for this same key can now join it, even if another
        // waiter consumed the last free slot before that caller woke up.
        available.notify_all();
        Retirement retirement(*this, key, owned);
        Producing producing(this);
        try {
            Value result = std::invoke(std::forward<Producer>(producer));
            owned->completed.set_value(result);
            return result;
        } catch (...) {
            owned->completed.set_exception(std::current_exception());
            throw;
        }
    }

    Snapshot snapshot() const {
        std::lock_guard guard(mutex);
        return {owners, joins, capacityWaits, entries.size(), peak, callers.load(std::memory_order_relaxed)};
    }

    // Admission must already be closed externally; this cannot race a new call.
    // Reject misuse rather than discard futures that a caller is still awaiting.
    void clearAfterDrain() {
        std::lock_guard guard(mutex);
        if (callers.load(std::memory_order_acquire) != 0 || !entries.empty())
            throw std::logic_error("Chunk requests must drain before clearing");
        owners = joins = capacityWaits = 0;
        peak = 0;
    }
};
}
