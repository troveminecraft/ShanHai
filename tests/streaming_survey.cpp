#include "runtime/StreamingSurvey.h"
#include "StreamingBudget.h"
#include "StreamPlanner.h"
#include "ChunkStateLayout.h"
#include <cassert>
#include <iostream>

using namespace terrain_runtime;
int main() {
    int visits = 0;
    assert(nearLoadPressure(-34, 22, [&](int x, int z) {
        assert(std::abs(x + 34) <= 8 && std::abs(z - 22) <= 8);
        ++visits;
        return false;
    }) == 0 && visits == 289);
    visits = 0;
    assert(nearLoadPressure(-34, 22, [&](int, int) { ++visits; return true; }) == 33 && visits == 33);
    StreamingSurvey sweep;
    ViewGapRecovery gaps;
    int work = 0, peak = 0, total = 0, parts = 0;
    // 25x25 stalled area, inside a ready disc. Half the area has no native entry.
    auto read = [&](int x, int z) {
        ++work;
        if (x >= -42 && x <= -18 && std::abs(z) <= 12) return x < -30 ? -1 : 5;
        if (x == 63 && z == 0) return 4;
        if (x == 64 && z == 0) return -1;
        return ChunkStateLayout<11>::canonical(11);
    };
    for (int i = 0; i < 10; ++i) {
        work = 0;
        bool done = sweep.sample(0, 0, 64, .2*i, StreamingSurvey::slice, read);
        ++parts;
        total += work;
        peak = std::max(peak, work);
        assert(work <= StreamingSurvey::slice && gaps.gaps.empty());
        if (done) break;
    }
    assert(parts == 9 && total == 12853);
    assert(sweep.publish(gaps, 0, 0, 2) == 1);
    assert(gaps.gaps.size() == 625 && !gaps.next(9.99, 0, 0));
    PipelinePressure pressure{8, 325, 625, true};
    SupplementalBudget prefetch;
    assert(!prefetch.update(pressure, 0, false));
    EnclosedBacklog stalled;
    for (auto const &[_, gap] : gaps.gaps)
        if (gap.dormant(10)) stalled.include(gap.state);
    assert(gaps.dormantAt(-18, 0, 5, 10));
    assert(!gaps.dormantAt(-18, 0, 6, 10));
    assert(!gaps.dormantAt(-18, 0, 5, 9));
    assert(!gaps.dormantAt(0, 0, -1, 10));
    assert(stalled.canRepair(pressure, 0, false));
    assert(!stalled.canRepair(pressure, 0, true));
    assert(!stalled.canRepair(pressure, 2, false));
    assert(!stalled.canRepair({8, 325, 625, false}, 0, false));
    assert(!stalled.canRepair({65, 325, 625, true}, 0, false));
    assert(!stalled.canRepair({8, 358, 658, true}, 0, false));
    auto *first = gaps.next(10, 0, 0, {}, true);
    assert(first && first->x == -18 && !first->z);
    gaps.requested(*first, 10);
    assert(gaps.next(11, 0, 0, {}, true) != first);
    // A partial pass must neither retire existing holes nor mix two views.
    assert(!sweep.sample(0, 0, 64, 11, 100, read));
    assert(gaps.gaps.size() == 625);
    assert(sweep.sample(500, -10, 5, 11.1, 2048, read));
    sweep.publish(gaps, 500, -10, 11.1);
    assert(gaps.gaps.empty());
    assert(!sweep.sample(500, -10, 5, 11.5, 2048, read));
    sweep.reset();
    assert(sweep.sample(-20, 0, 6, 12, 2048, read));
    sweep.publish(gaps, -16, 0, 12);
    for (auto const &[_, gap] : gaps.gaps)
        assert((gap.x+16)*(gap.x+16)+gap.z*gap.z <= 36);
    using Action = ArrivalRecovery::Action;
    for (bool initial : {true, false}) {
        ArrivalRecovery arrival;
        arrival.begin(0, initial);
        assert(arrival.poll(8, false, 0, false, true) == Action::Rebind);
        assert(arrival.poll(9, true, 0, false, true) == Action::None);
        assert(arrival.poll(10, true, 0, false, true) == Action::None && !arrival.active);
        arrival.begin(20, initial);
        arrival.poll(20, true, 0, false, true);
        assert(arrival.poll(21, true, 0, false, true) == Action::None && !arrival.active);
    }
    std::cout << "survey: lookups=" << total << " peak=" << peak << " slices=" << parts
              << " enclosed=" << stalled.unfinished << " recovery eligible; busy controls closed\n";
}
