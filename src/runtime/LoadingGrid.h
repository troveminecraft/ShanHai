#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string_view>

namespace mountains::loading {
using Clock = std::chrono::steady_clock;
enum class Phase { Off, Seed, Opening, Terrain, Ready };
struct Frame {
    static constexpr int radius = 6, side = 2 * radius + 1;
    Phase phase = Phase::Off;
    int percent = 0;
    std::array<unsigned char, side * side> tiles{};
    Clock::time_point since{}, started{};
    int centerX{}, centerZ{};
    bool creating{}, preview{};
    bool bridge(std::string_view name, Clock::time_point now) const {
        return creating && phase==Phase::Opening && name=="toast_screen" &&
               now>=since && now-since<std::chrono::milliseconds(1200);
    }
    static constexpr int mapSide = 29;
    static constexpr unsigned surveyColor = 0x989898, borderColor = 0x81bd55;
    // Square spiral, ordered from the center. This visualizes worker
    // milestones without inventing completed chunks in the server sample.
    static constexpr int surveyIndex(int x, int z, int r) {
        if (!r) return 0;
        int base=(2*r-1)*(2*r-1);
        if (z==-r) return base+x+r;
        if (x==r) return base+3*r+z;
        if (z==r) return base+5*r-x;
        return base+7*r-z;
    }
    // Inner 7x7 and three dependency rings, surrounded by the survey area.
    // The larger map is a projection, never an extra chunk request.
    unsigned color(int x, int z) const {
        auto ring = std::max(std::abs(x), std::abs(z));
        auto dx = std::clamp(x,-radius,radius), dz = std::clamp(z,-radius,radius);
        auto stage = tiles[(dz+radius)*side+dx+radius];
        if (phase == Phase::Ready) stage = 4;
        if (!stage) {
            if (!creating || phase==Phase::Off) return 0;
            int cells = std::min(percent,40)*mapSide*mapSide/40;
            if (surveyIndex(x,z,ring)>=cells) return 0;
        }
        if (ring == radius) return borderColor;
        if (ring > radius || stage < 2) return surveyColor;
        if (stage == 2) return 0x756c0c;
        if (ring == 5) return 0x30316d;
        if (ring == 4 || stage == 3) return 0xcccac8;
        return 0xffffff;
    }
    bool terrainLabel(Clock::time_point now) const {
        return phase == Phase::Ready && now-since >= std::chrono::milliseconds(500);
    }
    static bool localStart(std::string_view name) {
        if (name.starts_with("progress.")) name.remove_prefix(9);
        return name=="world_loading_progress_screen - start_local_world_progress";
    }
    bool accepts(std::string_view name) const {
        if (phase == Phase::Off) return false;
        if (preview) return localStart(name);
        if (name.starts_with("progress.")) name.remove_prefix(9);
        // ScreenView may append " - <task>". Match complete known pairs only:
        // other tasks share these screens, including cancel and error flows.
        if (name == "karma_seed_preparation" || name == "modal_progress_screen" ||
            name == "modal_progress_screen - karma_seed_preparation")
            return phase == Phase::Seed || phase == Phase::Opening;
        if (localStart(name)) return phase != Phase::Seed && !creating;
        return name == "world_loading_progress_screen" || name == "world_pre_loading_progress_screen" ||
               name == "overworld_loading_progress_screen" ||
               name == "world_loading_progress_screen - play_progress" ||
               name == "world_loading_progress_screen - local_world_load";
    }
    bool finishedAt(std::string_view name) const {
        return phase == Phase::Ready &&
               (name == "hud_screen" || name == "hud_crosshair_screen" || name == "start_screen");
    }
};
// Render-thread only. The first local loading view can precede both
// pack composition and ServerLevel. Do not start progress without a world.
struct LocalTransition {
    Clock::time_point first{}, last{};
    bool cover(std::string_view name, Clock::time_point now) {
        if (!Frame::localStart(name)) {
            if (name=="start_screen" || name=="play_screen") first=last={};
            return false;
        }
        if (last==Clock::time_point{} || now-last>std::chrono::seconds(2)) first=now;
        last=now;
        return now-first<std::chrono::seconds(2);
    }
};
class Grid {
    std::atomic<bool> visible{false};
    std::mutex mutex;
    Frame frame;
  public:
    bool active() const { return visible.load(std::memory_order_acquire); }
    void stop() {
        std::lock_guard lock(mutex);
        visible.store(false, std::memory_order_release);
        frame = {};
    }
    // World packs can be composed before ServerLevel exists. During this
    // short window only the saved-world start task can use the overlay.
    bool previewSaved() {
        std::lock_guard lock(mutex);
        if (frame.phase != Phase::Off) return false;
        frame = {};
        frame.preview = true;
        frame.phase = Phase::Opening;
        frame.percent = 1;
        frame.started = frame.since = Clock::now();
        visible.store(true,std::memory_order_release);
        return true;
    }
    void confirmSaved() {
        std::lock_guard lock(mutex);
        if (frame.phase==Phase::Opening) {
            frame.preview=false;
            return;
        }
        frame={};
        frame.phase=Phase::Opening;
        frame.percent=1;
        frame.started=frame.since=Clock::now();
        visible.store(true,std::memory_order_release);
    }
    void endPreview(Clock::time_point id) {
        std::lock_guard lock(mutex);
        if (!frame.preview || frame.started!=id) return;
        frame = {};
        visible.store(false,std::memory_order_release);
    }
    void start(bool creating) {
        std::lock_guard lock(mutex);
        frame = {};
        frame.creating = creating;
        frame.percent = 1;
        frame.phase = creating ? Phase::Seed : Phase::Opening;
        frame.started = frame.since = Clock::now();
        visible.store(true, std::memory_order_release);
    }
    void seed(float progress) {
        std::lock_guard lock(mutex);
        if (frame.phase != Phase::Seed) return;
        if (!(progress>=0.f && progress<=1.f)) return;
        // Recipe milestones use 0..0.65 in the worker. The expensive
        // regional survey occupies most of the preparation share on screen.
        int value = progress < .65f ? 1+int(6*progress/.65f)
                  : progress >= 1.f ? 40 : 7+int(32*(progress-.65f)/.34f);
        frame.percent=std::max(frame.percent,value);
        if (progress >= 1.f) {
            frame.phase = Phase::Opening;
            frame.since = Clock::now();
        }
    }
    void terrain(int x, int z) {
        std::lock_guard lock(mutex);
        if (frame.phase != Phase::Opening) return;
        frame.preview = false;
        frame.centerX = x; frame.centerZ = z;
        frame.phase = Phase::Terrain;
        frame.percent = frame.creating ? 41 : 2;

        frame.since = Clock::now();
    }
    // Before there is a player view, record actual completed terrain fills.
    void filled(int x, int z) {
        if (!active()) return;
        std::lock_guard lock(mutex);
        if (frame.phase != Phase::Terrain) return;
        auto dx = x - frame.centerX + Frame::radius, dz = z - frame.centerZ + Frame::radius;
        if (dx < 0 || dz < 0 || dx >= Frame::side || dz >= Frame::side) return;
        auto &tile = frame.tiles[dz * Frame::side + dx];
        if (tile >= 2) return;
        tile = 2;
        int base = frame.creating ? 41 : 2;
        int fills = int(std::count_if(frame.tiles.begin(),frame.tiles.end(),[](auto s){return s>=2;}));
        frame.percent = std::max(frame.percent,base+(60-base)*fills/int(frame.tiles.size()));
    }
    Frame snapshot() {
        std::lock_guard lock(mutex);
        return frame;
    }
    // Server tick supplies an existing view. Never request or pin extra chunks.
    template<class Read> void sample(int cx, int cz, Read read, bool ready) {
        if (!active()) return;
        auto next = snapshot();
        if (next.phase != Phase::Terrain) return;
        int i = 0;
        for (int z = -Frame::radius; z <= Frame::radius; ++z)
            for (int x = -Frame::radius; x <= Frame::radius; ++x) {
                auto stage = std::clamp(read(x,z), 0, 4);
                next.tiles[i++] = static_cast<unsigned char>(stage);
            }
        std::lock_guard lock(mutex);
        if (frame.phase != Phase::Terrain || frame.since != next.since) return;
        // Merge fills that finished during the sample by absolute position.
        int complete = 0;
        for (int k = 0; k < i; ++k) {
            int x = k % Frame::side, z = k / Frame::side;
            int px = x + cx - frame.centerX, pz = z + cz - frame.centerZ;
            if (px >= 0 && px < Frame::side && pz >= 0 && pz < Frame::side)
                next.tiles[k] = std::max(next.tiles[k], frame.tiles[pz * Frame::side + px]);
            if (std::abs(x-6)<=3 && std::abs(z-6)<=3 && next.tiles[k]==4) ++complete;
        }
        frame.centerX = cx; frame.centerZ = cz;
        frame.tiles = next.tiles;
        int base = frame.creating ? 41 : 2;
        frame.percent = std::max(frame.percent,base+(99-base)*complete/49);
        if (ready) {
            frame.percent = 100;
            frame.phase = Phase::Ready;
            frame.since = Clock::now();
        }
    }
};
inline Grid grid;
}
