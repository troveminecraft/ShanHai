#pragma once
#include <map>
#include <memory>
#include <mutex>
#include <list>
namespace terrain_runtime {
// Hold the directory lock only for lookup and eviction. The caller owns
// a lease through postProcess, so eviction cannot split a live instance.
template<class Key, class Value, size_t Limit = 512> class AnchorCache {
    struct Slot {
        std::mutex mutex;
        bool planned = false;
        Value value{};
    };
    std::mutex directory;
    std::map<Key, std::shared_ptr<Slot>> entries;
    std::list<Key> order;
    std::shared_ptr<Slot> acquire(Key const &key) {
        std::lock_guard lock(directory);
        if (auto it = entries.find(key); it != entries.end())
            return it->second;
        for (auto it = order.begin(); entries.size() >= Limit && it != order.end();) {
            auto entry = entries.find(*it);
            if (entry->second.use_count() == 1) {
                entries.erase(entry);
                it = order.erase(it);
            } else ++it;
        }
        auto slot = std::make_shared<Slot>();
        entries.emplace(key, slot);
        try { order.push_back(key); }
        catch (...) { entries.erase(key); throw; }
        return slot;
    }
  public:
    template<class Plan, class Place> void visit(Key const &key, Plan plan, Place place) {
        auto slot = acquire(key);
        std::lock_guard lock(slot->mutex);
        if (!slot->planned) {
            slot->value = plan();
            slot->planned = true;
        }
        if (slot->value)
            place(*slot->value);
    }
};
}
