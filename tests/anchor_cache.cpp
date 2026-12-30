#undef NDEBUG
#include "runtime/AnchorCache.h"
#include <atomic>
#include <cassert>
#include <future>
#include <chrono>
#include <vector>
int main() {
    using namespace std::chrono_literals;
    terrain_runtime::AnchorCache<int, std::shared_ptr<int>, 1> cache;
    std::atomic_int plans{}, inside{};
    auto plan = [&] { ++plans; return std::make_shared<int>(0); };
    std::promise<void> entered, release;
    auto wait = release.get_future();
    auto first = std::async(std::launch::async, [&] {
        cache.visit(1, plan, [&](int &n) { ++n; entered.set_value(); wait.wait(); });
    });
    entered.get_future().wait();
    auto other = std::async(std::launch::async, [&] { cache.visit(2, plan, [](int &) {}); });
    assert(other.wait_for(3s) == std::future_status::ready);
    other.get();
    std::vector<std::future<void>> threads;
    for (int i = 0; i < 12; ++i)
        threads.push_back(std::async(std::launch::async, [&] {
            cache.visit(1, plan, [&](int &n) { assert(++inside == 1); assert(n++ > 0); --inside; });
        }));
    release.set_value();
    first.get();
    for (auto &thread : threads) thread.get();
    assert(plans == 2);
    for (int i = 0; i < 5; ++i)
        cache.visit(3, [&] { ++plans; return std::shared_ptr<int>{}; }, [](int &) { assert(false); });
    assert(plans == 3);
    try { cache.visit(4, []() -> std::shared_ptr<int> { throw 7; }, [](int &) {}); }
    catch (int) {}
    cache.visit(4, plan, [](int &) {});
    assert(plans == 4);
}
