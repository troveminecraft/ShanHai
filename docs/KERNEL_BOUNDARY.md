# Terrain kernel and world ownership

The 0.4.1–0.4.7 refactors keep frozen recipe semantics, including the current 2.225 recipe. The runtime modules below separate ownership and selected algorithms. Native structure planning runs under the host's stage lock.

`src/kernel/xmake.lua` builds the SDK-free `terrain-kernel` static library. BDS terrain, BDS structures, Windows LL and `native-worldgen-check` link it. `TerrainKernel.h` exposes values and operations; `src/native/Engine.h` and `Field.h` remain internal algorithm implementations. Direct implementation access in regression tests is intentional, to compare the compiled facade against the previous entry point.

A `terrain_kernel::Context` owns regional plans, in-flight deduplication and disk-cache directory bindings. Different worlds may have identical seeds without sharing mutable cache residency. Each Field/Generator owns its recipe; generators retain a supplied Field's implementation even if its original handle is destroyed. Fields and generators are single-worker objects. A context may be shared by independent workers. `RegionalPlanStore.h` uses a scoped thread-local binding only to route nested synchronous algorithm calls to the explicit owner; its default store is for internal algorithm tests.

Windows `client.cpp`, `Worldgen.cpp` and the structure adapter compile separately. `WindowsWorldHost.h` defines orchestration calls; the entry point no longer includes implementation `.cpp` files or reaches into adapter globals.

`TerrainSession` owns the terrain worker pool, generators, decoded chunk cache, in-flight chunk requests, cache writer and latency measurements. World shutdown closes admission, drains admitted mod jobs, clears the request registry, flushes accepted derived-cache writes, releases generators and clears cache ownership before native registry references are released. Nested callbacks on an admitted thread may finish. `WorldTasks::Lease` is confined to the thread that acquires it. It is not Bedrock's task scheduler, and this barrier does not claim to cancel all native jobs. Native world-close ordering is controlled by Bedrock; the mod barrier only drains mod-owned jobs.

## Internal module contracts

