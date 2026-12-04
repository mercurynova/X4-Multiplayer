# unofficially-online: reference study (deterministic lockstep X4 mod)

Source: `references/unofficially-online/` (git clone, one commit dated 2026-12-03, commit subject "0.25.2: SETA, lower input delay,
travel and autopilot per player, effect-distance and waypoint desync fixes"; `VERSION.txt` says 7.6.0; PolyForm Noncommercial
1.0.0, `LICENSING.md`). **Reference only. X4MP must not copy code.** Everything below is paraphrased. Line refs are `file:line`
inside that clone; `PLAYTEST` = `docs/PLAYTEST.md`, `NETPLAY` = `docs/NETPLAY.md`. Reports are `reports/LOCKSTEP-*.txt`.
Context: ADR-011/-046/-047/-050 and `docs/x4-api-notes.md`. Verdict tags: **NEW** (not in our docs), **KNOWN**, **PARTLY**.
`third_party/` holds only Jolt Physics 5.5.0 and Monocypher 4.0.2 (`NOTICE.txt`); ignored otherwise.

## 0. Relationship to `references/lith7ium/`

`unofficially-online` is the **successor** of `lith7ium`, not a sibling. Evidence: same owner/licence text (`NOTICE.txt:1-3`,
`LICENSING.md`); `lith7ium` is the older "replica" design at VERSION 7.5.0 (last commit 2026-10-26) and its README describes
"experimental two-player co-op ... host prepares a native starting save, selected live gameplay is synchronized"; `unofficially-online`
README:38-39 says the replica design (host-authoritative NPC copies, packages 7.0-7.5) was **retired in November 2026** and kept
only at a git tag. `unofficially-online` is a ground-up rewrite to **deterministic lockstep** (VERSION 7.6.0 onward, public
release numbering 0.2x). Its docs also mention a separate "authoritative-server fork" of the same family (a server-owned design
closer to ours); its status there is quoted in section 5 (`docs/ATTENTION-PER-PLAYER.md:350`, `:41`).

## 1. Architecture

**Model.** Every player runs the whole universe from one starting save; only player inputs cross the network. A native "gate" makes
X4's simulation deterministic and a relay compares a SHA-256 state digest from every client each tick (`README.md:1-7`,
`docs/ARCHITECTURE.md:3-9`). This is the opposite of X4MP (one authority simulates, others show ghosts).

| Aspect | unofficially-online | X4MP |
|---|---|---|
| Topology | N equal clients + a tiny relay (Python, UDP barrier per tick, 2..8 clients) + optional central "master" lobby server (`NETPLAY:92-160`) | C# server owns everything; one authority X4; clients are viewers |
| Languages | C (gate DLL, ~hundreds of headers `src/native/engine/lockstep_*.h`, `lockstep_gate.c`), Lua (probe in X4 UI Lua), MD XML fixtures, Python (relay, launcher `x4ls`, master), Rust (Linux agent), Zig toolchain | C#/.NET 10, C++ mod on X4Native, Lua/MD shim |
| Game hook | **No X4Native.** A DLL is loaded from the UI Lua with `package.loadlib` (`docs/ARCHITECTURE.md:13-14`); the DLL verifies the exact `X4.exe` (size, PE timestamp, SHA-256, per-site hashes) and **patches code in process memory** (compare-and-swap, restored on stop), thousands of pinned RVAs (`:13-30`, `docs/ENGINE-INSTRUMENTATION.txt`) | X4Native + public exported functions, MD events |
| Transport | ASCII `|`-separated UDP datagrams, `NGSTATE`/`NGGO` per tick, protocol 3/4/5 (`docs/LOCKSTEP-NSLOT-WIRE.txt:1-40`), opt-in ChaCha20-Poly1305 + Ed25519 (Monocypher) per `reports/LOCKSTEP-WIRE-CRYPTO-20261101.txt`; separate native UDP DLL `x4lan_net_64.dll` | TCP 47780 + UDP 47781, FlatBuffers |
| Save handling | One session save every client loads; "X4's new game is not reproducible across PCs, the save is" (`NETPLAY:34-36`). Joiner downloads the save + a "join package" (side table) from the host/saver, sha-256 checked (`NETPLAY:39-46`) | Authority uploads save to server, clients fetch (bulk lane) |
| Build pinning | Two exact X4.exe builds accepted (9.00 build 611726 = Steam 23660954, and the **2 Dec 2026 hotfix, X4 build 634655 = Steam 27093066**); anything else refused (`docs/X4-BUILDS.md:1-12`, `README.md:31-37`) | 9.00 build 611726 + X4Native v9.0.0-611726 |
| Release compatibility | `release` = commit hash + gate DLL hash; equal release AND equal session sha-256 required (`NETPLAY:55-62`) | protocol version + mod list |
| Install | MSI from GitHub Actions + helper that adds a non-Steam shortcut and optionally rewrites Steam launch options; plays in a disposable profile (`NETPLAY:1063-1108`) | mod folder, X4Native |

Other structural points:
- **Disposable profiles.** Test clients use `-personalfolderid` 4585x, a wiped profile per run, and a "game view" of hard links and
  junctions (`docs/LAUNCHER.md:153-170`). Their own bug: a view removal under Python 3.10/3.11 followed junctions and deleted game files
  (`:~170`, "Before 24 Nov 2026"). A session must never run in the player's own profile (`NETPLAY:1066-1068`).
