## 0.4.24 - Pre-release

- Minecraft for Windows 1.26.60.05 with LeviLamina 26.60.6 only. The stable 0.4.0 packages remain available for 1.26.20.04 and 1.26.51.01.
- The loading view rotates through the active menu panorama and follows the panorama speed setting.
- New worlds reuse terrain probes near a candidate spawn and check solid ground and clearance across a 9×9 area, including thin snow. Spawn coordinates can change for the same seed.
- Flat entrances surrounded by raised planters can align with natural ground in newly planned villages. Existing buildings are preserved.

## 0.4.23 - Unreleased

- Windows 1.26.60.05 with LeviLamina 26.60.6 keeps pending chunk publication intact after local arrivals and teleports. View checks run in batches. A stalled enclosed gap can take priority over flight prefetch when the queue is quiet.
- Local Overworld rendering can request a section refresh after repeated checks find an exposed surface with received blocks and no drawable mesh. Missing saved blocks, incomplete transfers and other visibility problems can still leave gaps. The refresh does not modify world data.
- Standard builds sample the nearby dependency area for scheduling. Detailed database load tracking is available in diagnostic builds.

## 0.4.22 - Unreleased

- Windows 1.26.60.05 / LL 26.60.6 enrolls verified existing Y511 worlds in save protection on the next modded load and save. The first enrollment stages available level metadata backups before publishing the marker. Keep full world backups.
- A nearby Overworld check logs suspected missing terrain without requesting chunks or changing blocks. Player-cleared areas may trigger the same warning.
- The 26.60 client checks for incomplete imports, queues verified Y511 worlds for backup after game exit, and scans copied Overworld records. Reports distinguish normal and interrupted sessions. Keep an independent backup before first use.
- The bundled save tool exports exact rollbacks, protected copies and, for explicitly selected empty records only, copies ready for on-demand terrain regeneration. It refuses partial chunks, known entity or structure conflicts and mismatched profiles. No in-place save edits.

## 0.4.21 — Unreleased

- Windows 1.26.60.05 / LL 26.60.6 includes a single-mod save compatibility experiment for newly created mountains&seas worlds and marked test copies. Existing unmarked worlds remain unchanged. Native rejection is unverified.

## 0.4.20 — Unreleased

- Windows 26.60: recognize the creation and local world loading tasks reported by ScreenView and close the grid on HUD entry.

## 0.4.19 — Unreleased

- Windows 26.60: recognize qualified loading screens, show creation stages and stop surveying giant forest candidates after the first match.

## 0.4.18 — Unreleased

Release builds exclude test and diagnostic commands. Local development builds can enable these tools with the opt-in `dev_tools` build option.

## 0.4.17 — Unreleased

New Overworld chunks support active behavior packs that place building templates through decoration feature rules or jigsaw structure sets. Buildings use the pack's biome conditions and placement settings. Enable the behavior pack on the world and explore new terrain.

## 0.4.16 — Unreleased

In mountains&seas worlds, newly generated Nether and End chunks use their native terrain and structures. Each dimension uses its own generator settings. The fix applies to existing saves when exploring new chunks.

## 0.4.15 — Unreleased

On Windows **1.26.51.01 / LeviLamina 26.51.9**, `/locate biome` suggestions in a mountains&seas world show the `peakarma:` biomes supported by that save's terrain recipe. Chat and Tab completion use the same list. Ordinary worlds use the game's biome list.

## 0.4.14 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.226** for new worlds. Existing worlds use their saved recipes.

- Slanted ice spires check their whole footprint against channels and lakes. Glacial waterfalls and cold tributary steps leave hanging ice at the lip and open space above the receiving channel. In warmer terrain, streams continue to fall over a recessed wall that curves back into the plunge pool.
- High ridges enclosed by the super glacier and snowy cherry groves have cold biome identities. Use `/locate biome peakarma:glacial_high_peaks` or `/locate biome peakarma:snowy_cherry_grove`. Lowland lakes far from the glacier keep open water. Regional climate transitions blend across a broader area, with fewer savannas and jungles in marginal habitats.
- Villages in snowy terrain select the snowy building set. Village and temple surveys allow more buildable sites near mixed terrain, with footprint checks for the actual buildings and roads. Structure placement clears unsupported snow above air or fluid and above exposed magma.
- Small, medium and large inland ravines occur more often. They retain their narrow banks, curved axes and inland placement rules.

## 0.4.13 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

- Ore exposure queries at the solid outer edge of a cave group can read an empty cave mask without surveying the remote cave controls. An ore pass stores only the neighbouring surface columns it actually samples.
- Structure reservations now prepare vegetation removals across all intersecting pieces before submitting the block volume. Snow-covered plants, waterlogged roots and creaking-heart block entities follow the primary blocks retained by that submission.
- Rocks, shrubs and fallen trunks share their placement rules between full generation and structure vegetation checks.

## 0.4.12 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Structure surveys and the structure atlas now use terrain and village settings local to the calling thread. Other chunk workers continue reading the current world's recipe during a survey. Scattered structure candidates reuse the biome names loaded when the world opens.

Village selection shares its terrain survey across the template and layout rules. Historic building and small-tree placement use independent modules. Underground geology skips heights above the reach of its lower rock bands.

## 0.4.11 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Swamp and savanna woodland, forest edges and seeded giant trees use independent generation modules. Giant geometry scratch storage is allocated on the first model build and reused by its worker; generators that never build a giant do not allocate this buffer.

Saved recipes retain site selection, tree shapes, roots, vines and understory. Cache formats, native scheduling and historical reservation policies remain unchanged.

## 0.4.10 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Conifer and jungle generation separate site selection, tree geometry and chunk placement. Jungle workers continue sharing immutable tree shapes within the same world; construction and cache waits keep their existing ownership.

Saved recipes retain tree positions, cross-chunk crowns, roots, understory and placement order. Regional cache formats and native scheduling remain unchanged.

## 0.4.9 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Broadleaf and birch forests use separate site planners, tree geometry and chunk placement modules. Birch stands keep their sparse oak companions, connected branches, shrubs and crown-derived leaf litter. Candidate and model caches remain bounded and owned by each terrain worker.

Saved recipes retain their tree positions, placement order and structure reservation rules. The change preserves world and regional cache formats and uses the existing generation threads.

## 0.4.8 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Mangrove, dappled and ordinary cherry forests have separate site planning, tree model storage and chunk placement modules. Historical dark and pale trees use the same saved-recipe rules. Each terrain worker retains independent bounded caches for ordinary trees and basin mangroves.

