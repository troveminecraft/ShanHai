#undef NDEBUG
#include "runtime/LoadingGrid.h"
#include <cassert>
#include <iostream>
using namespace mountains::loading;
int main() {
    // 26.60.05 creation trace, including both screen tasks and the first HUD.
    Frame view;
    for (auto phase : {Phase::Seed, Phase::Opening, Phase::Terrain, Phase::Ready}) {
        view.phase = phase;
        assert(view.accepts("modal_progress_screen - karma_seed_preparation") ==
               (phase == Phase::Seed || phase == Phase::Opening));
        assert(view.accepts("world_loading_progress_screen - play_progress"));
        assert(view.accepts("world_loading_progress_screen - local_world_load"));
        assert(view.accepts("progress.world_loading_progress_screen - local_world_load"));
        assert(view.finishedAt("hud_crosshair_screen") == (phase == Phase::Ready));
        for (auto name : {"debug_screen", "toast_screen", "hud_crosshair_screen",
                          "modal_progress_screen - delete_world", "world_loading_progress_screen - error",
                          "world_loading_progress_screen - play_progress_extra",
                          "world_saving_progress_screen - local_world_load"})
            assert(!view.accepts(name));
    }
    constexpr auto saved = "world_loading_progress_screen - start_local_world_progress";
    LocalTransition pre;
    auto t=Clock::now();
    assert(pre.cover(saved,t));
    assert(!pre.cover("toast_screen",t));
    assert(!pre.cover("world_loading_progress_screen - error",t));
    assert(!pre.cover("world_loading_progress_screen - play_progress",t));
    assert(pre.cover(saved,t+std::chrono::seconds(1)));
    assert(!pre.cover(saved,t+std::chrono::seconds(2)));
    assert(!pre.cover("play_screen",t+std::chrono::seconds(2)));
    assert(pre.cover(saved,t+std::chrono::seconds(2)));
    Grid reload;
    assert(!reload.snapshot().accepts(saved));
    assert(reload.previewSaved());
    auto early=reload.snapshot();
    assert(early.accepts(saved) && early.accepts("progress.world_loading_progress_screen - start_local_world_progress"));
    assert(!early.accepts("world_loading_progress_screen - local_world_load"));
    assert(!early.accepts("world_loading_progress_screen - start_local_world_progress_error"));
    assert(!early.accepts("modal_progress_screen") && !early.accepts("toast_screen"));
    reload.confirmSaved();
    reload.endPreview(early.started);
    assert(reload.snapshot().accepts(saved) && reload.snapshot().started==early.started);
    reload.terrain(20,84);
    assert(reload.snapshot().accepts(saved));
    assert(reload.snapshot().accepts("world_loading_progress_screen - local_world_load"));
    assert(!reload.previewSaved());
    reload.stop();
    assert(reload.previewSaved());
    reload.endPreview(reload.snapshot().started);
    assert(!reload.active());
    reload.confirmSaved();
    assert(reload.snapshot().accepts(saved));
    reload.stop();
    // A full preparation pass must never go blank, regress, turn a
    // green border cell grey, or report any actual chunk as generated.
    Grid fresh;
    fresh.start(true);
    auto previous=fresh.snapshot();
    assert(previous.color(0,0)==Frame::surveyColor);
    for (int i=0;i<=1000;++i) {
        fresh.seed(i/1000.f);
        auto f=fresh.snapshot();
        int visible=0;
        for (int z=-14;z<=14;++z) for (int x=-14;x<=14;++x) {
            auto c=f.color(x,z);
            if (previous.color(x,z)) assert(c==previous.color(x,z));
            if (!c) continue;
            ++visible;
            bool border=std::max(std::abs(x),std::abs(z))==6;
            assert(c==(border ? 0x81bd55u : 0x989898u));
        }
        assert(visible==f.percent*841/40);
        for (auto tile:f.tiles) assert(!tile);
        previous=f;
    }
    fresh.terrain(0,0);
    auto first=fresh.snapshot();
    assert(first.percent==41);
    for (int z=-14;z<=14;++z) for (int x=-14;x<=14;++x)
        assert(first.color(x,z)==previous.color(x,z));
    for (int stage=1;stage<=4;++stage) {
        fresh.sample(0,0,[&](int,int){return stage;},stage==4);
        auto f=fresh.snapshot();
        for (int k=-6;k<=6;++k)
            for (int edge : {-6,6})
                assert(f.color(edge,k)==Frame::borderColor && f.color(k,edge)==Frame::borderColor);
    }
    assert(fresh.snapshot().color(0,0)==0xffffff);
    Grid g;
    assert(!g.active());
    g.start(true);
    assert(!g.previewSaved() && !g.snapshot().accepts(saved));
    assert(g.snapshot().accepts("modal_progress_screen"));
    assert(g.snapshot().accepts("progress.modal_progress_screen"));
    assert(!g.snapshot().accepts("other.modal_progress_screen"));
    assert(!g.snapshot().accepts("progress.world_saving_progress_screen"));
    g.seed(.65f);
    g.seed(.1f);
    assert(g.snapshot().percent == 7);
    g.seed(.82f);
    assert(g.snapshot().percent >= 22 && g.snapshot().percent <= 23);
    g.seed(.95f);
    assert(g.snapshot().percent == 35);
    g.seed(1.f);
    auto handoff=g.snapshot();
    assert(handoff.bridge("toast_screen",handoff.since+std::chrono::milliseconds(224)));
    assert(!handoff.bridge("toast_screen",handoff.since+std::chrono::milliseconds(1200)));
    assert(!handoff.bridge("error_screen",handoff.since));
    assert(g.snapshot().percent == 40 && g.snapshot().accepts("world_pre_loading_progress_screen"));
    g.terrain(-1,-2);
    g.filled(-1,-2);
    g.filled(-8,-2);
    assert(g.snapshot().tiles[84] == 2);
    assert(g.snapshot().accepts("world_loading_progress_screen"));
    for (auto name : {"error_screen", "hud_screen", "world_saving_progress_screen",
                      "nether_loading_progress_screen", "disconnect_screen", "modal_progress_screen"})
        assert(!g.snapshot().accepts(name));
    assert(g.snapshot().accepts("progress.world_loading_progress_screen"));
    assert(g.snapshot().accepts("progress.overworld_loading_progress_screen"));
    assert(!g.snapshot().accepts("progress.modal_progress_screen"));
    int reads = 0;
    auto read = [&](int x,int z) {
        assert(std::abs(x)<=6 && std::abs(z)<=6);
        ++reads; return x>=0 ? 4 : 3;
    };
    g.sample(-1,-2,read,false);
    assert(reads == 169 && g.snapshot().percent == 74);
    g.sample(-1,-2,[](int,int){return 0;},false);
    assert(g.snapshot().percent == 74);
    g.sample(-1,-2,read,true);
    assert(g.snapshot().percent == 100);
    auto done=g.snapshot();
    assert(!done.terrainLabel(done.since+std::chrono::milliseconds(499)));
    assert(done.terrainLabel(done.since+std::chrono::milliseconds(500)));
    int white=0, grey=0;
    for(int z=-14;z<=14;++z) for(int x=-14;x<=14;++x) {
        white+=done.color(x,z)==0xffffff;
        grey+=done.color(x,z)==0x989898;
        assert(Frame{}.color(x,z)==0);
    }
    assert(white==49 && grey==672 && done.color(6,0)==0x81bd55);
    assert(done.color(5,0)==0x30316d && done.color(4,0)==0xcccac8);
    g.sample(-1,-2,read,true);
    assert(reads == 338);
    g.stop();
    g.sample(-1,-2,read,false);
    assert(reads == 338 && !g.active());
    g.start(false);
    g.terrain(0,0);
    assert(g.snapshot().percent == 2 && !g.snapshot().tiles[84]);
    g.sample(1,0,[&](int x,int z) {
        if (x==6 && z==6) g.filled(0,0);
        return 0;
    },false);
    assert(g.snapshot().tiles[83]==2 && g.snapshot().tiles[84]==0);
    g.filled(2,0);
    assert(g.snapshot().tiles[85]==2);
    g.sample(80,80,[](int,int){return 0;},false);
    for (auto stage : g.snapshot().tiles) assert(!stage);
    g.stop();
    g.start(true);
    g.stop();
    g.seed(1.f);
    assert(!g.active() && !g.snapshot().accepts("world_loading_progress_screen"));
    std::cout << "loading grid handoff, cancellation, reentry, view bounds and screen isolation passed\n";
}