- The mod and the launcher never write game files; patches are memory-only, justified by Egosoft's fan policy (`docs/ENGINE-REIMPLEMENTATION.txt:3-27`).
- The gate verifies "fail closed": any unrecognised build disables it (`docs/ARCHITECTURE.md:97-99`).

## 2. What works vs aspirational (their own claims)

Works (their evidence is census logs, mostly **one PC, two or three windows, 150 ms emulated delay**):
- 2-4 clients held 13-20 minutes with zero differing objects of about 543,000 compared (`README.md:15-17`); a 2-hour soak profile reached 55.7 game
  minutes, remaining splits come from NPC pathing agents (`:17-21`).
- Own-ship flight by wire, UI guard/relay of every UI write (`README.md:22-24`), per-player factions and wallets, trade, missions per player,
  station construction, docking, walking on docks, hiring crew on foot for slot 1 (`docs/PLAYERS.md:15-24`, `:207-216`, `reports/LOCKSTEP-ROADMAP-20261101.txt` items 4, 4c, 4e).
- Hot join (third client loads save at tick T, replays inputs) census-equal in native tests on one PC (`README.md:25-30`).
- Internet play exists: a 3 Dec live game with player 2 at 220 ms over the internet found a real desync (`PLAYTEST:4343-4352`), so it is being used.