Waterlogged and muddy mangrove roots, fallen trunks, attached shelf mushrooms and hanging vegetation retain their placement order and support checks. Structure reservations are checked when models are selected and when their blocks are placed. Existing worlds keep their saved layouts and cache formats.

## 0.4.7 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Dark and pale forests use an independent canopy planner and chunk writer. Tree candidates and roof heights have bounded caches owned by each terrain worker. Placement checks current village reservations, including roots crossing a building boundary.

Saved recipes retain their tree positions, continuous canopy heights, hollow geometry, grounded creaking hearts and supported glow lichen. The change preserves regional cache formats and does not add background generation jobs.

## 0.4.6 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Village expansion keeps the piece factory with the native start that supplied it. If an expansion exceeds the village footprint, the original start and its factory are used together. A failed layout restores the original pieces and bounding box.

River planning reuses the lake owner's terrain survey when a route reaches another lake. Desert planning skips distant owners and seed-rejected sites. Regional cache files retain their existing identity, checksum and payload format. Glacier regions are sorted when their list changes.

Large forest mushrooms use a separate worker-local candidate cache and chunk writer. Habitat, tree clearance and red and brown cap geometry follow the world's saved recipe.

## 0.4.5 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Nested native structure planning now restores the caller's height-map settings and cache when it returns or throws. Catalog, audit and teleport planning use their own Field's heights while they inspect a temporary world.

Full terrain and structure vegetation checks share the original small-tree and cactus writer. Giant-tree writes apply each path's own water and lava rules. Legacy buildings read the terrain through a separate placement module.

Stone grottoes and all four frozen lava-flow formats now have independent readers and writers. Grotto painting and ore exposure read the same intervals. Terrain workers in one world can share the decoded grotto index for the same recipe and generation height.

## 0.4.4 — Unreleased

Windows **1.26.51.01 / LeviLamina 26.51.9** uses terrain recipe **2.225**.

Village, scattered and extra structures share a single cache entry per candidate. Each plan receives its native start after the registry or audit takes ownership. Interrupted planning now releases pending population entries and borrowed registrations, including when fragment validation or registry insertion fails.

The template loader tracks village, mansion and fossil readiness for the active world. Windows world opening warms village and fossil templates on the level thread. The same village site survey serves the native planner and the layout rules.

Forest generators now use a separate tree-ground policy for reservations, glacier habitat, surface materials and support below snow. Each worker keeps its own 8,192-entry rooted-soil cache.

## 0.4.3 — Unreleased

Targets Windows **1.26.51.01 / LL 26.51.9**, retaining terrain recipe **2.225**, frozen world recipes and save formats. The retained 26.20 client and BDS packages are unchanged.

Village, scattered and extra structure plans now share a world-owned cache boundary with explicit retirement, temporary planning exchange and release phases. Native execution still uses the existing stage lock and caller thread. Rejected-plan retention and native ownership rules are retained.

Ore-exposure reconstruction has a bounded cache of value descriptors and read-only carve checks. Cave waterfalls use a separate writer that touches only the supplied chunk and queries neighbouring material without loading chunks. Candidate order, heights, floor checks and generated shapes remain unchanged.

These are maintenance changes. Invisible terrain sections and end-to-end loading delays remain separate issues.

## 0.4.2 — Unreleased

Targets Windows **1.26.51.01 / LL 26.51.9**, with terrain recipe **2.225** and existing save formats retained. The retained 26.20 client and BDS packages are unchanged.

Ore placement, small underground pools and surface flora now take explicit inputs and write only their supplied chunk buffer. Ore exposure checks use bounded, lazy halo queries through the existing post-carve policy. These modules do not own a game world or load neighbouring chunks.

Native structure registry bindings and delegates have explicit world ownership, while native planning, locking and release phases stay in the existing host. This is a maintenance refactor; it does not change generated shapes or establish a fix for invisible terrain sections.

## 0.4.1 — Unreleased

Targets Windows **1.26.51.01 / LL 26.51.9**. Terrain recipe **2.225**, existing frozen recipes, save formats and generated shapes are retained. The retained 26.20 client and BDS packages are unchanged.

Terrain generation now has explicit synchronous stage ordering and separate recipe, water-mask, coastal-sampling, tree-writing and snow-finishing modules. Structure vegetation reservations and population recovery have world-owned state, with the original native execution thread and planning lock preserved. Recovery cursors reset between worlds.

Concurrent requests for the same chunk share one in-flight result. Different chunk keys no longer block one another solely because they map to the same lock bucket. Requests remain bounded and use the existing calculator worker pool. Diagnostics separate same-chunk waits, capacity waits and calculation. Giant cherry descriptor cache hits reuse immutable geometry rather than copying every branch and foliage vector.

Partial terrain sections remaining invisible until approached are still a known issue. These changes do not establish a fix for native renderer publication or guarantee end-to-end loading speed.

## 0.4.0 packaging revision — 2026-12-18

Repackaged the 0.4.0 Windows archives for LeviLauncher **1.2.0-beta.7** without changing the DLL or kernel/runtime file bytes. LeviLauncher's content-package import now requires a mod-manifest name made of letters, digits, `.`, `_` and `-`; `&` is rejected. The mod name, archive root, lip placement source and install folder are now `mountains-seas` (the displayed brand remains 山&海 / mountains&seas). The manifest also conflicts with the old `mountains&seas` and `karma-worldgen-client` names. Exit Minecraft, move the old `mods/mountains&seas` folder outside `mods`, import the new archive, and copy `client-config.json` and `seed-cache` into `mods/mountains-seas`.

Also corrected the format-3 `tooth.json` variant label from `client-26.20` to `client_26_20` and pointed both variants at the published game-labelled release archives. World saves and their terrain recipes are unchanged.

## 0.4.0 — 2026-11-04

The latest changes target Windows **1.26.51.01 / LL 26.51.9**, kernel **2.225**. The retained Windows 26.20 package remains kernel 2.219; BDS is unchanged by this revision.

Giant cherry trees now have slimmer trunks and roots, more inner crown shoots and denser flower sprays. The upper crown arches over the trunk, with a raised centre and gently lowered outer forks, while total height stays near 70–80 blocks. Curved, tapering forks retain open intervals between the sprays. River channels continue into submerged lake beds using the same cross-section, removing abrupt sand walls at regional lake mouths while retaining lake water levels and deep natural floors. These two rules apply to new recipes; saved recipes keep their previous shapes.

Broader inland basins preserve subordinate hills and valleys. Giant cherry trees use visible branching wood and separate irregular foliage clusters; smaller cherries grow taller, with the largest groves favoured at Y200–300. Snowy plains have fewer fallen logs and suitable open ground can carry larger boulders.

