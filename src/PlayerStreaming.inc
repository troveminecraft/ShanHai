// Included inside namespace terrain after the engine headers and globals.
std::atomic<ChunkBuildOrderPolicyBase *> streamingPolicy = nullptr;
std::atomic<std::shared_ptr<std::vector<StreamFocus> const>> streamingFocus{
    std::make_shared<std::vector<StreamFocus> const>()};
std::atomic_uint64_t priorityCalls = 0, priorityBoosts = 0;
std::atomic_bool priorityHigherFirst = false, priorityCalibrated = false;
unsigned nearPending = 0, farPending = 0, outsidePending = 0, streamTicks = 0;
uint64_t arrivalStarts = 0, arrivalResends = 0, arrivalRebinds = 0, arrivalTimeouts = 0;
uint64_t viewGapRepairs = 0, viewGapResolved = 0, viewGapResends = 0;
#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
constexpr bool stagedClient = true;
#else
constexpr bool stagedClient = false;
#endif
struct PlayerStream {
#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
    std::unordered_set<uint64_t> reportedVoid;
#endif
    terrain_runtime::StreamPlanner planner;
    terrain_runtime::ArrivalRecovery arrival;
    terrain_runtime::NearChunkWatchdog watchdog;
    int cx = 100000, cz = 100000, ax = 100000, az = 100000;
    bedrock_compat::View here, ahead;
    struct Patch {
        int x = 0, z = 0;
        double started = 0;
        bedrock_compat::View view;
    };
    std::array<Patch, terrain_runtime::RepairSlots> patches;
    uint64_t progress = 0;
    double nextProgressScan = 0;
    terrain_runtime::ViewGapRecovery visible;
    int viewRadius = 0;
    unsigned frontierPending = 0;
#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
    unsigned localPressure = 0;
    double nextPressure = 0;
#endif
    terrain_runtime::StreamingSurvey survey;
    double nextGapResend = 0;
    bool gapResendPending = false;
};
std::unordered_map<std::string, PlayerStream> playerStreams;
bool arrivalReady(ChunkViewSource &source, int cx, int cz) {
    for (int z = cz - 1; z <= cz + 1; ++z)
        for (int x = cx - 1; x <= cx + 1; ++x) {
            auto c = source.getExistingChunk(ChunkPos{x, z});
            if (!c || bedrock_compat::loadState(*c).load() != ChunkState::Loaded)
                return false;
        }
    return true;
}