| Module | Ownership and permitted operations |
|---|---|
| `recipe/GenerationProfile.h` | Decodes compatibility flags once from the immutable recipe. Exact `== 1` switches, historical thresholds and complete-version exceptions retain their original meanings. It is not serialized or used as a new cache identity. |
| `native/ChunkGeneration.h` | Owns one chunk's sampled surfaces, block buffer and encoding. The 32 synchronous stages execute in their frozen order. Only column sampling writes the surface snapshot; later passes receive const surfaces. |
| `native/hydrology/LakeMasks.h` | Owns bounded or infinite-world lake row spans, preserving signed coordinates, closed endpoints and overlap validation. Returned row/span pointers are borrowed until the next mutation. |
| `native/hydrology/CoastalSampler.h` | Owns the coastal node and height memo tables. Ocean sampling reuses the same height table. The caller supplies a read-only height operation. |
| `native/features/NaturalCherryWriter.h` | Owns a worker-local, bounded cache of immutable tree descriptors. It writes only the caller's chunk, with const surface and reservation inputs. Descriptor hits share vectors instead of copying them. |
| `native/features/SurfaceFinish.h` | Applies snow/plant layers, support cleanup and glacier cliff skin to the supplied buffer. It does not own a Field, recipe JSON or game object. |
| `native/features/VanillaOreWriter.h` | Owns no state. Takes height, seed, habitat flags, sampled surfaces and ore fields; writes the caller's chunk. Halo callbacks provide surfaces and the host's final post-carve air policy, without loading chunks. |
| `native/features/UndergroundPockets.h` | Borrows one aligned chunk and its surfaces. The deterministic anchor and retaining ring remain inside that chunk; mountain pool rules use the supplied flag. |
| `native/features/SurfaceFlora.h` | Borrows a chunk, surfaces, noise and eligibility predicates. Real azaleas require decorated lush caves; footprint mode retains conservative reservations. |
| `native/features/OreExposure.h` | Owns a worker-local 1,024-entry FIFO of immutable carve descriptions. Grotto intervals are stored by value. Air reconstruction reads descriptors and noise; cold-cache glacier geometry planning stays in the adapter. |
| `native/features/CaveWaterfalls.h` | Borrows the chunk and ordered owner candidates. The read-only material callback handles cardinal neighbours; water columns and splash pools write only the owned buffer. |
| `native/regions/DesertRegions.h` | A Field owns up to 64 seeded desert candidates. An influence bound selects reachable owners before the Field samples natural terrain. |
| `native/hydrology/WaterRegionPlanner.h` | A water plan borrows its owner's decoded survey and visited neighbouring lake catalogs for the duration of routing. Each pass visits owners in z/x order. |
| `native/regions/RegionalPlanFiles.h` | Validates and atomically writes derived JSON plans with the world's existing identity and checksum. The world store synchronizes producers and waiters in memory. |
| `native/features/ForestMushrooms.h` | A generator owns 1,024 mushroom candidates. Surface, reservation and tree-clearance checks run on that worker and the writer edits only the borrowed chunk. |
| `native/features/CanopySites.h` | A generator owns 2,048 tree candidates and 4,096 roof nodes. A short-lived terrain view borrows its Field and soil policy. Native reservations are checked after candidate lookup; they never enter the cached site decision. |
| `native/features/JoinedCanopy.h` | Writes the supplied chunk from ordered tree descriptors, const surfaces, live reservations and synchronous roof/ground queries. Ties retain the first candidate's leaf type. Geometry, hollows and root lichen share pure column rules. |
| `native/features/TreeGround.h` | Checks reservation and habitat at each query. For rooted trees a worker owns up to 8,192 soil decisions in FIFO order. The caller supplies rock and material sampling at the original coordinates. |
| `native/features/LegacyVegetation.h` and `LegacyStructures.h` | Borrow a chunk writer to place small trees and legacy buildings. Full terrain uses bounded giant runs with its river policy. The footprint pass places optional giants using its water and lava checks. |
| `native/features/StoneGrotto.h` | Decodes frozen intervals in recipe order. The world context can publish one immutable index per supported Field height for the same recipe. Painting and ore exposure read the same intervals. Alternate recipes use their own index. |
| `native/features/LavaFlows.h` | Decodes the four historical overflow formats into chunk-local columns and reservoirs. The worker's Field validates the natural pool during setup. Generation reads only the target chunk's list. |
| `runtime/VillageJigsawScope.h` | Binds native piece capture and growth limits to one synchronous start. Each candidate owns its factory until its start is released. Ordered lots stage clones and population flags before the native bounds pass. |
| `runtime/PlanningHeightScope.h` | Binds height hooks to the caller's Field and thread. A nested plan can create its own cache or borrow the outer cache for that Field. Temporary Field swaps isolate caches and counters through exception unwinding. |
| `runtime/StructurePlanState.h` | Owns village, scattered and extra plan maps. The host supplies live handles and retains its native lock. Ordered retirement, rejected-plan retention, temporary exchange and separate release phases share one contract. |
| `runtime/StructureStartOwnership.h` | Transfers each prepared start to its audit or native owner before exposing its pointer. A failed transfer rolls back pending population anchors. The native feature cache retains its own mutex. |
| `runtime/StructureTemplateWarmup.h` and `StructureTemplateSources.h` | Hold readiness for the active world and enumerate the selected groups' archives or names. The level thread loads them under the stage lock. World release clears readiness after work has drained. |
| `runtime/NativeStructureRegistryState.h` | Owns one world's feature ownership tracker, borrowed registry bindings and private delegates. Separate release phases retain the native host's stage lock and destruction order. |
| `runtime/StructureVegetationState.h` | Owns reservation snapshots, completion hints and two independent vegetation workers. Native footprint discovery happens in the host; the callback writes on the original caller thread. |
| `runtime/StructurePopulationState.h` | Owns one world's ledger, borrowed native-handle queue, recovery coordinates and cursors. The host stage lock protects shared state; tick counters also depend on the single main-thread lifecycle. Durable claims remain in the existing persistence format. |
| `runtime/NativeStructureHooks.h` | Isolates virtual-slot and SDK thunk operations from SDK-free structure rules. It does not move native execution to a background worker. |
| `runtime/ChunkRequests.h` | Coalesces only identical in-flight chunk keys within one world. It creates no thread, acquires no calculator and holds no registry lock during generation or waiting for a result. |

`Engine` remains the stage coordinator. Several legacy feature callbacks still access its members; the stage contract is not a claim that every algorithm is fully independent. `Field` is explicitly non-copyable and non-movable because its caches and read-only profile aliases belong to that instance. Mutable snow activation still occurs after river loading at the original constructor position.

The extracted feature writers receive values, borrowed buffers and synchronous callbacks; they retain none of them. No type-erased per-voxel callbacks, native objects or new background workers are introduced. Cold-cache geometry planning for glacier rifts and grottoes remains in the Engine adapter; the bounded descriptor cache and air reconstruction are independent. Native plan values live in the SDK-facing `NativePlanTypes.h`, while `StructurePlanState` owns their maps. The native planner, shared planning Field and templates still require the existing host lock.

Plan retirement checks villages, scattered plans and extras in that order. Null rejected entries are removed only when that individual map began retirement above 2,048 entries; live native handles remain borrowed. Temporary planning exchanges own separate value maps and restore them at the original host swap point, with an exception fallback for the plan maps. This does not add rollback for unrelated native writes or resource setup.

Village and mansion readiness checks run before a candidate acquires a cache node. Scattered candidates acquire their node before initialization and bounds checks. Recursive lookups and ordinary rejections reuse that node. When a checkpoint, fragment rule or owner transfer throws, the exception propagates to the host. The cached result retains its diagnostic data and has an empty start pointer. Durable checkpoints follow the existing world policy. Village site selection and final layout both sample the same nine positions in row order. Windows warms village and fossil templates when a world opens. The mansion planner requires a warm mansion group, which the Windows startup sequence currently omits.