Ruined portals clear vegetation around their occupied frame rather than the larger environmental execution envelope. Large trees whose roots overlap reserved structures are excluded whole. Village surveys skip slope calculations that the planner does not use. Existing saved blocks are not rewritten.

Biome searches directly enumerate authoritative regional candidates for rare habitats, expand those searches to 16,384 blocks and avoid a redundant dense scan after exhausting them. Ordinary glacier matching accepts its actual transition band. Every result is rechecked against the full saved terrain recipe. Mesh diagnostics now record bounded per-height section observations without renderer retries.

Super-glacier cliff faces now carry a thin ice skin. Grass and ferns can share a cell with thin snow using Bedrock's native secondary block layer. New terrain uses recipe **2.225**; existing worlds retain their saved terrain recipe.

Derived terrain caches use lossless compression and a 512 MiB background-managed budget per world recipe. Existing uncompressed caches remain readable. These disposable caches are separate from saved blocks, player data and structures. Detailed loading diagnostics retain the three most recent recognized sessions. World size still grows as new regions are explored.

Fixes narrow spikes along curved cliff rims by joining the two banks directly, preserving cliff height, contour and end transitions. Existing worlds retain their saved cliff recipe.

New 26.51 worlds use fewer high cliffs, with occasional small trees rooted in the exposed faces. Shallow differential-weathering grooves vary mountain slopes while retaining smooth rock domes. Dark and pale forests have irregularly spaced trunks and asymmetric hollows open to natural ground; roots use bark-covered wood, and creaking hearts have continuous ground support. Large villages retain their building count and use compact irregular plots with connected roads. Biome locating first surveys lightweight candidates, verifies results against the saved terrain recipe, and reuses a bounded world-local query cache separate from chunk generation.

Fixes the world-loading exit triggered when persistent forest leaves share a native block permutation with earlier palette entries. Frozen palette indices and existing terrain recipes remain unchanged.

`/locate biome` now lists `peakarma:` identifiers for the saved mountains&seas recipe, including forests, glaciers, volcanoes, plateaus, basins and snow-covered variants. Windows suggestions include localized descriptions; query descriptions and results default to English and switch to Chinese for players using a Chinese game language. Ordinary worlds and structure locating retain the native command. Searches stay bounded and do not load chunks.

Dark and pale forests now share connected canopies supported by 40–50-block trees with trunk radii of 5–7 blocks. Arched hollows can contain a jack-o’-lantern (66% per hollow); pale hollows can also contain a naturally generated creaking heart (11%). Glow lichen grows on supported root faces. Cherry groves form coherent 160–480-block stands, each with a central tree about 70–80 blocks high. The latest recipe reduces its former 10–20-block trunk-radius scale to 66%, with a narrower root flare and tapering upper trunk. Gentle river reaches can split into surveyed side channels and rejoin downstream. Villages target six times the previous building count on compact, irregular plots with connected roads, retaining native building templates. Initial resident and animal counts remain at the original scale to avoid multiplying AI work. Unsuitable terrain and layouts exceeding the bounded village footprint are rejected.

New cliff lines follow surveyed hillside contours and broad erosion-like recesses, producing curved faces with bounded local computation.

New worlds use wider cliff-end transitions and combine overlapping hillside remaps without adding height offsets. Tall central faces remain. Volcanic flanks descend more gradually and retain the existing crater sizes, rim variation and lava levels.

River connectivity now uses the same voxel rounding as the final riverbed, preventing a one-block barrier at shallow falling edges.

Package and launcher author attribution is corrected to **peakarma**.

Adds dark forests, pale gardens, cherry groves and mangrove swamps to new worlds on both supported game versions. Minecraft 1.26.51.01 also gains dappled forests with poplar foliage, fallen logs and shelf mushrooms. Forests follow the existing climate and terrain.

Pale trees include native natural creaking hearts; mangrove roots preserve water in the secondary block layer. Woodland mansions now require an actual dark forest. `/karma` adds forest entries 141–144, plus 145 on 26.51; existing numbers and optional teleport modes remain unchanged.

New forest recipes place denser mangroves in warm, shallow-water inland basins with a continuous span of at least 160 blocks. Coastal mudflats and the glacier vegetation collar are excluded. Existing forest revision 1 worlds keep their saved placement rules.

In mountains&seas worlds, `/locate biome` searches the world's frozen terrain recipe in the background. Ordinary worlds retain the native command. A bounded search reports incomplete work separately from an unavailable biome; it does not request or generate world chunks.

New 26.51 worlds use recipe **2.225** and a fixed game capability profile. Existing worlds retain their saved recipe and terrain, including 2.217. A world using 26.51-only forest content cannot open on 26.20. Sea level remains Y100 and the building range remains Y-64..511. The update also fixes world-to-world biome table reuse and seed preparation under non-ASCII paths.

Partial terrain sections remaining invisible until approached remain under investigation. Native structure lock stalls and mesh-section observations are reported separately; cold generation measurements do not establish complete game loading performance.


0.4.x maintenance priorities: [roadmap](docs/ROADMAP.md).

## 0.3.12 — 2026-10-31

Reduces terrain generation work by skipping relief samples with zero influence and applying the existing broadleaf density filter before querying neighbouring terrain. Generated terrain and vegetation layouts remain unchanged.

Kernel recipe **2.216** and saved regional plans remain compatible, so existing worlds can use the update without recreating terrain. The exploration benchmark now records calculator queues and the longest gaps between completed chunks, alongside cold/warm timings and exact chunk comparisons.

Regional planning is still synchronous and can pause chunk generation in unexplored areas. Native structure processing, chunk dependencies and rendering can add further loading delays.

## 0.3.11 — 2026-10-31

Terrain generators now decode frequently used relief and cliff parameters once per immutable world recipe. This removes repeated configuration lookups from river-bank surveys and terrain sampling while preserving the same generated blocks.

Kernel recipe **2.216** and existing regional plans remain compatible. The sea level, cliffs, waterfalls, glaciers and biome rules are unchanged. Existing worlds benefit from the calculation change without rebuilding their terrain.

Cold and warm generation comparisons check exact chunk equality and report their timings separately. Dense terrain, high view distances and memory pressure can still cause loading stalls; offline generation measurements do not establish in-game loading performance.

## 0.3.10 — 2026-10-31

Land ice bodies are now restricted to super-glacier regions. Cold parent biomes retain snow variants and frozen water without acquiring an unrelated packed-ice ground layer.

Mountain cliff cores can drop **100–300 blocks within two horizontal blocks**. Waterfalls span **60–180 blocks**. Large rivers use accumulated catchment along their course, and suitable steep bedrock reaches can form retreating waterfalls with a retained rock lip, an undercut recess, an incised downstream gorge and a plunge pool. River banks and lake containment remain enforced.

