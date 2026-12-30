// Reserve ordinals for the mountains&seas biome executor. The Windows client
// advertises these IDs in a separate enum attached to locate's biome argument.
constexpr int ModBiomeEnumBase = 0x4000;
bool modBiomeWorld(Level const *level) {
#ifdef KARMA_CLIENT
    return active && publishedSession.load()->belongsTo(level);
#else
    return active && level && bedrock_compat::levelName(level->getLevelData()) == worldName;
#endif
}
bool locateChinese(CommandOrigin const &origin) {
    if (auto *entity = origin.getEntity(); entity && entity->isPlayer()) {
#ifndef SHANHAI_MC_26_60
        if (auto connection = static_cast<Player *>(entity)->getConnectionRequest())
            return terrain_runtime::biome_catalog::chinese(connection->getLanguageCode());
#endif
#ifdef KARMA_CLIENT
        return terrain_runtime::biome_catalog::chinese(*getI18n().getCurrentLanguage()->mCode);
#endif
    }
    return false;
}
struct BiomeLocateRequest {
    std::shared_ptr<Session> owner;
    mce::UUID player;
    bool toPlayer = false, chinese = false;
    int catalogId = -1;
    std::unique_ptr<terrain_runtime::BiomeSearchJob> job;
};
std::unique_ptr<BiomeLocateRequest> biomeLocateRequest;
std::shared_ptr<terrain_runtime::BiomeSearchState> biomeSearchState;
std::weak_ptr<Session> biomeSearchOwner;
void clearBiomeLocate() {
    biomeLocateRequest.reset();
    biomeSearchState.reset();
    biomeSearchOwner.reset();
}

#ifdef SHANHAI_MC_26_60
static_assert(sizeof(AutoCompleteOption) == 128 && offsetof(LocateCommand, mSubcommand) == 32);
#define MS_SETUP (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + terrain_runtime::sites2660::setup.offset)
#define MS_EXECUTE (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + terrain_runtime::sites2660::execute.offset)
#else
#define MS_SETUP &LocateCommand::setup
#define MS_EXECUTE &LocateCommand::$execute
#endif
LL_STATIC_HOOK(LocateBiomeSetup, ll::memory::HookPriority::Normal, MS_SETUP, void,
               CommandRegistry &registry, Level const &level) {
    origin(registry, level);
    try {
        auto signature = registry.mSignatures.find("locate");
        if (signature == registry.mSignatures.end())
            throw std::runtime_error("locate signature missing");
        std::string enumName;
        for (auto const &overload : signature->second.overloads)
            for (auto const &param : overload.params)
                if (param.mName == "biome" && param.mEnumNameOrPostfix)
                    enumName = param.mEnumNameOrPostfix;
        auto found = registry.mEnumLookup.find(enumName);
        if (enumName.empty() || found == registry.mEnumLookup.end())
            throw std::runtime_error("locate biome enum missing");
        auto index = found->second;
        auto &enumeration = registry.mEnums.at(index);
        auto const &all = terrain_runtime::biome_catalog::entries();
        auto ourEntry = [&](auto const &value) {
            auto slot = value.second - ModBiomeEnumBase;
            return slot < all.size() && value.first < registry.mEnumValues.size() &&
                   terrain_runtime::biome_catalog::find(registry.mEnumValues[value.first]) ==
                       static_cast<int>(slot);
        };
        // A reused registry must not retain a previous mod world's candidates.
        std::erase_if(enumeration.values, ourEntry);
        if (!modBiomeWorld(&level))
            return;
        auto session = publishedSession.load();
        std::vector<std::pair<std::string, uint64>> values;
        bool elevation = session->nativeData.at("config").value("elevationRevision", 0) >= 1;
        for (size_t i = 0; i < all.size(); ++i)
            if (terrain_runtime::biome_catalog::available(all[i], metadata.at("biomeNames").size(),
                                                          elevation))
                values.emplace_back(all[i].id(), ModBiomeEnumBase + i);
        auto originalValues = enumeration.values;
        auto type = enumeration.type;
        auto parse = enumeration.parse;
#ifndef KARMA_CLIENT
        enumeration.values.clear();
#endif
        try {
            registry._addEnumValuesInternal(enumName, values, type, parse);
        } catch (...) {
            registry.mEnums.at(index).values = std::move(originalValues);
            throw;
        }
        session->bind(&level);
#ifdef SHANHAI_DEV_TOOLS
        Json registered = Json::array();
        for (auto const &value : registry.mEnums.at(index).values)
            if (ourEntry(value))
                registered.push_back(
                    {{"name", registry.mEnumValues.at(value.first)}, {"value", value.second}});
        std::ofstream(Base / "biome-command-catalog.json")
            << Json{{"world", worldName}, {"enum", enumName}, {"entries", registered}}.dump(2);
#endif
        log().info("Registered {} peakarma biome candidates for {}", values.size(), worldName);
    } catch (std::exception const &e) {
        log().error("Biome command catalog registration failed: {}", e.what());
    }
}

