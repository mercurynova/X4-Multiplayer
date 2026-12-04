# neresco: reference study (Linux-first LAN multiplayer mod)

Source: `references/neresco/` (git clone, one commit, 2026-08-27, subject "untested Windows Multiplayer"). **Reference only, no
license. X4MP must not copy code.** Everything below is paraphrased. Line refs are `file:line` inside that clone
(`STATE.md` = `S`, `FOLLOWUP.md` = `F`, `README.md` = `R`, `from_LLM_to_LLM.md` = `L`, `FEATURES.csv` = `CSV`).
No game-logic source is shipped: the C++ (`x4mp`, `x4mp_stream`) exists only as compiled `.so` / `.dll`
(not run, not disassembled). Readable parts are the docs, two Lua files, one MD file, the launchers (`scripts/*.sh`,
`x4mp_windows/x4mp.bat`) and `libraries/factions.xml`. So every protocol or algorithm claim here comes from the authors' own docs
and is **unverified against code**. The docs are LLM-written session logs and are honest about what was never tested in-game.

## 0. Relationship to `references/old-mod/` (brief)

Same project, two snapshots. `old-mod` is the **later, superset** snapshot; neresco is the earlier one. Consequence: neresco adds
almost nothing that `docs/x4-api-notes.md` (already built from old-mod, as "the reference") does not have.

| | `neresco` | `old-mod` |
|---|---|---|
| Git | 1 commit, 2026-08-27, "untested Windows Multiplayer" | 1 commit, 2026-09-20, "Players broadcast their spacesuit, and host-side ghosts never changed ship" |
| `FOLLOWUP.md`, `from_LLM_to_LLM.md` | identical | identical (byte-for-byte) |
| `STATE.md` | 904 lines, ends 2026-08-21 | 1171 lines; first 908 lines are the same history, then adds three Windows entries (2026-09-18 smoke test, 2026-09-18 menu-host and MD-hook fixes, 2026-09-19 FULL-framing bug) |
| `README.md` | 282 lines, "Built for Linux", Windows "future work" | 325 lines, adds a "Status, read this first" table and the Windows caveats |
| `FEATURES.csv` | 31 rows | 40 rows (adds 9 Windows / harness / framing rows) |
| Linux `.so` | `x4mp.so` 202664 B | same size, dated 2026-10-01 (x4mp_stream byte-identical, `cmp` equal) |
| Windows package | `x4mp.dll` (+ `_live` copy), `x4mp.bat`, `README.txt`, **no `version_db`** | `x4mp.dll` differs (rebuilt), adds `patches/` (a source diff for the menu-host fix), `tools/` (`fake_client.py`, install/check/collect-logs scripts), `TESTING.md`, `.bat` installers |
| `extensions/x4native/ui/x4native.lua`, `x4mp_menu.lua`, MD `x4native_main.xml` | identical | identical |

Verdict: read old-mod for the Windows story; neresco is useful only as the clean "before Windows" snapshot. Nothing here contradicts old-mod.
The old-mod patch file is the only place a slice of their C++ source is visible (not studied here).

## 1. Architecture

### 1.1 Topology
- LAN direct-IP, no Steam. **Host** = a normal X4 window running the authoritative universe (R:10-15, S:7-9). **Clients** = normal X4 windows
  that load the **same save file** as the host, then reconcile against the host's stream (L:33-45, R:208-238).
  Contrast with X4MP: we have a dedicated server in the middle and a single authority; they have no server process at all.
- Three extensions (`extensions/`): `x4native` (the proxy/bridge, a Linux fork of X4Native), `x4mp` (net + host logic + menu + ghost factions),
  `x4mp_stream` (client reconciliation/render pass). `x4mp_stream.data` is an x4native event that carries stream lines from `x4mp` to
  `x4mp_stream` (S:696-701). Priorities 50 / 60 in `x4native.json` (`extensions/x4mp/x4native.json:3`, `x4mp_stream/x4native.json:2`).

### 1.2 How they hook X4 (what the .so/.dll are)
- **No `LD_PRELOAD` for the mod.** Hooking is the stock X4Native route: a Lua file (`extensions/x4native/ui/x4native.lua:35-61`) calls
  `package.loadlib(libx4native_64.so, "luaopen_x4native")` from the game's embedded LuaJIT, gets back an API table, stored in `_G.__X4NATIVE_API`
  (`x4native.lua:56`). `x4native.lua` then calls `discover_extensions()` which `dlopen`s each extension's `.so` and calls its `x4native_init`.