Sea level stays at **Y100**, with building space at **Y-64..511**. Kernel **2.216** preserves saved world recipes. These generation changes apply to new worlds; existing blocks are not rewritten. Loading stalls under dense terrain, high view distances or memory pressure remain a known issue.

## 0.3.9 — 2026-10-30

New worlds preserve river banks against the actual neighbouring water surface and retain closed lake shorelines during river erosion. Regional river planning shares the lakes touched by its routes, uses surveyed lake endpoints and rejects crossings that would cut a lake at a different water level.

Mountain cliff cores can drop **60–100 blocks within two horizontal blocks**. Rivers can cross suitable **30–100-block ledges** as connected waterfalls. Cliff ends and surrounding slopes blend back into the terrain. Sea level remains **Y100**, with a building range of **Y-64..511**.

Kernel **2.215** preserves saved world recipes. These generation changes apply to new worlds; existing blocks are not rewritten. Bounded terrain caches and lazy lake planning limit repeat sampling. Dense terrain, large view distances or memory pressure can still cause loading stalls; offline checks do not establish full game loading performance.

## 0.3.8 — 2026-10-30

New worlds extend super-glacier ice bodies and tall, leaning ice spires onto cold plateaus. The glacier's surrounding snow and vegetation influence now fades out within **32 chunks (512 blocks)**. Natural cold-climate snow outside that distance is unchanged.

Plateau rivers can descend real terrain ledges as connected cascades. Channels still need a real lake, ocean or receiving river; their water cannot climb toward an outlet or float above a lower bank. Hillside cliffs are more frequent and can form up to **Y420**. Sea level remains **Y100**, with a building range of **Y-64..511**.

Kernel **2.214** keeps existing worlds' saved generation recipes. These terrain changes require a new world; existing blocks are not rewritten. The previous loading scheduler and jungle tree cache remain in place. Dense terrain, large view distances or memory pressure can still cause loading stalls; offline generation checks do not establish full game loading performance.

## 0.3.7 — 2026-10-30

Chunk scheduling now retains waiting time across generation stages, bounds the priority bonus of old requests, and promotes eligible structure, decoration and lighting work so nearby terrain can finish before the full distant view is generated. The nearest dependency window includes both edges at fractional and negative player coordinates. Native dependency checks remain authoritative.

New worlds use kernel **2.213** and a continuous coastal altitude fade. This removes an artificial step where the old coastal lift was cut off before its fade ended. Existing worlds keep their saved recipe and already generated blocks; the coastal correction is enabled in new worlds. Sea level remains **Y100**, with a building range of **Y-64..511**.

Client mesh timing now accepts the renderer’s separate client world. The bundled seed runtime no longer imports test modules or ships Python/NumPy test extensions and bytecode caches. Loading stalls under dense terrain, large view distances or memory pressure may still occur; offline dependency simulations do not establish complete game loading performance.

## 0.3.6 — 2026-10-30

Speeds up jungle terrain generation by reusing immutable tree shapes across workers in the same world. Concurrent requests for the same tree share one build, and recently used shapes stay in a bounded cache. Cache contents are isolated by world and generation recipe.

In an offline test of 1,089 chunks around a jungle, generation time decreased from 19.2 to 9.6 seconds, with every chunk matching the previous output byte for byte. These are terrain-kernel measurements, not complete game loading times. Loading stalls in native decoration, neighbour dependencies or rendering remain under investigation. The loading recorder includes jungle-cache counters.


## 0.3.5 — 2026-10-30

Fixes a Minecraft 1.26.51.01 crash during monster-room generation caused by an uninitialized feature transaction pointer. Adds a separate loading flight recorder for each Windows world session: background heartbeats, active task/thread/chunk spans, structure-lock waits, memory and CPU counters, and snapshot age. Diagnostic output is buffered and bounded. A local collector is included; it does not upload data.

Loading stalls and delayed distant chunks remain under investigation. No terrain recipes, sea level, saved blocks, or cloud settings change in this release. See [loading diagnostics](docs/LOADING_DIAGNOSTICS.md).


## 0.3.4 — loading state, bounded workers and lake shorelines

Corrects chunk completion tracking on Minecraft 1.26.51.01, preventing completed chunks from inflating the loading backlog and disabling look-ahead work. Terrain calculations use four bounded workers on CPUs with at least 12 logical processors, and two on smaller CPUs. Structure terrain reads reuse bounded column caches, and buffered diagnostic writes run after the native structure lock is released.

Regional lakes now verify connected shorelines at block resolution. This fixes straight mask edges that left adjacent ground below the water level dry. Lakebed sediment uses continuous patches. The kernel is **2.212**; sea level remains **Y100** and the building range remains **Y-64..511**.

Already generated chunks are preserved. Lake corrections affect newly generated terrain in supported regional worlds; borders with older saved terrain may remain visible. Back up worlds before updating. Dense areas and large view distances can still load slowly; this release does not claim to eliminate every loading stall. Vanilla worlds are not automatically converted.

Separate Windows packages support 1.26.51.01 / LeviLamina 26.51.9 and 1.26.20.04 / LeviLamina 26.20.7. Do not mix their DLLs.

## 0.3.3 — world-entry seed fix and launcher name

Fixes a world-entry failure on Minecraft **1.26.51.01** caused by reading the saved NBT seed name instead of the runtime seed property. Terrain and structures now read the native 64-bit seed consistently, and world initialization checks it against the creation settings. Optional session diagnostics no longer interrupt world cleanup.

LeviLauncher now displays **mountains&seas**, by **troveminecraft**. The install directory is `mods/mountains&seas`; the DLL filename and world markers remain compatible. When upgrading from 0.3.2 or earlier, fully close Minecraft, back up and move the old `karma-worldgen-client` folder outside `mods`, then import this ZIP. Copy `client-config.json` and, optionally, `seed-cache` from the backup into the new folder. Do not enable both entries.

Requires LeviLamina **26.51.9**, Windows x64 and AVX2. Kernel **2.211**, terrain recipes, sea level **Y100** and building range **Y-64..511** are unchanged. First entry and exploration can still show loading stalls or visible chunk gaps. Vanilla worlds are not automatically converted.

## 0.3.2 — Windows world-loading crash

Fixes a crash while loading a new world on Minecraft **1.26.51.01**. The native terrain-generator constructor passes a biome number directly, but the previous hook interpreted it as a pointer. The adapter now preserves the native calling convention and validates the corresponding game instructions. The 0.3.1 activation-order fix is retained.

