# lith7ium: reference study

Source: `references/lith7ium/` (git clone, last commit 2026-10-26, VERSION 7.5.0, PolyForm Noncommercial 1.0.0, **not
GPL-compatible**; the clone's history is a single sanitised commit). **Reference only. X4MP must not copy code.**
Everything below is paraphrased. Line refs are `file:line` inside that clone. Abbreviations: `ARCH` = `docs/ARCHITECTURE.md`,
`WSR` = `docs/WORLD-SYNC-REQUIREMENTS.txt`, `R/` = `reports/`, `UI/` = `src/extension/x4_lan_lab/ui/`,
`MD/` = `src/extension/x4_lan_lab/md/`. Context: ghost interpolation (F9/F9b), HostSimM3 steady-flight path error,
on-foot presence (ADR-046), save handoff (M1-12), and the research already in `docs/x4-api-notes.md`.

## 0. Verdict in one paragraph

A two-player, host-authoritative co-op mod: one X4 instance is the "host" (its universe is the truth), a Python UDP relay
routes and validates selected state, the guest X4 loads the host's pristine starting save and renders the host's NPCs as
spawned replicas. It is the same topology idea as X4MP (one authority, one relay) but at a much earlier stage: **two
players, one shared player faction, no teams, no persistence, no real economy sync**. Its value to us is not the
architecture; it is a large body of **carefully measured engine facts** (R/ reports, one probe per question, raw failures
kept) about velocity setters, damage events, weapon aim, docking, save headers and starting-world determinism. Treat
those as a free spike backlog. It is also an honest negative-results archive: many "obvious" sync approaches are shown to fail.

## 1. Architecture

### 1.1 Topology and languages

| Piece | Language | Role | Where |
|---|---|---|---|
| Relay / "server" | Python (stdlib, UDP + a TCP save-transfer port) | Session lease, auth by shared key, routing, ownership arbitration, dedup, per-sector baseline cache. Does not simulate. | `src/x4lan/host.py`, `coop.py`, `universe.py`, `cargo.py`, `economy.py`; ARCH:116-123 |
| Game-side network module | C, ~170 lines | Minimal non-blocking UDP socket exposed to Lua via `package.loadlib`; resolves the Lua C API from the already-loaded runtime; no hooks, no memory offsets | `src/native/net.c:1-4,36-60` |
| Game logic | Lua (UI context, ~30 files) + MD XML (~23 files) + 4 AI scripts | Lua does transport, interpolation, FFI reads/writes; MD does the things only MD can (cargo, damage, mission, docking, set_object_velocity) | `src/extension/x4_lan_lab/ui.xml`, `md/` |
| Launchers / installers | Python + PowerShell | Per-session invitation, profile and settings handling, save staging | `tools/distribution/` |
| Tests | Python + LuaJIT with a mocked engine | 636 tests claimed | `tests/` |

- **No X4Native.** The shipped mod uses only the supported extension surface (Lua UI, MD, AI scripts) plus its own tiny
  Lua C module. X4Native was only read as research (`docs/RESEARCH.md`, items 4-6). **NEW vs. us:** their module is
  loaded with `package.loadlib` and requires the player to turn **Protected UI mode off**; the mod asserts this at start
  (`UI/transport.lua:2,7-8,12`). They found `ffi.C.socket` is restricted and `ffi.load` is absent in the UI Lua even with
  Protected UI off (RESEARCH "Own game observations"). We never needed this because X4Native gives us a real DLL.
- **Frame loop:** everything runs from the UI `onUpdate` script (`UI/game.lua:206`), MD is poked through
  `AddUITriggeredEvent` and answers through `raise_lua_event` (`UI/game.lua:93,143,202`). So the network pump is tied
  to the UI frame rate. An Alt+Tab freeze killed their link (R/live-desync-7.2.0-20261022.txt: guest timed out after
  30 s of no updates once the game was backgrounded). Their fix was documentation, `-nocputhrottle`, and a 30 s lease
  timeout (R/BACKGROUND-TELEPORT-20261023.txt:11-14). X4MP's native thread avoids this class of problem.
- **Platforms:** native Linux was their main test platform (the developers ran Linux hosts); Windows was a guest and later
  a host. Windows gameplay acceptance is explicitly "separate" in most reports. This is the reverse of our situation.

### 1.2 Transport and protocol

- **Plain UDP, ASCII, pipe-delimited**, max 768 bytes, `version|…` envelope (`UI/client.lua:3-8`, ARCH:124-131). Fields are
  parsed with strict range checks (`UI/client.lua:9-26`). Player pose 20 Hz (`UI/client.lua:96-98`, `0.05` s send gate).
  No FlatBuffers, no quantisation, no reliable lane; "reliability" is selective ACK + 250 ms retry for baselines
  (ARCH:15-37) and request-id dedup for transactions.
- **Handshake:** `HELLO|token|build|sector|…|nonce` once per second until a `WELCOME` returns a lease; reconnect is
  `RESUME` with the old lease, same sequence numbers and request history (`UI/client.lua:96-110`, ARCH:225-229).
  Lease timeout 30 s both ways. Better than nothing; ours (session actor, ids, resume) is richer.
- **Messages worth knowing** (all paraphrased): `NAV2` (ship id, authority epoch, seq, sector macro, pose, dock id, shot
  counter, source time, linear + angular velocity; ARCH:139-146), `UMOVE` (same for NPC replicas), `UBEGIN/UOBJECT/UCOMMIT`
  baselines with Adler checksum and a 12-packet ACK window (ARCH:21-27), `FIRE2` (weapon group + per-trigger shot
  counters; ARCH:150-170), `COOPORDER/COOP_EXEC` (trade), `CARGOREQ/CARGOEXEC/CARGODONE`, `CINV`, `IDENT`, `QUEST`, `WALK`.
- **Trust model:** shared pair key + session lease; the relay is declared trusted only on LAN/ZeroTier and adds no
  encryption (ARCH:230). Their later `unofficially-online` sibling added a crypto library for this; see section 6.

### 1.3 How they hook X4

- **UI Lua FFI** for reading and writing the world: `GetAllFactionShips`, `GetObjectPositionInSector`,
  `SetObjectSectorPos`, `SpawnObjectAtPos2`, `RemoveComponent`, `ActivateObject`, `SetObjectForcedRadarVisible`,
  `GetContextByClass`, `IsComponentOperational` (usage counts in `UI/*.lua`; `UI/universe_game.lua:12-17`).
- **MD** for anything FFI cannot do: `set_object_velocity`, `set_object_min_hull`, `set_object_hull/shield`,
  `apply_attackstrength`, `drop_cargo`, `collect_drop`, `execute_trade`, mission cues (`MD/x4lan_coop.xml:37-73`,
  `x4lan_bubble.xml:16-19`, `x4lan_health.xml:107-140`, `x4lan_cargo.xml:80`).
- **Native IDs never cross Lua as doubles.** UniverseIDs are 64-bit; they key tables by stripped string form
  (`UI/universe_game.lua:21`) and the wire uses session-allocated integer network ids (`ARCH:19-20`). **KNOWN** to us.
- **LuaJIT-wrapper trick:** to show host display codes in X4 menus they wrap `ffi.C.GetObjectIDCode`, falling back to
  native for everything else; "X4 has no `debug` library, so the wrapper uses ordinary `getmetatable`" (ARCH:99-107).

### 1.4 Save handling and build pinning

- **Starting world only, no persistence.** Host launcher starts an isolated profile with the gameplay adapters off, loads
  the chosen start, MD marks and saves one slot, calls `QuitGame`, and the launcher seals the bytes. The relay serves the
  snapshot to the guest over a separate authenticated TCP port (45844); the guest verifies integrity, content and session
  id, then stages it in a reserved slot (R/SHARED-START-20261023.txt, `src/x4lan/seed.py:98-247`). Both roles load it and
  pass an MD load-count gate before spawning the fixtures. **Restarting returns to the pristine start**
  (CONTINUE-HERE.txt; README "Open reports"). There is no save of a progressed world and no absent-client catch-up.
- **Save header parse:** a bounded pull-parser reads only `savegame/info/game` (id, seed, start, version, build, guid),
  rejects DOCTYPE/ENTITY, caps at 1 MiB (`src/x4lan/save_origin.py:1-60`). The world seed is an **unsigned 32-bit** number
  (found when a random seed 3,416,042,533 overflowed a signed bound; R/SHARED-START:50-53).
- **Build pinning:** exact X4 9.00 build 611726 / Steam build 23660954; package has "matched pair" keys, `content.xml`
  `version="900"` dependency, and a build label the handshake compares (`content.xml`, ARCH:124-126). Their 7.x
  packages are exact-version-matched between host and guest. Roughly the same discipline as ADR-004.
- **Isolation:** a dedicated Steam profile id (45841) so the mod refuses to activate on a normal profile; autosave off;
  never load normal saves. The Workshop incident of 2026-10-22 (a helper that rewrote mod selection) is a
  warning that touching `content.xml` selection is dangerous (AGENTS.md "Workshop incident"; R/workshop-recovery-20261022.txt).

### 1.5 Process documents (AGENTS.md, CLAUDE.md, CONTINUE-HERE.txt, reports/)

- `CLAUDE.md` just imports `AGENTS.md`; `AGENTS.md` is the shared rules for all agents; `CONTINUE-HERE.txt` is a
  **handoff capped at roughly 800 words** which is rewritten, not appended. Dated `reports/*.txt` carry evidence with
  commit ids, SHA-256 of raw logs, the failed runs kept next to the passing ones ("failures are never overwritten").
  Evidence rules: say whether a test was native vs. mocked vs. synthetic peer; "a visual replica is not proof of shared
  combat, inventory or economy" (AGENTS.md). A useful discipline we already mostly follow (`docs/decisions.md` verification list).
- Parallel agents get separate worktrees and task branches; an owner / integrator merges and builds the matched packages.
  Same shape as `docs/execution-plan.md`.
- They wrote a draft "technical questions for the engine vendor" (R/EGOSOFT-TECHNICAL-QUESTIONS.txt, unsent). It is a good
  list of exactly the engine boundaries that block combat sync; see 4.3.

## 2. What works vs. aspirational

| Area | Status per their own evidence | Evidence |
|---|---|---|
| Two ships' pose sync (NAV2) both ways, handoff of pilot ownership by epoch | Works in human playtests, with jumps at high speed / in highways | README; R/PLAYTEST-7.5.0:26-39 |
| Shared start (same save for both) | Works; 1,359 station tuples matched, max error 0.031 m | R/SHARED-START:34-39 |
| NPC sector scenes (host captures, guest spawns replicas) | Visual only; intermittent (fire, speed 0, wrong targets) | R/PLAYTEST-7.5.0:18-25 |
| Ordinary cargo drop and magnet pickup | Works in human test | README; ARCH:62-97 |
| Trade at two **fixed test markets** | Works; arbitrary stations/NPCs not synced | ARCH:186-207 |
| One shared custom mission ("Cooperative Trial") + one vanilla kill-contract adapter | Works in a bounded scope | ARCH:209-224; R/FACTION-MISSIONS |
| Shield damage guest to host | Confirmed on both screens in 7.4.1; hull/death/docking not accepted | onboarding/03-CODE-AND-STATUS.txt |
| Docking and ship exchange | Observed working in sequences; occupied-pad cases open | R/PLAYTEST-7.5.0:14-17 |
| Dedicated headless host | Not demonstrated; "disable_rendering is not a proven GPU-free mode" | CONTINUE-HERE.txt; docs/INTERNET-HOSTING-ANALYSIS.txt |
| Background economy, progressed-world save, late join, 3+ players | **Not implemented** | README; WSR |
| Captured ships, fleet orders, wrecks/debris on guest, player-owned fleets | **Not working** | R/PLAYTEST-7.5.0:27-33 |
| Stations built in play, production, factions diplomacy | Not synced; independent guest simulation continues | ARCH:52-61 |

Their test count (636) is mostly Python/LuaJIT logic tests with mocked engines. Their native evidence is mostly "one real
game plus a synthetic UDP peer" on Linux; **two real native games over a network** is rarely the basis.

## 3. How they solve each topic

### 3.1 Ship sync and interpolation (our ghost interpolation, F9/F9b)

- **Source-clock buffer:** each sample carries the sender's game time; the receiver estimates the clock offset as the
  **minimum of (arrival time minus source time)** over the track, renders at `now - offset - delay` (`UI/motion.lua:42-52,
  54-60`). Delay 150 ms for rendering, bounded prediction horizon 350 ms, stale after 750 ms, ring of 16 samples
  (`UI/motion.lua:5-7,52`). Between two samples: linear position, shortest-arc Euler angles (`:62-81`).
  **KNOWN:** this is the same trick as the F9b fix proposed in our backlog (stamp samples with the sender's own time, not
  the latest world update's time). It confirms the idea; their min-offset estimator is the cheapest form (no controller),
  ours with an adaptive delay is stricter.
- **Reset rule:** a gap bigger than the stale window or a position jump larger than `10 km + |v|*dt` clears the track
  (`UI/motion.lua:34-40`). No snapback after loss: it **freezes at the predicted point** rather than returning (`:73-81`).
- **Rate caps:** apply a changed pose to the engine at most every 15 ms, at most 128 replicas visited per frame, 32
  motion records per tick for the whole relay and host, i.e. "no promise of 20 Hz per ship in a dense scene" (ARCH:38-47).
- **Velocity written to the engine, not just pose.** For the player ship's ghost they call MD `set_object_velocity` with
  the derivative of the *rendered* motion, zero at the first sample and at the prediction horizon; a watchdog releases the
  override ~0.05 s after expiry; generation/epoch/sequence fences discard stale commands; it only applies to a free ship in
  an aligned sector/zone/cluster; pilot takeover releases it (R/NATIVE-VELOCITY-FOLLOWUP.txt, `MD/x4lan_coop.xml:37-73`).
  Rationale: a ship with a physics velocity does not look static to the engine (target speed, aim lead, collision).
  Compare to our "velocity hint" (hostsim, in-game-session-4:468): same idea, **KNOWN** in outline.
- **Velocity setter frame (NEW):** the setter takes **sector-frame** velocity at non-zero headings, but the *getter* returns
  **component-local** velocity (yaw 90 with sector velocity (100,40,-25) reads back (25,40,100)). Whether the setter is
  sector- or parent/cluster-relative could not be separated because parent axes were identity; they fail closed outside
  aligned parents (R/VELOCITY-FRAME-RESEARCH.txt). Relevant to our superhighway/travel-mode bounce work.
- **Between-frame rotation drift (NEW):** after writing pose, the engine keeps rotating the object between frames (max
  ~0.001 rad, derived ~0.05-0.08 rad/s) even when readbacks right after the write read zero; this broke their
  projectile-basis gate once (R/ANGULAR-OBSERVATION.txt). No sustained angular override was added.
- **Highway / high-speed jumps are their open problem too.** Both players saw map jumps "IN THE HIGHWAY"; it vanished when the
  players got close; their offline replay of 712 captured NAV2 rows did **not** reproduce it; cause unproven; suspects are
  motion sampling and coordinate/parent transitions (R/PLAYTEST-7.5.0:34-55). Same symptom family as our highway fixes
  (in-game-session-4 notes on the highway avatar) and as the HostSimM3 path-error outliers. They have no fix.
- **No "sector transition" prediction:** existing ships are warped between sectors rather than recreated (ARCH:143-144).

### 3.2 Time and SETA

- Nothing real. The relay never runs a clock; every message carries the sender's game time and receivers map it with the
  offset estimator above. Pause: boundaries freeze per-epoch source cutoffs before a new NAV2 can reset the clock
  mapping, and "queued pre-resume fire is discarded" (ARCH:152-160). Their MD checks `player.timewarp.factor gt 0s`
  before applying native actions (`MD/x4lan_npc_combat.xml:~24`). No SETA handling at all; the later lockstep sibling has
  a `docs/SETA.md` (not read). For X4MP's authority/SETA design they are no help.
- Engine freezes (Alt+Tab, loading) simply show up as a 30 s lease timeout; no catch-up logic.

### 3.3 Combat

- **Player weapons:** replay by counters. The sender emits per-trigger shot counters and the active group; the receiver
  grants a finite budget of native shots, native weapon-fired callbacks consume it, negative overrun debt is kept, the
  credit expires after 350 ms, pause and ownership change cancel (ARCH:150-170). Aim is **not** transmitted (no gimbal or
  projectile orientation): the remote ship fires whatever way it is pointing.
- **Damage authority:** moved through several designs. HIT2 (apply reported hits) was withdrawn because **attack events are
  throttled to about one per second** (`event_object_attacked`, `event_object_attacked_object`, `event_player_owned_attacked*`)
  while shield/hull damage events are per hit but carry no source; only the player's own ship has a per-hit source
  (`event_player_ship_hit`). In one run, 43 shield-damage callbacks coincided with only 5 attacker notifications
  (R/VICTIM-PILOT-HEALTH-DESIGN.txt:5-9; R/EGOSOFT-TECHNICAL-QUESTIONS.txt:10-14).
- **Their current rule (option A):** the machine that pilots a ship is the authority for *its* health. Pilot streams
  hull/shield % to the other side (`HEALTH`, 10 Hz plus at once on decrease); the receiving side writes it with
  `set_object_hull/shield`; while remotely piloted the proxy gets a raised `min_hull` (2) so host-world damage cannot
  trigger death between frames; lethal only when the pilot reports it (R/VICTIM-PILOT-HEALTH-DESIGN.txt:15-60). This is a
  design doc that became part of 7.4; it is the same idea as our "client-authoritative own avatar" (ADR for movement),
  extended to health.
- **Protected hull floor (NEW):** with `min_hull` set (their ships use 1-2%), once at the floor the next hit emits one
  hull-damaged callback with the *clipped* amount, later hits emit `player_ship_hit` but no more hull callbacks. So do not
  reconstruct damage from hull callbacks near the floor (R/LAST-ATTACKER-NATIVE.txt).
- **Last attacker (NEW):** `object.lastattacker` is readable inside each shield-damaged callback and matches the shooter
  (22+34 real hits, NPC Mk1/Mk2 labelled); but `lastattacktime` is **not** refreshed per hit (8 of 34 hits kept an older
  time; 19 of 36 NPC callbacks), so equality with `player.age` is not a valid freshness gate. A scripted
  `apply_attackstrength` without attacker yields null lastattacker; with an explicit attacker it resolves. Damage setters
  alone emit no callbacks. All bounded to stock Pulse Mk1/Mk2 (R/LAST-ATTACKER-NATIVE.txt).
- **Per-shot damage data (NEW):** the stock encyclopedia gets `hullshielddpshot`, `hullonlydpshot`, `shieldonlydpshot`,
  `hullnoshielddpshot` and area variants through `GetMacroData(macro,'infolibrary')` then `GetLibraryEntry` (end of
  LAST-ATTACKER-NATIVE.txt). Useful if we ever compute damage from macros.
- **Synchronous damage restore (NEW, bounded):** inside a shield callback you can restore the delta synchronously; the
  native parser needs all four damage channels when strength is omitted (damage-undo-01 failed for that reason;
  R/LAST-ATTACKER-NATIVE.txt end).
- **Projectile steering is impossible via MD (NEW):** `set_object_velocity`/`add_object_velocity` reject a plasma bullet
  ("not destructible"), `SetObjectSectorPos` says "not an object", `SetPositionalOffset` changes the forward readback
  to 15 deg but leaves the actual flight; primary gun components reject `shoot`/`shoot_at` ("not defensible"); `aim_turret`
  rejects them ("not turrets"). A minimal `shoot_at` AI script can aim primary guns at a fixed *object* (R/WEAPON-AIM-PRIMITIVES.txt;
  R/EGOSOFT-TECHNICAL-QUESTIONS.txt:25-45). So free-aim remote shooting is unsolved for them; they preserve native
  misses deliberately ("never tighten tolerance ... to make a hit test pass").
- **NPC combat (7.5):** host reads NPC hull/shield and sends it, guest applies it to the replica with a tiny min hull;
  a cumulative-hit ledger survives sector returns; destruction on the guest uses `explosion=false`, so the guest sees a
  despawn where the host sees wreck and debris (R/PLAYTEST-7.5.0:21-25; `MD/x4lan_npc_combat.xml:~45-58`). Scope is S/M
  free-flying ships with stock guns only.
- **Replica NPCs fire only intermittently on the guest** because the replica renderer writes pose but not native velocity
  (R/PLAYTEST-7.5.0:22-24), which is a source-level hypothesis, not proven.
- **Our position:** X4MP keeps combat to authority-side simulation with state-based reconciliation (no shot-level sync in
  v1). Their data makes that choice look right.

### 3.4 Trade and credits

- Single **shared treasury** (200,000 Cr start) = the host's player-faction account; guest balance is a mirror. Proxy ship
  accounts stay at zero (ARCH:186-190).
- Trades are done **on the host** from the guest's request: the guest's MapMenu basket confirm sends `COOPORDER` with
  ship id and epoch; the relay checks pilot ownership; host validates docked station, stock, capacity, price, funds, runs
  native `execute_trade` (sales first), checks the real cargo and account deltas, marks the request id *pending before the
  engine mutation* and answers idempotent retries from the stored result (ARCH:195-207). Ambiguous outcomes are
  terminal ("UNCERTAIN"), never replayed into a new host. That pre-mutation request-id write and the UNCERTAIN state are
  good rules to copy conceptually for our credit ledger intents.
- Only 6 wares and 2 fixed test markets; NPC traders and other stations run independently on each side.
- Cargo: drop and pickup are **intents** to the host, with local prediction rolled back immediately by MD (ARCH:62-97).
  Container objects must be real `drop_cargo` results (full-quantity); synthetic pickup objects do not magnet correctly
  (**NEW**); callbacks carry a generation so late/duplicate creation callbacks cannot bind the wrong object.
- No per-player wallets, loans, teams or donation logic. Our design is strictly beyond theirs here.

### 3.5 Stations

- Only the **initial** stations, aligned by loading the same save (1,359 of 1,359 tuples within 0.05 m). Station
  construction, production and stock are independent per side after the start. Independent guest simulation
  "not yet suppressed" (ARCH:52-61).
- **Equal numeric seed is NOT enough (NEW):** two fresh worlds with the same seed gave 1,381 vs 1,382 stations;
  1,335 identical tuples, 46/47 only on one side. Only loading the same save aligns the world (R/SHARED-START-20261023.txt:5-9).
  This independently supports our "everyone loads the authority's checkpoint" decision (M1-12).
- **Docking** (draft, gated off): a persisted "dock reference registry" captured inside the pristine save; each co-op ship
  publishes FREE/APPROACH/EXTERNAL/STORED/UNKNOWN with saved dock index, epoch and sequence; the receiving side re-checks
  parent, macro, relative position, capacity, permission and actual occupancy, uses `request_docking_at_dock` for the
  reservation, never forces an occupied or reserved bay, and a stale or unknown attachment never lets a pose correction
  through (R/COOP-DOCKING-PLAN.txt). In a completed-story save, 51,506 dock references, 51,504 pass the witness check;
  two reference a transport ship that was attacked at low attention; "do not call this a proven serializer bug".
  Free-flight pose writes must be suppressed while docked (their v4 bug: docked ships got pose corrections).

### 3.6 On foot (ADR-046)

- **Essentially absent.** `UI/walk_game.lua` is 47 lines, off by default (`cfg.walking_avatars`), only maps **four explicitly
  shared containers**, sends a room-id plus xyz plus yaw/pitch/roll pose every 0.2 s, hides after 1 s of silence and is
  marked "not yet visually verified" (`UI/walk_game.lua:1-47`). Remote player figures on foot are disabled otherwise.
- **Seat exit stops the network (NEW lesson):** their v4 adapter returned early when the controlled-ship id was 0
  (player on foot), which stopped all updates and timed out the peer in 5 s; fixed by keeping the original session ship
  as the anchor (docs/testing/TRADE_TESTS.txt "V4 DOCKING / LEAVING THE SEAT"). **Directly relevant to us**: our
  presence pipeline must not key off `GetPlayerControlledShipID`.
- **Suit and death:** a remote spacesuit is spawned as `ship_arg_xs_spacesuit_01_a_macro` owned by the player and warped
  (`UI/life_game.lua:86-94`); lethal hull thresholds eject the real occupant first and destroy the ship afterward; native
  one-point suits are protected until a station teleport finishes (ARCH:171-176). **KNOWN idea** (suit/avatar spawn), but
  the one-point-suit protection detail is a small NEW.
- **Boarding:** guest boarding by teleport and being unable to seize an occupied cockpit work in their human test.

### 3.7 Factions and teams

- All players share **one** native player faction; there is no team machinery. Ships are `owner=player` and are
  deliberately excluded from NPC capture (`UI/universe_game.lua` capture filter; R/PLAYTEST-7.5.0:30-33). Hence "the
  guest's ordered fleet ship is absent on the host" and "captured-ship ownership" are open. X4MP's per-team factions
  (`x4mp_team_1..8`) avoid exactly this by owning ships by faction rather than assuming a single player faction.
- **Radar and display identity:** `SetObjectForcedRadarVisible(obj,true)` for host-visible ships near either player,
  expired locally after 2.5 s without fresh observation (`UI/identity_game.lua:39,62,126`); names and codes come from the
  host in an `IDENT` message (ARCH:99-114). **KNOWN** (ForcedRadar is in our hostsim docs).
- **Story state:** instead of blanket-patching ~29 story cues they use the game's own **Custom Game Start** (hidden
  `x4lan_internal` start in `libraries/gamestarts.xml`) to pre-complete plot branches, pre-create the HQ via the gamestart
  property definition (waiting for the mentor script is too late), pre-set research flags (R/STORY-TEST-PRESET.txt).
  Our ADR-049 team origins use the same vanilla gamestart machinery; their chosen "completed" branch list is a reusable
  reference for "what a quiet starting universe looks like", and the HQ-timing point is **NEW**.

### 3.8 Joining mid-game

- Not supported. Late guest gets the current NPC baseline for its sector (sorted full records, committed only when
  complete; an overflowing sector never publishes a prefix), but the world is the pristine start and the guest's own NPC
  simulation is only removed in its current sector. "Restart returns to the pristine starting world" and "late join obtains
  the current baseline, not the original" remain requirements (WSR "REQUIRED TWO-GAME REGRESSIONS").
- **Their requirement list is a good checklist for M4 anyway:** stable session-scoped network ids with generation numbers,
  retired ids never reused, creation descriptors plus ordered deltas plus explicit removals, interest management without
  separate worlds, guest simulation control (do not indiscriminately delete guest ships; missions/occupants may refer to
  them), and one committed transition for cargo (WSR "REQUIRED ARCHITECTURAL CHANGE"). We already have most of it.

## 4. X4 engine / API discoveries (NEW or KNOWN vs `docs/x4-api-notes.md`)

Checked with grep against `docs/` (KNOWN = already in our docs or spikes; NEW = not found).

### 4.1 Lua / FFI / MD environment

| Fact | Status |
|---|---|
| `ffi.C.socket` restricted, `ffi.load` absent in UI Lua; only `package.loadlib` with Protected UI off works | NEW as a fact; moot for X4MP (X4Native). Cite `docs/RESEARCH.md` "Own game observations" |
| Resolving the Lua C API from the host runtime (`lua51_64.dll` on Windows, `dlsym(RTLD_DEFAULT)` on Linux) to build a Lua C module without a Lua SDK | NEW (`src/native/net.c:36-60`); not needed by us |
| `GetNumAllFactionShips` + `GetAllFactionShips` + `GetAllFactions` for a full ship census; re-read the count after the fill to detect growth during enumeration | KNOWN (enumeration in our hostsim); the "count again after read" guard is a nice detail (`UI/universe_game.lua:44-55`) |
| `ActivateObject(obj,false)` to stop a replica's independent AI | KNOWN (our `avatars_inert_once` rule) |
| `SpawnObjectAtPos2(macro, sector, UIPosRot, 'player')` with spacesuit macro for remote avatar | KNOWN (spawn APIs in x4-api-notes 2.4) |
| `UIPosRot` angles in degrees for `SetObjectSectorPos`, radians from `GetObjectPositionInSector` | KNOWN (m3-plan, session results) |
| `IsNetworkEngineEnabled` returns constant false in the binary; `NewMultiplayerGame`/`ConnectToMultiplayerGame` exports exist but are unusable | KNOWN (x4-api-notes 2.11) |
| Velocity setter vs getter frames differ (setter sector, getter component-local) | NEW |
| `set_object_velocity` / `add_object_velocity` reject bullets ("not destructible"); `shoot`/`shoot_at` reject primary gun components; `aim_turret` rejects non-turrets | NEW |
| Attack events (`event_object_attacked*`) are throttled to ~1 per second; damage events per hit without source; `event_player_ship_hit` once per projectile for the player ship | partly KNOWN (we already note throttling, `docs/mod-design.md`); the per-event breakdown is NEW |
| `lastattacker` per-callback valid, `lastattacktime` stale | NEW |
| Hull floor: protected `min_hull` gives only one clipped hull event, later hits only `player_ship_hit` | NEW |
| `apply_attackstrength` inside a callback is synchronous and attributed only if an attacker is passed | NEW |
| `set_object_hull` with `min_hull` pairing (`set_object_min_hull` 1-2%) to avoid lethal races | NEW detail (we use `set_object_hull` elsewhere) |
| `GetMacroData(macro,'infolibrary')` -> `GetLibraryEntry` returns per-shot damage fields | NEW |
| `GetObjectIDCode` can be wrapped in the UI Lua via `getmetatable` since X4 has no `debug` library | NEW |
| UI-Lua event bridging: `AddUITriggeredEvent` in, `raise_lua_event` out; MD actions rechecking identity at execution (idcode, macro, owner, sector, `player.age` window) because queued actions run later | KNOWN pattern (SirNukes style); the "recheck at execution" discipline is worth keeping |
| `drop_cargo` / `collect_drop` and the four `event_*_collected_ware` / `dropped_objects` events exist in `libraries/common.xsd` | NEW to us (no mention in docs) |
| Save header: `<savegame><info><game id seed start version build guid>`; seed is **uint32** | NEW |
| `set_space_jobs_allowed` does not promise to stop existing AI/production/mission scripts | NEW caution; we have `docs/hostsim.md` for authority-side suppression |
| Two native stories break when patched with blanket cue overrides: two debug-wrapper condition modes were invalid; use gamestart-driven completion instead | NEW |
| Custom Game Start properties pre-create HQ before the Timelines `universe generated` callback | NEW |

### 4.2 Crashes and quirks

- **Docking crash on same pad (open):** "occupied-pad two-native crash regression" remains without a root cause; they mitigate
  by never overwriting a player or NPC occupant and by `request_docking_at_dock` (R/COOP-DOCKING-PLAN.txt;
  onboarding/03-CODE-AND-STATUS.txt "OPEN FINDINGS"). Compare with our docking/rooms work.
- **Replica occupied by the player:** removing an NPC replica while the player has boarded it would destroy the player; the
  adapter stops itself instead of removing (`UI/universe_game.lua:~120`, ARCH:52-61). **KNOWN** (CLAUDE.md "Never remove the
  player's own ship") but they also re-check live player ids at removal time.
- **Deleting guest NPCs can invalidate vanilla missions** (ARCH:52-61). Gate: only disposable worlds.
- **Shader compile failures on a Linux build** with low textures: shader texture overload errors before gameplay
  (R/NATIVE-VELOCITY-FOLLOWUP.txt:36-42). Linux-only, skip.
- **UI reload during startup** needs an explicit Lua/MD readiness handshake (RESEARCH "Own game observations"). KNOWN.
- **Windows tasklist output** is locale-encoded; match process names as raw bytes (R/COMMUNITY-PATCH-REVIEW). Launcher detail.
- **Component id reuse** with the same macro "not proved impossible"; they added a new id when the macro changes
  (ARCH:19-20). Same worry as our ghost-to-authority matching.
- **Floating-point/engine nondeterminism:** a seeded start does not give identical worlds (above); across Windows/Linux
  float results differ (`docs/ENGINE-INSTRUMENTATION.txt`). Their sibling's response to that is in section 6.

### 4.3 Open engine blockers they list (useful for our own backlog)

Free-aim projectile spawn/replay with observed muzzle transform; reliable per-hit attribution for NPC victims; stop
independent guest simulation; renderer-free host. All unresolved in their tree.

## 5. Lessons for X4MP

### 5.1 Where they are worse than our design (do not follow)

1. **Transport.** ASCII, pipe-delimited, 768 B, no codec; 20 Hz per-ship updates are not guaranteed. We have FlatBuffers,
   TCP+UDP lanes, quantisation and an interest manager; correct choices.
2. **Frame-coupled networking.** All IO is on the UI frame; a stall (Alt+Tab, loading) drops the session in 30 s. Our
   native thread and X4Native avoid this.
3. **One player faction, two ships, one treasury.** No teams, wallets, diplomacy, loans, escrow, or per-team HQ/origin.
4. **No persistence, no join, no 3+ players.** Our save handoff plus manifest matching is far ahead.
5. **Python relay holds domain rules** (coop.py is the game logic). Ours puts them in the actor/ledger with tests.
6. **Guest-side NPC deletion as the sync strategy.** Their W01 mode removes guest NPCs in-sector and replaces them with
   replicas, which also breaks vanilla missions. Our "ghosts for authority objects, no deletion" is safer.

### 5.2 Where they are better or instructive

1. **Evidence process.** One probe per question, raw failures kept with hashes, native-vs-synthetic stated. Their
   negative results save us weeks (see projectile steering, setter/getter frames, throttled events).
2. **Idempotent host transactions.** Request id marked pending *before* the engine mutation, results replayed for
   retries, UNCERTAIN as a terminal state, baseline "fence" so a client does not apply an old state after a mutation.
   Map to our ledger intents and escrowed trades (M5).
3. **Guard-heavy adapters.** Every queued MD action re-validates identity, ownership, sector, docking, occupancy and a game
   age window at execution; every replica is generation-tagged so late callbacks cannot bind the wrong object. Cheap to
   copy conceptually into our apply pipeline.
4. **Min-offset clock estimator** for interpolation is simple and robust. Compare to our F9/F9b work.
5. **Health authority by pilot, with raised min-hull on the remote proxy** (3.3). Cleaner than reconciling damage events.
6. **Gamestart-driven story completion** (3.7).

### 5.3 Our open problems vs. their findings

| Our problem | What lith7ium says |
|---|---|
| **Ghost interpolation / F9b stamp noise** | They stamp each sample with its own source time (`NAV2`), estimate the offset as min(arrival - source), render with a fixed 150 ms delay, freeze at 350 ms rather than extrapolating, and reset on gaps over 0.75 s or jumps over `10 km + v*dt`. Their buffer is only 16 samples; ours at 32 is fine. Confirms the F9b fix direction; suggests testing a **fixed-delay min-offset baseline** against our adaptive controller to see whether the controller is amplifying jitter. |
| **HostSimM3 steady-flight path error (10-19 m p95 on busy runners)** | They report no path-error metric at all, only "pose differences within 1.9 m" on a quiet local run (R/NATIVE-VELOCITY-FOLLOWUP.txt:11-15) including native integration between the Lua write and MD readback. That suggests ~1-2 m is the floor for pose write plus engine integration, so our 6-8 m typical and 10-19 m outliers on a CPU-starved CI runner are timing noise (delay jitter), not a systematic interpolation bug. Applying velocity (their `set_object_velocity` with the rendered derivative) mid-interval would reduce visible error without changing the metric. |
| **Highway / high-speed position jumps** | Same symptom on their side, cause unproven, no fix. Their suspicion list (motion sampling, coordinate/parent transitions, native velocity application) matches ours. They report it vanishes when players approach in normal space. Worth checking whether it correlates with **sector/zone parent change** in our captures. |
| **On-foot presence (M3b)** | Their only on-foot behaviour is a 47-line room-pose prototype and the "seat exit stopped the network" bug. Lesson: anchor sessions to the player id, not the controlled ship, and never early-return when `GetPlayerControlledShipID()==0`. No help on avatars or Talk menu. |
| **Save handoff** | They transfer a sealed pristine save over a separate authenticated TCP channel, verify it, and stage it in a reserved slot of an isolated profile; the host marks, saves and quits via `QuitGame`; a load-count MD gate confirms both roles loaded the same file before spawning fixtures. We already plan a content-addressed store and HTTP fallback; the **"save, QuitGame, seal bytes"** flow and the **post-load readiness marker** are good additions to our checklist. Also: header seed is uint32, only header fields should be parsed from untrusted XML (bounded, no DOCTYPE). |
| **Mid-game join** | Unsolved here; their WSR checklist is a good M4 acceptance list. |
| **Combat** | Do not attempt shot-level sync: they show throttled events, floor-clipped hull events and un-steerable bullets. Their "pilot machine owns its ship's health" rule is a viable v2 option beside our authority-side combat. |

## 6. Relationship to `unofficially-online`

Both folders are the same project at two points in time, not two independent mods.

- **Same project, same licence and notice.** `LICENSE.md` is byte-identical; `NOTICE.txt` has the same required notices
  and project statement, with `unofficially-online` adding vendored third-party notices (a physics library and a crypto
  library); `AGENTS.md`/`CLAUDE.md` and the reports/evidence style are the same. Both README titles describe the same
  product: "X4 Multiplayer" (lith7ium) vs. "X4 Online: deterministic lockstep multiplayer" (unofficially-online).
- **Which came first:** `lith7ium` (VERSION 7.5.0, last commit 2026-10-26, replica design) is the older tree. The
  `unofficially-online` README says the earlier **host-authoritative NPC-replica design, packages 7.0 to 7.5, was retired
  in November 2026** and preserved at a `legacy/replica-7.5` tag; its `VERSION.txt` says 7.6.0 but its latest commit
  message is "0.25.2" (2026-12-03), so the version scheme was also restarted. Treat `lith7ium` as the frozen replica
  line and `unofficially-online` as its successor.
- **What diverged:**

| | lith7ium | unofficially-online |
|---|---|---|
| Idea | Host simulates; guest renders replicas of host NPCs; relay routes | **Every client simulates the whole universe from one snapshot; only inputs travel; a relay compares per-tick state digests** |
| Determinism | None (accepts divergence, reconciles selected state) | Opt-in **native gate** patches process memory at runtime (fixed tick, keyed RNG, fixed engine ordering), pinned to exact `X4.exe` builds (Windows first), with a `lockstep_gate.c`, portable bit-exact math, Linux port, Rust agent |
| Players | 2 | 2-4 clients tested, per-player identities and factions, "hot join" by loading the save at tick T and replaying |
| Language mix | Python relay, Lua, MD, tiny C module | Python tooling and relay plus a larger C engine gate, a Rust fixed-tick agent, vendored libraries, launcher `x4ls`, master server, crypto on the wire |
| Docs | ARCH, WSR, ENGINE-INSTRUMENTATION (opt-in policy, "motivating research: reduce divergence so local sim plus hash-checked resync can replace replication") | ARCH, ATTENTION-PER-PLAYER, SETA, PLAYERS, LOCKSTEP-* , NETPLAY, X4-BUILDS, PIPELINING |
| Position on engine patching | "Permitted as opt-in work" (ENGINE-INSTRUMENTATION policy dated 2026-10-25) | Central: patches live process memory only, never files; fails closed on any other build |

- The `ENGINE-INSTRUMENTATION.txt` in `lith7ium` already names the pivot ("hybrid of local simulation plus hash-checked
  resynchronisation can replace full replication of distant NPCs") and its CONTINUE-HERE "OPEN" section mentions
  determinism and attention-architecture notes, which is the hand-over to the lockstep tree. `docs/ATTENTION-PER-PLAYER.md`,
  `docs/SETA.md` and `docs/PIPELINING.md` exist only in `unofficially-online`; the other agent covers them.
- **Relevance for X4MP:** the sibling's pivot is a strong negative signal on the replica design **for a 2-player
  client-simulates-everything world**, but it does not invalidate ours: X4MP keeps one authority and ghosts, avoids
  memory patching, and targets teams of 2-8 with a server that owns economy and saves. The pivot does show where the
  replica approach hit its limit in their hands: NPC scene fidelity (velocity, fire, wreck/debris), highway jumps, and
  inability to sync independent simulation (stations, production, missions) without making the guest world inert.

## 7. Top picks to act on (short)

1. Test the fixed-delay, min-offset interpolation baseline against our adaptive controller (F9/F9b, HostSimM3 path error).
2. Do not key presence off the controlled ship id; seat exit killed their network (ADR-046).
3. Treat attack events as throttled, damage events as sourceless, and hull events near min-hull as clipped; do not
   reconstruct damage from them. If a combat v2 happens, use pilot-owned health plus raised remote `min_hull`.
4. Pre-mutation request-id writes and UNCERTAIN outcomes for credit/trade intents.
5. Setter/getter velocity frame mismatch, and fail closed on non-aligned parent spaces, for highway/travel ghosts.
6. Save flow checklist: save, `QuitGame`, seal, verify, stage; MD load-count readiness gate; parse only the header; seed is uint32.
7. Same-seed worlds are not equal worlds (1,381 vs 1,382 stations): validates "everyone loads the authority's checkpoint".
8. Custom Game Start can pre-complete story branches and pre-create the HQ; their branch list is a ready quiet-universe preset.
