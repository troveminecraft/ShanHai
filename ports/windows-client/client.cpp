#ifdef SHANHAI_DEV_TOOLS
#include "LoadingFlightRecorder.h"
#endif
#include "BedrockAccess.h"
// One module coordinates two separately compiled host adapters.
#include <Windows.h>
#include "WindowsWorldHost.h"
#include "NativeRuntime.h"
#include "ReleaseVersions.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/storage/LevelData.h"
#include "mc/world/level/storage/LevelStorage.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include <array>
#include <fstream>
#include <map>
#include <mutex>
#include "mc/server/ServerLevel.h"
#include "mc/world/level/LevelSettings.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/resources/ResourcePackManager.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/core/file/PathView.h"
#include "WorldStartup.h"
#ifdef SHANHAI_MC_26_60
#include "HeightSelection.h"
#endif
#include "HookTransaction.h"
#include "ClientActivation.h"
#include "CloudHeight.inc"
#include "runtime/LoadingGrid.h"
#include "LoadingScreen.inc"
#ifdef SHANHAI_MC_26_60
#include "SaveGate.inc"
#include "SaveWatch.inc"
#endif

namespace client {
#if defined(SHANHAI_MC_26_60)
inline constexpr char GameLine[] = "26.60";
inline constexpr char GameBuild[] = "1.26.60.05";
#elif defined(SHANHAI_MC_26_51)
inline constexpr char GameLine[] = "26.51";
inline constexpr char GameBuild[] = "1.26.51.01";
#else
inline constexpr char GameLine[] = "26.20";
inline constexpr char GameBuild[] = "1.26.20.04";
#endif
Level *current = nullptr;
ll::event::ListenerPtr listener;
#ifdef SHANHAI_DEV_TOOLS
std::filesystem::path diagnostics;
#endif
using Json = nlohmann::json;
unsigned sessionTicks = 0;
unsigned tickErrors = 0;
std::mutex freshWorldMutex;
std::map<std::filesystem::path, std::string> freshWorldSeeds;
bool validateStoredGenerator(std::filesystem::path const &root, std::string const &seed) {
    bool fresh = false;
    {
        std::lock_guard lock(freshWorldMutex);
        auto it = freshWorldSeeds.find(std::filesystem::weakly_canonical(root));
        if (it != freshWorldSeeds.end()) {
            if (it->second != seed)
                throw std::runtime_error("Fresh world seed differs from its creation ticket");
            fresh = true;
            freshWorldSeeds.erase(it);
        }
    }
    // The saved Flat/TheVoid setting and the engine's resolved runtime generator
    // are different representations. Validate the durable world settings instead.
    auto path = root / "level.dat";
    // Only this process's successful create-world handoff may enter before the
    // first vanilla settings save. A marker file alone cannot bypass validation.
    if (!std::filesystem::exists(path) && fresh)
        return true;
    auto size = std::filesystem::file_size(path);
    if (size < 8 || size > 16 * 1024 * 1024)
        throw std::runtime_error("Invalid level.dat size");
    std::string bytes(size, '\0');
    std::ifstream input(path, std::ios::binary);
    if (!input.read(bytes.data(), bytes.size()))
        throw std::runtime_error("Cannot read level.dat");
    auto nbt = CompoundTag::fromBinaryNbt(std::string_view(bytes).substr(8));
    if (!nbt)
        throw std::runtime_error("Invalid level.dat NBT");
    if (int(nbt->at("Generator")) != 2 ||
        std::string_view(nbt->at("FlatWorldLayers")).find("TheVoid") == std::string_view::npos)
        throw std::runtime_error("Karma saved world generator setting was changed");
    return fresh;
}
#ifdef SHANHAI_DEV_TOOLS
void writeStatus(Level &level, bool closed = false) noexcept {
    try {
        Json status = terrain::clientStatus();
        status.update(lab::clientStatus());
        status["seed"] = bedrock_compat::seed(level.getLevelData()).toUiString();
        status["ticks"] = sessionTicks;
        status["closed"] = closed;
        status["tickErrors"] = tickErrors;
        status["clouds"] = clouds::status();
        status["players"] = Json::array();
        level.forEachPlayer([&](Player &p) {
            auto pos = bedrock_compat::position(p);
            status["players"].push_back(
                {{"pos", {pos.x, pos.y, pos.z}}, {"dimension", int(p.getDimensionId())}});
            return true;
        });
        terrain_runtime::loadingRecorder.snapshot(status);
    } catch (std::exception const &error) {
        // Status is optional. In particular, a rejected native world must still
        // release both sessions and run the original ServerLevel destructor.
        try {
            std::ofstream(diagnostics / "session-status-error.txt") << error.what();
        } catch (...) {
        }
    } catch (...) {
    }
}
#endif
void clearWorld(Level *level) {
    if (level != current)
        return;
#ifdef SHANHAI_DEV_TOOLS
    writeStatus(*level, true);
#endif
    mountains::loading::grid.stop();
#ifdef SHANHAI_MC_26_60
    savegate::bound.store(nullptr);
#endif
    terrain::clientRelease();
    lab::clientRelease(*level);
#ifdef SHANHAI_DEV_TOOLS
    terrain_runtime::loadingRecorder.stop();
#endif
    current = nullptr;
    terrain::log().info("Karma client: world state released");
}

void bindWorld(Level &level, std::string const &name, LevelSettings const &settings, bool &fresh) {
    auto root = std::filesystem::u8path(level.getLevelStorage().getFullPath().value);
    // DB storage implementations may return either the world root or its db directory.
    if (root.filename() == "db")
        root = root.parent_path();
    terrain::log().info("Karma client: opening {} at {}", name, root.string());
    if (!startup::managedWorld(root)) {
        auto &grid = mountains::loading::grid;
        if (grid.active()) grid.endPreview(grid.snapshot().started);
        return;
    }
    if (current)
        throw std::runtime_error("Previous Karma world is still active");
    auto marker = terrain::jsonFile(root / "karma-worldgen.json");
    if (marker.value("host", "") != "windows-client")
        throw std::runtime_error("Not a client world package");
    auto seed = bedrock_compat::seed(settings).toUiString();
    if (marker.at("worldSeed").get<std::string>() != seed)
        throw std::runtime_error("World seed differs from its immutable Karma seed package");
    fresh = validateStoredGenerator(root, seed);
    auto height = terrain_runtime::BuildHeight::read(marker);
    if (height.maxYExclusive != terrain_runtime::BuildHeight::LegacyMaxYExclusive) {
        auto manager = level.getServerResourcePackManager();
        std::string definition;
        if (!manager || !manager->load(ResourceLocation(Core::PathView("dimensions/overworld.json"),
                                                        ResourceFileSystem::UserPackage),
                                       definition))
            throw std::runtime_error(
                "Height behavior pack is absent from the native server pack stack; world initialization was stopped before generation");
        startup::requireHeightResource(definition, height.MinY, height.maxYExclusive);
    }
    terrain::log().info("Karma client: world generator provenance validated; runtime generator={}",
                        int(settings.mGenerator));
    auto &grid = mountains::loading::grid;
    grid.confirmSaved();

    current = &level;
#ifdef SHANHAI_DEV_TOOLS
    try {
        terrain_runtime::loadingRecorder.start(diagnostics / "sessions",
                                               Json{{"version", shanhai_release::Windows},
                                                    {"world", name},
                                                    {"worldPath", root.string()},
                                                    {"seed", seed},
                                                    {"gameLine", GameLine},
                                                    {"kernel", NativeRuntime::KernelVersion},
                                                    {"pid", GetCurrentProcessId()}});
    } catch (std::exception const &e) {
        terrain::log().warn("Loading recorder unavailable: {}", e.what());
    }
    terrain_runtime::LoadingSpan prepareTrace(terrain_runtime::loadingRecorder, "world.prepare");
#endif
    terrain::clientPrepare(level, root, name, seed, marker);
    lab::clientPrepare(root, name, marker.at("worldName").get<std::string>());
    terrain::clientActivate();
    lab::clientActivate(level);
#ifdef SHANHAI_MC_26_60
    // Capture crashes during native initialization, before the first save.
    if (height.maxYExclusive==512) {
        try { savewatch::track(root); }
        catch (std::exception const &e) { terrain::log().warn("Save audit unavailable: {}",e.what()); }
    }
#endif
    sessionTicks = 0;
    tickErrors = 0;
    terrain::log().info("Karma client ready: seed={} kernel={} bounds={}", seed, NativeRuntime::KernelVersion,
                        "saved terrain profile");
#ifdef SHANHAI_DEV_TOOLS
    std::ofstream(diagnostics / "world-session.json") << Json{
        {"world", name},
        {"path", root.string()},
        {"seed", seed},
        {"kernel", NativeRuntime::KernelVersion},
        {"entered", true}}.dump(2);
#endif
}

using BiomeData = std::optional<std::reference_wrapper<
    std::unordered_map<std::string, std::unique_ptr<BiomeJsonDocumentGlueResolvedBiomeData>>>>;
#ifdef SHANHAI_MC_26_60
// 26.60 adds a server initializer to ServerLevel::initialize; pass it through.
#define SHANHAI_WORLD_OPEN_EXTRA_PARAMS , ServerInitialization::IServerInitializer *initializer
#define SHANHAI_WORLD_OPEN_EXTRA_ARGS , initializer
#else
#define SHANHAI_WORLD_OPEN_EXTRA_PARAMS
#define SHANHAI_WORLD_OPEN_EXTRA_ARGS
#endif
LL_TYPE_INSTANCE_HOOK(WorldOpen, ll::memory::HookPriority::Normal, ServerLevel, &ServerLevel::$initialize,
                      bool, std::string const &name, LevelSettings const &settings,
                      Experiments const &experiments, std::string const *id,
                      BiomeData biomes SHANHAI_WORLD_OPEN_EXTRA_PARAMS) {
#ifdef SHANHAI_DEV_TOOLS
    auto startupStatus = [&](char const *phase, std::string const &error = std::string{}) {
        std::ofstream(diagnostics / "world-startup.json") << Json{
            {"version", shanhai_release::Windows},
            {"world", name},
            {"phase", phase},
            {"error", error},
            {"gameplayTested", false}}.dump(2);
    };
    startupStatus("preflight");
#endif
    bool fresh=false;
    try {
        bindWorld(*this, name, settings, fresh);
#ifdef SHANHAI_MC_26_60
        loading::localSession.store(this);
#endif
    } catch (std::exception const &e) {
        mountains::loading::grid.stop();
        terrain::log().error("Karma world rejected before generation: {}", e.what());
#ifdef SHANHAI_DEV_TOOLS
        std::ofstream(diagnostics / "world-error.txt") << e.what();
        startupStatus("rejected-before-native-initialize", e.what());
#endif
        if (current == this)
            clearWorld(this);
        return false;
    }
#ifdef SHANHAI_DEV_TOOLS
    startupStatus("native-initialize");
#endif
    bool ok;
    {
#ifdef SHANHAI_DEV_TOOLS
        terrain_runtime::LoadingSpan initializing(terrain_runtime::loadingRecorder,
                                                  "world.native_initialize");
#endif
        ok = origin(name, settings, experiments, id, biomes SHANHAI_WORLD_OPEN_EXTRA_ARGS);
    }
    if (ok && current == this) {
        try {
#ifdef SHANHAI_DEV_TOOLS
            startupStatus("validating-native-world");
#endif
            auto expectedSeed = bedrock_compat::seed(settings).toUiString();
            auto nativeSeed = bedrock_compat::seed(getLevelData());
            startup::requireSameSeed(expectedSeed, nativeSeed.toUiString());
#ifdef SHANHAI_DEV_TOOLS
            std::ofstream(diagnostics / "world-seed.json") << Json{
                {"version", shanhai_release::Windows},
                {"settings", expectedSeed},
                {"native", nativeSeed.toUiString()},
                {"structureSeed32", nativeSeed.to32BitRandomSeed()},
                {"matched", true}}.dump(2);
#endif
            auto dimension = getOrCreateDimension(0).lock();
            if (!dimension)
                throw std::runtime_error("Overworld dimension is unavailable after initialization");
            auto const &range = bedrock_compat::heightRange(*dimension);
            // Repository registration alone does not prove the pack was selected
            // by the native server. Reject a mismatched dimension before joining.
#ifdef SHANHAI_DEV_TOOLS
            std::ofstream(diagnostics / "world-height.json") << Json{
                {"world", name},
                {"minY", int(range.mMin)},
                {"maxYExclusive", int(range.mMax)},
                {"generatedMaxYExclusive", terrain::clientHeight().generatedMaxYExclusive},
                {"nativeDimensionVerified", int(range.mMin) == terrain_runtime::BuildHeight::MinY &&
                                                int(range.mMax) == terrain::clientHeight().maxYExclusive},
                {"playerPlacementTested", false}}.dump(2);
#endif
            terrain::clientHeight().requireDimension(range.mMin, range.mMax);
#ifdef SHANHAI_MC_26_60
            if (range.mMax == 512) {
                // Persist only the active validated pack after native startup.
                // A filesystem error here must never abort a running server.
                try {
                    auto root=std::filesystem::u8path(getLevelStorage().getFullPath().value);
                    if (root.filename()=="db") root=root.parent_path();

                    savegate::bind(root,getLevelData(),fresh);
                    bool restored=startup::persistHeightSelection(root);
                    terrain::log().info("Verified saved height selection, restored={}",restored);

                } catch (std::exception const &e) {
                    terrain::log().error("Height selection or save gate initialization failed: {}",e.what());
                }
            }
#endif
            // Finish native template loading on the level thread before chunk jobs can
            // mark decoration complete. Missing templates must not silently omit villages.
            lab::clientWarmTemplates(*this);
            terrain::log().info("Karma client: vanilla village and fossil templates ready");
#ifdef SHANHAI_DEV_TOOLS
            startupStatus("ready");
            std::error_code ignored;
            std::filesystem::remove(diagnostics / "world-error.txt", ignored);
#endif
        } catch (std::exception const &e) {
            terrain::log().error("Karma world validation failed after native initialization: {}", e.what());
#ifdef SHANHAI_DEV_TOOLS
            std::ofstream(diagnostics / "world-error.txt") << e.what();
            startupStatus("rejected-after-native-initialize", e.what());
#endif
            ok = false;
        }
    }
    // A failed initialize() can still have native chunk tasks queued. The
    // engine owns their teardown; keep their session alive until WorldClose.
    // Only failures BEFORE origin() are safe to release immediately above.
    if (!ok && current == this) mountains::loading::grid.stop();
    return ok;
}
LL_TYPE_INSTANCE_HOOK(WorldClose, ll::memory::HookPriority::Normal, ServerLevel, &ServerLevel::$dtor, void) {
    // ServerLevel destruction follows completion of its chunk work; release registry
    // references while dimensions still exist, before the original destructor.
#ifdef SHANHAI_MC_26_60
    Level *closing=this;
    loading::localSession.compare_exchange_strong(closing,nullptr);
    auto ticket = current == this ? std::exchange(savewatch::ticket, std::filesystem::path{}) : std::filesystem::path{};
#endif
    if (current == this)
        clearWorld(this);
    origin();
#ifdef SHANHAI_MC_26_60
    if (!ticket.empty()) {
        std::error_code error;
        auto closed=ticket;
        closed.replace_extension(".closed");
        std::filesystem::rename(ticket,closed,error);
        if (error) terrain::log().warn("Save audit: session not marked closed");
    }
#endif
}

} // namespace client
#include "NewWorldCreation.inc"
namespace client {
#ifdef SHANHAI_DEV_TOOLS
void activationStatus(char const *phase, bool ready, char const *reason = nullptr) noexcept {
    // Optional diagnostics must not turn a successful activation into a failure,
    // or replace the exception that caused a hook transaction to roll back.
    try {
        Json status{{"version", shanhai_release::Windows}, {"ready", ready}, {"phase", phase}};
        if (ready)
            status["newWorldsUseKarma"] = creation::enabled;
        if (reason)
            status["reason"] = reason;
        std::ofstream(diagnostics / "activation.json") << status.dump(2);
    } catch (...) {
    }
}
#endif
class Mod {
  public:
    static Mod &getInstance() {
        static Mod m;
        return m;
    }
    bool load() {
        auto &m = terrain::clientMod();
#ifdef SHANHAI_DEV_TOOLS
        diagnostics = m.getModDir() / "diagnostics";
#endif
        std::array<wchar_t, 32768> exe{};
        auto n = GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size()));
        if (!n || n == exe.size())
            return false;
        lab::clientVanillaPath(std::filesystem::path(std::wstring(exe.data(), n)).parent_path() /
                               "data/behavior_packs/vanilla");
#ifdef SHANHAI_DEV_TOOLS
        std::filesystem::create_directories(diagnostics);
        activationStatus("validating", false);
#endif
        if (!creation::supportedFacetLayout()) {
#ifdef SHANHAI_DEV_TOOLS
            activationStatus("failed", false, "Unsupported Minecraft executable");
#endif
            m.getLogger().error("Unsupported Minecraft executable. Expected Windows {}.", GameBuild);
            return false;
        }
        m.getLogger().info("Karma Windows client {} loaded; adapters pending activation",
                           shanhai_release::Windows);
        return true;
    }
    bool enable() {
#ifdef SHANHAI_DEV_TOOLS
        activationStatus("installing", false);
#endif
        try {
            terrain_runtime::HookTransaction hooks;
            activation::install(
                hooks, [] { creation::enable(); }, [] { creation::disable(); },
                [](auto &runtimeHooks) {
#ifdef SHANHAI_MC_26_60
                    runtimeHooks.template add<savegate::ReadGate>("ReadGate");
                    runtimeHooks.template add<savegate::WriteGate>("WriteGate");
                    runtimeHooks.template add<loading::SavedWorldPacks>("SavedWorldPacks");
#endif
                    runtimeHooks.template add<loading::WorldProgress>("WorldProgress");
                    runtimeHooks.template add<WorldOpen>("WorldOpen");
                    runtimeHooks.template add<WorldClose>("WorldClose");
                    terrain::clientHooks(runtimeHooks);
                    lab::clientHooks(runtimeHooks);
                    clouds::install(runtimeHooks);
                });
            listener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerLevelTickEvent>(
                [](auto &e) {
                    if (current != &e.level())
                        return;
                    ++sessionTicks;
                    try {
                        lab::clientTick(e.level());
                        terrain::clientTick(e.level());
                    } catch (std::exception const &ex) {
                        if (++tickErrors == 1 || tickErrors % 200 == 0)
                            terrain::log().error("Karma client tick ({} errors): {}", tickErrors, ex.what());
                    }
#ifdef SHANHAI_DEV_TOOLS
                    if (sessionTicks % (sessionTicks < 3600 ? 20 : 100) == 0)
                        writeStatus(e.level());
#endif
                });
            hooks.commit();
        } catch (std::exception const &error) {
#ifdef SHANHAI_DEV_TOOLS
            activationStatus("failed", false, error.what());
#endif
            throw;
        }
#ifdef SHANHAI_DEV_TOOLS
        activationStatus("enabled", true);
#endif
        terrain::log().info(
            "Karma Windows client fully enabled; creation, terrain, structures and cloud hooks installed");
        return true;
    }
    bool disable() {
        if (current)
            return false;
        creation::disable();
        ll::event::EventBus::getInstance().removeListener(listener);
        mountains::loading::grid.stop();
        loading::WorldProgress::unhook();
#ifdef SHANHAI_MC_26_60
        if (savewatch::worker) { CloseHandle(savewatch::worker); savewatch::worker=nullptr; }
        savegate::WriteGate::unhook();
        savegate::ReadGate::unhook();
        loading::SavedWorldPacks::unhook();
#endif
        WorldOpen::unhook();
        WorldClose::unhook();
        clouds::remove();
        terrain::clientUnhook();
        lab::clientUnhook();
#ifdef SHANHAI_DEV_TOOLS
        activationStatus("disabled", false);
#endif
        return true;
    }
    bool unload() {
        return !current;
    }
};
} // namespace client
LL_REGISTER_MOD(client::Mod, client::Mod::getInstance());