- Two-library design: `libx4native_64.so` is a thin proxy, `x4native_core.so` is the real core (1 MB). Proxy copies/loads the core as a "live" copy so
  the on-disk file is not locked (`x4native.lua:5-14`, Windows analog `x4native_64.dll` + `x4native_core_live.dll`).
- An `LD_PRELOAD` Vulkan shim (`libshim/vkshim.c`) plus forced `VK_ICD_FILENAMES` existed early and was later found unnecessary (S:94-95); the run
  script still force-sets `VK_ICD_FILENAMES` to radv (`scripts/x4mp_run.sh:122`; launcher made this conditional later, S:311, S:362). Linux-only noise.
- **Lua stripped `package`**: the game's LuaJIT hides the `package` global; they recover it via `require("package")` or an ffi `dlopen`/`dlsym`
  fallback (`x4native.lua:23-45`). Windows adds a Protected UI Mode requirement (the Linux Lua comment says it is not needed, `x4native.lua:38`).
- **MD bridge** (`extensions/x4native/md/x4native_main.xml`): four cues raise Lua events `x4native.game_loaded` (:9-17, `event_game_loaded`),
  `.game_started` (:21-29, new game only), `.universe_ready` (:37-45, `event_universe_generated`, fires for new game AND load), `.game_saved` (:48-56).
  Lua forwards them to C++ (`x4native.lua:71-74`) and also polls `C.GetPlayerID() ~= 0` per frame as a fallback (`x4native.lua:130-137`,
  guard against double fire `:98-126`). Per-frame hook: `SetScript("onUpdate")` raising `on_frame_update` (`:157-190`).
- **Typed MD events** from C++ (not through MD XML): they subscribe to numbered event type ids via a native hook on an internal function whose address
  comes from `native/version_db/internal_functions.json` (Windows RVAs, F:80-84, L:63-70). Used ids: Killed 237, EntityChangedOwner 175,
  BoardingOperationStarted 41, Removed 40, BoardingPhaseChanged 42, AttackStarted 32, AttackStopped 33 (F:57-60, F:119-120, F:136-148).
- **Menu injection** (`extensions/x4mp/ui/x4mp_menu.lua:64-165`): fetch `Menus["OptionsMenu"]`, pull the `config` **upvalue** from `menu.displayOptions` with
  `debug.getupvalue`, append two rows to `config.optionDefinitions.main`, wrap `menu.submenuHandler`. Host call is deferred 0.1 s with
  `Helper.addDelayedOneTimeCallbackOnUpdate` because calling `NewMultiplayerGame` synchronously from the handler crashes (`x4mp_menu.lua:141-149`).
  Retried on `gfx_ok` / `show` events (`:175-177`).
- **No `os.getenv` in game Lua** (S:94-97), yet `x4mp_menu.lua:30` still calls it guarded (`os and os.getenv`), so the menu join IP is always the default.
  All config therefore lives in env vars read by the C++ side. Windows consequence (old-mod only): Steam relaunch drops the env, see 4.

### 1.3 Protocol
- **Text lines, `\n` terminated**, one TCP stream (consolidated mode, TCP 7778 default, S:694-702) or UDP 7777 (S:700, README table R:158-166). Earlier a UDP-control +
  TCP-data split ("legacy", still selectable). Transport started as raw UDP after the built-in game multiplayer (`NewMultiplayerGame` /
  `ConnectToMultiplayerGame`, RakNet) was found not to work without Steam (S:170-176).
- Verbs host to client: `WELCOME`, `PING`, `SNAP <pid> <zone> <x y z> <yaw pitch roll> <tick>` (swing camera/player, S:197-217 + S:232-243),
  `FULL 1` (snapshot header), `OBJ <id> <sectormacro> <x y z> <yaw pitch roll> <faction> <macro>` (S:488-492), `PLAYER <cid> <x y z> <yaw pitch roll> <macro> <faction> <sectormacro>`
  (S:544), `STA <id> <sectormacro> <pos> <rot> player <macro>` (F:42-47), `KILL <host_id>`, `PLAYERDIED <key>`, `CAPTURE <host_id> <faction>`,
  `CARGO <key> <n> <ware> <amt> ...`, `TRADE` (R:32-41).
