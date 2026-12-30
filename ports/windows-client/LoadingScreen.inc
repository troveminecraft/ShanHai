#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/deps/minecraft_renderer/renderer/BedrockTextureData.h"
#include "mc/deps/core/string/HashedString.h"
#include "ll/api/io/Logger.h"
#ifdef SHANHAI_MC_26_60
#include "runtime/LoadingPanorama.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/gui/screens/CubemapBackgroundResources.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/resources/ResourcePackStack.h"
#include "mc/resources/PackInstance.h"
#include "mc/platform/UUID.h"
#endif
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/gui/controls/UIRenderContext.h"
#include "mc/deps/input/RectangleArea.h"
#include "mc/deps/core/math/Color.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/client/gui/CaretMeasureData.h"

namespace client::loading {
using namespace mountains::loading;
inline RectangleArea area(float x, float y, float w, float h) {
    RectangleArea box{};
    box._x0 = x; box._x1 = x+w; box._y0 = y; box._y1 = y+h;
    return box;
}
bool draw(UIRenderContext &ui, Frame const &frame, RectangleArea const &bounds, bool backgroundOnly=false) {
    float width = bounds._x1 - bounds._x0, height = bounds._y1 - bounds._y0;
    if (!(width >= 120 && height >= 112)) return false;
    auto now = Clock::now();
    auto cx = std::floor(bounds._x0+width*.5f), cy = std::floor(bounds._y0+height*.5f);
    bool panorama = false;
#ifdef SHANHAI_MC_26_60
    // Seal native progress even while the theme texture is reloading.
    ui.fillRectangle(bounds,mce::Color(0x253244u),1.f);
    // ScreenView uses MinecraftUIRenderContext in the 26.60 client. Borrow
    // the menu's SDR locations for this frame only, including theme reloads.
    auto &client = static_cast<MinecraftUIRenderContext&>(ui).mClient;
    auto menu = client.getMinecraftGame_DEPRECATED().getCubemapBackgroundResources();
    auto const &faces = *menu->mPanormaResourceLocations;
    bool themed = std::all_of(faces.begin(),faces.begin()+4,[](auto const& f){return !f.mPath->value.empty();});
    auto load = [&](int i) {
        if (themed) return ui.getTexture(faces[i],false);
        std::string path = "textures/ui/panorama_" + std::to_string(i);
        return ui.getTexture(ResourceLocation(Core::PathView(path),ResourceFileSystem::UserPackage),false);
    };
    std::array<mce::TexturePtr,4> textures{load(0),load(1),load(2),load(3)};
    static thread_local auto previous = now;
    static thread_local double yaw = 0;
    yaw = std::fmod(yaw + std::clamp(std::chrono::duration<double>(now-previous).count(),0.,.25)
                          * .075 * std::clamp(client.getOptions().getPanoramaSpeed(),0.f,4.f), 2*std::numbers::pi);
    previous = now;
    if (std::all_of(textures.begin(),textures.end(),[](auto const &texture){
        auto const &data = texture.mClientTexture;
        return data && data->mIsMissingTexture == IsMissingTexture::No &&
               (int(data->mTextureLoadState) & int(TextureLoadState::LoadedBit));
    })) {
        static const HashedString material("ui_textured");
        auto flush = [&]{ui.flushImages(mce::Color(0xffffffu),1.f,material);};
        int current = -1;
        projectPanorama(width,height,yaw,[&](int i,float l,float r,float u,float v,float span){
            if (r<=l || v<=u) return;
            if (current>=0 && current!=i) flush();
            current=i;
            ui.drawImage(textures[i].mClientTexture->mClientTexture.get(),
                         {bounds._x0+l,bounds._y0},{r-l,height},{u,(1-span)*.5f},{v-u,span},false);
        });
        if (current>=0) flush();
        panorama = current>=0;
    }
    static thread_local int last = -1;
    if (last != int(panorama)) {
        last = int(panorama);
        terrain::log().info("Loading panorama ready={} menuTheme={} faces=4", panorama, themed);
    }
#endif
    if (backgroundOnly) return true;
    ui.fillRectangle(bounds,mce::Color(0x090b10u),panorama ? .42f : .63f);
    bool labelOnly = frame.terrainLabel(now);
    if (!labelOnly) {
        // Merge adjacent cells so large uniform areas cost one draw per row.
        for (int z=-14; z<=14; ++z)
            for (int x=-14; x<=14;) {
                unsigned color=frame.color(x,z);
                int end=x+1;
                while (end<=14 && frame.color(end,z)==color) ++end;
                ui.fillRectangle(area(cx+2*x-1,cy+2*z-1,2*(end-x),2),mce::Color(color),1.f);
                x=end;
            }
    }
    constexpr auto center = ui::TextAlignment::Center;
    TextMeasureData measure{1.f,0.f,true,false,false,center};
    CaretMeasureData caret{-1,false};
    std::string text = labelOnly ? "加载地形中..." : std::to_string(frame.percent)+"%";
    float y = labelOnly ? cy-50 : cy-40;
    for (int shadow=1;shadow>=0;--shadow)
        ui.drawDebugText(area(bounds._x0+shadow,y+shadow,width,10),std::string(text),
                         mce::Color(shadow ? 0x3f3f3fu : 0xffffffu),1.f,center,measure,caret);
    ui.flushText(0.f, std::nullopt);
    return true;
}
#ifdef SHANHAI_MC_26_60
inline std::atomic<Level*> localSession{nullptr};
LL_TYPE_INSTANCE_HOOK(SavedWorldPacks, ll::memory::HookPriority::Normal, ResourcePackManager,
                      &ResourcePackManager::composeFullStack, int, ResourcePackStack &output,
                      ResourcePackStack const &global, ResourcePackStack const &world) {
    // Observe only the level's pack list. Never mutate pack order or selection.
    if (!grid.active() && !world.mStack->empty()) {
        static auto const heightId=mce::UUID::fromString("734125c0-ae21-4c1f-86ab-9568a521ebc0");
        for (auto const &pack : *world.mStack) {
            if (*pack.mPackReport->mIdentity->mId == heightId) {
                if (grid.previewSaved()) terrain::log().info("Loading preview from height pack");
                break;
            }
        }
    }
    return origin(output,global,world);
}
#endif
// Keep the native lifecycle, input and cancellation. Only paint over known
// loading screens. In particular, never obscure a confirmation or error.
LL_TYPE_INSTANCE_HOOK(WorldProgress, ll::memory::HookPriority::Normal, ScreenView,
                      &ScreenView::render, void, UIRenderContext &context) {
#ifdef SHANHAI_MC_26_60
    // Skip the lookup in gameplay. Before identification show only the
    // theme on the specific local task, never a fictitious percentage.
    if (localSession.load() && !grid.active()) return origin(context);
    auto name = getScreenName();
    if (!grid.active()) {
        static thread_local LocalTransition pending;
        auto now=Clock::now();
        bool cover=pending.cover(name,now);
        if (cover) {
            Frame backdrop;
            backdrop.started=pending.first;
            context.saveCurrentClippingRectangle();
            context.setFullClippingRectangle();
            bool painted=draw(context,backdrop,context.getFullClippingRectangle(),true);
            context.restoreSavedClippingRectangle();
            if (now==pending.first) terrain::log().info("Loading local preflight view={} covered={}",name,painted);
            if (painted) return;
        }
        return origin(context);
    }
#else
    if (!grid.active()) return origin(context);
    auto name = getScreenName();
#endif
    auto frame = grid.snapshot();
    if (frame.preview && Clock::now()-frame.since > std::chrono::seconds(5)) {
        grid.endPreview(frame.started);
        return origin(context);
    }
    if (frame.finishedAt(name) ||
        (frame.phase != Phase::Seed && Clock::now()-frame.since > std::chrono::minutes(3))) {
        grid.stop();
        return origin(context);
    }
    if (!grid.active()) return origin(context);
    // The native modal is popped before play_progress is pushed. The toast
    // layer keeps rendering in between, including while the creation form exits.
    static thread_local Clock::time_point opened{};
    bool matched = frame.accepts(name);
    if (matched && frame.phase==Phase::Opening && name.find("world_loading_progress_screen")!=std::string::npos)
        opened=frame.started;
    if (opened!=frame.started && frame.bridge(name,Clock::now())) matched=true;
    // Intercept only the local task's render call, not input, updates,
    // errors, the toast bridge or the server startup operation.
#ifdef SHANHAI_MC_26_60
    bool intercept=matched && Frame::localStart(name);
#else
    bool intercept=false;
#endif
    if (!intercept) origin(context);
    if (frame.preview && !matched) return;
    RectangleArea bounds{};
    if (matched) bounds = context.getFullClippingRectangle();
    if (matched) {
        context.saveCurrentClippingRectangle();
        context.setFullClippingRectangle();
    }
    bool paint = matched && draw(context,frame,bounds);
    if (matched) context.restoreSavedClippingRectangle();
    if (intercept && !paint) return origin(context);
    // Bound diagnostics even when several stacked views alternate every frame.
    static thread_local Clock::time_point seenSince{};
    static thread_local std::array<std::string, 12> seen{};
    static thread_local size_t count = 0;
    if (seenSince != frame.since) { seenSince = frame.since; count = 0; }
    if (count < seen.size() && std::find(seen.begin(), seen.begin()+count, name) == seen.begin()+count) {
        seen[count++] = name;
        terrain::log().info("Loading view={} phase={} grid={} matched={} width={} height={} intercepted={} elapsedMs={}",
            name, int(frame.phase), paint, matched, bounds._x1-bounds._x0, bounds._y1-bounds._y0, intercept,
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-frame.since).count());
    }
}
}