The temporary audit copies its recipe and validates its spacing options before swapping the live input and Field. This also permits the audit to receive the live input itself as its recipe. A failed setup unwinds the temporary height scope with the original Field still bound.

Registry shutdown first drains structure tasks under the existing lifecycle. Extra plans are cleared before private delegates. Later, borrowed feature bindings are invalidated, only mod-owned native registry entries are removed, and the ownership tracker is cleared last. A removal exception leaves tracking intact, matching the existing retry state. The registry state neither acquires the stage lock nor invents a new scheduling policy; callers retain that responsibility.

The request registry has a 4,096-entry bound. Admission to it precedes the existing calculator lease. Its producer rechecks the decoded cache, reads disk or generates, then publishes the decoded result before completing the shared future. Duplicate callers receive the same result or exception. Capacity waits and same-key waits are separate from generation time. Producers must not recursively request this registry or wait on an indirect request from another thread. Shutdown drains callers before clearing it.

Native structure writes remain protected by the existing stage lock. Prefill and decoration are tracked before resources are released. BDS refuses live hot-disable of either runtime. Generation errors that could leave partially written chunks retain the existing stop/pause protection; returning an empty chunk or marking failed decoration complete would corrupt saved generation state. Reducing the scope of these failures requires transactional native-write/rollback evidence and is not completed here.

The remaining work includes further extraction of legacy feature callbacks and native planner/template dependencies, scoped recovery for proven rollback-safe failures, and measured native scheduling/loading optimization. The shared planning Field, village templates and native starts require the existing stage lock. Removing it without replacing those shared mutable dependencies is unsafe. A static library or more translation units alone does not make runtime generation faster.

## Reproducible checks

`structure_planning_height` covers nesting, Field swaps, sampling failures and thread isolation. `legacy_vegetation_writer` exercises both giant-write policies and the historical small trees and buildings. `sparse_recipe_geometry` exercises all four overflow formats, overlapping grotto intervals, concurrent publication and same-seed recipe isolation through the kernel.

`structure_plan_entry` covers same-key reentry, invalid scattered geometry, native collisions, failed audit transfers and village survey bounds. `structure_template_warmup` covers archive visitation, failure and world reload. `tree_ground` exercises historical recipe thresholds, reservations, snow support, cache eviction and worker isolation.

Canopy roof nodes sample base terrain; candidate and root-support queries sample the final surface without rock resolution. Their order is retained. The adapter reads compatibility options at call time, after Engine construction has set the soil flags. It still supplies a synchronous legacy-structure veto; extracting that planner is separate work. Cached canopy candidates exclude native reservations. Each local lookup filters intersecting roots again, and the writer checks each column and neighbouring lichen support against current reservations.

`canopy_sites` checks candidate rejection order, negative coordinates, exact height limits, historical and natural layouts, bounded FIFO eviction, failure retry and worker isolation. Reservation changes filter cached candidates without resampling them. `canopy_forests` covers continuous adjacent canopies, natural hollows, grounded hearts and complete tree removal when only its roots touch a structure reservation.

Run `tests/run.ps1` for the host suite. `kernel_facade`, `regional_plan_concurrency`, `world_tasks` and `terrain_session` cover owned recipe/Field lifetimes, context isolation, parallel deduplication, shutdown admission, two-worker queue draining and accepted cache-write completion. The static-lifetime regression also closes an already-drained owner after thread-local destructors have run; lease tracking uses a trivial thread-local head rather than a destructible container. These tests exercise the offline adapters and kernel.

To compare two binaries, give both the same immutable recipe and separate new output directories:

```powershell
python tests/kernel_baseline.py --exe path/to/old.exe --recipe path/to/native-input.json --output ../baseline-old
python tests/kernel_baseline.py --exe path/to/new.exe --recipe path/to/native-input.json --output ../baseline-new --compare ../baseline-old/result.json
```

The report hashes the recipe, binary and 12 complete chunks, records 289 surface probes and verifies repeated generation. Timings identify the CLI process scope; they exclude server scheduling, native filling, lighting, networking and rendering. Keep hardware, compiler flags and competing workloads comparable. Do not infer in-game loading speed from these numbers.

`tests/refactor_equivalence.py` accepts a suite of immutable recipes and coordinates. It compares complete encoded chunks and surface fields for first generation, repeated generation, and reverse order in a fresh process. The suite and binary hashes are part of the output; test data and outputs belong outside source control.

Additional focused targets are `generation_profile`, `generation_stages`, `chunk_requests`, `structure_vegetation_state`, `structure_population_state`, `structure_stage`, `kernel_bounds`, `canopy_forests`, `ore_writer`, `small_feature_boundaries`, `structure_registry_state`, `structure_planning`, `ore_exposure` and `cave_waterfalls`. They cover compatibility switches, ordering/encoding, same-key deduplication, independent keys, exception propagation, bounded capacity, native callback thread preservation, world isolation, tree geometry, ore replacement/halo boundaries, pool containment, flora footprint semantics and native registry release phases, plan retirement/exchange, ore-exposure reconstruction and waterfall containment. Game rendering, resident AI, native save reload and end-to-end loading require the matching game host.