void calibrateStreamingPriority() {
#ifdef SHANHAI_MC_26_51
    // Native 26.51 server/client scoring takes the minimum of every influence.
    // Offline native-code checks establish near=0, far=141. Live comparisons
    // would be confounded by ticking-area/spawn influences and are not calibration.
    bedrock_compat::generationTaskEntry(0);
    priorityHigherFirst = false;
    priorityCalibrated = true;
    log().info("[区块优先级] 原生低分优先，已启用近处及前方优先");
#else
    ChunkBuildOrderPolicy::Influence i;
    i.position = ChunkPos{0, 0};
    i.parameter = Vec3{0, 0, 0};
    i.type = ChunkBuildOrderPolicy::HintType::Player;
    int nearScore = i.getPriority(ChunkPos{0, 0}), farScore = i.getPriority(ChunkPos{100, 100});
    if (nearScore == farScore)
        throw std::runtime_error("Cannot establish engine chunk priority order");
    priorityHigherFirst = nearScore > farScore;
    priorityCalibrated = true;
    log().info("[区块优先级] 原生近点={} 远点={}，已启用近处及前方优先", nearScore, farScore);
#endif
    std::vector<StreamFocus> test{{0, 0, 8, 0, 128}};
    if (!(streamingScore(0, 0, test) < streamingScore(8, 0, test) &&
          streamingScore(8, 0, test) < streamingScore(-8, 0, test)))
        throw std::runtime_error("Streaming priority invariant failed");
}
LL_TYPE_INSTANCE_HOOK(StreamPriority, ll::memory::HookPriority::Normal, ChunkBuildOrderPolicy,
                      &ChunkBuildOrderPolicy::$getChunkRebuildPriority, int, ChunkPos const &cp) {
    int base = origin(cp);
    if (!active || !priorityCalibrated.load() || this != streamingPolicy.load())
        return base;
    priorityCalls.fetch_add(1, std::memory_order_relaxed);
    auto f = streamingFocus.load();
    if (f->empty())
        return base;
    int score = streamingScore(cp.x, cp.z, *f);
    // Preserve native priorities elsewhere; bounded local promotion also covers
    // the neighbour stages and lighting, since BDS owns the same build policy.
    auto ages = readyAgeCredits.load();
    auto age = ages->find(terrain_runtime::streamingKey(cp.x, cp.z));
    bool visible = std::any_of(f->begin(), f->end(), [&](auto const &p) {
        return inDependencyHalo(cp.x, cp.z, p.x, p.z, p.radius + 8);
    });
    bool critical = std::any_of(f->begin(), f->end(),
                                [&](auto const &p) { return inDependencyHalo(cp.x, cp.z, p.x, p.z, 8); });
    auto priority = age == ages->end() ? terrain_runtime::ReadyPriority{} : age->second;
    if (critical || visible)
        score = terrain_runtime::scheduledStreamingScore(score, priority.ageCredit, critical, priority.state);
    else if (score > 512)
        return base;
    priorityBoosts.fetch_add(1, std::memory_order_relaxed);
    return priorityHigherFirst ? std::max(base, 1000000 - score) : std::min(base, -1000000 + score);
}
void updatePlayerStreaming(Level &level) {
    auto wall = Clock::now();
    double wallSeconds = std::chrono::duration<double>(wall.time_since_epoch()).count();
    streamingClock.tick(wallSeconds);
    worldSession->streamActiveMicros = uint64_t(streamingClock.seconds * 1000000.);
    if (++streamTicks % 4)
        return;
    auto dim = level.getDimension(0).lock();
    if (!dim)
        return;
    streamingPolicy.store(&bedrock_compat::buildPolicy(*dim));
    sampleNativeQueue(bedrock_compat::chunkSource(*dim));
    readyPlayers = 0;
    auto next = std::make_shared<std::vector<StreamFocus>>();
    std::unordered_set<std::string> seen;
    auto now = Clock::now();
    double seconds = streamingClock.seconds;
    unsigned views = 0;
    unsigned optionalViews = 0;
    for (auto const &[_, s] : playerStreams)
        optionalViews += bool(s.ahead) + bool(s.patches[0].view);
    if (lastStreamingWall && wallSeconds - lastStreamingWall > .5)
        streamingBusyUntil = seconds + 2.;
    lastStreamingWall = wallSeconds;
    bool tickBusy = seconds < streamingBusyUntil;
    bool extrasAllowed =
        supplementalBudget.update(pipelinePressure, worldSession->waitingCalculators.load(), tickBusy);
    if (!extrasAllowed)
        ++supplementalThrottles;
    level.forEachPlayer([&](Player &player) {
        if (static_cast<int>(player.getDimensionId()) != 0)
            return true;
        auto name = player.getRealName();
        seen.insert(name);
        auto &s = playerStreams[name];
        auto p = player.getFeetPos();
#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
        // Keep release and diagnostic scheduling identical. The DB request
        // history in the diagnostics build is observational only.
        if (seconds >= s.nextPressure || !s.here) {
            int px = int(std::floor(p.x / 16)), pz = int(std::floor(p.z / 16));
            auto &src = bedrock_compat::chunkSource(*dim);
            s.localPressure = terrain_runtime::nearLoadPressure(px, pz, [&](int x, int z) {
                if (!validChunk(x, z)) return false;
                auto chunk = src.getExistingChunk({x, z});
                return !chunk || bedrock_compat::loadState(*chunk).load() != ChunkState::Loaded;
            });
            s.nextPressure = seconds + .5;
        }
        unsigned localPending = s.localPressure;
#else
        unsigned localPending = nearPending;
#endif
        bool firstSample = !s.planner.sampled;
        auto motion =
            s.planner.update(p.x, p.z, std::chrono::duration<double>(now.time_since_epoch()).count(),
                             worldSession->waitingCalculators.load(), localPending);
        int cx = int(std::floor(p.x / 16)), cz = int(std::floor(p.z / 16)),
            ax = int(std::floor(motion.aheadX / 16)), az = int(std::floor(motion.aheadZ / 16));
        if (validChunk(cx, cz)) {
            next->push_back(
                {p.x / 16.0, p.z / 16.0, motion.aheadX / 16.0, motion.aheadZ / 16.0, motion.speed});
            next->back().radius =
                terrain_runtime::recoveryViewRadius(int(bedrock_compat::viewRadius(player)));
        }
        bool arrival = motion.teleport || firstSample || !s.here;
        if (arrival) {
            s.here.reset();
            s.ahead.reset();
            s.visible.gaps.clear();
            s.survey.reset();
            s.frontierPending = 0;
            s.nextProgressScan = 0;
#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
            s.nextPressure = 0;
            localPending = 33;
#endif
            for (auto &v : s.patches)
                v.view.reset();
            s.gapResendPending = false;
#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
            s.arrival.begin(seconds, firstSample);
#else
            s.arrival.begin(seconds);
#endif
            ++arrivalStarts;
        } else if (motion.turned)
            s.ahead.reset();
        // Keep a complete dependency halo. Far legacy references are released when
        // the player moves, leaves, or exceeds the finite custom test world.
        if (!validChunk(cx, cz) || views++ >= 4) {
            s.here.reset();
            s.ahead.reset();
            s.visible.gaps.clear();
            for (auto &patch : s.patches)
                patch.view.reset();
            s.gapResendPending = false;
            s.arrival.active = false;
            return true;
        }
        auto move = [&](bedrock_compat::View &v, int x, int z) {
            if (!v)
                v = bedrock_compat::deferredView(bedrock_compat::chunkSource(*dim));
            v->move(BlockPos{(x - 8) * 16, 0, (z - 8) * 16}, BlockPos{(x + 9) * 16 - 1, 0, (z + 9) * 16 - 1},
                    false, ChunkSourceViewGenerateMode::GenerateAll, {}, nullptr);
        };
        if (!s.here || cx != s.cx || cz != s.cz) {
            s.arrival.readySince = -1;
            move(s.here, cx, cz);
            s.cx = cx;
            s.cz = cz;
        }
        bool ready = arrivalReady(*s.here, cx, cz);
#ifdef KARMA_CLIENT
        if (mountains::loading::grid.active())
            mountains::loading::grid.sample(cx, cz, [&](int dx, int dz) {
                auto c = s.here->getExistingChunk({cx + dx, cz + dz});
                if (!c) return 0;
                int state = NativeChunkStates::canonical(int(bedrock_compat::loadState(*c).load()));
                return state >= 13 ? 4 : state >= 10 ? 3 : state >= 4 ? 2 : 1;
            }, ready);
#endif
        if (ready)
            ++readyPlayers;
        for (auto &patch : s.patches)
            if (patch.view &&
                (seconds - patch.started >= 45 ||
                 std::max(std::abs(patch.x - cx), std::abs(patch.z - cz)) >
                     terrain_runtime::recoveryViewRadius(int(bedrock_compat::viewRadius(player)))))
                patch.view.reset();
        // Track the entire dependency halo, not just the final central state. A
        // stationary TerrainGenerated chunk may be waiting on progressing neighbours.
        if (!ready && s.arrival.active && seconds >= s.nextProgressScan) {
            s.nextProgressScan = seconds + 1.;
            uint64_t signature = 1469598103934665603ULL;
            for (int z = cz - 8; z <= cz + 8; ++z)
                for (int x = cx - 8; x <= cx + 8; ++x) {
                    auto c = s.here->getExistingChunk({x, z});
                    signature =
                        (signature ^ uint64_t(c ? int(bedrock_compat::loadState(*c).load()) + 1 : 0)) *
                        1099511628211ULL;
                }
            s.progress = signature;
        }
        // Observe the full view, but do not generate the unrequested frontier.
        // Repair only stalled existing jobs or missing chunks enclosed by ready rows/columns.
        // Readiness always comes from BDS; never mark unfinished chunks as Loaded.
        int radius = terrain_runtime::recoveryViewRadius(int(bedrock_compat::viewRadius(player)));
        auto &source = bedrock_compat::chunkSource(*dim);
        auto sample = [&](int x, int z) {
            if (!validChunk(x, z)) return -2;
            auto c = source.getExistingChunk({x, z});
            if (!c) return -1;
            int state = NativeChunkStates::canonical(int(bedrock_compat::loadState(*c).load()));
#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
            if (state == 13) {
                int dx = x - cx, dz = z - cz;
                // A player-cleared bottom is also possible. Report only.
                if (dx*dx+dz*dz<=64 && s.reportedVoid.size()<128) {
                    auto key=(uint64_t(uint32_t(x))<<32)|uint32_t(z);
                    auto emptyBase=[&] {
                        for (int y : {-64,-58,-50})
                            for (int k : {2,8,13})
                                if (!c->getBlock(ChunkBlockPos{BlockPos{k,y,15-k},-64}).isAir())
                                    return false;
                        return true;
                    };
                    if (!s.reportedVoid.contains(key) && emptyBase()) {
                        s.reportedVoid.insert(key);
                        log().warn("Save audit: possible missing base chunk=({},{}) samples=9 action=none",x,z);
                    }
                }
            }
#endif
            return state;
        };
        if (s.survey.sample(cx, cz, radius, seconds, stagedClient ? terrain_runtime::StreamingSurvey::slice : 16641, sample)) {
            s.viewRadius = radius;
            s.frontierPending = s.survey.publish(s.visible, cx, cz, seconds);
            terrain_runtime::EnclosedBacklog backlog;
            if constexpr (stagedClient)
                for (auto const &[key, gap] : s.visible.gaps)
                    if (gap.dormant(seconds)) backlog.include(gap.state);
            bool quietRepair = backlog.canRepair(pipelinePressure, worldSession->waitingCalculators.load(), tickBusy);
            // Only replace the near-pressure gate when stalled enclosed gaps
            // account for the backlog. Retain the live native queue and worker gates.
            bool constrained = !extrasAllowed || localPending > 32;
            if (quietRepair && localPending > 32) {
                auto activeNear = terrain_runtime::nearLoadPressure(cx, cz, [&](int x, int z) {
                    if (!validChunk(x, z)) return false;
                    auto chunk = source.getExistingChunk({x, z});
                    int state = chunk ? NativeChunkStates::canonical(int(bedrock_compat::loadState(*chunk).load())) : -1;
                    if (state == 13) return false;
                    return !s.visible.dormantAt(x, z, state, seconds);
                });
                quietRepair = activeNear <= 32;
            }
            bool canRepair = ready && (quietRepair || (extrasAllowed &&
                terrain_runtime::allowSupplementalLoading(ready, worldSession->waitingCalculators.load(),
                                                          localPending, tickBusy)));
            for (auto &patch : s.patches) {
                if (patch.view) {
                    bool done = true;
                    for (int z = patch.z - terrain_runtime::RepairCoreRadius;
                         z <= patch.z + terrain_runtime::RepairCoreRadius; ++z)
                        for (int x = patch.x - terrain_runtime::RepairCoreRadius;
                             x <= patch.x + terrain_runtime::RepairCoreRadius; ++x) {
                            auto c = patch.view->getExistingChunk({x, z});
                            done &= c && bedrock_compat::loadState(*c).load() == ChunkState::Loaded;
                        }
                    if (done)
                        ++viewGapResolved;
                    if (done || seconds - patch.started >= 45 ||
                        std::max(std::abs(patch.x - cx), std::abs(patch.z - cz)) > radius)
                        patch.view.reset();
                }
                std::vector<std::pair<int, int>> occupied;
                for (auto const &p : s.patches)
                    if (p.view)
                        occupied.emplace_back(p.x, p.z);
                bool yieldAhead = quietRepair && s.ahead && optionalViews == 1;
                if (!patch.view && (optionalViews == 0 || yieldAhead) && canRepair)
                    if (auto gap = s.visible.next(seconds, cx, cz, occupied, yieldAhead || constrained)) {
                        // An earlier slice can already be obsolete at the end of the sweep.
                        if (stagedClient && sample(gap->x, gap->z) != gap->state) {
                            s.visible.gaps.erase(terrain_runtime::ViewGapRecovery::key(gap->x, gap->z));
                            continue;
                        }
                        if (yieldAhead) {
                            s.ahead.reset();
                            --optionalViews;
                        }
                        patch.x = gap->x;
                        patch.z = gap->z;
                        patch.started = seconds;
                        patch.view = bedrock_compat::deferredView(bedrock_compat::chunkSource(*dim));
                        // Keep eight dependency rings OUTSIDE the entire 5x5 repaired core.
                        constexpr int halo = terrain_runtime::RepairDependencyRadius;
                        patch.view->move(
                            BlockPos{(patch.x - halo) * 16, 0, (patch.z - halo) * 16},
                            BlockPos{(patch.x + halo + 1) * 16 - 1, 0, (patch.z + halo + 1) * 16 - 1}, false,
                            ChunkSourceViewGenerateMode::GenerateAll, {}, nullptr);
                        s.visible.requested(*gap, seconds);
                        ++viewGapRepairs;
                        ++optionalViews;
                    }
            }
            // Native publication sends newly completed chunks. Do not resend the entire
            // view per repaired patch: that amplifies bandwidth during normal flight.
        }
        if (s.watchdog.poll(cx, cz, seconds, ready, s.arrival.active)) {
            s.arrival.begin(seconds);
            ++arrivalStarts;
            log().warn("[就近加载] {} ({},{}) 停留后近邻仍未就绪，启动一次有界恢复", name, cx, cz);
        }
        using Action = terrain_runtime::ArrivalRecovery::Action;
        bool joining = s.arrival.active && s.arrival.initialJoin;
        auto action = s.arrival.poll(seconds, ready, s.progress, tickBusy, stagedClient);
        if (joining && !s.arrival.active && action == Action::None)
            log().info("Loading join ({},{}) near=ready kept publisher frontierPending={}",cx,cz,s.frontierPending);
        switch (action) {
        case Action::Rebind: {
            bedrock_compat::View renewed;
            move(renewed, cx, cz);
            s.here = std::move(renewed);
            ++arrivalRebinds;
            log().warn("[传送加载] {} ({},{}) 近邻依赖连续 8 秒无阶段进展，重新请求依赖范围（仅一次）", name,
                       cx, cz);
            break;
        }
        case Action::Resend:
            bedrock_compat::resendChunks(player);
            ++arrivalResends;
            log().info("[传送加载] {} ({},{}) 近邻已就绪，已请求重发玩家区块", name, cx, cz);
            break;
        case Action::Timeout:
            ++arrivalTimeouts;
            log().warn("[传送加载] {} ({},{}) 30 秒仍未就绪；保留正常加载，停止自动重试", name, cx, cz);
            break;
        default:
            break;
        }
        if (!unboundedWorld) {
            ax = std::clamp(ax, -Half, Half - 1);
            az = std::clamp(az, -Half, Half - 1);
        }
        if ((s.ahead || optionalViews == 0) && extrasAllowed &&
            terrain_runtime::allowSupplementalLoading(ready, worldSession->waitingCalculators.load(),
                                                      localPending, tickBusy) &&
            !s.patches[0].view && motion.allowAhead && std::max(std::abs(ax - cx), std::abs(az - cz)) >= 3) {
            if (!s.ahead || std::max(std::abs(ax - s.ax), std::abs(az - s.az)) >= 2) {
                if (!s.ahead)
                    ++optionalViews;
                move(s.ahead, ax, az);
                s.ax = ax;
                s.az = az;
            }
        } else if (s.ahead) {
            s.ahead.reset();
            if (optionalViews)
                --optionalViews;
        }
        if (!next->empty()) {
            auto &f = next->back();
            f.repair = bool(s.patches[0].view);
            f.repairX = s.patches[0].x;
            f.repairZ = s.patches[0].z;
            f.repair2 = false;
        }
        return true;
    });
    for (auto it = playerStreams.begin(); it != playerStreams.end();)
        if (!seen.contains(it->first))
            it = playerStreams.erase(it);
        else
            ++it;
#ifdef SHANHAI_DEV_TOOLS
    if (next->empty() && requested)
        next->push_back({double(probeX), double(probeZ), double(probeX), double(probeZ), 0});
#endif
    pipelinePressure.postprocess = pipelinePressure.unfinished = 0;
    frontierPendingTotal = 0;
    for (auto const &[_, s] : playerStreams)
        frontierPendingTotal += s.frontierPending;
#ifdef SHANHAI_DEV_TOOLS
    struct Stalled {
        int x, z, state;
        double age;
    };
    std::vector<Stalled> stalled;
#endif
    for (auto const &[_, s] : playerStreams)
        for (auto const &[key, g] : s.visible.gaps) {
            ++pipelinePressure.unfinished;
            if (g.state >= 2 && g.state < 13)
                ++pipelinePressure.postprocess;
#ifdef SHANHAI_DEV_TOOLS
            if (seconds - g.since >= 5)
                stalled.push_back({g.x, g.z, g.state, seconds - g.since});
#endif
        }
#ifdef SHANHAI_DEV_TOOLS
    std::sort(stalled.begin(), stalled.end(), [](auto const &a, auto const &b) { return a.age > b.age; });
    std::vector<uint64_t> watched;
    stalledChunkSample = Json::array();
    for (size_t i = 0; i < std::min<size_t>(16, stalled.size()); ++i) {
        auto const &c = stalled[i];
        watched.push_back(terrain_runtime::streamingKey(c.x, c.z));
        Json queued = Json::array();
        for (auto const &q : nativeReadySample)
            if (q.x == c.x && q.z == c.z)
                queued.push_back(NativeChunkStates::canonical(q.state));
        // Surrounding state evidence is explicitly a probe, not an invented engine
        // dependency list. Failed native predicates are separately captured below.
        Json neighbours = Json::array();
        for (int z = c.z - 1; z <= c.z + 1; ++z)
            for (int x = c.x - 1; x <= c.x + 1; ++x) {
                if (x == c.x && z == c.z)
                    continue;
                auto n = bedrock_compat::chunkSource(*dim).getExistingChunk({x, z});
                neighbours.push_back(
                    {x, z, n ? NativeChunkStates::canonical(int(bedrock_compat::loadState(*n).load())) : -1});
            }
        stalledChunkSample.push_back({{"chunk", {c.x, c.z}},
                                      {"state", c.state},
                                      {"activeStageSeconds", c.age},
                                      {"queuedExpectedStates", queued},
                                      {"neighbourProbe", neighbours}});
    }
    recordPipelineHistory(wallSeconds);
    worldSession->pipelineTrace.watch(watched);
#endif
    streamingFocus.store(std::shared_ptr<std::vector<StreamFocus> const>(next));
    // Native task completion already launches successors. Only wake a sampled
    // queue that remains idle; never add another pump while tasks are in flight.
    if (idleQueuePump.poll(seconds, pipelinePressure.queueSampleValid, pipelinePressure.queued,
                           nativeInFlight)) {
        ++queuePumps;
        bedrock_compat::chunkSource(*dim).checkAndLaunchChunkGenerationTasks(false);
    }
}
