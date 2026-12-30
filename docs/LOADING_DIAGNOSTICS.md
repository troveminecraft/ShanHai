# Loading and crash diagnostics

## Local surface checks on Windows 26.60

Starting with 0.4.23, the normal game log includes a `Surface:` summary on local world exit. Counts are samples, so one location can appear many times. `unavailable` covers absent, incomplete or placeholder client chunks. `waiting` counts visible sections without confirmed local block data. Neither count establishes damage to a saved world.

`meshes` counts matching render entries. `candidates` counts suspect exposed sections. `requests` counts local rebuild requests and `renderable` counts sections later observed with drawable geometry. These observations cannot confirm GPU display or prove that a particular request caused the change. `gapRequests` and `gapReady` refer to integrated server recovery windows and completed 5×5 cores. `publisherResets` counts full view resets requested by arrival recovery.

If a section stays invisible, note the coordinates, dimension and whether walking closer changes the result. Compare those observations with the summary and the independent save scan before considering any recovery on a copy.

## Development builds

The session recorder and loading/mesh timing hooks described here require a local development build with `--dev_tools=y` (or `-DevTools` in the PowerShell build scripts). Release builds omit these diagnostics.

Each Windows local-world session has a separate directory under `mods/mountains-seas/diagnostics/sessions/`. The session header records the installed mod version, game line, seed, world path and process start time.

The structure performance snapshot counts `completionHintMisses` when a completed prefill cannot retain its optional hint. Decoration then checks the reservations again. `prefillDiagnosticFailures` counts exceptions raised by the diagnostic callback after a successful native submission. The deferred writer maintains its own I/O failure counters. Native submission failures continue through the structure failure report.

A background writer records a heartbeat every 500 ms, including active task spans, recently completed spans, OS thread IDs, parent span IDs, chunk coordinates, memory use, page faults, and process CPU time. It reads copied diagnostic data only; it never accesses Minecraft world objects. The main thread contributes a status snapshot once per second during the first three minutes, then once per five seconds. `statusAgeUs` shows when that snapshot stops advancing. Four rotating event files retain up to roughly 64 MiB per session. Capacity drops and write failures are counted; this is a bounded flight recorder, not an exhaustive trace of every native operation.

Spans distinguish the request gate, derived-cache reads, calculator waits, calculation, terrain fill, regional prewarming, structure lock waits/holds, native structure/decoration/lighting tasks, and small-feature placement. An active span with a growing duration identifies the operation still in progress; completed spans alone cannot reveal a blocked task. Missing mesh samples mean renderer coverage is unknown, not that rendering is healthy. GPU publication is not measured.

Since 0.4.1, `terrain.same_chunk_wait` covers sharing an existing in-flight request; `terrain.request_capacity_wait` covers the 4,096-request bound. Neither includes the producer's own computation as a wait sample. `nativeWork.chunkRequests` records owners, joins, capacity waits, active and peak entries, callers and the limit. The older `latency.sameChunkWait` field remains available but now measures actual same-key waits instead of hash-bucket lock acquisition. Compare revisions with this change in measurement scope in mind.

Coalesced callers are counted as `joins`, rather than a second decoded-cache lookup. Consequently, a lower `cacheMemoryHits` count alone does not indicate a cache regression across this revision.

After reproducing an issue, exit Minecraft if it still responds and run `collect-diagnostics.cmd` in the mod directory. It produces a local `diagnostics/support-*.zip` containing recent session records, installed-module identity, launcher logs, the two latest LL crash traces and minidumps, and relevant terrain metadata. It excludes saved chunk databases and derived chunk caches. An optional `--include-system-dumps` argument to the Python collector adds the two latest Windows Minecraft dumps; those files are explicitly labelled as not yet associated with a particular game instance. Logs and dumps can contain local paths and game/account identifiers; the collector does not transmit them.

The 26.51 monster-room crash fixed in 0.3.5 was an uninitialized feature transaction pointer after the native constructor disappeared from the SDK. Loading stalls remain under investigation. Diagnostic timestamps and task durations are evidence for that investigation, not a promise that all stalls are resolved.

Since 0.3.7, `pipeline.scheduler` identifies the completion-oriented bounded-age policy. `clientMeshBuild` times active client Overworld builders without requiring the renderer ClientLevel to equal the integrated server Level. It still excludes GPU upload and visibility. A long main-thread snapshot gap can also occur while the game is paused or unfocused; correlate it with the player’s actions and background task progress before attributing it to a loading stall.


## Section-level observations

`nativeWork.clientMeshBuild.sections` records the existing builder hook by chunk and vertical section. Bit 0 represents Y-64..-49, through bit 35 at Y496..511. `seenMask` means a builder was entered; `builderReturnedMask` means it returned; native built/can-render flags are sampled on return, before GPU publication. They are not proof that the section was visible on screen.

The collector uses 512 fixed slots, emits the 64 most recent columns and counts skipped observations under contention. It does not request chunks, resend terrain or retry rendering. The three most recent recognized diagnostic sessions are retained.

Compare structure lock hold/wait times with terrain calculation and per-height mesh observations. A lock stall can delay many neighbouring chunks, but does not prove why an already built lower section remains invisible. Paused or unfocused intervals must be separated from active work. Previously reported end-to-end gameplay checks and new regression measurements describe different revisions.