The English product name is **mountains&seas**. ZIP metadata now includes **troveminecraft** as the author for LeviLauncher. Existing internal IDs, save paths and package filenames remain compatible.

Requires LeviLamina **26.51.9**, Windows x64 and AVX2. Terrain recipes, kernel **2.211**, sea level **Y100** and building range **Y-64..511** are unchanged. Known issue: first entry and exploration may still show loading stalls or visible chunk gaps. Worlds created while the generator was disabled remain vanilla worlds.

This 26.51 update applies to Windows only.

## 0.3.1 — Windows generator activation

World creation now activates before cloud rendering patches are installed. This fixes 0.3.0 reporting the DLL as loaded but then rejecting its own patched executable, disabling the terrain hooks and creating vanilla worlds. Strict executable compatibility checks remain enabled. Startup diagnostics now distinguish a loaded DLL from a fully enabled generator.

Minecraft **1.26.51.01** and LeviLamina **26.51.9** are required. Terrain recipes, kernel **2.211**, sea level **Y100** and building range **Y-64..511** are unchanged. Worlds created while activation failed remain vanilla worlds; create a new normal world after updating.

Known issue: first entry and exploration can still show loading stalls or visible chunk gaps. This update addresses generator activation, not those separate performance problems.

Windows **0.3.1**. This 26.51 update applies to Windows only.

## 0.3.0 — Bedrock 26.51 compatibility

Windows now targets Minecraft **1.26.51.01** with LeviLamina **26.51.9**. World creation, height-pack discovery, chunk views, save-state tracking and native structure placement use the new game interfaces. The shared source retains a separate 26.20 build path; DLLs for different game builds are not interchangeable.

The Y500 cloud adjustment uses the two native cloud-height call sites shared by original graphics and Vibrant Visuals. Executable layout and instruction checks reject unsupported builds. Native chunk task timing follows each task’s owning chunk, and client mesh-build timing remains available. Diagnostics explicitly identify unavailable dispatch/neighbour predicate traces on 26.51.

Terrain recipes, kernel **2.211**, sea level **Y100** and building range **Y-64..511** are unchanged. Existing supported recipes remain pinned. Known issue: first entry and exploration can still show loading stalls or visible chunk gaps; this compatibility update does not establish that those problems are resolved.

Windows **0.3.0**, BDS terrain **1.0.54** / structures **1.0.69**.

## 0.2.10 — first-entry priority and structure lock contention

The player’s complete nearby dependency halo now stays ahead of older distant jobs. This corrects the 0.2.9 priority inversion that could delay first entry while view-distance work aged. Extra native scheduling checks run only after a sampled queue remains idle, rather than while native tasks are already running.

Ordinary chunks reuse bounded, value-only structure reservation snapshots without acquiring the native placement lock. Proven rejected structure candidates can also finish the adapter stage without that lock; unknown or accepted candidates retain the original planning and placement paths. Expected unfinished dependency rings at the view boundary are excluded from interior backlog pressure; enclosed holes are still tracked.

Diagnostics retain the longest lock holders and a bounded startup/recent timeline using wall time. Terrain generation rules, existing worlds, Y100 sea level and Y-64..511 build height are unchanged. Loading stalls and visible gaps can still occur during exploration.

Windows **0.2.10**, BDS terrain **1.0.53** / structures **1.0.68**, kernel **2.211** (unchanged). Existing supported worlds can be used.

## 0.2.9 — chunk scheduling fairness and structure-lock latency

Dependency-ready chunks now gain priority as they wait, including visible chunks outside the former local-only boost. Native ready queues receive a bounded scheduling check even after the nearby 3×3 has loaded. Supplemental views share one budget and pause while native queues or postprocessing are backed up. Existing native dependency checks and chunk states remain authoritative.

Cold regional water/ice planning runs on independent workers before acquiring the structure registry lock. Bounded diagnostics record queued stages, native dispatch results, failed neighbour-stage predicates and slow structure-lock sites. Stall timers discount long gaps between game ticks. The terrain recipe, saved chunks, sea level Y100, build range Y-64..511 and Y500 cloud changes are preserved; this runtime update also applies to existing supported worlds.

Known issue: exploration can still produce loading stalls or visible gaps.

Windows **0.2.9**, BDS terrain **1.0.52** / structures **1.0.67**, kernel **2.211** (unchanged). No world reset is required.

## 0.2.8 — glacier spire shape and cold-region ecology

New-world glacier spires regain slender bases and pronounced lean, correcting the incomplete height-only change in 0.2.4. Trees, shrubs and ground plants thin continuously toward super glaciers. Freezing a snowy wetland removes lilies whose water support becomes ice. Both hosts restrict natural polar-bear spawning to frozen oceans and glacier ice, excluding frozen lakes; commands, eggs, spawners and existing bears are unaffected.

Generation changes require a new recipe/world; existing immutable recipes and saved chunks are preserved. Sea level Y100, building range Y-64..511 and the 0.2.7 Y500 cloud-rendering change remain. Chunk-loading stalls and visible gaps can still occur during exploration.

Windows **0.2.8**, BDS terrain **1.0.51** / structures **1.0.66**, kernel **2.211**. Offline regressions cover real-seed spire descriptors, voxel tip displacement, connectivity and chunk order, vegetation density, warm/frozen lily support, spawn policy and old-recipe output compatibility.

## 0.2.7 — Windows cloud rendering at Y500

Fixes clouds staying at their native altitude despite the old Y500 setting. The renderer recalculated cloud placement from the dimension getter, bypassing the cached value previously changed by the mod. This update shifts the actual cloud render translation to Y500 and adjusts upper/lower mesh selection at the same altitude for original graphics and Vibrant Visuals.

Diagnostics now report the native and corrected output world heights separately for each graphics mode. Native surface bias and cloud thickness remain, so the cloud base is approximately Y500.33. This is a Windows rendering change; existing supported worlds can be used without regeneration. Terrain remains at kernel 2.210, sea level Y100 and building range Y-64..511; BDS stays at terrain 1.0.50 / structures 1.0.65.

## 0.2.6 — Windows native pack-source path identity

- Fix the mixed path separators that made Windows new-world creation report a missing native behavior-pack source. Bedrock registers forward-slash UTF-8 paths and compares them byte for byte; filesystem path joining produced a backslash before `behavior_packs`.
- Use the same UTF-8 path format when binding and looking up the world source, record both lookup and registered paths, and retain the height validation and safe failed-attachment retry introduced in 0.2.5.
- Avoid an additional repository refresh after `addWorldResourcePacks`, which already performs that operation in the pinned client.