Aspirational / open (their own "Not yet", `PLAYTEST:4432-4561`, `docs/ARCHITECTURE.md:96-106`):
- **No desync recovery**: "a session that differs stays different" (`PLAYTEST:4471`); no in-game desync indicator (`:4475`).
- Intel vs AMD untested (approximate reciprocal instructions) (`PLAYTEST:4435`); Windows/Linux mixed sessions only partially (`docs/X4-BUILDS`, `reports/LOCKSTEP-LINUX-*`).
- 5-8 players only unit-tested; native runs had 2-3 clients (`docs/ARCHITECTURE.md:102-106`).
- Hot join across PCs untested; timed at some ticks it still parts (one ship's census differs; `reports/LOCKSTEP-FAST-JOIN-20261123.txt`, "FINDINGS").
- Slots 2..N: on-foot, spacesuit, long-range scan, story plots beyond the player-start story, faction plots (`PLAYTEST:4440-4561`).
- Pause, quicksave, quickload and the save/load menu are **refused** in a session (`docs/PLAYERS.md:248-250`); changing the window size mid-session reloads the UI and stops that client (`PLAYTEST:4455-4458`).
- Asymmetric attention / sharding judged **not buildable** in lockstep (`docs/ATTENTION-PER-PLAYER.md:23-45`).
- The README is honest: "source-available ... not an OSI project", "Tested on one PC so far" (`docs/ARCHITECTURE.md:101`). The headline sentence "Both players fly their own ships and see each other" is true on one PC with scripted and some human tests.

## 3. How they solve the hard problems

### 3.1 Position sync / interpolation / extrapolation
Not needed for the world (everyone simulates it). What they do instead is **hide the input delay** of the own ship and smooth other players'
ships, display-only:
- Input applied at tick t+d on every client (d = 3 ticks = 100 ms at 30 Hz with lookahead 1; larger under the adaptive window)
  (`docs/ARCHITECTURE.md:85`, `reports/LOCKSTEP-OWN-SHIP-PREDICTION-20261101.txt:34-48`).
- **Own-ship prediction**: per slot an online-fitted command model (stock record -> processed control channels) and response model (channels
  -> body rates, acceleration limited), predicting from the newest authoritative pose every step (`...PREDICTION...:10-18`). Display is
  `P(T+h) + correction offset C`, C decays exponentially with tau 150 ms; the first 5 cm + 10 % of the step's motion is shown at once
  (a 2 % band gave several times the model error); a **snap** only past 20 m + one step of motion or 0.35 rad; a **reset** (history cleared)
  on ship change (respawn), parent change (dock/undock/zone/highway), a 50 m velocity step, unreadable pose; the lead `h` is faded to 0 above
  1200 m/s (travel drive) and back below 800 m/s, and when the predicted lead exceeds 300 m (`:104-132`). Collisions: the impulse is in S(T+1)
  at once, correction decays over tau. Other players' pending inputs inside the window are held then corrected (`native_gate_own_predict_others`).
- Drawn by **swapping the ship's published pose block pointer** only inside the render slot and restoring it afterwards (compare-and-swap),
  never touching simulated state (`...PREDICTION...:150-175`, section 4). X4Native cannot do that; our ghosts are real objects we move.
- **Render-only frames**: simulation stays at 30 Hz; extra frames are drawn between steps with game time frozen (stage 1), then camera
  (stage 2) and moving-object (stage 3) interpolation (`reports/LOCKSTEP-RENDER-FRAMES-20261101.txt:1-40`); later pipelined so a frame is drawn
  while the step simulates (`docs/PIPELINING.md`, session default since 27 Nov). Measured X4 cost ~28 ms per step with two instances on one PC, so 60 Hz
  stepping is out of reach (`reports/LOCKSTEP-ROADMAP-20261101.txt` item 1).
- HUD brackets/lead marks, radar attachment, throttle bar must also use the **drawn** (predicted) pose or they slide off (`PLAYTEST:4440-4470`):
  they re-attach radar/crosshair to the own ship 10 ticks into a session, after respawn and after join (`native_gate_hud_ship_refresh`).

### 3.2 Input delay and latency
- Barrier per tick: the relay releases tick t only when every client reported t-1 with equal digest (`README.md:79-87`). A "lookahead" window k lets the
  round trip leave the critical path; model: `period = max(frame, (RTT+frame)/(k+1))` (`reports/LOCKSTEP-ADAPTIVE-DELAY-20261101.txt:1-12`).
  Measured at 100 ms RTT: k=1 0.38x speed, k=3 + delay 5 0.76x.
- **Adaptive input delay (protocol 5)**: relay pings every client (20 ms while holding tick 0, 200 ms later), picks k from the slowest client's **p90** RTT
  plus a 10 ms margin, announces `k` and pilot delay in every permit; changes during a session are agreed schedules "from proposal tick c lag is L"; a
  client stalled >1 s is reported, past a second bound it is dropped (`:12-40`). Ping answers carry a `held_us` field (time since the client last found its socket empty) so a
  ping that waited for a frame does not inflate RTT; without it a 40 ms link read 55-72 ms and k flapped 2->3->2 (`:25-32`).
- Side finding: Python `time.monotonic` on Windows is a 15.6 ms timer; every frame time read 15/31/47/62 ms (`reports/LOCKSTEP-TICK-RATE-20261030.txt:13-18`); use `perf_counter`. Same issue with socket timeouts.
- Tick rate: fixed 30 Hz, paced so a cheap tick does not run faster than real time; a late client may catch up 250 ms, beyond that it re-bases (`:36-45`).
- Direct peer links, NAT traversal (PCP/NAT-PMP/UPnP, relay-assisted hole punching, classification of unpunchable pairs) and encryption are built offline/in simulation
  (`reports/LOCKSTEP-NAT-TRAVERSAL-20261101.txt`, `LOCKSTEP-PEER-LINKS-20261101.txt`); not needed by X4MP (server relay).

### 3.3 SETA / time sync with several players (`docs/SETA.md`)
This is the best-documented single topic and directly informs our "SETA disabled" decision (Q4, decisions.md:886).
- SETA is **not more simulation frames**: FrameTick advances `game += dt * speed`; SETA just scales the step (`SETA.md:9-19`). TimerBase fields and the
  speed word are named with RVAs (`:11-14`).
- Entering SETA ramps to **6.0x over 2.5 s real time**; leaving ramps back over **0.5 s** (`:27-31`). The ramp reads *real time*, so per-process boot times would desync it; they re-implement
  the ramp in ticks (75 ticks up, 15 down, smoothstep) (`:97-105`).
- X4's cancel conditions (reason codes): no SETA research, not at the controls, conversation running, notification with an object, player hit within the last real second, hostile object fired
  within the last real second, player controller "moved" stamp within the last real second, player inside a component class that answers a flag (`:39-44`). Events:
  `TimeWarpFailedEvent(reason)`, `TimeWarpCancelledEvent(reason)`, `TimeWarpStarted/StoppedEvent`; MD reads `player.timewarp.available` and `player.timewarp.factor` (`:21-37`).
- **Rule for several players: SETA runs only when every present player asks for it** (unanimity). Any player's interruption (attack, left seat, autopilot travel drive) ends it for
  all; the others' requests remain. The HUD says who is awaited. Rejected alternatives: host decides, majority (`:55-80`). A joiner ends SETA at once (not yet "asked").
- Autopilot's travel drive takes the activity (stops SETA) in X4 itself: so in a session any player's autopilot flight ends SETA for everybody (`:147-158`).
- Accessibility "reduced speed mode" (config `gamespeed`, 0.1-1.0) changes what "normal" is; refused while on (`:13-14`, `:166-168`).
- Pause is refused in a session (`:166`).
- Verdict for X4MP: **NEW**. Their unanimity rule is a ready-made answer to our "vote later" placeholder, and the activity/cancel-reason facts let us mirror vanilla refusal reasons.

### 3.4 Travel drive / autopilot per player
- Autopilot hands the ship to its pathing; the player's stick does nothing while it runs (their `apsteer` test, `PLAYTEST:4468-4473`) **NEW**.
- Travel drive start is a player activity that stops the current activity with no SETA test (`SETA.md:152-157`).
- "Is this player the pilot" must answer yes inside a slot's own scripts, otherwise autopilot refuses with "you are not piloting this ship" (`PLAYTEST:4450-4456`).
- 0.25.1 live bug: `player.activemissionwaypoint` is a **per-client display** (X4 writes its guidance record for whichever mission is active on that client); one client matched a gate
  waypoint another did not, causing an extra MD frame and shifted runtime IDs; fixed by answering the property from the simulation per slot every 30 ticks (`PLAYTEST:4343-4375`). For us:
  anything MD reads about "the player" is client-local on the authority too; keep the authority's UI quiet (see 4).

### 3.5 Effect distance and waypoint desync
- `effectdistance` (graphics option) decides which **EffectObject** components are created: effects are simulation objects (component ids, RNG draws). A player at 0.30 against host 0.50 split a live game at tick 30600
  (`docs/LAUNCHER.md:225-240`, `docs/X4-BUILDS.md:125-137`). Fix: the gate gives the simulation a fixed 0.5 regardless of the setting. Effects are culled from the nearest view point of the sector so
  fights beside player 2 are made and heard (`PLAYTEST:4214-4240`). **NEW, relevant to our authority**: the authority's graphics options leak into the simulation (component ids, spawned effects).
  Recommend: authority profile keeps `effectdistance` default and the mod documents it (and `lodfactor` is draw-only, per `LAUNCHER.md:~235`, safe).
- The "waypoint desync" is the `activemissionwaypoint` bug above plus pathing-agent waypoint state in hot join (`reports/LOCKSTEP-HOTJOIN-20261101.txt:83,877-939`).

### 3.6 Combat, damage, kills
- Pilot firing: the record's trigger bit fires the slot ship's guns at the apply tick on every client through native weapon code (`reports/LOCKSTEP-HIT-CLAIMS-NATIVE-20261029.txt:1-30`).
- "Hit claims" mode (`native_gate_hit_claims = 'victim'`): the victim's own client decides hits (ahead evaluation against the displayed pose), claims travel in the `hits` input section, resolved and injected with a keyed RNG word; this is how they would
  let predicted ships stay consistent. Our model has no such problem: the authority resolves damage. Their weak spot is exactly the one we avoid.
- Kill rewards, notices and police thanks are attributed to the **killer slot** by running notice scripts in that player's own scope; stock MD assumes one player and hands rewards to "the player" (slot 1) (`PLAYTEST:4376-4425`). **NEW lesson for per-team rewards** (`x4mp_team_k`): vanilla reward cues are player-centric.
- Death of slot 2..N: spacesuit then respawn (300 ticks) (roadmap 5b); a client's UI soft target cleared by the death caused a split once (`reports/LOCKSTEP-SUIT-VIEW-20261101.txt:15-22`).

### 3.7 Trading, economy, credits
- Players are **factions**: pool `x4lan_player1..16`, allied to `player` at +0.75, each with its own `<account amount="0"/>` (`src/lockstep/base/libraries/factions.xml:1-9`, `docs/PLAYERS.md:207-216`).
  Modes: `coop` (one `player` faction, shared wallet) or `factions` (own faction per slot). This is the same split as our CreditMode PerPlayer/Shared.
- **X4 keeps "the player's money" on the player FACTION** (global `g_PlayerFaction`), not on the player entity; every faction has its own account; a faction without one is answered from a
  **dummy account** whose balance getter draws from the RNG and whose outgoing transfers create money (`reports/LOCKSTEP-UI-TRADE-20261101.txt:24-40`, `docs/PLAYERS.md:210-216`). Our team factions need
  `<account amount="0"/>` (we already do, `mod-design.md:1921`): **PARTLY KNOWN**; the dummy-account behaviour and that player-money APIs resolve through one global faction pointer is **NEW**.
- A ship/container with its own account is paid into that account, else the owner faction's; X4 removes a container's own account and hands the money over when ... (`reports/OWN-COMPANIES-AUDIT-20261130.txt`, Leaks 1: a sale by player 2's ship never reached player 2's account). **NEW**: money destination depends on per-container accounts, watch for that in team wallets.
- Trade offers are not components; replayed as portable references (station + ware + buy/sell + list + place among matching offers) and refused if no longer matching (`UI-TRADE...:4-12`).
- Trade menu amount sliders plan on **virtual cargo** (`AddCargo`/`RemoveCargo` with a virtual flag); when they blocked these, the slider handler failed on the missing number (`docs/PLAYERS.md:276-285`). **NEW** if we ever gate those FFI calls.

### 3.8 Station building, per-player assets
Plot + plan commit, upgrades, budgets and construction ships replayed per slot in both coop and factions modes (roadmap items 4e; `PLAYTEST:2772-2900`). Research/blueprints per faction via a library per faction
(`reports/OWN-COMPANIES-AUDIT-20261130.txt` "Research/blueprints per faction"). Headquarters plot first form per player in factions mode (`PLAYTEST:4540-4545`). Terraforming kept for the player faction alone in X4 (`docs/PLAYERS.md:251`): same limit as our ADR.

### 3.9 Boarding
Not covered in any doc I found (grep for "board" yields only UI families "missions, relations, boarding, research" in the census table `docs/PLAYERS.md:49-57`). Nothing to learn.

### 3.10 On foot and player avatars
- 1 Nov study: walking uses `U::FirstPersonController` driven by a process-global "walking bank" (key/axis ids FP_*); only the singleton player gets a controller update; slot P_k (a virtual player built by X4's factory) has no body, no room membership (`reports/LOCKSTEP-ON-FOOT-20261101.txt:13-60`). Their lockstep work to make slots 2..N walk is deep memory work and **not applicable to X4Native**.
- **What is applicable (they found it by playtest):** "X4 draws no body for a player on foot, even when another player's object stands in the room." So each player on foot gets a **figure NPC** at their place;
  it was first re-placed every step (restarting its walk animation: it slid in a standing pose); now it **walks to the player's position with X4's own NPC walk, re-asked a few times a second**, stands about half a metre behind the player so the crosshair is not inside it, is a step or two behind, and uses the player's own character model (`PLAYTEST:2625-2640`). **PARTLY KNOWN** (ADR-046/051 already use actor macros), but the "walk-to a few times a second instead of teleport" technique and the 0.5 m offset are **NEW** and fit our 5-20 Hz on-foot stream.
- **Doors**: X4 opens a door when someone stands at it, counting the station's people lists; a person without a post is not counted, so a figure/virtual body never opened doors. They run X4's own door test for every walking player (`PLAYTEST:2656-2664`). **NEW**: our ghost actors will not open doors/lifts for the local player? The reverse (local player opens doors) is native; for remote actors they only matter if they are expected to walk through doors on their own. Watch for "ghost is stuck at a closed door".
- Transporters are teleports between rooms: they move the player and they re-place (`PLAYTEST:2664-2675`), consistent with our `Teleport` flag (`research/on-foot-presence.md:298`).
- Interiors/NPC instantiation follow the player's **sector and object attention**, not the room (`ON-FOOT:1e`): **KNOWN** (on-foot-presence.md:32).
- Hiring crew on foot (talk, Hire, post, fee) works for slot 1 (roadmap 4c); crew creation needs `SetEntityToPost` in the same click for `CreateNPCFromPerson` (`docs/PLAYERS.md:256-258`).
- Hearing: a slot player's hull "muffles" outside sounds because X4 checks for an entity at the pilot post; fixed by a gate (`PLAYTEST:4240+`). Not our problem unless remote ships carry no pilot.

### 3.11 Factions and relations
Relations are written into the factions library once per pool faction (allied 0.75 to `player`; vs `buccaneers` -0.032, etc. copied from the player's) and per-pair relations set by the identity plan (`allied 0.75 | neutral 0 | hostile -0.5`; `reports/LOCKSTEP-PLAYER-IDENTITY-20261029.txt:25-34`). "No implicit library default decides whether two humans fight." Matches our ADR-047 intent. A start's reputation can only raise shared coop relations, not lower them (`PLAYTEST:4486-4487`).

### 3.12 Joining mid-game
- Hot join: at agreed tick T every running client saves, plus a "join package" because **X4's loader re-draws things the running game did not** (AI Wait deadlines, MD cue delays, attention/nav deadlines, runtime-ID allocator head, pathing manager state): a loaded world is not the world that saved (`reports/LOCKSTEP-HOTJOIN-20261101.txt:1-60`, catalogue in section 1). The joiner replays the relay's input journal and is handed over at an announced tick; a failed save, disagreeing savers or a diverging joiner is a refusal, never a silent desync.
- Costs measured (`reports/LOCKSTEP-FAST-JOIN-20261123.txt`): save stop 8 s (X4 save 3 s, side table 4 s, 192 MB package write 2 s), fetch 6 s, X4 boot 31 s, load 40 s, 2,356 ticks behind at first step, ~70 s of the whole session stopped in the first version; afterwards gzip level 1 (192 MB -> 30 MB) and an early start (X4 boots while the save is requested). Joiner on the same hardware cannot outrun a 30 Hz session, so only a pause closes the gap.
- Non-blocking save by `fork()` of the Linux X4 (Factorio-style) built offline for a Linux server peer (`reports/LOCKSTEP-NONBLOCKING-SAVE-20261101.txt`); X4 save is queued (3-frame countdown) so the entry point is a deferred step in the frame update.
- A joiner's DLC set must equal the host's: checked from `<patch extension="ego_dlc_*">` rows of the save header, **not** the `<history>` section; Ventures (`ego_dlc_ventures`) appears in `<history>` only and is therefore invisible to that check; two games differing in Ventures were apart from step 1 (`NETPLAY:63-90`). **NEW** for our mod-management and join check.
- Their rule for mods: third-party mods in the installation are **not linked** into the test views (`docs/LAUNCHER.md:153`); no mod list/negotiation. We are well ahead (ADR-044).

## 4. X4 engine / API discoveries vs our `docs/x4-api-notes.md`

| # | Finding (cite) | Verdict |
|---|---|---|
| 1 | **Steam hotfix 2 Dec 2026: X4 build 634655 (Steam 27093066)**, `X4.exe` 55,413,280 bytes; changes: config-version upgrade step (`configversion` 4 -> 5 sets `privacypolicychanged`), new exports `IsPrivacyPolicyChanged`/`ResetPrivacyPolicyChanged`, a start-menu privacy pop-up in `gameoptions.lua` that Escape does not close (OK button), text page 1001 ids 13500-13512; `.text` shifts by up to 0x170 so RVA-pinned patches break, no `md`/`aiscripts` change (`docs/X4-BUILDS.md:1-30`) | **NEW, urgent**: our pin is build 611726 and X4Native v9.0.0-611726; Steam auto-updates, so check `version_db` against 634655 and the pop-up behaviour in headless/CI runs |
| 2 | `effectdistance` option changes the simulation (EffectObject creation `0xd717a0`, visible distance `(100 + 4900*effectdistance)`); `lodfactor` is draw-only (`docs/LAUNCHER.md:225-240`) | NEW |
| 3 | SETA internals: speed scales `dt`; ramp 6.0x/2.5 s, 0.5 s back; cancel reason codes; MD `player.timewarp.available/factor`; events (`SETA.md`) | NEW |
| 4 | X4 refuses some FFI symbols to extension code ("Access to FFI function ... is restricted!"); a pointer to the export avoids symbol resolution (`docs/PLAYERS.md:85-88`) | NEW (check against our Lua FFI list) |
| 5 | X4's UI reaches the engine through FFI exports of X4.exe plus Lua C globals (`GetPlayerMoney`, `TransferPlayerMoneyTo`, `AddUITriggeredEvent` ...); 9.00 exports 2,378 named functions, 802 non-query; 81 UI scripts call 668 of them (`docs/PLAYERS.md:26-70`). Useful as a **checklist of which exports a UI click can call** when we decide what must go through the server | NEW (list is in their tool, not copied) |
| 6 | Player money lives on the player faction; `AddPlayerMoney`, `GetPlayerMoney`, `TransferPlayerMoneyTo` all resolve through `g_PlayerFaction`; containers have own accounts or a dummy account with random balance (`UI-TRADE:24-40`) | PARTLY KNOWN |
| 7 | `md/`, `aiscripts/`, `libraries/` are re-read on every new game and load; the md/aiscripts folders are listed live then, but the **extension set and load order are fixed at X4 start**, and a patch path found missing at start is remembered until exit (except MD patches from the start menu) (`NETPLAY:1100-1118`) | NEW (matters for hot-enabling our mod and for ghost-effect MD) |
| 8 | `-seed:` is two GameClient fields (+0x218, +0x220) read at each new game and load; two fresh new-games with one seed still differed (1381 vs 1382 stations) (`reports/LOCKSTEP-STARTS-20261101.txt:15-22`) | NEW (new-game generation is not reproducible, only a save is: supports our save-handoff design) |
| 9 | Steam: `steam_api64` finds Steam through `HKCU\Software\Valve\Steam\ActiveProcess\pid`; when it is 0, directly started X4 stops with "Steam client is required"; only `SteamAppId`/`SteamGameId` env needed (copying the whole Steam env crashed Steam once) (`docs/LAUNCHER.md:282-300`) | NEW (CI/multi-instance only; our env-config rule already knows B3) |
| 10 | MD conditions that read client-local UI state: `player.isinfullscreenmenu`, `player.camera.*`, `player.autosave.*`/`event_game_saved` AutoSave tree in `md/notifications.xml`, `player.computer.isspeaking`, `player.activemissionwaypoint`, `player.input.*` tutorials (`docs/PLAYERS.md:174-191`, `PLAYTEST:4343`) | NEW. **Our authority runs these on one machine, so the risk is the reverse: a human at the authority's keyboard (menu open, map open) changes MD results**. They fixed by answering "no menu open" |
| 11 | A map open on one client desynced it: stock scripts ask whether a full-screen menu is open (`PLAYTEST:4478-4482`) | NEW (same as 10) |
| 12 | X4 UI reloads on window resize; a script that starts again mid-session fails (`PLAYTEST:4455-4458`) | PARTLY KNOWN (we handle `/reloadui`) |
| 13 | Pause/quicksave/quickload keys: the pause key stopped a gate in testing; they refuse them (`docs/PLAYERS.md:248-250`, 270-272) | NEW for our authority (host pressing Pause/F5 would stall or fork the sim) |
| 14 | Save is deferred: request sets a 3-frame countdown; save entry in GameClient frame update; the serializer waits on a ConstructionSequence condition; `IsSavingPossible` gate; game-modified check raises `gameModified` and returns false (`NONBLOCKING-SAVE:1.1-1.2`) | PARTLY KNOWN (our save-handoff) |
| 15 | Docking: U::Player docks a ship once within the docking computer's reach (parameters.xml, S dock Mk2: 50 m along pad axes, pitch < 89 deg) (`PLAYTEST:2650-2662`); nav octree shown only after every slot reported built; a slot nobody plays never reports so autopilot ended 230-470 m short (`:2640-2655`) | NEW (watch for it if a ghost player's presence ever gates autopilot) |
| 16 | A `GetGameStartName()` of `startmenu` identifies the main menu; `LoadGame('save_009')` via delayed callback (`src/lockstep/launcher/autoload.lua:1-8`) | KNOWN-ish (our LoadGame notes `x4-api-notes.md:353`) |
| 17 | Settings that touch the simulation (not just visuals): `chardensity`, `trafficdensity`, `gamespeed`, `speaktargetname`, `autoroll`, `stopshipinmenu`, `aimassist`, `collisionassist`, `emergencyeject`, `orderqueue` ... (`docs/LAUNCHER.md:215-224`) | NEW (the authority's config; tell admins) |
| 18 | Autosave must be off (their profile forces it) because a save on one client resets the AutoSave MD tree (`PLAYERS.md:183-185`) | NEW for the authority: the Autosave interval vs our own save pipeline |
| 19 | Windows timer 15.6 ms for `time.monotonic`/socket timeouts in Python (`TICK-RATE:13-18`) | n/a (.NET) |
| 20 | Chat: the stock chat window is not used; they render lines at the same tick through input blobs as a presentation-only section (`docs/ARCHITECTURE.md:80-83`) | n/a |

## 5. Lessons for X4MP

### 5.1 Where their approach is better
1. **SETA with unanimity** (3.3): drop-in answer for ADR "vote later". We can run the whole thing on the authority: authority sets `time scale`, server counts who asked, server broadcasts "waiting for Mara, Tobi". Their HUD strings are a good UX template. Cost to us: need an MD/API route to scale the authority's step; their finding that this scaling is just `dt*speed` suggests MD `set_value player.timewarp...` is not enough and the authority must use the player's own SETA activity (their `Mode_SETA` check). Needs a spike.
2. **Adaptive latency plan from p90 RTT with `held_us`**, hysteresis (raise on low-end sample, lower on high-end) and agreed schedule changes (`ADAPTIVE-DELAY:12-32`). Our ghost delay controller reads jitter from timestamps; F9b (`backlog.md:58`) says it reads noise as jitter. Their ping design (measure idle vs blocked) maps to "separate transport RTT from frame-stall jitter on the authority". Port the idea, not code.
3. **Display-time correction vocabulary**: smooth (exponential, tau 150 ms), band (small error shown immediately), snap (>20 m + motion or >20 deg), reset (parent change, teleport, respawn), fade the lead near travel speed (`PREDICTION:104-132`). Our `architecture.md` ghost interpolation has delay controller and Teleport flag but no explicit **snap/reset taxonomy tied to parent changes (dock/zone/highway)** nor **travel-speed lead fade**. Worth adding to the HostSim path-error metric: score steady flight excluding snap/reset events.
4. **Honest fail-closed pinning with a build table** and machine-checked mapping between builds (`X4-BUILDS.md:35-60`): they proved the 2 Dec hotfix changed 3 of 82,571 functions. Applicable to our `version_db` check: a script that diffs two `X4.exe` builds and lists changed exports before we bump the pin.
5. **Tests with emulated 150 ms RTT jitter and loss** as the default for every multi-client run (`docs/LAUNCHER.md:~120-135`, `--latency-jitter-ms 80 --latency-loss 2`). Our HostSim already has latency; adopting 150 ms and 2 % loss as default CI profile would expose the runner-load stalls behind HostSimM3 (worst latency 2876 ms) earlier.
6. **Fail loudly with in-game info lines** for every refusal/degraded mode (`LOCKSTEP-ROADMAP:B9`). Good habit for our refusals (mod mismatch, SETA blocked).
7. **Kill/mission/reward attribution per slot** (3.6): they found how many stock MD cues assume one player; we have the same issue per team on the authority, and a documented list of those cues (notifications, reward triggers, police thanks) is useful when we map `x4mp_team_k`.
8. **DLC set check from save header patches** (3.12), with Ventures caveat.

### 5.2 Where ours is better
1. **Scales to many players and mixed hardware.** Lockstep needs every client to compute everything, bit-identically, on the same two exact builds, with no recovery; their own study concludes sharding is "not buildable" (`ATTENTION-PER-PLAYER:23-45`) and every PC pays for every player's bubble (`ATTENTION-STUDY:175-205`). Our authority design avoids Intel/AMD float risk, Windows/Linux determinism, and "a session that differs stays different".
2. **No memory patching / no pinned RVAs**: they must re-map thousands of addresses per Steam build (hotfix cost them a generated table); we rely on X4Native's exported API (a build bump is a `version_db` entry).
3. **Persistent server, saves, teams, wallets, admin GUI, mod management.** They have none of: persistent server state independent of clients, per-team economy ledger, join/leave at will (hot join takes ~1-3 minutes and pauses everyone for ~70 s at first), mod list policy, admin web GUI. A client leaving does not end their world.
4. **Single simulator means no desyncs and no census tooling needed**; no player can break the world by an unrelayed UI write (their biggest ongoing burden: guard, census of 802 exports, 234 blocked).
5. **Low per-client CPU**: their clients each run the full sim at ~28-33 ms/tick and cannot exceed 30 Hz with two instances on a PC; ours ghosts are cheap.
6. **Per-player independent time/state**: their pause, quicksave, window resize etc. are refused; we have no such constraint on clients (SETA, pause remain authority-wide).
7. **Real separation of presentation from simulation**: for them the own-ship prediction and render-only frames live inside the render slot with pointer swaps; for us the ghost *is* the presentation.
8. **Mod stance**: they exclude all third-party mods from test views; we explicitly track and negotiate them.

### 5.3 Specific open problems

**Ghost interpolation ring buffer (PR #78, 32 samples; Early frames count).**
- Their snap/reset rules (5.1-3) supply objective categories for the "Early" frames: classify each as steady, parent-change, teleport or stall instead of counting all alike.
- Their "lead" notion (display ahead of simulation) is the same trade-off as our render delay: they fade it near travel-drive speeds. We interpolate behind; at travel speed (>1200 m/s) a fixed 100-250 ms delay is >100 m of visual lag. Consider a speed-dependent delay (shorter at high speed) or extrapolate only in travel drive.
- Parent changes (dock, zone, highway) must clear history in the ring buffer; their reset list is a checklist for our `Teleport`/`Keyframe` flags.

**HostSimM3 steady-flight path error.** Three failures (`backlog.md:115`) correlate with busy runners: p95 11.9 m, 11.7 m, 18.8 m, worst window 373 m, display latency worst 2.9 s. Their lesson: the **time axis** must be the sender's sample time (they carry `game`/`real` double bits per tick, `NSLOT-WIRE:25-33`); our F9b (player samples stamped with WorldUpdate time) is the same class of bug. Their relay fixed the **measurement** clock (15.6 ms timer), a reminder to audit our own `Stopwatch`/`DateTime` use in the delay controller. For flakiness: keep passing-run numbers (E8) and gate on p95 excluding windows with a stall > N ms rather than the raw p95.

**On-foot presence.** Their figure-NPC walk-to approach (3.10) and the "walk to position several times a second" correction fits our M3b/M3c stream; plan for: figure stands slightly behind the player, uses player's own character macro, does not slide (do not re-spawn/teleport per sample), room change = teleport with hide. Doors: figures without a post do not open doors for themselves; expect remote actors blocked at doors unless we use `Teleport` on room changes (we already do). Their approach cannot see remote players' bodies natively; neither can we, so the figure is required in both.

**Save handoff.** Their central lesson: **a loaded save is not the world that saved** (AI wait deadlines, MD cue delays, runtime IDs, attention, nav state, pathing batches; `HOTJOIN:1-60`). For X4MP clients this matters little (they don't simulate), but for the **authority** reloading from our own save (host crash / restart), all NPC timers re-roll: ghosts and journals must tolerate a restart that is not bit-continuous. Also: queued saves and deferred countdown (3 frames), `IsSavingPossible` gating and the `gameModified` check (`NONBLOCKING-SAVE:1.1-1.2`) are things our `RequestSave` path must handle (retry on false). Compressing the transfer with gzip level 1 gave 192 MB -> 30 MB in ~1 s for them; our `SaveChunk` path already gzips (verify level and time).

**Mod management.** Their only mod policy is exclusion in test views and DLC parity. Add to our checks: DLC list from `<patches>` (not `<history>`); Ventures is client-local and unconstrained (ours already: "Ventures stay client-local").

**Authority hygiene (new items for docs/decisions or x4-api-notes, not yet filed).**
- Block or neutralise on the authority: Pause, QuickSave, QuickLoad, the save/load menu, window resize, `Autosave` MD tree (`PLAYERS.md:183-185, 248-250`).
- Keep `effectdistance` at X4 default on the authority (affects created effect objects).
- Authority humans with open maps/menus change `player.isinfullscreenmenu`-based MD behaviour; document "idle authority" mode or answer false through MD.
- Re-check whether the 2 Dec hotfix privacy-policy pop-up blocks unattended authority start-up (CI and headless hostsim).

## 6. Top findings (summary)
1. `unofficially-online` is the **successor** of `lith7ium`: replica (host-authoritative copies, 7.5.0) retired Nov 2026, replaced by a deterministic lockstep with memory-patched gate; README:38-39.
2. **Steam hotfix 2 Dec 2026 (X4 build 634655)** is real and already accepted by them; our pin is 611726 and X4Native v9.0.0-611726. `X4-BUILDS.md:1-30`.
3. SETA works as "game time step scaled to 6x", ramp 2.5 s up / 0.5 s down; multi-player rule = unanimity; any interruption (hit, autopilot travel drive) cancels for all. `SETA.md:9-80`.
4. `effectdistance` changes the simulation (EffectObject creation), so one player's graphics option split a live game; `lodfactor` is draw-only. `docs/LAUNCHER.md:225-240`.
5. X4 draws no body for a player on foot; they show others as an NPC figure walked to the player's position several times a second (not teleported), 0.5 m behind, with the player's own model; doors ignore figures without a post. `PLAYTEST:2625-2664`.
6. Own-ship prediction vocabulary: exponential correction tau 150 ms, 5 cm + 10 % band, snap at 20 m / 20 deg, reset on parent change, lead faded to 0 above 1200 m/s. `PREDICTION:104-132`. Useful for our ghost correction classes.
7. Adaptive latency: choose lookahead from p90 RTT + margin; ping answers carry "time since socket last empty" to avoid frame-stall noise; raise on low-end sample, lower on high-end. `ADAPTIVE-DELAY:12-32`.
8. Money: player money is a property of the player faction; factions without `<account>` use a dummy account with random balance and money-creating transfers; containers with own accounts divert payments. `UI-TRADE:24-40`, `OWN-COMPANIES-AUDIT` Leaks 1.
9. Stock MD is single-player-centric: kills, rewards, notices, `player.activemissionwaypoint`, menu-open and AutoSave conditions read client-local state; they needed per-slot scoping. For us, the authority's own UI/menus must not feed MD. `PLAYTEST:4343-4425`, `PLAYERS.md:174-191`.
10. A loaded X4 save is not the world that saved (AI waits, MD delays, runtime IDs re-rolled); their hot join needs a 192 MB side table. Supports our server-centric save handoff and warns that authority restarts are not bit-continuous. `HOTJOIN:1-60`, `FAST-JOIN`.