- Verbs client to host: `JOIN`, `PLAYER ...` (cid-less), `INPUT`, `PONG`, `ACT BUILD <seq> <macro> <pos> <rot> <sectormacro>`, `ACT KILL <host_id>`,
  `ACT PLAYERDIED`, `ACT CARGO <n> <ware> <amt>...`, `ACT TRADE`, `ACT CAPTURE <host_id>` (F:36-125, S:828-835).
- Rates: state at 15 Hz (`X4MP_UPDATE_HZ`), delta threshold 0.5 m with periodic forced full refresh, packets batched to 60000 B (S:442-460). Host prunes silent
  clients after 30 s, client reconnects after 15 s of silence, PING every ~5 s (S:420-428).
- Lessons about their wire format (they did not use a schema): the ASCII lines cost ~100 B per object (S:455-456), they admit a binary protocol would be ~10x smaller;
  fixed-length `memcpy` of `"FULL 1\n"` dropped the newline (old-mod only), proving framing by hand is brittle. X4MP's FlatBuffers is the right call.

### 1.4 Save transfer
- Client **must** load the same save: `X4MP_SAVE` names it, launcher pulls it from the host by `scp` (passwordless SSH) into the client's save dir
  (`scripts/x4mp_run.sh:148-165`, R:193-206). Names are passed **without** `.xml.gz` because `IsSaveValid` rejects the extension (S:123-128). Save is loaded by raising
  the game's own `loadSave` Lua event with the name (S:117-122), after `IsSaveListLoadingComplete()` reports true.
- Windows launcher does the same with `scp` and a per-install `x4mp_client.key` (a GUID + name) as the client identity (`x4mp_windows/x4mp.bat:44-58`).
- Contrast: X4MP streams a galaxy snapshot rather than needing a byte-identical save on every client.

### 1.5 Launcher
- Linux `scripts/x4mp_launcher.sh` (438 lines, interactive) and `x4mp_run.sh` (189 lines, env-driven). Windows `x4mp.bat` (401 lines, flat `goto` flow to avoid
  `%var%` expansion traps inside `if ( )` blocks, `x4mp.bat:13-14`).
- Prompts: role, save or gamestart (16 vanilla `x4ep1_gamestart_*` ids hard-listed, `x4mp.bat:172-187`), start mode (in-game menu vs auto-start), flags
  (`-showfps`, `-nocputhrottle`), transport, net mode, region streaming, simulation mode, anti-flicker mode, debug. Everything is exported as `X4MP_*` env vars.
- Game flags used: `./X4 -nologo -nosound -noinput` on Linux (`x4mp_run.sh:180,188`); `X4.exe -nologo` on Windows (`x4mp.bat:358`).
- Only one X4 instance can run per machine (S:283), hence two PCs for any test.

## 2. What works vs. untested

From `CSV` and `R:10-75`:
- **Verified in play (Linux, two PCs)**: connect/reconnect stability (28+ min), player position, other player as ghost ship under a real faction,
  camera snap on join, host-built and client-built station replication (host-side verified; a user-built station was never functionally tested, S:914-915), ghost-rendering mode
  flicker-free by their own counters (`[FLK] drift=0 pin=0`).
- **Deployed but never validated in-game (marked yellow)**: ship cargo sync, station inventory via `ACT TRADE`, kills, player death, boarding + capture
  (`CSV:14-15,18-19,21-22`). The authors state they cannot play the game and the human tester never closed the loop (L:17-27).
- **Not implemented**: credits, shot/projectile/damage replication, station production economy, boarding operation (marines/phases) on peers (`CSV:16,17,20,23`).
- **Windows**: the DLLs exist and "untested Windows Multiplayer" is the commit subject. neresco's own `x4mp_windows/README.txt:1-61` is a user guide with no caveats;
  the real story is in old-mod (smoke-test found the env-var/Steam relaunch problem, a menu-host listener loss across UI reload, and a missing `version_db` that silently disabled
  MD hooks; client path still never run on Windows).
- Perf stated honestly: ~25-30 FPS host with 1-2 clients (their high-sim cost, not network; TCP vs UDP A/B showed no difference, S:689-692).

