// Runs only after the local Overworld coordinator tick. Never read a client
// chunk from the integrated server tick, or hold a renderer object between ticks.
namespace local_surface {
using Watch = terrain_runtime::SurfaceWatch;
using Section = Watch::Section;
using Evidence = Watch::Evidence;
bool installed = false;

struct Reader {
    RenderChunkCoordinator &renderer;
    ChunkSource &source;
    Watch &watch;

    auto mesh(Section p) {
        auto const &map = *renderer.mRenderChunkSharedMap;
        auto it = map.find(SubChunkPos{p.x, p.y, p.z});
        if (it == map.end()) return std::shared_ptr<RenderChunkShared>{};
        auto rc = it->second.lock();
        if (rc && (rc->mPosition->x != p.x*16 || rc->mPosition->y != p.y*16 || rc->mPosition->z != p.z*16))
            rc.reset();
        if (rc) ++watch.meshes;
        return rc;
    }
    static bool drawable(RenderChunkShared const &rc) {
        auto const &g = rc.mCurrentRenderChunkGeometry;
        using Flag = RenderChunkGeometry::Bit;
        return g && g->mFlags->test(size_t(Flag::CanRender)) && g->mFlags->test(size_t(Flag::Built));
    }
    static bool ready(LevelChunk const &chunk, int y) {
        auto i = unsigned(y + 4);
        if (i >= chunk.mSubChunks->size()) return false;
        auto const &sub = (*chunk.mSubChunks)[i];
        using State = SubChunk::SubChunkState;
        return sub.mAbsoluteIndex == y && sub.mIsInitialized && sub.mBlocksReadPtr[0] &&
               (sub.mSubChunkState == State::Normal || sub.mSubChunkState == State::ProcessedSubChunk ||
                sub.mSubChunkState == State::RequestFinished);
    }
    static bool exposed(LevelChunk const &chunk, int sy) {
        // Heightmaps include foliage. Require a real non-leaf solid face with
        // air above it, all in received sections. Do not guess from height alone.
        using Face = Watch::Face;
        return Watch::hasFace(sy, ready(chunk, sy + 1), [&](int k, int y) {
            auto const &b = chunk.getBlock(ChunkBlockPos{BlockPos{k, y, k}, -64});
            if (b.isAir()) return Face::Air;
            return b.mCachedComponentData->mIsSolid && !b.hasProperty(BlockProperty::Leaves)
                ? Face::Solid : Face::Other;
        });
    }
    auto column(int x, int z) {
        auto c = source.getExistingChunk({x, z});
        if (!c || c->mIsEmptyClientChunk || bedrock_compat::loadState(*c).load() != ChunkState::Loaded ||
            c->mPosition->x != x || c->mPosition->z != z || c->mHasSubChunksToPrune) {
            ++watch.unloaded;
            c.reset();
        }
        return c;
    }
    Evidence inspect(Section p, LevelChunk const &chunk) {
        auto rc = mesh(p);
        if (!rc) return Evidence::Unavailable;
        if (!rc->mVisibleCameraSet) return Evidence::Hidden;
        if (rc->mBuildState->load() == RenderChunkShared::BuildState::Building ||
            rc->mBuildingRenderChunkGeometry ||
            rc->mVisibilityBuildState->load() != RenderChunkShared::VisibilityBuildState::Ready)
            return Evidence::Building;
        if (drawable(*rc)) return Evidence::Renderable;
        if (!ready(chunk, p.y)) {
            ++watch.waiting;
            return Evidence::Unavailable;
        }
        if (!exposed(chunk, p.y)) return Evidence::NoSurface;
        // Require a visible upper layer or adjacent surface. Ignore invisible
        // columns beyond the actual camera's render distance.
        for (auto neighbour : {Section{p.x,p.y+1,p.z}, Section{p.x,p.y+2,p.z}, Section{p.x,p.y+3,p.z},
                               Section{p.x+1,p.y,p.z}, Section{p.x-1,p.y,p.z},
                               Section{p.x,p.y,p.z+1}, Section{p.x,p.y,p.z-1}}) {
            auto other = mesh(neighbour);
            if (other && other->mVisibleCameraSet && drawable(*other)) return Evidence::Missing;
        }
        return Evidence::Hidden;
    }

    void run(int cx, int cz, int radius, double now) {
        watch.confirm(cx, cz, radius, now, [&](Section p) {
            auto c = column(p.x, p.z);
            return c ? inspect(p, *c) : Evidence::Unavailable;
        }, [&](Section p) {
            BlockPos low{p.x * 16, p.y * 16, p.z * 16};
            renderer._setDirty(low, BlockPos{low.x + 15, low.y + 15, low.z + 15}, false, true, false);
            if (watch.requests < 4)
                log().info("Surface: scheduled local mesh check section=({},{},{})", p.x, p.y, p.z);
        });
        watch.walk(cx, cz, radius, [&](int x, int z) {
            auto c = column(x, z);
            if (!c) return;
            int height;
            {
                bedrock_compat::QueueSampleLock heightLock(*c->mClientRequestHeightmapAdjustSpinLock);
                std::unique_lock guard(heightLock, std::try_to_lock);
                if (!guard.owns_lock()) return;
                height = (*c->mHeightmap)[136].mVal;
            }
            if (height < 1 || height > 576) return;
            int top = (height - 1) / 16 - 4;
            for (int sy = top; sy >= std::max(-4, top - 4); --sy) {
                Section p{x, sy, z};
                if (inspect(p, *c) == Evidence::Missing) {
                    watch.suspect(p, now);
                    break;
                }
            }
        });
    }
};
LL_TYPE_INSTANCE_HOOK(SurfaceTick, ll::memory::HookPriority::Normal, RenderChunkCoordinator,
                      &RenderChunkCoordinator::tick, void) {
    origin();
    if (!active || static_cast<int>(*mDimensionId) != 0 || mountains::loading::grid.active()) return;
    auto owner = publishedSession.load();
    auto lease = owner->tasks.tryEnter();
    if (!lease || !active || !mLevel.isClientSide()) return;
    std::unique_lock lock(owner->surfaceMutex, std::try_to_lock);
    if (!lock.owns_lock()) return;
    auto &watch = owner->surface;
    double now = owner->streamActiveMicros.load() / 1e6;
    if (watch.disabled || now < 2. || now < watch.nextTick) return;
    watch.nextTick = now + .05;
    auto focus = streamingFocus.load();
    if (focus->empty() || mRenderChunkSharedMap->empty() ||
        bedrock_compat::levelName(mLevel.getLevelData()) != worldName) return;
    auto const &player = focus->front();
    auto dim = mLevel.getDimension(0).lock();
    if (!dim || !dim->mChunkSource || dim->mHeightRange->mMin != -64 ||
        dim->mChunkSource->mShuttingDown->load()) return;
    if (!watch.checkedKeys) {
        // An incompatible key hash must never be interpreted as a missing mesh.
        auto const &map = *mRenderChunkSharedMap;
        auto first = map.begin();
        if (map.find(first->first) != first) {
            watch.disabled = true;
            log().warn("Surface: native render map key mismatch; local mesh check skipped");
            return;
        }
        watch.checkedKeys = true;
    }
    try {
        Reader{*this, *dim->mChunkSource, watch}.run(int(std::floor(player.x)), int(std::floor(player.z)),
                                                    player.radius, now);
    } catch (std::exception const &e) {
        watch.disabled = true;
        log().warn("Surface: suspended local checks for this session: {}", e.what());
    }
}
} // namespace local_surface