The cause was confirmed by read-only inspection of the failing 0.2.5 client: the source existed, its discovery latch was set, and its registered path used forward slashes.  BDS stays at terrain 1.0.50 / structures 1.0.65; terrain kernel 2.210 and generation rules are unchanged.

## 0.2.5 — Windows new-world height-pack discovery and retry

- Rearm discovery for the new world's behavior-pack directory after native pack copying and before repository refresh. A directory scanned before the height pack was written must not keep an empty cached result.
- If height-pack handoff fails before native server startup, preserve this job's unchanged terrain attachment in its creation-task backup. A retry can attach again; initialized worlds, changed payloads and unrelated pack selections are protected.
- Record pack discovery state and the actual failure phase in the creation task. Keep height-resource and runtime-height checks in place.

Windows **0.2.5**. BDS remains terrain **1.0.50** / structures **1.0.65**, kernel **2.210**; generation rules, sea level and building limits are unchanged. Source is maintained in both repositories. World creation depends on native resource-pack discovery as well as the generated files.

## 0.2.4 — regional planning stalls and tall glacier spires

- Connect native structure queries to the same regional-plan disk cache as terrain generation. Exclude only structure policy fields from terrain cache identity; avoid repeating drainage planning while holding the shared structure lock.
- Sample lake surveys on demand and reuse river survey columns. Clip conifer crowns before expensive per-voxel work, hoist repeated broadleaf/birch calculations, and reuse jungle shapes within each serial vegetation worker.
- Restore new-world large glacier spires to the 88–159-block design range, retaining wider bases and the build ceiling. Existing recipes preserve their original spires.
- Record actual native load, structure, decoration, lighting and Windows mesh-builder durations, separately from polled stage residence. Add structure-lock and regional-cache statistics. These timings do not measure GPU upload or visibility.

Windows **0.2.4**, BDS terrain **1.0.50** / structures **1.0.65**, kernel **2.210**. Sea level Y100 and build range Y-64..511 are unchanged. Visible gaps and forest-loading stalls can still occur.

## 0.2.3 — 2026-10-27

- Recover stalled chunk jobs and enclosed holes without generating the untouched view frontier; keep one repair halo per player.
- Add Windows queue, compute, fill, native stage and tick diagnostics. Mesh/network timings are not inferred from native chunk readiness.
- Filter jungle vine candidates before sorting and skip empty structure vegetation reservations. Preserve terrain output.
- Target Y500 clouds in both classic and Vibrant Visuals rendering for expanded Overworlds.
- BDS terrain 1.0.49 / structures 1.0.64. Android remains archived. Forest chunk loading can still stall during exploration.

## 0.2.2 — Windows local-world startup

- Register the new world's pack source before loading its height behavior pack; include the exact height pack identity in native `LevelSettings` as well as the saved pack-selection file.
- Read and validate the overworld resource selected by the native server pack manager before activating terrain generation. Missing/conflicting resources reject startup before native chunk jobs can begin.
- Do not release the terrain session immediately after native initialization returns failure: native queued work still belongs to the level until engine teardown.
- Add persistent startup-phase diagnostics and remove stale error text after successful initialization.
- Correct the bundled installation README's stale version and sea-level text.

Windows **0.2.2**; BDS remains terrain **1.0.48** / structures **1.0.63**; kernel **2.209** and generation recipes are unchanged. This is a Windows adapter fix, maintained in both source trees. No new BDS world is needed. Android remains archived.

Evidence from the reported 0.2.1 failure: native height -64..319 vs saved -64..511, zero generated chunks/players/ticks, followed by `closed-world-request` after early session release. The same height behavior pack works in isolated BDS with experimental toggles both disabled and enabled.

## 0.2.1 — visible chunk recovery and inland landforms

- Recovery scans the player's requested view (up to 64 chunks), instead of stopping at 32. Two disjoint 5×5 repair cores retain eight dependency rings each. Distant repairs no longer count as nearby player backlog and suppress their own follow-up. Repair lifetime is 45 seconds with bounded retries; no incomplete chunk is marked loaded.
- Basins have wider floors and irregular outlines. Inland basin slopes no longer inherit a sea-level beach ring. The catalogue still uses 133 for a representative basin, not a guarantee that all basins share one size.
- Entries 134–136 now cut deep, narrow, asymmetric surface canyons. Width and depth vary along curved paths; a surveyed inland canyon may descend below sea level without being treated as ocean.
- Jungle trees gain 20–30 blocks within the build ceiling. Raised mountain interiors gain two local cave levels, irregular branches and descending connections to the deep network; lowland cave geometry is preserved.
- Lakes accept quantized local minima and larger closed depressions, with a higher regional cap. Surface lava pools use the same sealed, up-to-three-lobe layout as water pools, at a lower selection probability, with a one-block stone border. Village candidate spacing is 16 chunks instead of 20; footprint safety checks remain in place. Candidate density is not an observed village count.

Windows **0.2.1**, BDS terrain **1.0.48** / structures **1.0.63**, kernel **2.209**. Sea level remains Y100 and building range Y-64..511. New generation uses immutable `elevationRevision=2`, `smallPoolsVersion=3`, and `cave.uplandNetworks=1`; supported older recipes retain their rules. Android remains archived.

Known issue: chunk-loading stalls and visible gaps can still occur. Create a new world to use the changed terrain generation rules.

本版修正可见区块恢复的范围与积压计数，扩大并打散盆地、移除盆缘海滩环，将三档裂谷调整为深窄峡谷。丛林树增加 20–30 格，补充山体上层洞网与连接；增加湖泊和村庄候选机会，岩浆坑复用水坑封闭布局并增加石边。保留旧配方与旧世界。

## 0.2.0 — basins, altitude variants and snowy landscapes

- New worlds use sea level **Y100**. Land rises with a continuous profile while the existing peak range and **Y-64..511** building limits remain.
- Inland basins have **Y60–100** floors, surrounding drainage divides and independent local water levels. Low, middle and high altitude variants preserve their parent landscape; the transition bands overlap instead of forming height steps. Plateaus remain above Y150.
- Added small, medium and large rifts with curved axes, asymmetric sides, tapered ends and solid floors.
- Every parent biome can receive a snow skin. Glaciers have a fully snowy collar extending about 32 chunks beyond their edge, fading over the next 32 chunks. Hot volcanic cores stay clear; cold outskirts can retain snow.
- Broadened ice-spire roots and reduced excessive lean and height. Ice-body geometry no longer follows the patchy surface-material selector.
- Volcanically coated rock touching coastal water can form irregular obsidian patches.
- Visible chunk recovery now includes its dependency halo in loading priority. A stalled request can retry twice with backoff; immediate player surroundings still come first.