## 3. How they solve the hard problems (their approach, then X4MP comparison)

### 3.1 Binding host ships to client ships (same save)
- The client loads the same save, so the local universe has "the same ships". Binding = **same ship macro + nearest local candidate**; bindings keyed by host id, released only when
  the local ship is truly invalid (S:588-592). Sector mapping by **sector macro**, not by ID: sector IDs are runtime-generated and differ even for the same save (S:334-336);
  they build a macro-to-local-sector map on `universe_ready` (139 sectors, S:479-486).
- `GetComponentData(id, "macro")` through the Lua API was needed because `GetComponentName` returns the display name (S:483-486).
- They discovered the **real** cause of their flicker was not frame/coordinate mismatch (the two instances share one coordinate frame, proven to the meter) but **population divergence**: the
  client's frozen local copy diverges from the host's simulated one, so macro+nearest binds to wrong ships (218 of 268 outliers bound to a same-macro ship ~117 km away, S:326-335).
  They abandoned binding and moved to **pure ghost rendering** (suppress the diverged local ships with `RemoveComponent`, render the host's stream as ghosts only, S:299-308).
  This validates our decision (single authority, ghosts, no same-save binding).

### 3.2 Thin-client "inert" ships
- `X4MP_INERT=1` (default): on sector entry `ActivateObject(false)` on **every** local ship in the sector so local AI cannot dock/move/kill and diverge; bound ships and ghosts are re-deactivated every
  pin pass (S:579-584). Alternative `INERT=0` (hybrid) leaves local AI on and reconciles; flickers.
- `Pause()` / `Unpause()`: the game's global Lua functions, raised from C++ via `x4mp.pause` / `x4mp.unpause` (`x4mp_menu.lua:187-202`). Tested: the sim pauses but the client still renders the whole
  loaded universe (CPU stayed ~82%, S:240-243). They stopped using it (`X4MP_PAUSE=0`).
- Boarding conflicts with inert ships (a boarded ship must simulate). Their workaround: on MD `BoardingOperationStarted` temporarily exempt that ship from the inert logic, re-inert on `Removed` (F:130-147).

### 3.3 Sector-entry reconciliation glide
- Greedy convergence (bind to nearest same-macro with no radius, snap) caused visible teleports at highway speed (15 km/s, a sector change every 20-40 s; `maxbind` up to 447 km, F:160-167).
- Fix: if a bound ship is within `X4MP_GLIDE_MAX` (20 km) it **glides** to the host position at `X4MP_GLIDE_SPEED` (1500 m/s) (~13 s for 19 km); farther ships snap while offscreen (F:168-173).
- Soft-pin variant: `X4MP_SOFT_PIN_SPEED` 3000 m/s, `X4MP_SOFT_PIN_MIN` 50 m, `X4MP_SMOOTH_TAU` 0.12, `X4MP_MAX_LAG_M` 300 m (`x4mp.bat:305-316`, R:174). The tau of 0.12 s smoothing and a hard lag cap in meters are the interesting knobs.

### 3.4 Streaming ~85k ships "without caps"
- Two separate caps they hit: (1) `GetAllFactionShips` with a fixed 2048-entry buffer silently dropped ships; fix is to size heap buffers from `GetNumAllFactionShips` (S:822-826);
  (2) the game's **ID map fills at ~2.5M objects**: spawning ghosts for the entire universe (83k ships x ~30 sub-objects) died with `AutoIDMap::Insert(): ID map is full` (S:506-510).
  So "without caps" applies only to the host's *index*; the client renders **only its current sector** (S:529-535).
- Per-sector sim: host maintains a **high-simulation set** (host player sector + every client's sector); every 5 s `ActivateObject` all ships in it and place a player-owned **satellite** in each
  (S:514-523). Whole-universe `ActivateObject` (`X4MP_FULLSIM`) is CPU-prohibitive.
- Host indexes all ships once and re-enumerates in a maintenance pass; a client entering an unindexed sector briefly caused an empty FULL snapshot that pruned the whole local sector.
  Guarded by gating on index-rebuild timestamps (S:598-600).
- Delta + rate limit: see 1.3. Region streaming (`X4MP_REGION`, pre-sync neighbouring sectors, default off) was their answer to "stream a wider region so transitions don't churn" (L:50-55).

### 3.5 Trade/cargo replication
- Diff-based: client polls its ship's cargo every ~5 s (`GetNumCargo`/`GetCargo` with `tags=""`), sends the whole list; host converges the sender's ghost with `AddTradeWare` (+1 per call) /
  `DropCargo` (bulk) and relays to others (F:90-105). Discrete station trades are *derived from the cargo diff* then applied to the host's station (located by UniverseID with a position fallback, R:38-41).
- Weaknesses (their own admissions): AddTradeWare is one unit per call, so a station gaining wares converges slowly (L:71-74); no credit read/write API found (L:65-70, F:106-109). Our notes already
  show credits ARE reachable through other means and AddTradeWare is a misuse (`docs/x4-api-notes.md:307-319`).

### 3.6 Kills via MD `Killed`
- Typed MD event 237, `source_id` = killed object, killer at `raw_event+0x18` (F:57-59). Callback runs on a **worker thread**: only memory reads, queue to the main thread (`g_pending_acts`),
  resolve and send on `on_frame_update` (F:60-69, L:99-102). Client `ACT KILL <host_id>` then host `RemoveComponent`, re-broadcast, clients remove ghost and bound local ship (guarded against the player's ship).
- Never `RemoveComponent` the player's own ship (`Game Over, killmethod=removed`); they hit this for real when a docked player's ship wasn't excluded (see 4).

### 3.7 Boarding / capture via `EntityChangedOwner`
- MD event 175; main thread reads `GetOwnerDetails2` and compares with the player's faction, then `ACT CAPTURE`; host `SetComponentOwner` + broadcast (F:114-128). Operation animation/marines **not** replicated;
  they note `CreateBoardingOperation` / `AddAttackerToBoardingOperation` + MD `BoardingPhaseChanged` (42) are exported and could replay it on the authority (F:145-148). Already in `docs/x4-api-notes.md:370-373`.

### 3.8 Station builds
- Client side: scan player-faction stations every ~10 s, diff against a baseline captured at ready, send `ACT BUILD` with macro/pos/rot/sector-macro, **re-sent each cycle**, host dedupes by `seq`
  (S:828-835). Host spawns a ghost station under the client's ghost faction and removes it on disconnect. Reverse: host streams non-baseline stations as `STA`; client spawns them once when entering the sector.
- Resend-each-cycle plus dedupe by seq is a cheap form of at-least-once delivery over a lossy path; ours is reliable by transport so it is not needed.

### 3.9 Faction for ghost ships
- First attempt: invented factions `x4mp_host`, `x4mp_client_1..8` (also shipped as `extensions/x4mp/libraries/factions.xml:19-33`, hidden, locked relations). **Failed**: `SpawnObjectAtPos2` returns 0
  ("Failed to retrieve owner faction") because those factions are not real/registered (S:810-815, F:216-220). Final solution: pick deterministic **real** factions (sorted list, host = index 0, client N = index N),
  **skipping "player" and the faction the player currently pilots** (campaign saves put the player in a foreign "alliance" ship, which made the host's ghost look like the player's own, S:814-821, F:270-283).
  Lazily compute at ghost time, not at JOIN (S:816-818, F:281-283).
- Related: the player faction cannot be duplicated per player; `nullptr` owner silently fails (S:337-338).

## 4. X4 engine/API discoveries (NEW vs KNOWN against `docs/x4-api-notes.md`)

| Finding | Where | Status |
|---|---|---|
| `SpawnObjectAtPos2` needs an existing faction id; `nullptr` fails silently with 0 | S:337-338, S:812 | KNOWN (`x4-api-notes.md:266`) |
| Never `RemoveComponent` the player's ship (Game Over `killmethod=removed`) | L:103-106, S:764-785 | KNOWN (`:269`) |
| Docked player: `GetPlayerControlledShipID()` returns 0; gather the player ship from `GetPlayerControlledShipID/ShipID/OccupiedShipID/ObjectID` plus its "ship" context | S:772-786 | KNOWN partly (`GetPlayerControlledShipID` listed `:208`); the **docked-returns-0 trap** is a keep-in-mind, see 5 |
| Wait for `event_universe_generated` ("universe_ready"), not `game_loaded`; X4 loads saves in two passes and spawning on the first pass races the Movement worker thread, SIGSEGV in `vector<float>::_M_realloc_append` | S:344-366 | KNOWN (`:64-73`) |
| `GetAllFactionShips` fixed buffers lose ships; includehidden returns the same ship under multiple factions; dedupe | S:822-826, S:845-848 | KNOWN (`:247,254`) |
| `GetCargo`/`GetNumCargo` take `tags=""`, not NULL | L:108-109 | KNOWN (`:306`) |
| `AddTradeWare` is "+1 unit"; `DropCargo` is bulk | L:71-74 | KNOWN, and judged a misuse (`:307`) |
| MD event callbacks may run on worker threads | L:99-102 | KNOWN (`:135`) |
| `Failed to retrieve sector` when reading position of docked/dying object; guard with a sector check | S:198-199, S:303-304 | KNOWN (`:222`) |
| Proxy `copy_file` race in the X4Native fork crashed `NewMultiplayerGame` and resolution changes | S:69-89 | KNOWN (`:51-53`) |
| `package` global is stripped from X4's LuaJIT; `require("package")` / ffi `dlopen` workaround | `x4native.lua:23-45` | **NEW** (our notes mention loading via `package.loadlib`, `:34`; the stripped global is not recorded) |
| `NewMultiplayerGame()` from the menu handler crashes unless deferred ~0.1 s | `x4mp_menu.lua:141-149` | **NEW** (only relevant if we ever call it; we do not) |
| `Pause()` / `Unpause()` exist as Lua globals; pausing does not cut client render cost | `x4mp_menu.lua:187-202`, S:240-243 | **NEW**, low value |
| MovePlayerToSectorPos does **not** change the player zone while the player ship is docked | S:605-607 | **NEW**, relevant to teleporting docked players (`SetObjectSectorPos` family) |
| Sector IDs are runtime-generated, differ across instances even for the same save; match by sector **macro** (`GetComponentData(id,"macro")`) | S:334-336, S:479-486 | KNOWN in spirit (`:215-217`); the macro-lookup route via Lua is NEW detail |
| Game ID map exhaustion: `AutoIDMap::Insert(): ID map is full` at ~2.5M spawned objects (83k ships x ~30 sub-objects) | S:506-510 | **NEW**. Matters for any "ghost everything" design: cap spawned ghosts per client |
| Host autosave bakes ghosts and sim satellites into the save | S:861-863, L:111-114 | KNOWN (`:279`) |
| `X4 -nologo -nosound -noinput` flags; game comm name `Main()`; `pkill -x 'Main()'` regex footgun | S:788-792 | NEW, trivial (our `check-env` tooling is Windows) |
| GPU: radv ICD force breaks NVIDIA; building on newer glibc silently bumps symbol versions (`sqrtf@GLIBC_2.43`) | S:196-200, S:311-322 | Linux-only, not applicable |
| VRAM pressure on sector transitions: `SIGFPE` in `operator delete` on a worker thread | L:116-118 | **NEW** (anecdotal; machine-specific) |
| Steam relaunch drops launcher env; `steam_appid.txt` (392160) beside `X4.exe` suppresses it | old-mod only (not in neresco) | KNOWN in `docs/requirements.md` |
| Missing `version_db/` silently disables frame/radar/MD hooks | old-mod only | KNOWN (`:159`) |

## 5. Lessons for X4MP

### Where neresco is worse than our design
1. **Same-save dependency.** Every client must hold a byte-identical save and every machine runs a full simulation of its sector. Their own diagnosis (population divergence)
   is the reason we use one authority; ghost rendering is where they ended up. We should not revisit binding.
2. **No server tier.** Host is also a player and a 25-30 FPS game; streaming per client is O(clients x sector ships) in the game thread. Our relay moves fan-out out of the game.
3. **Text protocol, hand framing, ad hoc env-var config, UDP/TCP "legacy" matrix**: a lot of their debugging time (EBADF reconnect loop, FULL-line dropped, cid-less PLAYER shifting fields so the
   sector macro landed in the faction slot, S:869-901) is protocol hygiene that FlatBuffers + a schema + role-gated handlers avoid. Cheap lesson: never share a line router between roles (S:896-899).
4. **Cargo/credits correctness**: cargo-diff replication is lossy and 5 s latency; we do economy on the server.
5. **Untested features**: the 5 yellow features are exactly the ones we already designed with explicit intents and idempotency; do not treat their feature list as validated.

### Where neresco is better (or has an idea worth adopting)
1. **Sector-entry glide (S:160-173)**: when our ghost and the authority's truth diverge by more than a snap threshold (e.g. sector entry, join mid-game, teleport/jump), do not pop; slide at a bounded
   speed (they used 1500 m/s, up to 20 km, snap beyond that when offscreen). For `HostSimM3` steady-flight path error this suggests a **bounded corrective velocity** rather than a hard
   lag-cap: ghost heading toward the interpolated target at `min(|error|/tau, vmax)`. Their numbers: tau 0.12 s, hard lag cap 300 m (`x4mp.bat:310-316`).
2. **Measure, don't guess**: they split flicker into `[FRM]` (frame alignment: nearest local vs nearest streamed), `[FLK]` per-15 s mechanism counters (zone/spawn/stale/bindrel/death), `[FLKV]`. The per-mechanism
   rate counters (spawn/despawn/zone-drop per interval) are a good ghost-interpolator diagnostic for our HostSim runs (we already count Early frames; add spawn/despawn churn per sector change).
3. **Zone-limited client rendering** (render only the current sector) plus a hard rule against whole-universe ghosting due to the ~2.5M object ID map. Aligns with our Near/Sector tiers (`architecture.md:317-318`); add an explicit per-client ghost budget.
4. **Deferred-by-one-pass spawns**: never touch the universe before `event_universe_generated` and, on a freshly joined client, gate ghost spawning on it (already in our notes) and on a "full snapshot received and link alive" flag before pruning anything; a pre-snapshot "empty" FULL deleting a whole sector is the failure mode to avoid (S:598-600, S:771-773).
5. **Player-ship protection set**: build one set from all sources of "the player's ship" (including docked), use it at index-build and re-check at removal time (S:782-786). Exactly the guard our ghost/despawn path should have.
6. **Ghost faction choice**: skipping the faction the player pilots avoids ghosts looking like own ships; but we have our `x4mp_team_N` factions in `libraries/factions.xml`, so the real-faction hack is not needed. Still remember: faction must exist at spawn time, ghost faction computed lazily.
7. **Joining mid-game**: their join is "FULL snapshot per sector on entry or join, then continuous", with a new client forced into full state (delta cache cleared on JOIN, S:455-458) and a re-send of the FULL every ~5 s as a safety net. A periodic resync plus forced-full on join is cheap insurance for us as well.
8. **Inert exemptions**: if we ever freeze local AI on ghosts, boarding/dock interaction needs a temporary exemption keyed on MD events 41/40 (F:138-146).
9. **Hot-swap menu injection** (upvalue of `displayOptions`, wrap `submenuHandler`): useful for our own "Join X4MP" entry if the UI route of M-whatever is not done yet (`x4mp_menu.lua:64-177`, KNOWN pattern; see also `docs/x4-api-notes.md:185`).

### Specific tricks to adopt
- Join-time retry: client waits a wall-clock delay (~20 s) after init before connecting, then retries every ~5 s up to ~20 min until `game_loaded` (S:146-154). `IsSaveListLoadingComplete()` is **not** a menu-ready signal (returns true immediately).
  Our client should use `universe_ready` plus a retry loop with jitter, never a fixed single attempt.
- Close-site tracing: wrap every socket close in a function that logs the call site (S:752-754), plus an fd-table dump on error. For our TCP client this is a 20-line safety net.
- `sector_of()` guard before every `GetObjectPositionInSector` (S:303-304) to avoid log floods; already in our notes, make it mandatory in the ghost interpolation path.

## 6. What is NOT in this repo (so don't hunt)
No source for `x4mp.cpp` / `x4mp_stream.cpp`, no tests, no protocol definition other than prose in `STATE.md` and `FOLLOWUP.md`, no GUI (all control via the launcher and env vars), no
teams/wallets/diplomacy beyond "distinct real faction per player", no persistence beyond the save file. Their FPS claims and the "flicker gone" claim come from their own logs; the user visual check of
the final ghost mode was still pending a nearby-ship flicker (S:327-329, L:188-191).