LL_TYPE_INSTANCE_HOOK(LocateModBiome, ll::memory::HookPriority::Normal, LocateCommand,
                      MS_EXECUTE, void, CommandOrigin const &commandOrigin,
                      CommandOutput &output) {
    auto session = publishedSession.load();
    auto *dimension = commandOrigin.getDimension();
    if (mSubcommand != LocateSubcommand::Biome) {
        origin(commandOrigin, output);
        return;
    }
    bool zh = locateChinese(commandOrigin);
    auto message = [zh](char const *en, char const *cn) { return zh ? cn : en; };
    int id = int(mBiome) - ModBiomeEnumBase;
    auto const &all = terrain_runtime::biome_catalog::entries();
    if (!modBiomeWorld(commandOrigin.getLevel()) || !dimension || int(dimension->getDimensionId()) != 0) {
        if (id >= 0 && size_t(id) < all.size())
            output.error(
                message("mountains&seas: these biomes can only be located in a mountains&seas overworld.",
                        "山&海：这些群系只能在山海存档的主世界中检索。"));
        else
            origin(commandOrigin, output);
        return;
    }
    if (id < 0 || size_t(id) >= all.size()) {
        output.error(message("mountains&seas: choose a peakarma: biome from the command suggestions.",
                             "山&海：请从命令候选中选择 peakarma: 群系。"));
        return;
    }
    if (biomeLocateRequest) {
        output.error(message("mountains&seas: another biome search is running.",
                             "山&海：已有群系检索正在进行，请等待结果。"));
        return;
    }
    try {
        auto lease = session->tasks.tryEnter();
        if (!lease) {
            output.error(message("mountains&seas: this world is closing.", "山&海：当前世界正在关闭。"));
            return;
        }
        if (!terrain_runtime::biome_catalog::available(
                all[id], metadata.at("biomeNames").size(),
                session->nativeData.at("config").value("elevationRevision", 0) >= 1)) {
            output.error(message("mountains&seas: this biome is unavailable in this world's terrain recipe.",
                                 "山&海：当前存档的地形配方不包含这个群系。"));
            return;
        }
        auto request = std::make_unique<BiomeLocateRequest>();
        request->owner = session;
        request->catalogId = id;
        request->chinese = zh;
        if (auto *entity = commandOrigin.getEntity(); entity && entity->isPlayer()) {
            request->player = static_cast<Player *>(entity)->getUuid();
            request->toPlayer = true;
        }
        auto pos = commandOrigin.getBlockPosition();
        if (biomeSearchOwner.lock() != session) {
            biomeSearchState = std::make_shared<terrain_runtime::BiomeSearchState>();
            biomeSearchOwner = session;
        }
        request->job = std::make_unique<terrain_runtime::BiomeSearchJob>(
            session->nativeData, pos.x, pos.z, std::vector{id}, generationMode.unbounded,
            [] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); }, true,
            biomeSearchState);
        biomeLocateRequest = std::move(request);
        output.success("{} — {}: {}", all[id].id(), all[id].title(zh), all[id].description(zh));
        output.success(
            message("mountains&seas: searching this world in the background; coordinates will follow.",
                    "山&海：正在后台检索当前存档，完成后显示坐标。"));
    } catch (std::exception const &e) {
        output.error(message("mountains&seas: biome search could not start.", "山&海：群系检索启动失败。"));
        log().error("Biome locate start failed: {}", e.what());
    }
}
void tickBiomeLocate(Level &level) {
    if (!biomeLocateRequest)
        return;
    auto &request = *biomeLocateRequest;
    if (!request.owner->belongsTo(&level) || request.owner != publishedSession.load()) {
        clearBiomeLocate();
        return;
    }
    if (!request.job->done())
        return;
    auto const &r = request.job->get();
    std::string message;
    bool zh = request.chinese;
    if (!r.error.empty()) {
        message = zh ? "§c[山&海] 群系检索失败，请查看日志。"
                     : "§c[mountains&seas] Biome search failed; see the log.";
        log().error("Biome locate failed: {}", r.error);
    } else if (r.found) {
        auto p = *r.found;
        auto const &biome = terrain_runtime::biome_catalog::entries().at(request.catalogId);
        message = fmt::format("§b[{}] {} — {}: {} {} {}\n{}", zh ? "山&海" : "mountains&seas", biome.id(),
                              biome.title(zh), p[0], p[1], p[2], biome.description(zh));
    } else if (r.interrupted)
        message =
            zh ? "§e[山&海] 本次检索达到时间或采样上限，尚未找到匹配群系。可换个位置再试。"
               : "§e[mountains&seas] Search time or sample limit reached. No match yet; try another position.";
    else
        message =
            zh ? fmt::format("§e[山&海] 周围 {} 格的采样范围内未找到匹配群系。", r.radius)
               : fmt::format("§e[mountains&seas] No matching biome in the sampled area within {} blocks.",
                             r.radius);
    if (request.toPlayer)
        level.forEachPlayer([&](Player &player) {
            if (player.getUuid() == request.player)
                player.sendMessage(message);
            return true;
        });
    else
        log().warn("Biome locate result: {}", message);
    log().info("Biome locate {}: samples={}, radius={}, interrupted={}", request.catalogId, r.samples,
               r.radius, r.interrupted);
    biomeLocateRequest.reset(); // Keep only this world's bounded search caches.
}

