#pragma once
#include "regions/RegionalPlanFiles.h"
#include "../RegionalAlgorithms.h"
#include "../recipe/GenerationProfile.h"
#include <filesystem>
#include <mutex>
#include <deque>
#include <future>
#include <atomic>
#include <chrono>
namespace nativegen::regional {
inline bool supportedAlgorithm(std::string const &name) {
    return terrain_runtime::supportedRegionalAlgorithm(name);
}
inline std::string identity(J const &data) {
    auto config = data.at("config");
    // These fields select native structures, never regional terrain. The structure
    // adapter changes them at startup; that must not duplicate drainage planning.
    config.erase("sharedRules");
    config.erase("villageSpacing");
    config.erase("orderedVillages");
    config.erase("structureLandscapeRevision");
    J key{{"algorithm", data.at("regionalGeneration").value("algorithm", std::string(Algorithm))},
          {"seed", data.at("seedManifest").at("terrainSeed")},
          {"config", config},
          {"template", data.at("seedManifest").at("templateSha256")}};
    if (data.contains("capabilityProfile"))
        key["capabilityProfile"] = data.at("capabilityProfile");
    // Older files used only the recipe configuration. From 2.226 the kernel
    // revision itself changes relief and ice habitats used in drainage surveys.
    if (auto revision = terrain_recipe::kernelRevision(data); revision >= 226)
        key["terrainRevision"] = revision;
    return std::to_string(digest(key.dump()));
}
// A world owns this store; concurrent workers may share it. The default is
// retained only for direct internal algorithm tests, never host runtime state.
struct Store {
    std::recursive_mutex mutex;
    std::unordered_map<std::string, std::shared_ptr<J const>> plans;
    std::unordered_map<std::string, std::shared_future<std::shared_ptr<J const>>> pendingPlans;
    std::deque<std::string> residentOrder;
    std::unordered_map<std::string, std::filesystem::path> folders;
    std::atomic_uint64_t memoryHits = 0, diskHits = 0, builds = 0, waits = 0, buildUs = 0, waitUs = 0;
};
inline Store defaultStore;
inline thread_local Store *selectedStore = nullptr;
inline Store &store() {
    return selectedStore ? *selectedStore : defaultStore;
}
class StoreScope {
    Store *previous;

  public:
    explicit StoreScope(Store &selected) : previous(selectedStore) {
        selectedStore = &selected;
    }
    ~StoreScope() {
        selectedStore = previous;
    }
    StoreScope(StoreScope const &) = delete;
    StoreScope &operator=(StoreScope const &) = delete;
};
inline void storage(J const &data, std::filesystem::path const &folder) {
    auto &cache = store();
    if (!data.contains("regionalGeneration"))
        return;
    std::lock_guard lock(cache.mutex);
    cache.folders[identity(data)] = folder;
}
template <class F>
std::shared_ptr<J const> get(std::string const &id, char const *kind, int gx, int gz, F make) {
    auto &cache = store();
    auto name = std::string(kind) + "-" + std::to_string(gx) + "-" + std::to_string(gz);
    auto key = id + ":" + name;
    std::filesystem::path path;
    std::shared_future<std::shared_ptr<J const>> waiting;
    std::optional<std::promise<std::shared_ptr<J const>>> produced;
    {
        std::lock_guard lock(cache.mutex);
        if (auto i = cache.plans.find(key); i != cache.plans.end()) {
            ++cache.memoryHits;
            return i->second;
        }
        if (auto i = cache.pendingPlans.find(key); i != cache.pendingPlans.end())
            waiting = i->second;
        else {
            if (auto dir = cache.folders.find(id); dir != cache.folders.end())
                path = dir->second / id / (name + ".json");
            auto future = produced.emplace().get_future().share();
            cache.pendingPlans.emplace(key, std::move(future));
        }
    }
    // Same-region callers share one result. Unrelated regions, and nested desert
    // lookups made by a water planner, never wait while holding the global lock.
    if (waiting.valid()) {
        ++cache.waits;
        auto start = std::chrono::steady_clock::now();
        auto result = waiting.get();
        cache.waitUs +=
            std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start)
                .count();
        return result;
    }
    try {
        J value;
        if (auto saved = readPlanFile(path, id)) {
            value = std::move(*saved);
            ++cache.diskHits;
        }
        if (value.is_null()) {
            auto start = std::chrono::steady_clock::now();
            value = make();
            ++cache.builds;
            cache.buildUs += std::chrono::duration_cast<std::chrono::microseconds>(
                                 std::chrono::steady_clock::now() - start)
                                 .count();
            writePlanFile(path, id, value);
        }
        auto result = std::make_shared<J const>(std::move(value));
        {
            std::lock_guard lock(cache.mutex);
            cache.residentOrder.push_back(key);
            try {
                cache.plans.emplace(key, result);
            } catch (...) {
                cache.residentOrder.pop_back();
                throw;
            }
            if (cache.residentOrder.size() > 384) {
                cache.plans.erase(cache.residentOrder.front());
                cache.residentOrder.pop_front();
            }
            produced->set_value(result);
            cache.pendingPlans.erase(key);
        }
        return result;
    } catch (...) {
        std::lock_guard lock(cache.mutex);
        produced->set_exception(std::current_exception());
        cache.pendingPlans.erase(key);
        throw;
    }
}
}