Use a new world to experience the new generation. Existing supported recipes keep their original rules.

新世界海面 Y100、内陆盆地 Y60～100、连续海拔变种、三档裂谷、各群系覆雪和冰川外围雪带；改善冰尖峰根部与倾斜，火山海岸增加黑曜石接触带。可见区块恢复加入依赖优先级和有间隔的有限重试。

## 0.1.19 — kernel and world-session foundations

- BDS, Windows LL and the packaged CLI now link the same SDK-free terrain library. The library owns immutable recipes and hides the Engine/Field implementation behind a facade.
- Windows compiles its entry point, terrain host and structure host separately. World setup, status, hooks and release operations use explicit adapter interfaces.
- Regional plans and cache-directory bindings belong to a world context. Terrain sessions own calculators, worker queues, chunk caches, the cache writer and latency statistics. Closing drains admitted mod work before releasing these resources; nested admitted callbacks can finish.
- Added world/recipe lifetime, same-seed context isolation, shutdown/worker-queue/cache-flush tests and a reproducible byte/latency comparison tool. Windows world counters reset on re-entry. Running BDS structure runtimes now refuse hot-disable, matching the terrain runtime.
- CI uploads the actual manifest-derived package name instead of the obsolete fixed 0.1.5 filename.

Terrain recipe **2.207** is unchanged: this release adds no terrain redesign. The existing native-write locks and fatal protection against persisting unfinished chunks remain. This is the first foundation stage; internal algorithm modules and remaining native structure state still need incremental separation. Offline timing is not a measurement of server-to-client loading, and no loading-speed improvement is claimed.

BDS terrain **1.0.46**, structures **1.0.61**; Windows **0.1.19**. Sea level Y64 and build range Y-64..511 remain. Android stays archived.

本版整理共享内核、Windows 接口边界和世界会话资源，不改地形配方。缓存、计算器与统计按世界隔离，关闭前等待已接收任务完成；保留原生写入锁和防止半成品区块落盘的保护。完整结构状态拆分和服务器加载性能优化尚未完成。

## 0.1.18 — volcano scale and world creation

- Reduced typical crater radii to 18–42 blocks, with a 5% large category of 45–58 blocks before boundary variation. The previous revision widened every crater.
- Raised lava to 7–10 blocks below the lowest sampled rim. Bent, asymmetric underground lobes and rock shelves replace the regular funnel profile; the connected magma core, bedrock seal, deepslate and diamond rules remain.
- Windows creation no longer treats an empty pre-start pack-repository snapshot as a failed world. Pack files and selection are still checked, and the actual Overworld height must match before joining.
- Existing 0.1.17 and earlier supported recipes keep their generation. New volcano rules apply to new worlds. Sea level remains Y64; building remains Y-64..511. BDS and Windows LL share the terrain changes; Android remains archived.

常见火山口缩小，少量保留大型个体；岩浆面靠近最低口缘，地下改为偏转、不对称的膨大与岩壁。Windows 取消原生加载完成前的包仓库误拦截，仍校验文件、选包及进入世界前的实际高度。

## 0.1.17 — volcano magma body and Windows loading

- Volcanoes now have a broad lava mouth connected to one continuous magma body that widens towards the world bottom. The bedrock floor and a solid rock seal remain intact.
- Fixed Windows mod startup rejecting the supported game after LeviLauncher added its loader section. Version, code-section and instruction checks remain active, and diagnostics now state the failing check.
- New worlds use the revised volcano. Existing supported world recipes, including 0.1.16, keep their original generation. Existing vanilla worlds are not converted.

Sea level remains Y64 and the build range remains Y-64..511.

火山改为从宽阔熔岩口连续向地下扩大的岩浆体，保留基岩封底。修复 Windows LL 因启动器增加加载段而被误判为不兼容、模组未加载的问题。新火山用于新建世界；已有受支持模组存档保留原规则，原版存档不自动转换。

## 0.1.16 — rebuilt from 0.1.13 / 从 0.1.13 重新实现

- Sea level Y64; raised land, continuous foothills and five mountain height bands, with a higher mountain snow belt. Build range remains Y-64..511.
- Removed the barren outer volcanic ring. Added a curved, flaring conduit, finite underground chambers, deepslate and tuff. Diamond generation gains independent extra attempts towards the centre, capped at twice the normal attempt rate and retaining normal height/host/exposure rules.
- Sparse surface moss patches and occasional azaleas above actual lush cave columns.
- Village candidate density 2.56×, with terrain suitability checks and at least 272 blocks between candidate anchors.
- Teleport recovery watches dependency-stage progress. Busy ticks suspend optional preloading; at most one gap-repair window is active.
- Default README is English; Chinese documentation remains available.

BDS and Windows LL share these rules. Android remains archived. Existing 0.1.13 and earlier supported recipes retain their terrain; experimental 0.1.14/0.1.15 (kernel 2.204) worlds require their retained matching release and are not silently migrated.

The three reported seed-15 coordinates did not show persisted missing solid blocks in the saved snapshot. The cause of the reported gap remains undetermined.

本次基于 0.1.13 重做。海面 Y64、分级山地和高原衔接、雪线、火山地下、苔藓与杜鹃、村庄密度、传送恢复均同步两端。新测试世界使用种子 18，旧世界保留。种子 15 的三处疑似永久缺块尚未复现，原因未确定。

## 0.1.15 / 0.1.14 (archived experiments / 已撤回的实验方向)

Historical packages and Git tags are retained for rollback. Version 0.1.16 restores the 0.1.13 source baseline before implementing the changes again; these experimental worlds are not automatically converted.

## 0.1.13

- 新增宽阔缓起伏高原，主要位于 Y180～300，边缘连续缓坡衔接低地与高山；保留海面 Y40、约 Y480 的峰顶和 Y511 建造上限。
- 高原采用共享地形采样，河谷沿新地势生成，植被随高原权重向疏林过渡。既有存档配方保持原规则，新世界才启用高原。
- /karma 新增 [132] 高原，目的地检查周围地势与干燥落点，保留原编号与可选模式；入服蓝字提示本次变更。
- BDS 与 Windows LL 同步；Android 封档。

## 0.1.12

- 修复新高度世界中洞群在 Y319 被截断的问题：掩码、材料写入及查询同步支持 Y511，保留自然洞顶和旧配方。
- 山地植被采用与雪线一致的地表生态温度和等效海拔，针叶林、阔叶林、白桦林及其他树型按统一树线渐变；山地灌木与地被随山体适配。
- 高山地下补充岩脉、洞穴生态、小型密闭水池和水洞，扩展怪物房候选高度，补全覆雪山体的绿宝石资格；原版矿物高度分布、深层熔岩和低地规则保留。
- 修复无限世界旧范围以外超级冰川的专属天气判断；诊断版本号与实际安装清单统一，并加入回归校验。
- 海面 Y40、峰顶约 Y480、建造范围 Y-64..511、服务端视距48保持。新规则仅随新世界配方启用，旧存档不自动迁移。
- BDS 与 Windows LL 同步，Android 继续封档。

