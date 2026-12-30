#ifdef KARMA_CLIENT
LL_TYPE_INSTANCE_HOOK(ClientMeshTiming, ll::memory::HookPriority::Normal, RenderChunkBuilder,
                      &RenderChunkBuilder::build, void, RenderChunkGeometry &geometry, bool lightingType,
                      BakedBlockLightType forExport, bool capabilities,
                      mce::framebuilder::FrameLightingModelCapabilities const &models) {
    auto owner = publishedSession.load();
    auto observing = owner->tasks.tryEnter();
    auto *source = mLocalSource.get();
    auto *dimension = source ? static_cast<Dimension *>(source->mDimension) : nullptr;
    // The renderer owns a ClientLevel, not the integrated server Level bound to
    // TerrainSession. Comparing their addresses suppresses every mesh sample.
    // Hold only the session task lease; never mutate either level here. These
    // timings cover active client Overworld builders, not server publication/GPU.
    if (!observing || !active || !dimension || static_cast<int>(dimension->getDimensionId()) != 0) {
        origin(geometry, lightingType, forExport, capabilities, models);
        return;
    }
    auto position = *geometry.mPosition;
    owner->meshSections.record(position.x, position.y, position.z, false, 0);
    auto start = Clock::now();
    origin(geometry, lightingType, forExport, capabilities, models);
    // Builder duration only; GPU upload/queue visibility is not measured here.
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
    owner->nativeWorkLatency[4].observe(us);
    owner->meshSections.record(position.x, position.y, position.z, true,
                               unsigned(geometry.mFlags->to_ulong()), us);
}
#endif
