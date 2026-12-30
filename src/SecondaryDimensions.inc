#if defined(KARMA_CLIENT) || !defined(SHANHAI_MC_26_51)
namespace dimension_factory = terrain_runtime::dimension_factory;
bedrock_compat::DimensionFactoryBranch secondaryFactories[2];

LevelData const *inheritedOverworldVoid(Dimension &dimension, char const *name) {
    auto &level = bedrock_compat::level(dimension);
    if (!active.load())
        return nullptr;
#ifdef KARMA_CLIENT
    if (!publishedSession.load()->belongsTo(&level))
        return nullptr;
#else
    if (bedrock_compat::levelName(level.getLevelData()) != worldName)
        return nullptr;
#endif
    auto const &definitions = *level.getDimensionManager().mDimensionDefinitionGroup->mDimensionDefinitions;
    auto primary = definitions.find("minecraft:overworld");
    if (primary == definitions.end() || primary->second.mGeneratorType != GeneratorType::Void ||
        definitions.contains(name))
        return nullptr;
    return &level.getLevelData();
}

#if defined(KARMA_CLIENT) && defined(SHANHAI_MC_26_60)
// The 26.60 client does not export these overrides. They are the two factory
// functions whose Void branches DimensionFactoryBranches pins (sites[0]/[1]),
// verified by dimension_factory::matches before the hooks are installed.
inline uintptr_t nativeFactoryEntry(uint32_t rva) {
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + rva;
}
#define SHANHAI_NETHER_FACTORY nativeFactoryEntry(dimension_factory::windows2660NetherCreate)
#define SHANHAI_END_FACTORY nativeFactoryEntry(dimension_factory::windows2660EndCreate)
#else
#define SHANHAI_NETHER_FACTORY &NetherDimension::$createGenerator
#define SHANHAI_END_FACTORY &TheEndDimension::$createGenerator
#endif
LL_TYPE_INSTANCE_HOOK(NativeNetherFactory, ll::memory::HookPriority::Normal, NetherDimension,
                      SHANHAI_NETHER_FACTORY, std::unique_ptr<WorldGenerator>,
                      br::worldgen::StructureSetRegistry const &registry) {
    return secondaryFactories[0].create(inheritedOverworldVoid(*this, "minecraft:nether"),
                                        [&] { return origin(registry); });
}
LL_TYPE_INSTANCE_HOOK(NativeEndFactory, ll::memory::HookPriority::Normal, TheEndDimension,
                      SHANHAI_END_FACTORY, std::unique_ptr<WorldGenerator>,
                      br::worldgen::StructureSetRegistry const &registry) {
    return secondaryFactories[1].create(inheritedOverworldVoid(*this, "minecraft:the_end"),
                                        [&] { return origin(registry); });
}

void secondaryDimensionHooks(terrain_runtime::HookTransaction &hooks) {
#if !defined(KARMA_CLIENT)
    constexpr auto image = dimension_factory::bds2620;
#elif defined(SHANHAI_MC_26_60)
    constexpr auto image = dimension_factory::windows2660;
#elif defined(SHANHAI_MC_26_51)
    constexpr auto image = dimension_factory::windows2651;
#else
    constexpr auto image = dimension_factory::windows2620;
#endif
    auto *base = reinterpret_cast<uint8_t *>(GetModuleHandleW(nullptr));
    auto read = [&](uint32_t rva, void *bytes, size_t n) {
        SIZE_T got{};
        return ReadProcessMemory(GetCurrentProcess(), base + rva, bytes, n, &got) && got == n;
    };
    if (!dimension_factory::matches(image, read))
        throw std::runtime_error("Unsupported Nether/End generator instructions");
    for (size_t i = 0; i < image.sites.size(); ++i) {
        hooks.onRollback([i] { secondaryFactories[i].remove(); });
        secondaryFactories[i].install(base, image.sites[i]);
    }
    hooks.add<NativeNetherFactory>("native Nether generator selection");
    hooks.add<NativeEndFactory>("native End generator selection");
}
void secondaryDimensionUnhook() {
    NativeEndFactory::unhook();
    NativeNetherFactory::unhook();
    for (auto &branch : secondaryFactories)
        branch.remove();
}
#else
void secondaryDimensionHooks(terrain_runtime::HookTransaction &) {}
void secondaryDimensionUnhook() {}
#endif