## 0.1.11

- 山地覆雪带随山峰抬升后的高度调整，低海拔冰雪群系保留原规则；海面 Y=40、峰顶约 Y=480、建造上限 Y=511 保持。
- 区域规划改为按区域共享计算结果，不再在完整规划期间持有全局锁；仅规划影响当前采样点的相邻区域，保留逐格河岸校验。
- 进服、传送时优先完成脚下 3×3 区块；就近区块未就绪或计算拥堵时，暂缓额外的前方预加载和远处缺口修复，保留八区块依赖范围。
- BDS 默认视距上限为 48；实际视距取服务端上限与客户端请求的较小值。
- BDS 与 Windows LL 共享修复；新配方仅用于新世界，旧存档不自动迁移。安卓保持封档。

## 0.1.10

- 新增 MIT 协议，项目原创代码采用 MIT；第三方及上游衍生内容保留各自许可和声明。
- 修复河流水位高于天然岸边：规划时逐格检查河道及岸边，支流优先寻找更低的汇流点，避免形成裸露水带。
- 修复恶地内部被冰川规则切出草地、沙带的问题；统一干旱气候，侵蚀石柱的高度在水系规划前计算，保留陶瓦高原和陡坡。
- 修复 `/karma tp 111` 把恶地边缘小块沙地当作沙漠：目的地及周围 128 格范围取样，排除过渡沙带和积水；旧目录会重建。
- 共享修复覆盖 BDS 和 Windows LL；新世界启用新配方，旧存档不回填或删除区块。海面 Y=40、峰顶约 Y=480、建造上限 Y=511 保持，安卓封档。
- 增加种子 11 的边界坐标与区块输出回归。

- 修复探索期间结构缓存回收与待处理实体任务之间的失效指针风险；回收和引用清理统一在结构阶段锁内完成。
- BDS `/karma tp <序号> [模式]`：模式可省略，省略时保持当前模式；1 为创造、0 为观察者。移除 `/karma back` 及退出时自动返回。
- 新世界的水坑水面和坑底上升一格，部分水坑连成两至三个；每个水体共用水位，并检查岸边闭合。
- 陶瓦地形增加高原抬升、层状阶地和陡峭崖面；沙漠、恶地外围增加干湿缓冲，避免紧邻丛林、沼泽等湿润群系。
- 区域河网 v3 给原本共线的河段增加贝塞尔弯曲，保留汇流坐标和连续水位。
- BDS 与 Windows LL 共用生成与结构修复；海面 Y=40、峰顶约 Y=480、建造上限 Y=511 保持。旧世界沿用原生成配方；安卓封档。

# 更新日志

## 0.1.6 / BDS 指令组件 1.0.48 — 2026-10-23

- `/karma` 显示完整群系/结构目录；`/karma tp <序号> <模式>` 要求两个整数，1 为创造、0 为观察者，保留稳定编号和 `/karma back`。
- 玩家进入时用蓝字显示最近更新地形的编号和内容；缺少坐标的目录条目仍可见。
- Windows LL 同步构建，生成规则保持 0.1.5；该测试命令由 BDS 提供，未新增 Windows 单机命令。
- 隔离运行当前 BDS，确认维度配置可把范围从 -64..319 扩至 -64..511，正常重启后保持。此版本仅包含高度范围实验，尚未加入发布包。详见 [高度方案](docs/HEIGHT-FEASIBILITY.md)。
- Android 已停止维护。

## Windows LL 0.1.0 — 2026-10-19

- Windows 客户端启用独立版本号，当前版本定为 0.1.0；BDS 版本号不变。
- 继承 Windows 1.0.40 的地形和结构规则，支持普通新世界、自定义种子与随探索生成。
- 提供 LeviLauncher 可直接导入的完整 ZIP，包含种子生成运行文件、安装说明和依赖许可。
- 兼容 Minecraft 1.26.20.04 / LeviLamina 26.20.7 客户端版。

## 1.0.42 — 2026-10-19（BDS 测试功能）

- 修复关闭命令反馈时 `/karma tp` 不显示列表的问题；结构和群系列表直接发给执行者，分批显示。
- 控制台仍使用命令输出；传送编号、已保存坐标和世界生成规则不变。

## 1.0.41 — 2026-10-18（BDS 测试功能）

- `/karma tp` 增加群系传送，每类一个位置，编号从 101 开始；原有结构编号保持不变。
- 普通冰川、超级冰川、火山、小型石峰林、巨木森林单独列出。
- 空服时分批搜索并保存进度，未找到的项目显示状态；支持 `/karma back`。
- 本次仅更新 BDS 测试菜单，保留现有世界和种子，不改变生成规则。

## 1.0.40 — 2026-10-18

- 修正入口附近坡地将整栋建筑抬高的问题，入口按自身地面定位，外围保留可通行坡度。
- 栅栏门不再被识别为地面，修正围栏庭院下沉一格的问题。
- BDS 与 Windows LL 使用相同规则。BDS 新测试世界使用种子 2，保留旧世界。

## 1.0.39 — 2026-10-18

- BDS 与 Windows LL 使用同一结构规划流程；旧种子配置不再切回旧结构分支。
- 村庄地基排除植被，建筑按可通行边沿适配地面，避免内部水坑抬高整栋建筑。
- 篝火保留地面支撑；道路使用规划后的高度，移除依据放置结果再次降低路面的处理。
- 修整操作按所属区块索引，保留房屋内部空气和结构方块。

已生成的区块不会自动重建。

## 1.0.27-a — 2026-10-16

首个 GitHub BDS 预发布包，包含地形生成、原版结构组件和新世界模板。

- 山地、沙漠、火山、冰川、河流与湖泊，以及森林和地下洞穴。
- 原版结构接入及道路、地基和周边地形适配。
- 支持 BDS `1.26.20.5`、LeviLamina `26.20.7`，运行于支持 AVX2 的 Windows x64 设备。
- 包内地形种子为 `288493980`，X/Z 范围为 `-20000` 至 `19999`。

此包用于新世界，不包含 Windows 客户端或 Android 安装包。安装步骤见[安装指南](docs/INSTALL.md)，使用前请阅读[已知问题](docs/KNOWN_ISSUES.md)。
