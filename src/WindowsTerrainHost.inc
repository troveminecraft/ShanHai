// Windows adapter operations compiled in the terrain host translation unit.
ll::mod::NativeMod &clientMod() {
    return Mod::getInstance().self;
}
std::shared_ptr<terrain_kernel::Context> clientRegionalOwner() {
    return publishedSession.load()->kernelContext;
}
void clientPrepare(Level &level, std::filesystem::path const &root, std::string const &name,
                   std::string const &seed, Json const &marker) {
    clientWorldPath = root;
    Base = root / "karma";
    readData();
    worldSession->bind(&level);
    if (marker.value("buildMaxYExclusive", 320) != buildHeight.maxYExclusive ||
        marker.value("generatedMaxYExclusive", 320) != buildHeight.generatedMaxYExclusive)
        throw std::runtime_error("World marker height differs from its immutable terrain profile");
    if (worldSession->nativeData.at("seedManifest").at("terrainSeed").get<std::string>() != seed)
        throw std::runtime_error("Terrain was baked for a different world seed");
    worldName = name;
    auto spawn = metadata.value("spawn", Json::object());
    if (!spawn.is_object() || !spawn.contains("x") || !spawn.contains("z") ||
        !spawn["x"].is_number_integer() || !spawn["z"].is_number_integer())
        spawn = Json::object();
    mountains::loading::grid.terrain(int(std::floor(spawn.value("x", 0) / 16.0)),
                                    int(std::floor(spawn.value("z", 0) / 16.0)));
}
void clientActivate() {
    generated = 0;
    errors = 0;
    flatGenerated = 0;
    voidGenerated = 0;
    observedMinY = 0;
    observedMaxYExclusive = 0;
    observedDetached = 0;
    observedCoalesced = 0;
    observationDrops = 0;
    oldestPendingMs = 0;
    pendingByState.fill(0);
    loadRequests = 0;
    loadReady = 0;
    loadReleased = 0;
    nearPending = farPending = outsidePending = 0;
    arrivalStarts = arrivalResends = arrivalRebinds = arrivalTimeouts = 0;
    viewGapRepairs = viewGapResolved = viewGapResends = 0;
    priorityCalls = 0;
    priorityBoosts = 0;
    mainThread = GetCurrentThreadId();
    startPolarBearSpawning();
    active = true;
}
void clientRelease() {
    clearBiomeLocate();
    stopPolarBearSpawning();
    worldSession->close();
    active = false;
#ifdef SHANHAI_MC_26_60
    auto const &w = worldSession->surface;
    log().info("Surface: columns={} unavailable={} waiting={} meshes={} candidates={} requests={} renderable={} "
               "gapRequests={} gapReady={} publisherResets={}", w.columns, w.unloaded, w.waiting,
               w.meshes, w.suspects, w.requests, w.recovered, viewGapRepairs, viewGapResolved, arrivalResends);
#endif
    unboundedWorld = false;
#ifdef SHANHAI_DEV_TOOLS
    requested = false;
    view.reset();
#endif
    playerStreams.clear();
    glacierWeatherPlayers.clear();
    streamingPolicy = nullptr;
    streamingFocus.store(std::make_shared<std::vector<StreamFocus> const>());
    streamTicks = 0;
    logTicks = 0;
    palette.clear();
    biomes.clear();
    registryOnce = std::make_unique<std::once_flag>();
    {
        std::lock_guard lock(loadMutex);
        loadEvents.clear();
    }
    pendingLoads.clear();
}
void clientTick(Level &level) {
    auto now = Clock::now();
    if (lastTick != Clock::time_point{})
        worldSession->tickGapLatency.observe(
            std::chrono::duration_cast<std::chrono::microseconds>(now - lastTick).count());
    lastTick = now;
    updatePlayerStreaming(level);
#if !defined(SHANHAI_MC_26_60) || defined(SHANHAI_DEV_TOOLS)
    pollLoads(level);
#endif
    glacierWeatherTick(level);
    tickBiomeLocate(level);
}
terrain_runtime::BuildHeight clientHeight() {
    return buildHeight;
}
#ifdef SHANHAI_DEV_TOOLS
Json clientStatus() {
    Json result = {{"world", worldName},
                   {"kernel", NativeRuntime::KernelVersion},
                   {"generatedChunks", generated.load()},
                   {"flatGeneratedChunks", flatGenerated.load()},
                   {"voidGeneratedChunks", voidGenerated.load()},
                   {"terrainErrors", errors.load()},
                   {"buildMaxYExclusive", buildHeight.maxYExclusive},
                   {"generatedMaxYExclusive", buildHeight.generatedMaxYExclusive},
                   {"worldPath", worldPath().string()},
                   {"streaming",
                    {{"loadRequests", loadRequests},
                     {"ready", loadReady},
                     {"pending", pendingLoads.size()},
                     {"gapRepairs", viewGapRepairs},
                     {"gapResolved", viewGapResolved},
                     {"priorityBoosts", priorityBoosts.load()}}}};
    result["polarBears"] = {{"allowed", polarBearAllowed.load()}, {"rejected", polarBearRejected.load()}};
    result["nativeWork"] = workReport();
    result["pipeline"] = pipelineReport();
    result["latency"] = {{"request", latencyJson(worldSession->requestLatency)},
                         {"calculatorQueue", latencyJson(worldSession->queueLatency)},
                         {"compute", latencyJson(worldSession->computeLatency)},
                         {"fill", latencyJson(worldSession->fillLatency)},
                         {"observedReady", latencyJson(worldSession->readyLatency)},
                         {"tickInterval", latencyJson(worldSession->tickGapLatency)}};
    result["streaming"].update(
        {{"nearPending", nearPending},
         {"farPending", farPending},
         {"oldestPendingMs", oldestPendingMs},
         {"calculatorWaiting", worldSession->waitingCalculators.load()},
         {"calculatorBusy", worldSession->busyCalculators.load()},
         {"repairsPerPlayer", terrain_runtime::RepairSlots},
         {"stallSeconds", 8},
         {"frontierRepair", false},
         {"clientMeshMeasured", worldSession->nativeWorkLatency[4].snapshot().count > 0},
         {"calculatorWorkers", worldSession->activeWorkers},
         {"states", Json::array()}});
    for (int i = 0; i < 14; ++i)
        result["streaming"]["states"].push_back({{"name", loadStateName(i)},
                                                 {"pending", pendingByState[i]},
                                                 {"residence", latencyJson(worldSession->stageLatency[i])}});
    result["playerViews"] = Json::array();
    for (auto const &[name, s] : playerStreams)
        result["playerViews"].push_back({{"name", name},
                                         {"chunk", {s.cx, s.cz}},
                                         {"radius", s.viewRadius},
                                         {"unfinished", s.visible.gaps.size()},
                                         {"repairActive", bool(s.patches[0].view)}});
    return result;
}
#endif
void clientHooks(terrain_runtime::HookTransaction &hooks) {
    calibrateStreamingPriority();
#ifdef SHANHAI_DEV_TOOLS
    nativeTimingHooks(hooks);
#endif
    hooks.add<Generate>("terrain::Generate");
    hooks.add<GenerateVoid>("terrain::GenerateVoid");
#if !defined(SHANHAI_MC_26_60) || defined(SHANHAI_DEV_TOOLS)
    hooks.add<ObserveLoad>("terrain::ObserveLoad");
#endif
    hooks.add<StreamPriority>("terrain::StreamPriority");
    secondaryDimensionHooks(hooks);
    biomeLocateHooks(hooks);
#ifdef SHANHAI_MC_26_60
    try {
        hooks.onRollback([] { local_surface::installed = false; });
        hooks.add<local_surface::SurfaceTick>("terrain::SurfaceTick");
        local_surface::installed = true;
    } catch (std::runtime_error const &e) {
        log().warn("Surface: local mesh checks unavailable: {}", e.what());
    }
#endif
}
void clientUnhook() {
#ifdef SHANHAI_MC_26_60
    if (local_surface::installed) {
        local_surface::SurfaceTick::unhook();
        local_surface::installed = false;
    }
#endif
    secondaryDimensionUnhook();
    biomeLocateUnhook();
#ifdef SHANHAI_DEV_TOOLS
    nativeTimingUnhook();
#endif
    Generate::unhook();
    GenerateVoid::unhook();
#if !defined(SHANHAI_MC_26_60) || defined(SHANHAI_DEV_TOOLS)
    ObserveLoad::unhook();
#endif
    StreamPriority::unhook();
}