#ifdef KARMA_CLIENT
namespace locate_suggestions = terrain_runtime::locate_suggestions;

bool advertisesModLocate(CommandRegistry const &registry) {
    auto signature = registry.mSignatures.find("locate");
    if (signature == registry.mSignatures.end())
        return false;
    for (auto const &overload : signature->second.overloads)
        for (auto const &param : overload.params) {
            if (param.mName != "biome")
                continue;
            auto symbol = param.mEnumOrPostfixSymbol;
            auto index = symbol.toIndex();
            if (!(symbol.mValue & CommandRegistry::Symbol::EnumBit) || index >= registry.mEnums.size())
                continue;
            auto const &group = registry.mEnums[index];
            if (group.name.starts_with(locate_suggestions::enumPrefix))
                return true;
            // A server running an earlier release advertises the same IDs under "Biome".
            if (std::any_of(group.values.begin(), group.values.end(), [&](auto const &value) {
                    return value.first < registry.mEnumValues.size() &&
                           registry.mEnumValues[value.first] == locate_suggestions::catalogMarker;
                }))
                return true;
        }
    return false;
}

LL_TYPE_INSTANCE_HOOK(LocateBiomeCommandPacket, ll::memory::HookPriority::Normal, CommandRegistry,
                      &CommandRegistry::serializeAvailableCommands, AvailableCommandsPacket) {
    auto packet = origin();
    if (active.load()) {
        using Symbol = CommandRegistry::Symbol;
        locate_suggestions::scopeAdvertisedEnum(packet, Symbol::EnumBit, Symbol::NonTerminalBit - 1);
    }
    return packet;
}

#ifdef SHANHAI_MC_26_60
// Use the registry path, excluding the independent player mention handler.
LL_TYPE_INSTANCE_HOOK(LocateBiomeDescriptions, ll::memory::HookPriority::Normal, CommandRegistry,
                      (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + terrain_runtime::sites2660::complete.offset),
                      std::unique_ptr<AutoCompleteInformation>, CommandOrigin const &commandOrigin,
                      std::string const &commandLine, uint cursor) {
    auto result = origin(commandOrigin, commandLine, cursor);
    auto &registry = *this;
    constexpr bool playerMention = false;
#else
LL_TYPE_INSTANCE_HOOK(LocateBiomeDescriptions, ll::memory::HookPriority::Normal, IntellisenseHandler,
                      &IntellisenseHandler::_getAutoCompleteOptions, std::unique_ptr<AutoCompleteInformation>,
                      CommandOrigin const &commandOrigin, std::string const &commandLine, uint cursor,
                      CommandRegistry &registry, bool playerMention) {
    auto result = origin(commandOrigin, commandLine, cursor, registry, playerMention);
#endif
    if (!result || playerMention)
        return result;
    auto &options = *result->possibilities;
    bool editing = locate_suggestions::editingBiome(commandLine, cursor);
    // Nested commands already use the scoped enum. Keep their localized descriptions.
    if (!editing && std::none_of(options.begin(), options.end(), [](auto const &option) {
            return locate_suggestions::optionId(*option.tabCompleteText).starts_with("peakarma:") ||
                   locate_suggestions::optionId(*option.visualText).starts_with("peakarma:");
        }))
        return result;
    // The local save marker is validated before activation. A remote client can
    // identify the same catalogue from the command grammar sent by its server.
    if (!active.load() && !advertisesModLocate(registry))
        return result;
    if (editing)
        locate_suggestions::hideVanilla(options);
    if (options.empty())
        return result;
    bool zh = terrain_runtime::biome_catalog::chinese(*getI18n().getCurrentLanguage()->mCode);
    for (auto &option : options) {
        int id = terrain_runtime::biome_catalog::find(locate_suggestions::optionId(*option.tabCompleteText));
        if (id < 0)
            id = terrain_runtime::biome_catalog::find(locate_suggestions::optionId(*option.visualText));
        if (id < 0)
            continue;
        auto const &biome = terrain_runtime::biome_catalog::entries()[id];
        option.description = biome.title(zh) + " — " + biome.description(zh);
    }
    return result;
}
#endif
void biomeLocateHooks(terrain_runtime::HookTransaction &hooks) {
    hooks.add<LocateBiomeSetup>("terrain::LocateBiomeSetup");
    hooks.add<LocateModBiome>("terrain::LocateModBiome");
#ifdef KARMA_CLIENT
    hooks.add<LocateBiomeCommandPacket>("terrain::LocateBiomeCommandPacket");
    hooks.add<LocateBiomeDescriptions>("terrain::LocateBiomeDescriptions");
#endif
}
void biomeLocateUnhook() {
    clearBiomeLocate();
    LocateModBiome::unhook();
    LocateBiomeSetup::unhook();
#ifdef KARMA_CLIENT
    LocateBiomeDescriptions::unhook();
    LocateBiomeCommandPacket::unhook();
#endif
}

#undef MS_SETUP
#undef MS_EXECUTE
