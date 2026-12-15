# In-game test session 4 (M3: two players see each other)

> **Status (2026-10-04): FINALISED.** Sitting 0 ran on 2026-10-03 (results: [spikes/session-4-sitting-0-results.md](spikes/session-4-sitting-0-results.md)). Sittings 1-3 were finalised by
> the kit-check task M3-14 against the merged code: every script, parameter and log line named below exists in the code, and the kit was dry-run without X4
> (`mod/tests/hostsim/session4_dry_run.ps1`: `-Part kit` = CI step `Session4Kit`, `-Part topology` = the three topologies end to end with the real `x4mp.dll` in hostsim).
> Not verified by anything but your eyes: how it LOOKS (ghost model, colours, orientation, smoothness), the chat window, real highways and docks, real frame cost, two real PCs.

Claude can't play X4, so you run these steps and send back the log zips plus your notes. Plan: [m3-plan.md](m3-plan.md) (exit criteria in section 3, spikes in section 5).

| Sitting | When | PCs / X4 copies | Time | What it answers |
|---|---|---|---|---|
| **0** | done | 1 / 1, throwaway kit | ~60 min | Spikes S13.1-S13.12 |
| **1** | next | 1 / 1: real X4 = **client**, FakeNode authority serving your save + 2 FakeNode **wingman** bots | ~70 min | Criteria 2, 3, 5-7, 9 (one-PC part), 10, 11 (client half), 12, 14 |
| **2** | after 1 | 1 / 1: real X4 = **authority**, FakeNode wingmen (3, then 7) | ~60 min | Criteria 4, 5, 8, 11 (authority half), V21b |
| **3** | after 1-2 pass | **2 / 2** (Q1): PC A = server + authority, PC B = client | ~100 min | Criteria 1, 2, 3, 6, 9, 10, 13 over a real LAN |

## START HERE (sittings 1-3, 11 lines)

1. Back up `Documents\Egosoft\X4\<id>\save\` on **every** PC (OneDrive paused; Steam Cloud syncs it). Slots 1-7 are never touched; your working copy is `save_004` (any name works: `-List` shows them). Same build **634655** (since 2026-12-04, backlog E20) and **same DLCs** on both PCs.
2. Steam launch options on every PC: `-debug all -logfile x4mp_s4.log`; Steam auto-update for X4 off. In X4 bind **Toggle Chat Window** (Settings > Controls).
3. Two PowerShell windows in the repo folder: window 1 = server / fake nodes (stays open), window 2 = helpers. Always `powershell -ExecutionPolicy Bypass -File <script>`; switches only (`-FreshDownload`, never `-X $false`).
4. Window 2: `mod\build.ps1`, then `tools\session4\install.ps1` (if the sitting-0 kit is still installed: `install-spike.ps1 -Restore` first, or add `-RemoveTestExtensions`). X4 > Settings > Extensions: **Protected UI Mode OFF**, **x4native** and **X4 Multiplayer** on.
5. `out\session4\galaxy-dump.json` (written by `collect-logs.ps1 -Label s0`, 140+ sectors) must exist: the fake nodes use its real sector names. The scripts warn when it is missing.
6. **Sitting 1**: window 1 `tools\session4\start-fake-authority.ps1 -SaveName save_004 -FreshDownload -Wingmen 2`; wait for `checkpoint stored`; start X4; Multiplayer > Join a server: `127.0.0.1:47780`, name **`Tester`**.
7. **Sitting 2**: window 1 `tools\session4\start-fake-clients.ps1 -SaveName save_004 -Wingmen 3`; start X4; Join dialog: name `Tester`, **Host this session as the authority = Yes**, the admin password the script printed; after the load stand 30 s, then sit down: the wingmen start by themselves.
8. **Sitting 3**: PC A `tools\session4\make-client-kit.ps1` and copy the zip to PC B; PC A window 1 `tools\session4\start-server-lan.ps1 -SaveName save_004` (read its firewall output); PC A hosts, PC B joins `<PC A address>:47780`.
9. **After every X4 quit**, on the PC where X4 ran: `tools\session4\collect-logs.ps1 -Label s1` (s2, s3a, s3b), then `tools\session4\sync-report.ps1`. X4 overwrites its log at the next start.
10. **Record the screen** of every PC running X4: OBS (Windows Game Bar `Win+Alt+R` as fallback) into the `Video Recordings` folder in the repo root (git-ignored, never committed), with a clock showing **seconds** in view (Windows taskbar clock with seconds, or an OBS Text source with a clock). Start it before X4 and write down the start time; the clock lets Claude match the footage to log timestamps (ffmpeg pulls single frames).
11. Send Claude: the zip names, the recording file names, your notes with clock times, ratings (1-5), the `sync-report.ps1` output, screenshots where asked. At the end `uninstall.ps1` on every PC and remove the launch option.

## Lessons carried from sessions 2 and 3 (read once)

- The Load Game list hides `x4mp_*` saves; the mod loads them by name. Copy a checkpoint into a normal slot with Explorer when a step asks for it.
- A save load and `/reloadui` both restart our DLL; the connection survives. Write down anything that looks frozen after a load.
- Steam Cloud restores deleted `x4mp_*` files: use `-FreshDownload` on `start-fake-authority.ps1` when you want a real download.
- Quicksave still writes a file on a client (hard block is M4); the janitor removes `[MP] ` ships from it when it is loaded with the mod.
- UIX and SirNukes may stay enabled (session 3 ran with both).
- **New in M3:** your client's NPC world is **not** the host's (NPC sync is M4). Different traffic around you is expected, and local NPCs can attack you (Q12): stay in quiet, friendly sectors. The ships you see of the other players are ghosts named `[MP] <name>`.
- Where you appear (sittings 1 and 2): sitting 1 with wingmen puts the fake host ship and your avatar in the **first sector of the galaxy dump with a gate** (index 1; **Grand Exchange I** in this galaxy dump, seen in sitting 1), at `-HostStand` (default 25 km off-centre, empty space); without wingmen you appear next to where your save's ship really is. If you land in something, change `-HostStand x,y,z` and restart.

---
## Sitting 0: spikes S13 (before coding, one PC, ~60-75 min) - FINALISED (M3-002)

One PC, no server, no FakeNode. The throwaway test kit (`x4native` + `x4mp_probe` native DLL + `x4mp_spike` Lua/MD) replaces the product mod for the
sitting. Everything that spawns, moves you or removes a ship runs on a **scratch save slot** you can lose.

### 0.A START HERE (sitting 0 only)

1. **Back up** `Documents\Egosoft\X4\<id>\save\` (copy the folder somewhere else). OneDrive paused. Steam Cloud syncs this folder and restores deleted files (session 3 A1); that is why the scratch slot is a *numbered slot you overwrite*, never a file you delete.
2. Steam launch options: `-debug all -logfile x4mp_s4.log`. Steam auto-update for X4 **off**. Build 634655.
3. In X4 Settings > Extensions: **Protected UI Mode OFF** (the spike's Lua is not loaded otherwise). Bind **Toggle Chat Window** (Settings > Controls) for step 0.13.
4. PowerShell window in the repo folder. Always `powershell -ExecutionPolicy Bypass -File <script>` (switches only, no `-X $false`).
5. Build the probe once: `powershell -ExecutionPolicy Bypass -File mod\build.ps1 -Spikes` (needs the build tools, see `docs\dev-setup.md`).
6. Install the kit (X4 must be closed): `powershell -ExecutionPolicy Bypass -File tools\session4\install-spike.ps1`. It **parks the product `x4mp` outside the X4 install** (`out\session4\parked\`), switches it off in your `content.xml` (backup `content.xml.x4mp-bak`), installs the kit and unblocks the files. Never touches saves. (`-WhatIf` shows what it would do.) The product and the kit must never be enabled together.
7. Write the probe settings: `powershell -ExecutionPolicy Bypass -File tools\session4\write-probe-config.ps1 -ScratchSlot save_007` (`7` also works). It writes `hooks=false` (with hooks the probe pins its DLL: session-2 lesson), no server, no password, and the scratch slot name; it tells you whether `save_007.xml.gz` exists.
8. **After every X4 quit run `tools\session4\collect-logs.ps1 -Label s0`** (before the next X4 start: X4 overwrites its log). Send the zip file name plus your notes.
9. At the very end: `install-spike.ps1 -Restore` (kit out, product back and enabled), remove the launch option.

### 0.B Scratch slot setup (once, about 3 minutes)

The scratch slot is overwritten by the sitting (the persistence step saves into it). Pick a game you can afford to lose:

1. Start X4 (kit installed), **load** the save you want to test with (a normal, single-player game; a quiet Argon/Teladi sector is best, no wars nearby).
2. Fly to **open space** in a friendly, quiet sector (not near a gate, not in a mining field) and stop.
3. Esc menu > **Save Game** > choose **slot 7** (`save_007`). This is the scratch copy; the original slots stay untouched. If the slot already holds something, it is overwritten: check the name first.
4. Keep playing in that same session. Whenever a step says "load the scratch save", load **slot 7**.
5. Steam Cloud note: Steam may restore an older `save_007` at the next X4 start. If a step behaves like an old situation, load slot 7 and save again over it before continuing.
6. The probe checks the *loaded* save's name against the scratch slot. A line `REFUSED ... scratch` in the log means you are on another save: load slot 7 and run the block again (the log prints the raw value it saw).

### 0.C How a block is started and where to look

`powershell -ExecutionPolicy Bypass -File tools\session4\run-block.ps1 <block> [args]` (second window or the Terminal). The probe re-reads its settings file every few seconds; X4 shows a short on-screen message (`X4MP spike: ...`) when a block starts. Do not use Alt-Tab-heavy workflows: leave X4 in **windowed or borderless** mode so you can run the command. Other usable launcher: the in-game chat window (`/x4mpspike <block> args`) for the Lua blocks.
Logs (collect-logs picks them all up): the game log `x4mp_s4.log` (`[X4MP-SPIKE] S13.n ...`) and the probe log `x4native\x4mp_probe\x4mp_probe.log` (`[X4MP-PROBE] ... s13 <S13.n> block=<name> PASS|FAIL|INFO|WARN|REFUSED`). You never need to read them: you send them. Ratings are 1-5 (1 = bad, 5 = perfect) with a short sentence.

### 0.D The steps (in this order; the order matters)

Each step: **Do** = what you run/do; **Look** = what you watch; **Rate/Note** = what you write down (always add the clock time).

| Step | Spike | Do | Look | Rate / note |
|---|---|---|---|---|
| 0.1 | smoke | `run-block.ps1 list`, then `run-block.ps1 s13_check`, `run-block.ps1 ping` | Messages "X4MP spike: blocks: ..." and "ping ok". If none appears: see "If something does not work" | Did both messages appear? |
| 0.2 | S13.5 seat | **Load the scratch save (slot 7)**. Right after the load, while still **standing in the cockpit**: `run-block.ps1 seat` (60 s). Stand 15 s, sit down in the pilot seat, 15 s, stand up again, 15 s, walk out of the cockpit if you can | nothing special; just do it slowly | Clock times of: loaded, "I stand", "I sit down", "I stand up", "I walked out" |
| 0.3 | S13.6 takeover | **Load slot 7 again**. Right after the load (still standing): `run-block.ps1 takeover` | A fighter appears about 300 m away; you are moved into it; the old ship stays behind and disappears a few seconds later. **Never** more than one block at a time | Did it work (yes/no)? Anything odd (black screen, you are on foot, game over, two ships)? Time until you could fly the new ship |
| 0.4 | S13.6 docked | Dock **inside** a station (hangar/dock, not a pad), then Esc > Save Game > **slot 7**, then **load slot 7** (you wake up docked). `run-block.ps1 takeover_docked` | As 0.3 but from a docked state (it refuses by itself when you are not docked) | Same as 0.3 |
| 0.5 | S13.7 teams | **Load slot 7 again** and fly to open space in the quiet sector. **First** `run-block.ps1 teams_product` (this activates the team factions; run it BEFORE `ghost_spawn`, otherwise the ghosts fall back to "ownerless"). Two Argon fighters (MP Team 1 / MP Team 2) appear about 1.5 km ahead. Target both (look around with the target key; open the Map). Then shoot **MP Team 2** (the hostile one) for about 5 s with a weak weapon. Then `run-block.ps1 teams_report`, then `run-block.ps1 teams_end` | Targeting colour and name of each (team 1 should read as friendly/allied, team 2 as hostile, each in its own team colour on the map?). Is the hostile one shown red? Does its hull stop at 50 % (the block sets a minimum)? | Colours you see (words), hull % of team 2 after shooting, anything attacking you |
| 0.6 | S13.1 | `run-block.ps1 ghost_spawn` (about 70 s). Two ships appear 1 km ahead (small one left, bigger one right). Target each, open the Map, wait the full 60 s | Name `[MP] ...` shown? colour (team 2)? visible on radar/map? do they move by themselves (they must not)? | yes/no for name, colour, radar, moves; the colour in words |
| 0.7 | S13.2 motion | `run-block.ps1 ghost_motion a`, wait until the on-screen message says it is done (about 100 s), then `ghost_motion b`, then `ghost_motion c`. Each runs the ghost on a circle at 100 / 300 / 600 m/s and on a fast line | Smoothness while it circles near you. (c adds an engine-velocity helper at 5 Hz.) Trails / engine glow | **Rate smoothness 1-5 for a, b and c** separately (also say if fast speeds look different). Pass target: a or c rated 4 or more |
| 0.8 | S13.2 collision | After 0.7 the ghost is parked. Fly **slowly** (under 30 m/s) into it | What happens: bounce? ghost pushed away? your hull damaged? nothing? | One sentence + hull % before/after |
| 0.9 | S13.3 | `run-block.ps1 ghost_xsector`. The S ghost moves into another sector for 20 s, then back. Open the **Map** and look for it in the other sector during that time | Is it visible there on the map (as a ghost/ship icon)? | yes/no, which sector |
| 0.10 | S13.10 pause | `run-block.ps1 pause_move`, then within 60 s open the **Esc menu** and keep it open for 20 s, look behind the menu, then **close it with Esc** (never click Save/Load while it runs) | Does the ghost keep moving behind the menu? | yes/no; any freeze or error after closing |
| 0.11 | S13.4 sample | `run-block.ps1 sample` (120 s), one manoeuvre group per run, run it **three times**: (a) cruise, boost, travel drive, turns; (b) a local highway (a ring-shaped speed highway inside a sector) and a **superhighway** (between sectors, as far as available) and a gate jump; (c) dock on a **pad**, undock, dock **inside**, undock, **stand up** and walk, sit down, turn SETA on and off | Nothing visible; the log is matched to your times | Clock time of every manoeuvre (to the second where you can) |
| 0.12 | S13.9 SETA | `run-block.ps1 seta` (120 s): turn SETA **on** (you need the SETA item; if you have none, say so). Wait 5 s. Then turn it **on** again after it was switched off. Also try the Lua path once: with SETA on, `run-block.ps1 seta_off` | Was SETA switched off by itself within about 1 s? A notification? | yes/no, time it took, did SETA come back on by itself? |
| 0.13 | S13.8 persistence | `run-block.ps1 persist_spawn` (a team ship appears next to you; note its name). Esc > Save Game > **slot 7**. Then **load slot 7**. Then `run-block.ps1 persist_check` and `run-block.ps1 md_table` | The ship is where you left it? still named? does not move on its own? | yes/no for each |
| 0.14 | S13.11 | `run-block.ps1 galaxy_dump` (a few seconds) | On-screen message "galaxy_dump: N sectors" | N; "file written" or "logged" (both are fine) |
| 0.15 | S13.12 chat | Make sure no Ventures account is needed. `run-block.ps1 chat`, then **open the chat window** with your Toggle Chat Window key: lines from **Alice** (orange) and **Bob** (default colour) should be there. Type `hello` and Enter. Type `/x4mpspike list` too. Later `run-block.ps1 chat off` | Shown at all? names in colour (Alice orange, Bob another colour)? your own `hello` appears in the window? | yes/no for each, the colours in words |
| 0.16 | cleanup | `run-block.ps1 cleanup` (removes the probe's spawned ships; the ship you sit in is refused by design) | the ghosts disappear | Anything left behind? |
| 0.17 (optional, 10 min) | S11 | session-2 `diplo1`, `diplo2` as in `docs\in-game-session-2.md` part E | as there | as there |

Between steps you may run `run-block.ps1 s13_status` (what is active) or `run-block.ps1 s13_stop` (abort the active native block).

### 0.E After the last step

1. Quit X4 normally. Run `powershell -ExecutionPolicy Bypass -File tools\session4\collect-logs.ps1 -Label s0`. It zips the game log, the probe logs, your probe settings (no password), and `galaxy-dump.json` (read from `Documents\Egosoft\X4\x4mp\galaxy-dump.json`, or rebuilt from the game log; a copy is kept in `out\session4\galaxy-dump.json` for the FakeNode in sittings 1-2). It prints the sector count: **it must say 140 or more**.
2. `powershell -ExecutionPolicy Bypass -File tools\session4\install-spike.ps1 -Restore` (kit out, product back and enabled).
3. Send Claude: the zip file name, your notes with clock times, your ratings, and screenshots of the colours (0.5, 0.6, 0.15) if easy.

### 0.F If something does not work

| Symptom | What to do |
|---|---|
| No on-screen message after `run-block.ps1` | Wait 10 s (the probe re-reads the file every few seconds). Check the X4 Extensions list: `x4native`, `x4mp_probe`, `x4mp_spike` enabled, Protected UI Mode OFF, and **`x4mp` (the product) not enabled**. Check `run-block.ps1` printed `spike_block = ...`. If still nothing, collect the logs and send them |
| "X4MP spike: unknown block" | Typo in the name; `run-block.ps1 list` shows the Lua blocks, the native ones are in 0.D |
| `REFUSED` in the probe log | Not on the scratch save (or not docked for `takeover_docked`). Load slot 7 (or dock first), then run the block again |
| `run-block.ps1` says it needs a scratch slot | `write-probe-config.ps1 -ScratchSlot save_007` first |
| Ghosts show the wrong colour or "ownerless" | You ran `ghost_spawn` before `teams_product`. Run `teams_product`, then `cleanup`, then `ghost_spawn` again |
| The ghost appears above/below instead of ahead | Tell Claude; the probe has a `pitch_sign` setting for it |
| A block seems to hang | `run-block.ps1 s13_stop`; only one native block runs at a time (starting another aborts the first) |
| X4 crashes or you get Game Over | Do not repeat it: quit, **collect the logs**, load slot 7 (never your real saves), write down the last step and the clock time |
| `collect-logs.ps1` says no `[X4MP-...]` lines | The launch option `-debug all -logfile x4mp_s4.log` is missing, or X4 was started with another log name (`-GameLogName <name>`) |
| Sector count below 140 | Send the log anyway; say which DLCs are enabled |
| `install-spike.ps1` says X4.exe not found / probe dll missing | Pass `-X4Dir "<folder with X4.exe>"`; run `mod\build.ps1 -Spikes` first |
| You want to start over | `run-block.ps1 cleanup`, load slot 7 (Steam Cloud may have restored an older one; save over it again) |

---

## Sitting 1: real X4 = client, FakeNode authority + wingmen (one PC)

**1.0 Start** (window 1): `powershell -ExecutionPolicy Bypass -File tools\session4\start-fake-authority.ps1 -SaveName save_004 -FreshDownload -Wingmen 2`
(`-WhatIf` shows the plan; `-HostStand x,y,z` moves where you appear). It prints the plan (galaxy file, `Wingmen   : 2 bots (Wing01..) ... around the player 'Tester'`, your DLCs), starts the server and
`fakenode swarm --with-authority ...`. Wait for `checkpoint stored` and two `[Wing0N] avatar net_id=` lines. The bots wait until a player named **`Tester`** is in game and then orbit it at 400 m.
Admin GUI: `http://127.0.0.1:47790` (password file `out\session4\admin-password.txt`, never printed).

**1.1 Join and takeover (criteria 3, 14).** Start X4 (start menu): **Multiplayer > Join a server**, address `127.0.0.1:47780`, name `Tester`, Connect. Status: download (a real one, no `CACHE HIT` in window 1), load, matching, Connected. After the load you stand in the cockpit of your save's ship; within seconds you are moved into **your own fighter** (an Argon Elite) in empty space; the host ship copy is gone and reappears as the ghost `[MP] Host`.
*Mod log* (`%LocalAppData%\X4MP\logs\x4mp.log`), in this order: `takeover: standing in ship ... requesting the avatar`, `takeover: avatar granted: net_id=`, `takeover: the avatar is not in the loaded save: spawned a local copy`, `takeover: teleported the player into ship`, `takeover: the guard confirmed (10 frames, ...)`, `takeover: removed the local copy`, `takeover: done in`, then `janitor: swept: 0 leftover`. Lines `remove_blocked_by_guard` are fine, a Game Over is not.
*Write down:* seconds from the end of the load to being in the fighter; whether you saw the HUD hint "Sit in the pilot seat to take over your ship" (then sit down and note it: it means the teleport was refused while standing); **what equipment the fighter has** (Info > ship: early-game parts or Mk2/Mk3? the client's local copy gets no loadout yet, so expect high-end parts; the authority's avatar gets the early-game loadout); quit and join again (**rejoin**) and check the **Last server** line and the pre-filled address and name (criterion 14).

**1.2 See the wingmen (criteria 2, 6).** Fly straight, turn, boost, travel drive. *Look for:* `[MP] Wing01`, `[MP] Wing02` (they orbit you) and `[MP] Host` (parked 300-600 m away), names and colours (team 1), on the map and radar; rate **smoothness 1-5**; do the ghosts **face their direction of travel** (nose forward; sideways, upside down or nose-down means the orientation signs in `GhostsApi::to_pos_rot` must flip: say which); the ship model; no ghost pops (a ghost vanishing and reappearing). Then jump a gate (the wingmen follow and appear in the new sector, no streak), take a local highway and, if near, a superhighway, dock on a pad, dock inside, undock, walk out of the cockpit if you can.
*Mod log:* `ghost spawned: net=... label='[MP] Wing01'` once per ghost (3 in total), every 5 s `[sync] player=Wing01 net=.. frames=.. err_p50/p95/max=.. m steady_p95=.. lat_p95=.. ms` and `[sync] ghosts tracked=3 visible=3 spawned=3 respawned=0 ...`.

**1.3 Reloads (criterion 7).** `/reloadui` twice. *Look for:* no duplicate wingmen, no leftover ships where the old ones were. *Mod log:* `ghosts: init (restored 3 ghost records and N strings from the stash ...)`, then `ghost adoption: records=3 adopted_by_id=.. adopted_by_idcode=.. lost=0`, and in the next `[sync] ghosts` line `spawned=0 ... adopted=3`. Then quit to the menu and join again: you are in a fighter again where you left it (no ghost of yourself anywhere); `janitor: swept: N` with N the number of old copies.

**1.4 Chat (criterion 10).** Toggle Chat Window: `hi all`, then `/t team only`, then `/w Wing01 psst` (the bots answer `echo: ...`; the whisper answer is for you only). *Look for:* do our lines show in the vanilla window outside Ventures, is the author name coloured (team colour), does your own line appear, does a toast show when the window is closed. With SirNukes enabled one of its `/` commands still works. *Mod log:* `chat: sent channel=all bytes=N` (no text).

**1.5 Relations (criterion 9, bot on team 2).** GUI **Teams & Factions**: **+ New team** (team 2), move `Wing02` to it with the member's **Move to...** menu; then click the cell team 1 / team 2 of the relation grid until it says **Hostile**, **Apply relations (1)**, then **Allied**, apply. *Look for:* `[MP] Wing02`'s targeting colour and its name colour change within 2 s each time (target it, look at the map). *Mod log:* `teams: apply seq=N reason=...`, `teams: MD report ... -> ok`. **M3-18:** right after the move `[MP] Wing02` itself (not only the relations) must change to the team-2 colour/faction within 2 s, without flicker or a second ship; FakeNode log: an `EntityChange` for its net id; client log: `ghost` re-own.

**1.6 SETA (criterion 12).** Turn SETA on if you have the item (if you have none, say so). It must go off within 1 s with the notification "SETA is disabled in multiplayer". *Mod log:* `selfship: SETA is active while connected: switch-off requested` then `selfship: SETA is off again after N ms`, or `selfship: SETA was stopped at the source (MD)`.

**1.7 Quicksave (criterion 8, client half).** Quicksave (a file is written). Quit, start X4 **single player**, load that quicksave (the mod loaded): `janitor: swept: N leftover '[MP] ' object(s) removed` with N = ghosts + old copies. Window 2: `tools\session4\savescan.ps1 -Save <the quicksave name> -Role Client` before the load lists them (exit 1); load it single player, save to a **new slot**, scan that: the list is empty (exit 0). Do not pass `-OwnAvatar` on a client: the takeover line's idcode is the *authority's* copy, the client's local copy gets its own idcode (sitting 1).

**1.8 Performance (criterion 11).** Window 1: Ctrl+C, then `start-fake-authority.ps1 -SaveName save_004 -FreshDownload -Wingmen 7`; join again, fly 10 minutes among them. *Look for:* GUI **Players > Tester**: "Mod main-thread cost (p95)" below 0.2 ms, "Realtime lane: UDP", "Ghosts shown 8"; write down your FPS with the 7 wingmen and 1 minute later after `Disconnect` at the same spot.

Quit X4, `collect-logs.ps1 -Label s1`, `sync-report.ps1`.

---

## Finding 4 experiments (M3-23): why does the client lose its map knowledge? (one PC, sitting-1 setup)

**The problem.** Sitting 1 (Finding 4): as a client the map shows only the radar bubble, explored areas are fog, the HUD says "To: Unknown Sector", stations carry "?". Single player with the mod and the authority role are fine. So something client-only (takeover, client janitor, ghosts, the client's download/load path) costs the player's knowledge. M3-23 adds a **knowledge probe** and four **switches** (all off by default) so four short runs narrow it down. Same setup as sitting 1: window 1 `tools\session4\start-fake-authority.ps1 -SaveName save_004 -FreshDownload -Wingmen 2`, join as `Tester`.

**The probe.** One line in the mod log (`%LocalAppData%\X4MP\logs\x4mp.log`; also forwarded to the server log as `[knowledge]`):

`knowledge: sectors_known=N/M stations_known=x/y gates_known=u/v clusters_known=a/b samples=[01_001=1,07_001=0,14_001=-] at='<stage>' game_age=123.4s`

N/M = sectors known to the player / all sectors of the galaxy (same for stations, gates, clusters). `samples`: three named sectors (`01_001` Grand Exchange I, `07_001`, `14_001`): 1 known, 0 unknown, `-` not found. `game_age` is the game clock at the moment of the count (the answer comes back through MD a frame later, so use it to order lines). It is written at: `universe ready` (before anything else of ours runs), `takeover: avatar spawned` (or `avatar bound from the save`), `takeover: teleported`, `takeover: guard confirmed`, `takeover: original removed`, `after janitor sweep`, `after first ghost spawn`, and whenever you type **`/x4mp knowledge`** in the chat window (while connected). The counts come from the game itself (MD `find_sector/find_station/find_gate` with `known="true"`, `.isknown`).

**Switches** (X4 closed!). Edit `%LocalAppData%\X4MP\x4mp.json` (M3-24: per PC, no longer in Documents; in portable mode it is `x4mp.json` in the extension folder; create it if missing; keep the other keys, e.g. `last_address`; a pre-M3-24 `Documents\Egosoft\X4\x4mp\x4mp.json` is copied there once at the first start). Add a `"diag"` object:

```json
{ "diag": { "takeover_keep_original": true } }
```

Keys (true/false, default false): `takeover_keep_original` (the takeover runs but the host ship copy is never removed), `takeover_off` (no takeover at all: you stay in the save's ship, no avatar, nothing removed; ghosts are shown, your state is not sent), `ghosts_off` (no ghosts are spawned), `janitor_off` (the load-time janitor sweep removes nothing). The log says `diag.<key>` as a warning when one is active (`takeover_keep_original: the host ship copy ... is kept`, `takeover_off: no takeover`, `ghosts: diag.ghosts_off is set`, `janitor: diag.janitor_off`). **Reset afterwards:** delete the `"diag"` object (or set every key to false) before the next normal session.

**Each run:** window 1 as above (`-FreshDownload` only for run 0), join as `Tester`, wait until the log shows `janitor:` (or the `takeover_off` line), then look at the **galaxy map** (explored sectors coloured or fog?), the **HUD target line** ("To: ..." sector name or "Unknown Sector") of a gate, and **stations** (name or "?"), standing still for 30 s. Then type `/x4mp knowledge`. Quit X4, `collect-logs.ps1 -Label f4r<N>`. Send the zip names and, for each run, **what the map and the "?" looked like** plus the `knowledge:` lines (`findstr knowledge Documents\Egosoft\X4\x4mp\logs\x4mp.log`).

| Run | Keys | What it tells |
|---|---|---|
| **0** | none | Baseline. Read the `knowledge:` lines in order: if `universe ready` already shows few sectors known, the loss is in the **load path** (the downloaded save, nothing of ours has run yet). If it drops between two later lines, the stage before the drop is the culprit (avatar spawned / teleported / guard / original removed / janitor / ghost). |
| **1** | `takeover_keep_original` | Takeover runs, the save's original ship stays. Knowledge fine now = removing the original ship (it carries the player's knowledge) is the cause. |
| **2** | `takeover_off` | No takeover: you stay in the save's ship. Knowledge fine = something in the takeover (the spawn, `SetComponentOwner(player)`, the teleport) is the cause; still lost = the load path or ghosts/janitor. |
| **3** | `ghosts_off` + `janitor_off` | Neither ghosts nor sweep. Knowledge fine = ghosts or janitor; still lost = the takeover or the load path. |

If every run loses it from `universe ready` on, tell Claude: the next step is comparing the loaded save with the original (the client loads `x4mp_<hash>`, a downloaded copy). If a run is fine, send which one; that run is the lead.

---

## M3-28 map fog experiment (Finding 18: the authority's map flips to fog; one PC, sitting-2 setup)

**The problem.** Sitting 3 (Finding 18): the authority's map flips every ~10-17 s between the normal explored view and "the whole sector black except one radar bubble", and in the fog state the bubble sits around ANOTHER ship (probably a remote player's avatar), as if the engine took a team ship for the player's own. Analysis and ranked hypotheses: [spikes/finding-4-map-fog-analysis.md](spikes/finding-4-map-fog-analysis.md). M3-28 adds five **switches** (all off by default) and a **live-view watch** so one operator can find the cause in about 1.5 hours. Setup is the sitting 2 one: real X4 = **authority**, FakeNode wingmen: `powershell -ExecutionPolicy Bypass -File tools\session4\start-fake-clients.ps1 -SaveName save_004 -Wingmen 2`, host as `Tester` (section 2.1). The GUI is `http://127.0.0.1:47790`.

**The watch.** Type **`/x4mp knowledge watch`** in the chat window (again to stop; `/x4mp knowledge watch off` also stops; it switches itself off after 60 min). Every 2 s the mod log (`%LocalAppData%\X4MP\logs\x4mp.log`, also the server log as `[knowledge]`) gets one header line and one line per team ship **whose state changed** (all of them every 20 s):

```
knowledge-watch: age=456.7s psector=cluster_22_sector001 pship=ABC-123 undisc2km=none ships=2/2
knowledge-watch:   DEF-456 own=t1 rel=1.0 radar=1 live=0 gravidar=0 active=0 known=1 sec=cluster_22_sector001
```

`psector` / `pship` = your sector and ship (`-` = none, e.g. on the highway); `undisc2km` = the closest undiscovered position within 2 km of your ship (`none` = the area around you counts as discovered; `x:y:z` = a position; `-` = not asked); `ships=shown/total` = team ships listed (max 12, your sector first); per ship: `own` team faction, `rel` relation to you, `radar` isradarvisible, `live` isinliveview, `gravidar` isgravidarplayeraccessible, `active` isactive, `known` isknown, `sec` its sector. `age` is the game clock (the log line's own time is the wall clock). **A flip shows as a changed ship line (and/or `undisc2km` changing) at the time the map flips.** Note the local clock time of every flip.

**Switches** (X4 closed!). Edit `%LocalAppData%\X4MP\x4mp.json` (keep the other keys, e.g. `last_address`) and add ONE key to a `"diag"` object, e.g. `{ "diag": { "avatars_inert_once": true } }`. The log shows `diag.<key> is set` as a warning when active. All keys are true/false, default false.

| Key | What it changes | Hypothesis | If the flip stops = |
|---|---|---|---|
| `team_self_relation_100` | **M3-31: +0.99 is now the default** for you <-> your own team (the M3-28 experiment switch `team_self_relation_099` was removed); this switch writes the OLD +1.0 again (the read-back check uses the written value) | H1 | +1.0 is the engine's `self` range: team ships were treated as yours |
| `team_move_respawn` | a team move **despawns the avatar and spawns a fresh one** under the new team at the same pose (same net id; clients see a refreshing spawn) instead of `SetComponentOwner` | H2 | the native re-own leaves stale state |
| `avatars_inert_once` | `ActivateObject(false)` on avatars and ghosts only at spawn / re-own / load (not every 5 s) | H3 | the periodic inert write toggles the avatar's radar |
| `dress_no_radar_no_known` | the avatar / ghost dress skips forced radar visibility and `set_known` | H4 | the forced-visible, known avatar is drawn as live view |
| `no_set_faction_known` | the team apply skips `set_faction_known` | (side path) | the faction-known flag matters |

**Steps.** Window 1: start-fake-clients as above, host as `Tester`, wait for `Starting 2 wingman bot(s)`. Run **step 0 first (no switch)**; then repeat steps 1-5 one switch at a time, each with X4 closed while editing the file (change only that one key). Each run is the same 6 actions:

- **A.** Start X4 and host (same name, it loads the newest checkpoint). Wait until both bots appear (`[MP] Wing01`, `Wing02`).
- **B.** Fly (gates or highway) to a sector that is **not the start sector**; the bots follow. Wait until they are next to you.
- **C.** Open the **map** (on that sector). Type `/x4mp knowledge watch`. Watch the map for **90 s** and note the local time of every flip (or screen-record).
- **D.** GUI **Players**: move **Wing01 to team 2**. Back in X4 watch the map **60 s**, note flips.
- **E.** GUI **Players**: move Wing01 **back to team 1**. Watch **60 s**, note flips.
- **F.** `/x4mp knowledge watch` (stops it), quit X4, `powershell -ExecutionPolicy Bypass -File tools\session4\collect-logs.ps1 -Label f18-<run>` (`f18-0`, `f18-1` ...).

| Step | Switch | Stop at the first run where the flips are gone in B-E |
|---|---|---|
| 0 | none (reproduce; the watch must show the changing ship line when the map flips) | if it does not flip at all here, tell Claude (it may need the real second player) |
| 1 | (done: +0.99 is the default since M3-31; `team_self_relation_100` brings back +1.0 for a comparison run) | |
| 2 | `avatars_inert_once` | |
| 3 | `team_move_respawn` (only D and E differ: look at whether the flips start after the first move) | |
| 4 | `dress_no_radar_no_known` | |
| 5 | `no_set_faction_known` | |

If one switch stops the flips, send which one (that is the cause; Claude then makes it the default and removes the others). If none does, send all zips: the watch lines still show which flag changes at the flip times. Also grep the game log (`x4mp_s4.log`) for `invalid frame ID`: the HUD fix of this task should make it 0.

**Reset.** Delete the `"diag"` object from `x4mp.json` (or set every key to false) before the next normal session. Nothing else is changed by the experiment (no save format, no server setting).

**Send:** the zips, and for every run the list of local flip times per phase (B, C-E) plus where the bubble was centred in the fog state (on you, on a bot, on nothing).

## M3-34 check (Findings 22 and 23: re-host ghost, map icon bouncing in fast flight; two PCs: Alice = authority, Bob = client)

What changed: after a re-host Bob's ghost of Alice no longer starts at the sector origin and no longer carries a fake "33 s old" time; the interpolator no longer parks a ghost 14 km off after a pose-less start; the velocity hint is zero above 1000 m/s; a hold zeroes the velocity at once; an **engine guard** reads our ghosts / avatars back from the game (pose, sector, highway context) every 200 ms and puts them back when the engine moved them. Build with M3-34 on both PCs, keep both windows' FPS in mind (an unfocused X4 runs at ~10 fps: numbers from it are void).

1. **Fast in-sector travel, both directions (Finding 23).** Bob opens the **map** on Alice's sector (same sector first, then another). Alice flies in-sector with travel drive for ~20 s (toward a highway, as in the run). **Expected on Bob:** one icon moving along her path, no jumping back and forth. Swap: Bob travels, Alice watches the map. Both logs: grep `engine guard`. `[sync] engine guard: ghosts moved by the game=N ... in a highway context=M` on the viewer, `avatars: engine guard:` / `engine_moved=` on Alice. **Send the numbers:** 0 hits and the icon still jumps = the map extrapolates by itself (then run step 3a); hits with `highway context YES` = the engine captures our objects into highways (the guard now puts them back, tell me whether the icon is calm).
2. **Re-host with Bob online (Finding 22).** Alice quits to the menu and re-hosts the same session with Bob connected; Alice stands still 2 minutes. **Expected on Bob:** `[MP] Alice` appears once, at her real spot (no flash at the sector origin: his log has no `pos=(0,0,0)` after the re-host and the first `[sync]` has `snaps=0`), stays there without alternating; `newest_age_ms` in `[sync]` stays at a few seconds (a standing ship is replicated about once per 5 s, so 2-4 s and a `lat_p95` around 4.4 s are normal) instead of the 34 -> 47 s sawtooth; a steadily growing age is the fault (K6). Check both ways: map and 3D view in the same sector.
2b. **Hard brake (F23c, session 2026-10-28).** The ship's owner flies at travel speed in-sector and brakes hard (Backspace) to a stop; the viewer watches the **map** icon the whole time. **Expected:** the icon slows down with the ship and stops, no random jumps while braking (the velocity hint is now zeroed while the ghost decelerates faster than `hint_max_decel_mps2`, 30 m/s2; a gentle slow-down keeps its hint). Repeat a gentle slow-down (release the throttle, no brake): also calm. If the hard brake still jumps, send the log and try `hints_off` (step 3a) once more for comparison.
3. **Diag switches (only if step 1 still shows the bounce).** In `x4mp.json` on the PC whose view bounces (both PCs for the avatar side), restart X4, repeat step 1: (a) `{"diag":{"hints_off":true}}` = no velocity hint at all (target info shows 0 m/s; if the icon is calm now, the hint was the cause); (b) `{"diag":{"hints_all_speeds":true}}` = the OLD hint at any speed (the icon should bounce again: proves the cap is what fixed it); (c) `{"diag":{"engine_guard_off":true}}` = no read-back (isolates the guard). Flat spellings work too (`"diag.hints_off": true`). One switch per run; remove the `diag` object afterwards.
4. **Highway regression.** Bob rides a **local highway** with Alice parked near its entry: Alice's log has no `repaired the parked avatar ... 286` line (or, if the engine still carries it, an `avatars: engine guard` line within 0.3 s and the avatar is back at the entry).

4b. **Local highway: the map icon follows (F21b).** Same ride as step 4, Alice watching the **map** on Bob's sector. **Expected:** Bob's icon moves along the highway with him the whole ride (no freeze at the entry, no jump at the exit); the 3D ghost is as before. Bob's log: `selfship: highway context on (sector N, superhighway signalled: false)` and then his tx stays at the normal ~2 kB/s (it used to fall to ~280 B/s: the 1 Hz hidden stream); Alice's `avatars: [drive]` line: `states_in` keeps about 20 per second and `set_pose` keeps rising during the ride. Look at `engine guard` lines on Alice during the ride: a few `highway context YES` hits that put the avatar back are acceptable, but a repeating hit every frame or an avatar that ends up far from the highway is a finding (the avatar is now driven along the highway at highway speed, which the old hold avoided). **A superhighway ride must still hide the ship** (step 4 of the M3-33 check): icon frozen at the entry, no marker in the middle, reappears at the exit.

Send: both log zips, the time of each fast flight and of the re-host, whether the icon bounced (which map, which direction), every `engine guard` line, and the `[sync]` window after the re-host.

---

## M3-33 check (Finding 21, markers around a superhighway; two PCs: Alice = authority, Bob = client)

What changed: **M3-32's speed threshold is gone** (many ships, especially with mods, exceed 3.5 km/s in ordinary travel; speed is never a stand-in for "on a superhighway"). Instead (1) player ships replicate at the full rate everywhere (no 2 Hz floor in far sectors), (2) the ghost's display delay now covers the stream's own sample interval (a slow stream is interpolated, not extrapolated), (3) the game's own superhighway events (MD: `event_player_entered_gate` on a superhighway entry gate, `event_object_changed_zone` into a superhighway zone, `event_object_changed_sector` with a null sector) make the sender flag `Hidden + InHighway` at once; the exit event / the exit sector clears it. Which signal fires, and when, is what this run must show.

1. Both PCs: install the build, same setup as the M3-31 check. Bob opens the **map** on the sector Alice will leave.
2. Alice rides the superhighway from the two-PC run, exits, flies 30 s. **Expected on Bob:** the `[MP] Alice` marker flies the real approach smoothly (no flashing between spots), is hidden once the ride starts, and shows again once at the exit sector. In Bob's `[sync]` windows after the exit: no `err_p95` of hundreds of metres (was `868 m`, max `1221 m`, `extrap=101`), `lat_p95` low in the same-sector windows.
3. **Alice's log (the point of this check):** grep `superhighway` and `highway context` and `not in the sector map` in `x4mp.log`. Expected lines, in this order if a signal is earlier than the old one: `selfship: superhighway entry signalled by <gate|zone|sector> at sector N`, then `selfship: superhighway entry also signalled by ... (+X ms after the first)` for the others, `selfship: highway context on (...)`, `selfship: no state is sent: the ship's sector is not in the sector map`, `selfship: superhighway exit signalled by exit ...`, `selfship: teleport state, sector M`. Send which source came first and how many ms before the "not in the sector map" line (wall clock). If `gate` never appears, the event does not fire for superhighway gates (fine: `zone` / `sector` are the fallbacks); if all three come at the same time as "not in the sector map", the game gives no earlier signal and the smoothness comes from the full rate + delay change alone.
4. Swap: Bob rides it. **Expected on Alice:** Bob's avatar stays at the entry, then moves once to the exit sector; no marker flashing; Alice's log has no `PlayerState of player N is not stamped with the server clock` line; if her game hitches, no warning and no jump.
5. Regression (must NOT hide the ghost): a fast ship, boost, travel drive in open space (the fastest ship you have, ideally a modded one above 3.5 km/s) is never hidden on the other PC; a gate jump (the ghost shows ~3 s after the jump); a **local** highway (hidden while in it, shown after, as before). Bob's `selfship:` lines show no `superhighway entry signalled` outside a superhighway.

Send: both log zips, the time of each ride, whether the marker flashed (and where), and the signal lines from step 3.

---

## M3-31 check (Finding 18, superhighway exit; two PCs: Alice = authority, Bob = client)

What changed (build with M3-31): the authority's avatar of a player in a superhighway no longer drifts or jumps back (no stale velocity hint, the pose is held, one move to the exit sector); the client says "hidden" once when its sector leaves the sector map; the player <-> own-team relation is **+0.99** (no longer the engine's `self` +1.0). Use the same setup as the two-PC run (Alice hosts, Bob joins over the VPN, Bob takes over his avatar).

1. Alice opens her **map** on the sector Bob will leave and types `/x4mp knowledge watch`.
2. Bob rides the **same superhighway** that triggered it (the one in the two-PC run), exits, flies 30 s.
3. Alice watches the map during and 60 s after the exit. **Expected:** no flip between the explored view and the black-with-one-bubble view; in the watch lines Bob's avatar (`TLH-...`) shows `sec=` changing **once** (old sector -> exit sector), never back and forth; `live=0`; no flashing of Bob's position on four spots.
4. Colours / relations still right: Bob's avatar is the team colour (green/ally) for Alice, `rel=0.99` in the watch line (was `rel=1`), the faction/ship list shows the team as friendly; an other-team avatar is still hostile/neutral per the GUI.
5. Alice's log: `avatars:` lines without `repaired the parked avatar` during the ride; Bob's log: `selfship: no state is sent: the ship's sector is not in the sector map` once at the highway entry, `selfship: teleport state, sector N` once at the exit.

Send: both log zips, the watch lines from 20 s before the entry to 60 s after the exit, and whether the map flipped (time).

---

## M3-30 check: the client's own ship records explored space (Finding 4; two PCs)

**What changed.** The old takeover re-owned the avatar copy of the save to the player natively (`SetComponentOwner`) and teleported the player into it; on that ship the map left no revealed trail (while the save's original ship did, `diag.takeover_off`). The default is now: the client's ship is **created by MD** (`create_ship`, `owner="faction.player"`, the engine's own path for a player ship, as the vanilla gamestarts do) at the avatar's pose (the team copy of the save, if any, only gives the pose and is removed after the guard), then the usual teleport / guard / removal of the host copy. Three modes, set in `%LocalAppData%\X4MP\x4mp.json` under `"diag"`:

| Mode | Switch | What the client flies |
|---|---|---|
| default | none | a new MD-created, player-owned ship of the avatar's macro |
| keep own ship | `"takeover_keep_own_ship": true` | the save's own player ship (the authority player's ship copy), bound to the avatar's net id; no teleport. An engine test: it is known to leave a trail but it is Alice's ship macro / pose |
| old | `"takeover_mode_reown": true` | the exact pre-M3-30 flow (native spawn or native re-own of the save's copy) |

1. Install the build on both PCs, start the server, Alice = authority, Bob joins (fresh download, no `diag` keys).
2. Mod log on Bob: `takeover: asked MD to create the player's ship`, `... spawned a local copy through MD create_ship (player-owned), ship N`, `teleported the player into ship`, `the guard confirmed`, `done`. Game log (`x4mp_s4.log`): `[X4MP] avatars: created the player ship ... isplayerowned=1`. If it says `isplayerowned=0` or there is no created line, send the logs.
3. Type `/x4mp knowledge watch` on Bob. The header shows `pship=<idcode>/<owner>/po<0|1>`: expect `/player/po1`. Fly 30 s into unexplored space. **Does the map show a revealed trail behind the ship?** `undisc2km=` should go from a position to `none` as the area is discovered.
4. If NO trail: close X4, set `"diag": {"takeover_keep_own_ship": true}`, rejoin, repeat step 3 and report which mode leaves a trail (and the `pship=` and `undisc2km` series of both).
5. `/reloadui` on Bob, then leave and rejoin: still exactly one ship for Bob on Alice's side (one avatar `[MP] Bob`), one player-owned ship on Bob's PC, no leftover team copy.
6. After the takeover `/x4mp knowledge` counts (known sectors) are unchanged.

Known limits: the created ship has the avatar's macro and the server's starter loadout (the early-game basic one), not the loadout of an avatar copy found in the save (a returning player's upgrades are not carried over); it keeps the macro's default name.

---

## F1 main-menu leave check (ADR-052, Finding 1; one PC, sitting-1 setup or two PCs)

What changed: exiting X4 to the **main menu** now counts as LEAVING the session. About 30 s after the start menu is up (and no game has loaded) the mod sends the normal leave (`Disconnect ClientQuit`, the same as the Multiplayer screen's **Disconnect**): the server parks your ship/avatar like any leave, the GUI **Players** list shows you as not in game, and loading back in is a normal rejoin. A `/reloadui` or a save LOAD inside the session must NOT leave. Build with F1 on every PC. The mod log is `%LocalAppData%\X4MP\logs\x4mp.log`.

1. **Menu exit leaves (client, then authority).** Join as in 1.1 and stand in the game for a minute. Esc > **Exit to main menu** (not "quit game"). Write down the clock time. In the mod log look for, in this order: `extension shutdown: session unloaded for a resume`, then `resuming the session after an extension reload (stage ingame`, then `main menu: the start menu is up while the session is waiting for its universe (stage ...); leaving in 30000 ms unless a game loads`, then **30 s later** `main menu: the player exited to the main menu; leaving the session (F1)` and `leaving the session (main menu)`. **Expected:** the GUI **Players** row for you turns offline/not in game within a second of that line; on a second PC (or with the wingmen) `[MP] Tester` stays where you parked, no despawn and no flicker; the start-menu **Multiplayer** screen says disconnected afterwards (it may still say Connected for the first 30 s: that is the delay). Repeat once as the authority (sitting 2 / Alice): the session phase in the GUI goes to **AuthorityLost** with the grace countdown (NOT Stopping or Ended at once; the grace is the existing `AuthorityGraceSeconds`).
1b. **Disconnect then Join does not cancel itself (F1b).** After step 1's `main menu: the start menu is up ...` line (inside the 30 s), press **Disconnect** in the Multiplayer screen, wait a minute, then **Join** again. **Expected:** `joining ... (roles N, fresh)` is NOT followed by `main menu: the player exited to the main menu; leaving the session (F1)`; the first Join click works.
1c. **Authority rejoins fresh from the main menu (F1c).** As Alice (authority) exit to the main menu, **Disconnect** (or wait for the F1 leave), then Join again from the start menu as authority. **Expected:** the server log has `the authority is sent the session's start save` (or the checkpoint's save), the game shows the save download / load, and it ends in the session without restarting X4. The mod's `ClientHello` carries no loaded save from the start menu.
1d. **No world clock from the main menu (F1d).** As Alice (authority, in a session) exit X4 to the main menu (or reload the extension while the start menu is up), keep Bob in game. **Expected:** Alice's mod log has NO `world clock: keepalive WorldUpdate ... started (game_time 2.x)` while the start menu is up; the line appears again only after Alice's universe is ready (load a save). Bob's `[sync]` window for Alice's ghost shows no negative `newest_age_ms`. The server may log `the authority's game time went back` (at most every 30 s) after a real in-place load; that is expected then.
1e. **No denied ManifestReport after a load (F25).** As a client in a session do the fast-return Load (Esc > Exit to main menu, then Load within 10 s) and an in-session Esc > Load Game. **Expected:** the mod log has `universe ready: the server keeps this node InGame ... no ManifestReport (F25)` and the server log has NO `policy violation "ManifestReport"`. An ordinary join must still log `manifest report counts only`.
2. **Rejoin is normal.** From the start menu **Multiplayer > Join a server** again (same name). **Expected:** a normal join (save check, load, takeover), your fighter is yours again, no second `[MP]` ship of you, the old parked avatar is reused (M3 rejoin behaviour). Log: a fresh `Welcome ... resumed=false`.
3. **Fast return does not leave.** Esc > Exit to main menu, and within 10 s **Load** the same session save from the start menu (or any save). **Expected:** NO `leaving the session (F1)` line; `main menu: no longer the start menu` or the load takes over as a save load (`reload resume: new universe (save load` / `same universe`). If it DOES leave, that is a finding: send the log (it means the Lua state reports the start menu for the whole load, which the 30 s delay was meant to outlast; the delay is `menu_leave_confirm_ms` in `x4mp.json`, 1000..120000).
4. **`/reloadui` and an in-session save load never leave.** `/reloadui` twice: no `main menu:` line at all. Esc > **Load Game** (a save from inside the running session, not via the main menu): the loading screen takes 20-60 s; **Expected:** no `leaving the session (F1)` line, the log shows `reload: game loaded after N frame(s), a load in progress` and the usual `reload resume: new universe (save load`.
5. **What the game alone can confirm (please note):** whether `ui_ready` of the new Lua state really says `startmenu` true at the main menu (the line `main menu: the start menu is up ...` appears only then) and false during the in-session load of step 4. If step 1 shows no `main menu:` line at all, send the log: the detection did not fire.

Send: the mod log of every step, the clock time of each action, the GUI Players screenshot after step 1, and whether the avatar stayed.

---

## F24 save on planned leave (ADR-054; two PCs: Alice = authority, Bob = client, or one PC + a FakeNode client)

What changed: when the **authority** leaves on purpose with its game running, the server takes a fresh checkpoint first and the leave happens once it is stored (up to 60 s, `leave_save_timeout_ms` in `x4mp.json`, 5000..300000). Planned leaves: the Multiplayer screen's **Disconnect**, and Esc > **Exit to main menu** / **Quit** (the mod holds the two Esc entries back until the checkpoint is stored). A crash, a closed X4 window (Alt+F4) or the 30 s F1 leave after an exit to the main menu take NO checkpoint. Build with F24 on the server and on Alice's PC. Mod log `%LocalAppData%\X4MP\logs\x4mp.log`, server log in the console / GUI.

1. **Disconnect takes a checkpoint.** Alice hosts, Bob joins, both play 2 to 3 minutes **without** pressing Request save (note the clock time of the last checkpoint in the GUI Sessions page). Alice opens the Multiplayer screen (`/x4mp`) and presses **Disconnect** once. **Expected:** an on-screen notice "Saving the universe before leaving. Press Disconnect again to leave at once."; Alice's log `planned leave: asking the server for a checkpoint first (kind 0, up to 60000 ms)`, then the usual authority save lines, `planned leave: the server answered saved=true`, `planned leave: leaving now (the checkpoint is stored; kind 0)`, `leaving the session (disconnect)`. Server log: `save request N (Leave) sent as slot`, `checkpoint ... is now the current save`, `leave checkpoint answered saved=True`, then `left: "ClientQuit"`. GUI: a new checkpoint stamped at the leave, reason Leave. **Send:** how many seconds it took from the click to the disconnect (target: well under 30 s for a 30 MB save).
2. **Re-host keeps the play.** Alice joins again as the authority. **Expected:** the world is the one from step 1 (no loss of the 2 to 3 minutes).
3. **Second press leaves at once.** Repeat 1, but press **Disconnect** again while the notice is up. **Expected:** `planned leave: leaving now (pressed again; kind 0)` within a second, the session is left, the checkpoint (if it was running) may still land on the server or be dropped (both fine).
4. **Esc > Exit to main menu.** Alice (authority, in game) Esc > **Exit to main menu**, confirm. **Expected:** the notice appears over the game (the menu has closed), the log shows `leave requested by the game menu (exit to the main menu)` and the same checkpoint lines, then the main menu appears (the held call runs after the checkpoint). The session then follows the F1 path (the leave 30 s later, `main menu: ...`). **Send:** the seconds between confirming the question and the main menu.
5. **Esc > Quit.** Same with **Quit** (X4 closes). **Expected:** checkpoint lines, then `leaving the session (disconnect)` and X4 closes; the server shows the authority left (`ClientQuit`), not a lost socket.
6. **Timeout and unplanned leaves.** (a) With `leave_save_timeout_ms` set to 5000 (restart X4): Disconnect while the game is paused or the save is slow: `planned leave: leaving now (timed out waiting for the checkpoint ...)` after 5 s and the leave happens anyway. (b) Alt+F4 in game: NO `planned leave:` line, server `SocketLost`, grace starts. (c) A client (Bob) pressing Disconnect or Exit leaves at once, no `planned leave:` line.
7. **What the game alone can confirm (please note):** (a) whether the checkpoint completes while the Multiplayer screen is open (if the screen pauses the game, MD cannot collect and the save never starts: step 1 then ends with the timeout line after 60 s; tell me and I move the wait to the screen close), (b) that Esc > Exit / Quit really call the globals `QuitModule` / `QuitGame` (the log line `leave requested by the game menu` appears) and the notice is visible over the game, (c) that the held Quit really quits afterwards.

8. **Held Esc leave when the session ends meanwhile (review 2026-10-28).** Alice: Esc > **Exit to main menu** while the checkpoint is being taken, and at once stop the session in the GUI (or kill the server). **Expected:** the mod log shows `planned leave: the session ended (...), releasing the held menu action` and the game goes to the main menu; Esc > Exit never does nothing. Also: a manual F5 save by Alice during the wait must not end the wait early (the leave is answered by its own checkpoint, server log `leave checkpoint answered`).

Send: both mod logs and the server log of steps 1, 4 and 5, the clock time of each click, the seconds to disconnect, and whether the re-host loaded the leave checkpoint.

---

## 634655 smoke test (backlog E20: X4 hotfix build, self-built X4Native; two PCs: Alice = authority, Bob = client)

> **Status (2026-12-07): PASSED** on two PCs, no privacy notice shown. New findings F33 (wrong ship type after a re-host) and
> F34 (engine guard, round distances): [results](spikes/session-4-2026-12-07-results.md).

**F33b re-test (after the F33b fix is in the build; add to the re-host step of this test):** make the galaxy gain a faction before the re-host (for example let a sector change owner, or start the second session with a different set of owners than the first), then re-host: Alice leaves with the planned leave, Bob takes over the same session as the authority. Check on Bob (new authority) and on Alice (client): sector owner names on the map are right, the host ship ghost has the right type, and the server log shows no string-table conflict (`Conflicts` stays 0). The mod log of the new authority should show `authority: the server's string table was merged` right after the join, before its first checkpoint.

What changed: X4 9.00 hotfix build 634655 replaced 611726 on both PCs. The mod now pins `900-634655` and ships an X4Native
we built from the upstream 634655 commit (no official release yet). Nothing else in the mod changed, so this only checks
that the new base loads and a normal session still works. About 20 minutes.

1. **Both PCs:** `mod\build.ps1`, then `tools\session4\install.ps1` (Bob: a fresh `make-client-kit.ps1` zip from Alice).
   This replaces the old X4Native in `extensions\x4native`. Settings > Extensions: Protected UI Mode OFF, x4native and
   X4 Multiplayer on.
2. **Start X4 on each PC.** If a **privacy-policy notice** shows in the start menu, click OK (Escape does not close it; it
   comes once per profile). **Expected** in the mod log: the hello line says `game build pin 900-634655`, there is **no**
   `REFUSING TO START`, and the selftest row `build.supported` reads `900-634655 pin 900-634655`. Anything else: stop and
   send the log.
3. **Session:** Alice `tools\session4\start-server-lan.ps1 -SaveName save_004` and hosts; Bob joins `<Alice>:47780`.
   **Expected:** Bob loads the save, both see each other's `[MP]` ghost, each other's ship moves smoothly in flight and on
   the map for 2-3 minutes, chat works both ways.
4. **Save path:** Alice presses **Disconnect** (planned leave, waits for the checkpoint) and re-hosts. **Expected:** the
   checkpoint is stored (`checkpoint stored` in the server window) and Bob's avatar is back without Bob reconnecting.
5. **Quit X4 on both PCs, then** `tools\session4\collect-logs.ps1 -Label e20` on each and `sync-report.ps1`.

Send: both zips (they include the x4native logs), the server log, anything odd with the clock time. One extra note:
whether the privacy notice appeared and on which PC.

---

## F28 + F32 re-check (session 4 internet run; two PCs: Alice = authority, Bob = client)

What changed (F28): a client that leaves (Disconnect) and joins again FRESH sees its own parked avatar replicated to it. The takeover used to take that parked avatar for the authority's answer and never asked, so the authority did not put the avatar online again (every PlayerState counted as `unknown_net_id`, the avatar stayed frozen and a re-host dropped it). Now the client asks (`takeover: avatar granted`, a PlayerShip request goes out), the server also asks the authority on the client's behalf when a PlayerState names the player's own parked avatar (`relay: player N names its parked avatar ...`), and the authority's checkpoint ledger entry is made when the upload starts (`authority: the checkpoint joined the avatar ledger as its upload starts`), so a re-host that loads the checkpoint of a planned leave keeps the avatar records. What changed (F32): one shared velocity-hint gate (`core/ghost/hint_gate.h`) for ghosts and avatars: no non-zero hint until 0.6 s of calm, valid rendered speed after any sector change, spawn, show, snap or hold; the last hint is zeroed in the very frame of the jump; the engine-guard log lines now say the last non-zero hint and the gate state.

1. **Client rejoin keeps its avatar driven (F28).** Alice hosts, Bob joins and flies a minute. Bob presses **Disconnect** (Multiplayer screen), waits 15 s, joins again (fresh). **Expected:** Bob's log shows `takeover: avatar granted: net_id=<the old id>` and the avatar takeover finishes; Alice's log has `avatars: PlayerShip from player <Bob>: avatar net_id=<old> exists ... answering with the same ship`; in Alice's `avatars: [drive]` line `unknown_net_id` stays flat and `set_pose` rises while Bob flies; Bob's avatar moves on Alice's map.
2. **Authority re-host keeps it (F28).** Alice presses **Disconnect** (planned leave, wait for the checkpoint), starts X4 again and re-hosts from the leave checkpoint. **Expected:** Alice's log has `avatars: loading a checkpoint of the ledger: 1 of 1 avatar record(s) kept` (not `a save that is no checkpoint of the ledger`), `avatars: rebound player <Bob>`, the janitor sweep says `avatars 1` (not `swept: 1 leftover`), and Bob's avatar is visible and moves on Alice's map, with Bob NOT reconnecting. Repeat once with Alice leaving by **Esc > Quit** while Bob stays connected.
3. **Re-host from a save that has no avatar (F28).** Alice loads a plain start save as the authority while Bob stays connected and flying. **Expected:** `relay: player <Bob> lost its avatar to a world rollback` in the server log and a fresh avatar for Bob (`avatars: PlayerShip from player <Bob>: provisioning a new avatar`), no `unknown_net_id` growth after it.
4. **Superhighway ring, sector changes (F32).** Bob flies the superhighway ring around a few sectors (4 or 5 sector changes), Alice watching Bob's avatar on the **map** and in the sector; then the same with Alice flying and Bob watching Alice's ghost. **Expected:** no icon flicker in 3 places, no `engine guard` bursts: `engine_moved` in the `[drive]` / `[sync]` lines does not jump by 20+ at a sector change. If a guard line still appears, send it: it now ends with `last non-zero hint N m/s M ms ago` and `hint gate calm S s`, which tells whether a hint was involved (a hint 0 ms to a few hundred ms before the move with calm 0.00 = the gate failed; no recent hint = the engine moved the object without one, e.g. a highway capture by the placement itself).
5. **What the game alone can confirm (please note):** (a) F28 steps 1 and 2 on the real game; (b) whether the F32 bursts are gone or only shorter, and the new guard-line fields when one remains.

Send: both mod logs, the server log, the clock time of each Disconnect/join/re-host.

---

## F23b speed readout (two PCs: Alice = authority, Bob = client; both directions)

What changed: the velocity hint of a remote player's ship stays gated (zero above 1000 m/s, for 0.6 s after a sector change / spawn / snap, and while braking hard), so the game's own target info shows 0 m/s then. The HUD line at the top right now adds a second line `[MP] <name>  <n> m/s` when your current target is another player's ship: the TRUE replicated speed, independent of the hint. Log line at start: `ghost speed readout on` (Bob) / `avatars: speed readout on` (Alice) and `hud: target speed line on`.

1. **Normal speed.** Alice flies at 100 to 400 m/s, Bob targets Alice's ship (the ghost) and watches the HUD; then the other way round (Alice targets Bob's avatar). **Expected:** the second line shows the name and a speed within a few percent of what the pilot's own speedometer shows; with no target, or a non-MP target (a station, an NPC ship), only the status line shows.
2. **Travel speed above 1000 m/s.** Alice engages travel drive (several km/s), Bob keeps her targeted. **Expected:** the game's target info says 0 m/s (that is the gated hint, unchanged) but the HUD line shows the travel speed (compare Alice's speedometer); no icon flicker or engine guard bursts beyond what F32 allowed.
3. **Hard brake.** Alice brakes hard from travel speed to a stop. **Expected:** the HUD number falls to about 0 within a second or so and follows her speedometer; the map icon stays smooth (F23c).
4. **After a gate / sector change.** Alice takes a gate (or a superhighway exit) with Bob targeting her. **Expected:** the line may blank for a moment (the target changes sector) and comes back; for the first 0.6 s the game's own target info shows 0 m/s while the HUD line already shows the speed.
5. **Match speed (vanilla).** Below 1000 m/s, Bob uses the vanilla "match speed" on Alice's ship. **Expected:** it works as before (the hint is untouched); with the HUD number Bob can also match by eye at travel speed.
   Also target Bob's PARKED avatar (Bob disconnected, "(offline)"): the line reads `[MP] Bob  0 m/s`, it does not disappear.
6. **Modes (optional).** With `hudMode` set to `notify` or `off` (user data `__X4MP_USER.hudMode`) there is no frame and no second line; the Lua tests cover this, so only check it if the setting is at hand.

Send: both mod logs (`ghost speed readout` / `speed readout` lines), the HUD number vs the pilot's speedometer at the four moments with clock times, whether the target info showed 0 m/s at travel speed, anything odd about the line (flicker, wrong name, stale number after the target is gone).

---

## Sitting 2: real X4 = authority, FakeNode wingmen (one PC)

**2.0 Start** (window 1): `powershell -ExecutionPolicy Bypass -File tools\session4\start-fake-clients.ps1 -SaveName save_004 -Wingmen 3` (`-Target` = the name you host with, default `Tester`). It starts the server, uploads the save, creates and starts the session, prints the in-game admin password (`x4mp-host-test`), then **waits until the session runs and your ship exists** before it starts the wingmen (the real authority can only place their avatars next to your ship).

**2.1 Host and self-spawn (criteria 4, 5).** Start X4: **Multiplayer > Join a server**: `127.0.0.1:47780`, name `Tester`, click **Host this session as the authority** until it says **Yes**, the admin password. After the load **stand in the cockpit for 30 s**, then sit down (sitting 2 run 1: X4 seated the player itself during the first checkpoint save right after the load, so this may not be possible). *Mod log:* `authority: no player ship was reported by MD with the checkpoint; the self-spawn waits for the pilot seat (the player stands)`, nothing more while you stand, then `selfship: the player sat down`, `authority: self-spawn sent net_id=1 ...` within 1 s, `authority: world clock: keepalive WorldUpdate at 20 Hz started`. Window 1 then prints `Your ship exists for the session. Starting 3 wingman bot(s)`. The three bot avatars appear next to you as team ships (names `[MP] Wing01`..), orbit you, and take no damage if shot. *Mod log:* `avatars: PlayerShip from player N: provisioning a new avatar`, `avatars: spawned the avatar of player N: id .. macro ship_arg_s_fighter_01_a_macro owner x4mp_team_1 name '[MP] Wing01' ...`. *Write down:* does the avatar appear clear of any station (get_safe_pos), what equipment it has (**early-game**, not Mk2/Mk3: open its info), does it keep that after a checkpoint and a load.

**2.2 Checkpoint with avatars (criteria 4, 8).** GUI **Sessions & Saves > Request save now** (the host sees X4's save screen for about 5 s: note it). *Mod log:* `janitor: checkpoint check: 0 stale '[MP] ' object(s) ... ghosts_cleaned=true`, `authority: manifest lists 3 avatar(s)`, `stored (save`. Then window 2: `tools\session4\savescan.ps1 -Save <x4mp_ckpt_... name from the log> -Role Checkpoint -Manifest out\session4\data\saves\<sha256>.x4mf` (the manifest is in the server's save store, not next to the save: the newest `.x4mf` there) must end `[MP] objects: 0` and exit 0, with 3 team ships (the avatars). **Check the first real save against the scanner** (`SaveScan` assumes the XML shape `<component class= macro= code= owner= name=>`; if it finds nothing or errors, send the zip). Stop one wingman (Ctrl+C in window 1 stops all; restart with `-Wingmen 2`): the avatar of the one that left stays parked: `avatars: player N left: avatar net_id=.. stays parked at its pose`.

**2.3 Authority reload (criterion 4).** Quit X4 and host again with the same name (it loads the newest checkpoint). *Look for:* the avatars are where they were saved. *Mod log:* `avatars: N avatar record(s) restored`, `avatars: rebound player N net_id=.. to the ship in the loaded universe`, **no** second `avatars: spawned the avatar` line. The ship ids changed by the load; the idcode and name decide.

**2.4 Perf (criterion 11).** Window 1: Ctrl+C, restart with `-Wingmen 7`; 10 minutes; GUI Players > Tester (mod p95), your FPS.

**2.5 V21b (criterion 8 / Q9).** Copy the newest `x4mp_ckpt_*.xml.gz` into a normal slot with Explorer, `uninstall.ps1`, load it **without the mod**. Write down exactly what X4 says (refuses? loads with warnings? the avatar ships?). Reinstall afterwards (`install.ps1`).

Quit X4, `collect-logs.ps1 -Label s2`, `sync-report.ps1`.

---

## Sitting 3: two PCs (needs Q1)

> **2026-10-04 (user): PC B is on a different network, joined over Tailscale (tailnet).** PC B joins `<PC A's 100.x Tailscale address>:47780`; the firewall commands `start-server-lan.ps1` prints allow `LocalSubnet,100.64.0.0/10`. UDP datagrams are capped at 1200 bytes, inside Tailscale's 1280 MTU. Expect real internet latency/jitter: this is the first real-world network test (criterion 6 latency, UDP lane, fallback).

> **One operator (2026-10-04, user):** PC B is reached over **Parsec** from PC A, so there is one person, one screen at a time, no quick typing on both. Every step below is **sequential**: start something on PC A, switch to PC B, look, switch back. PC A's ship moves on its own via **autopilot** (map: right-click a far station > Fly to / set as guidance, then autopilot on) so PC B always has a moving target to watch. Parsec costs frames on the PC it streams from: FPS numbers taken while streaming are rough only. Record on **both** PCs (OBS + clock with seconds) and note which PC you are on when you write a time down.

**3.0 Network (PC A, then PC B).**
1. PC A, window 2: `powershell -ExecutionPolicy Bypass -File tools\session4\make-client-kit.ps1`. Copy the zip from `out\session4\` to PC B (Parsec file transfer, a share or a USB stick). On PC B: unzip anywhere and follow `START-HERE-PC-B.txt` (`install.ps1`; no build tools).
2. PC A, window 2: `powershell -ExecutionPolicy Bypass -File tools\session4\start-server-lan.ps1 -Check`. Note the **Tailscale address** (`100.x.x.x`, adapter "Tailscale"): PC B joins `<that address>:47780`. For every port it reports as not open, it prints a `New-NetFirewallRule ...` line: run those yourself in an **elevated** PowerShell on PC A, then `-Check` again.
3. PC B: `tailscale ping <PC A address>` (or `ping`): write down the round trip (sitting 3 prep: ~14 ms).
4. **Where each PC keeps its identity (M3-24).** The mod's own files (`player.key` = who you are on the server, `x4mp.json`, `logs\`, `launch.json`, `avatar-records.txt`, `authority-saves.json`, `authority\`, `ext-hash-cache.json`) live in **`%LocalAppData%\X4MP\`** on each PC, no longer in `Documents\Egosoft\X4\x4mp\`. Reason (sitting 3, finding 15): with Documents redirected to OneDrive both PCs read the same `player.key`, the server took Bob for Alice rejoining and dropped the authority. Each `player.key` now carries a machine tag (`machine=<hash>`, second line) and a key file that is not tagged with THIS PC is never adopted. Nothing to do for a new setup. **The workaround file `extension\x4mp\x4mp.portable` is not needed any more**; delete it, or leave it (portable mode still keeps everything in the extension folder, and a key there that is not tagged for this PC is replaced by a fresh one too).
   - **One-time consequence of the update:** the first start after it creates a **new identity** on every PC (an old untagged `player.key` is never reused, it may be shared; the log says so: `a new player identity was created`). The server still has the old identity bound to the name, so the first join with `Alice` / `Bob` says **name is bound to another player**. Fix once on PC A: GUI **Players** > the old `Alice` row (the player must be offline: **Kick** first) > **Release name**; do the same for `Bob`; then join again. Release only renames the old row to `released-<id>` (history stays); the new identity gets a fresh player row (wallet and team start new). Two players that are ONLINE at the same time can never share a name.
   - `x4mp.json` (diag switches, last address) is copied once from the old Documents folder to the new one at the first start; the old file is kept.

**3.1 Join (PC A, then PC B).**
1. PC A, window 1: `powershell -ExecutionPolicy Bypass -File tools\session4\start-server-lan.ps1 -SaveName save_004`.
2. PC A: start X4, host (`127.0.0.1:47780`, name **`Alice`**, Host = Yes, the printed admin password), sit down. Map: pick a station **3-5 sectors away through a gate** and turn the **autopilot** on. Leave PC A flying.
3. Switch to PC B: start X4, Join `<PC A Tailscale address>:47780`, name **`Bob`**. *Look for:* the **download progress** on the status line (a real download, ~30 MB over the internet), load, takeover into Bob's fighter, then `[MP] Alice` as a ghost (it is flying away on autopilot: find it on the map).
4. GUI on PC A (`http://127.0.0.1:47790`, Players > Bob and > Alice): **Realtime lane UDP**, ping (expect ~15 ms).

**3.2 Fly together (criteria 1, 2; about 30 min, mostly hands-off).**
1. PC B: set the **same destination** as Alice on the map, autopilot on, so both ships travel the same route; catch up with travel drive if needed.
2. While both fly (switch every ~5 minutes, note the time and which PC): on **PC B** rate Alice's ghost: smoothness 1-5, facing, pops, its speed in the target info; on **PC A** do the same for `[MP] Bob`.
3. The route must include a **gate** and a **highway** (local or super) and **>= 5 sectors** in total over the 30 minutes: set the next destination when one is reached. *Look for:* the ghost of the other player follows through the gate within a few seconds; no Game Over; nothing attacks the ghosts.
4. Map check on PC B (Finding 4): does Bob see explored areas or only the radar bubble?

**3.3 Chat and relations (criteria 9, 10).**
1. PC B: chat `hi from Bob`; switch to PC A: is it there (and did a **toast** show if PC A's chat window was closed: the toast check sitting 1 could not do)? PC A: `/t team only`, then switch to PC B and check.
2. GUI on PC A: Teams & Factions: move **Bob** to team 2, relation **Hostile**, apply; check `[MP] Alice`'s colour on PC B and `[MP] Bob`'s on PC A (red). Then **Allied**. Then move Bob back to team 1.

**3.4 Reload, checkpoint, leave, rejoin.**
1. PC B: `/reloadui`: Alice's ghost stays (adopted, no duplicate).
2. PC A: GUI **Request save now** (PC A shows a ~5 s save screen; PC B keeps flying).
3. PC B: Esc > exit to the main menu, Multiplayer > **Disconnect**: on PC A `[MP] Bob` stops and stays parked (no back and forth).
4. PC B: Join again: back in Bob's fighter where it was parked, no second Bob on PC A.

**3.5 UDP fallback (criterion 13).** Only PC A, no timing pressure: in the elevated PowerShell run the `New-NetFirewallRule ... -Action Block` line `-Check` printed (an inbound **block** rule on UDP 47781; disabling the allow rule is not enough, the firewall keeps the live UDP flow open: K4, internet run); within ~3 s GUI Players > Bob shows **TCP**, Bob stays connected (check on PC B that Alice still moves). After a minute run the `Remove-NetFirewallRule ...` line: UDP comes back within ~30 s (~5 s in the internet run).

Quit X4 on both, `collect-logs.ps1 -Label s3a` (PC A) / `-Label s3b` (PC B; send the zip), `sync-report.ps1` on both.

---

## Exit criteria and what each sitting answers (m3-plan section 3)

| # | Criterion | In game | Without X4 (CI, `HostSimM3` unless said) |
|---|---|---|---|
| 1 | Fly together 30 min | 3.2 | pending the two-PC sitting |
| 2 | Ghost quality (path error, latency, no pops) | 1.2, 3.2, `sync-report.ps1` | host ghost path error < 10 m p95 from the mod's `[sync]` lines; 0 respawns. `sync-report.ps1` also counts the one respawn that follows a save load (`ghost respawned` ~1-2 s after the load, next to a `ghost adoption ... lost=1` line): that one is expected, not a pop (K6) |
| 3 | Avatar takeover, rejoin | 1.1, 1.3, 3.1, 3.4 | takeover, guard, host copy removed, adoption after `/reloadui` |
| 4 | Avatars on the authority | 2.1-2.3 | 7 avatars driven, parked, in the manifest, rebound after a renumbering load (`HostSimAvatars` too) |
| 5 | Pilot-seat self-spawn | 2.1 | `authority_flow.hostsim`, `session4_authority.hostsim` |
| 6 | Ghost lifecycle (gate, highway, dock, leave, kick) | 1.2, 3.2, 3.4 | gate jump; Hidden / highway flags in Catch2 and `pair_scenario.hostsim` |
| 7 | Reloads | 1.3, 3.4 | 3 `/reloadui` with adoption (`reloadui` command), `HostSimGhosts` 20 reloads |
| 8 | Save hygiene v1 | 1.7, 2.2, 2.5 | pre-save check clean, `savescan` on fixtures |
| 9 | Teams in game | 1.5, 3.3 | hub tests |
| 10 | Chat | 1.4, 3.3 | both ways + bot echo |
| 11 | Performance | 1.8, 2.4, `sync-report.ps1` | mod p95 about 0.10 ms client / 0.12 ms authority with 7 remote players, about 1-2 kB/s per client |
| 12 | SETA off in 1 s | 1.6 | pair scenario (hostsim) |
| 13 | UDP lane + fallback | 3.1, 3.5 | `UdpLane` step; GUI/API `udpActive` asserted |
| 14 | Remembered fields | 1.1 | hostsim |
| 15 | No regressions | - | CI + `./tools/e2e.ps1` |
| 16 | S13 verdicts | - | recorded by the lead |

## F13 authority grace + resume check (the authority's X4 is restarted; two PCs or one PC + a FakeNode client)

What it settles: the authority grace is now 600 s, and an Ended session can be resumed by the admin from its last checkpoint. Needs the build with ADR-052 F13.

1. Server running, GUI open (Sessions & Saves, Settings). In Settings check `Session.AuthorityGraceSeconds` shows **600** (if it shows 120 someone saved it earlier: use the reset arrow). Note the value.
2. Start the session as usual (authority = real X4, optionally a second player or a FakeNode client). Wait until the state is RUNNING, fly around, and make a checkpoint: Sessions & Saves > **Request save now** (note the clock time).
3. **Long restart (grace test).** Close X4 on the authority PC (Alt+F4 or quit). The GUI state goes AUTHORITYLOST with a countdown from about 600. Wait at least **3 minutes** (longer than the old 120 s) and confirm the session is still AUTHORITYLOST, then start X4 again and join as the authority. Expect: the session returns to a running state and the Players list shows the authority again.
4. **Ended session (resume test).** Close the authority's X4 again. Lower the grace to make this quick: Settings > `Session.AuthorityGraceSeconds` = 30, then wait 30 s plus the 30 s stop timeout until the state is ENDED (players are disconnected). Alternatively press **Stop session** (untick "Take a final save first" to test the autosave checkpoint).
5. Sessions & Saves > **Resume session** > confirm. Expect: state WAITING FOR AUTHORITY, the same session name/id, the Players list keeps the teams, Economy wallets unchanged; the audit log (or the server log) has `session.resume`.
6. Start X4 on the authority PC, join as the authority. Expect: it downloads/loads the last checkpoint (state AUTHORITYLOADING, then RUNNING after a fresh checkpoint, which can take a minute). What you did after the checkpoint of step 2 is gone; ships/stations from before it are there.
7. Players join again (each one: Multiplayer > Join, nothing was kept). Expect normal join, ghosts of the other player(s), chat works, wallets as at the checkpoint (step 9).
8. Clean up: set `Session.AuthorityGraceSeconds` back to 600 (reset arrow).

3b. **Second player keeps moving after the authority's rollback (review 2026-10-28, with a second player Bob connected).** In step 3 Bob stays connected while Alice reloads an older checkpoint (her game time drops by minutes). Expect: server log `game time went back` once, and Bob's ship keeps moving smoothly in Alice's view at once (not frozen for the minutes the game time was behind); the viewer's ghost of Bob shows no multi-minute stall.
9. **Credits follow the checkpoint (F13b, ADR-053).** Repeat steps 2 to 6 with money involved: after the checkpoint of step 2 note the authority's balance (and a second player's, if any), then **spend a noticeable amount** (for example buy a ship for a few million Cr; a second player can also send a teammate transfer and repay a loan) and earn something, wait a minute, then force the rollback (close the authority's X4 and resume as in step 4 to 6, or just let it reconnect as in step 3). When the authority has loaded the checkpoint expect: the on-screen notice "Session restored to the checkpoint of <time>; your balance is now <X> Cr" on every connected player; the authority's in-game money equals the balance from the checkpoint (not the amount after the spend); the ship you bought is gone and so is the money you spent; the GUI Economy wallets show the same numbers and the ledger lists a Reversal per undone transaction (note "rollback to checkpoint ..."); the audit log has `economy.rollback`. If you or the admin changed credits by hand in the GUI after the checkpoint, that change is still there. Write down the balance before the checkpoint, after the spend, and after the reload.

Send back: the clock times of each step, whether the authority's X4 reconnected **by itself** when it was closed in step 3/4 or needed a manual join (and any message it showed after the end: ServerShutdown), the GUI state names you saw, whether the loaded checkpoint matched your expectation (what was missing), the server log and the mod log (`authority:` lines).

## Session-tooling re-checks (2026-11-07 findings F27, F29, F30, F30b, K7, K8, K9, F31, low-FPS alert)

Quick re-checks of the fixes from the 2026-11-07 sitting; all need a running server, most also one real X4.

1. **Fresh server and GUI (F30).** `tools\session4\start-server-lan.ps1` (and the `start-fake-*.ps1` scripts) now rebuild what is stale. After pulling or switching branch expect lines `Publish: rebuilding the web GUI (...)` / `Publish: republishing the server (...)` naming the reason, or `Publish: ... up to date (nothing rebuilt)`. The server banner build hash in `out\session4\data\logs` must equal `git rev-parse --short=10 HEAD`, and the GUI Sessions page must show the newest buttons. `-Rebuild` still forces everything.
2. **No save: the authority is told (F30b).** In the GUI create a session with Save = `(none: the authority's own save)` (the page now says what that means), start it, join as the authority. If X4 has a game loaded it starts from that game. If X4 sits in the main menu expect, within a second, the on-screen notice "This session has no save: your running game becomes the session start. If X4 is at the main menu, load the game you want to run, ...". Load a game: the session goes on.
3. **Grace countdown (K8) and live settings (F29).** With a Running session close the authority's X4. The GUI Sessions page shows `authority grace: N s left`, counting down. While it counts, change `Session.AuthorityGraceSeconds` in Settings (for example to 60): the countdown jumps to loss time plus the new value (the grace ends at once if that time has already passed); changing it back lengthens it again.
4. **Stale history (K9, F31).** Stop the server (Ctrl+C) while a session is Running or AuthorityLost, start it again. Sessions & Saves history shows that session as `Ended` (not Running/AuthorityLost) with a normal duration; the server log says `session(s) left open by a previous server run marked as ended (server restarted)`. The history hint reads: resume after a restart is not supported: create a new session from its checkpoint.
5. **Disconnect button stays put (K7).** As the authority in game open Multiplayer, note where Disconnect is, press it. The notice "Saving the universe before leaving..." appears BELOW Back; Disconnect and Back do not move.
6. **No PhaseDenied at join / load (F27).** Join as a client (fresh join and a rejoin) and, as the authority, load a save inside a running session. The server log must show no `policy violation "PlayerShip"` / `"PlayerState"` (`PhaseDenied`); the avatar takeover still starts (it may wait up to a second for the roster to show the node live).
7. **Low-FPS warning goes away.** Let the authority run below 15 FPS for 30 s until the GUI alert `Authority <name> has been below 15 FPS ...` shows, then close the authority's X4 (or leave): the alert disappears from the GUI within a few seconds.

## In-game checks the code could not settle (collected from the M3 handoff notes)

Look at these during the sittings; each is "does it behave like the code assumes?":

- **Map with the HUD on (M3-16)**: open the map and leave it open > 30 s; it must stay intact (no blur, no empty 3D view), also over Esc menu / ship config / trade. Log shows "hud: blocked by MapMenu (live), not forcing"; the line returns after the menu closes. (M3-16)
- **Loadout**: the authority's avatar has early-game equipment (`apply_loadout` of the basic Elite loadout replaces the spawn default; are the `../con_*` paths right); the client's local copy of its own ship currently has the **default** equipment (known gap, report what it is). (2.1, 1.1)
- **Safe position**: MD `get_safe_pos` result and its number format; no avatar inside a station. (2.1)
- **Ghost orientation**: yaw / pitch / roll signs (`kYawSign` ...), model, name colour, radar. (1.2)
- **Velocity hints**: MD `set_object_velocity` accepted at 5 Hz together with the per-frame set; the batch list shape. (1.2)
- **Gate jump**: `SetObjectSectorPos` with sector-local metres across a gate, `ConvertStringTo64Bit` for sector components. (1.2, 3.2)
- **Takeover**: works standing without the hint; time to the guard; idcode and name survive a checkpoint (`takeover: the avatar is in the loaded save: local ship ...` for a returning player); `GetAllFactionShips("x4mp_team_k")` lists the avatars after a load; is the own ship's name `[MP] <name>` a problem. (1.1, 3.4)
- **Idcode rebind** after a load (avatars on the authority). (2.3)
- **Teams**: the Lua array reaches MD as a list; the effect of the `<relations>` block (Xenon / Khaa'k hostile to team ships); re-sending relations while locked; a checkpoint with active team factions loads **without** the mod (Q9, 2.5). (1.5, 2.5)
- **Chat**: the vanilla window outside Ventures, the coloured author, `menu.shown` while faded, clicking a name. (1.4)
- **SETA**: whether `stopactivity` ends a started SETA (only if you have the item). (1.6)
- **SaveScan** against the first real checkpoint and quicksave (XML shape; `RemoveComponent` and `GetAllFactionShips`; `GetComponentName` of stations). (1.7, 2.2)
- **Janitor sweep lines**: `janitor: waiting for the takeover to finish before sweeping`, `swept: ...`, `checkpoint check: ...`. (1.1, 1.7, 2.2)
- **Remembered fields** survive a run without the mod. (1.1)

## If something does not work

| Symptom | What to do |
|---|---|
| A script says `Galaxy dump ... : N sectors (FEWER than 140)` or `No galaxy dump` | Sitting 0 first (`collect-logs.ps1 -Label s0`), or pass `-GalaxyFile`. Without it the bots use sectors your X4 does not have |
| The wingmen never appear (sitting 1) | The Join name must be exactly `Tester` (or pass `-Target`). Window 1 shows `[Wing01] avatar net_id=` when they have their avatars |
| The wingmen never start (sitting 2) | The script waits for your ship: sit down in the pilot seat; it prints `session Running; waiting for your ship` meanwhile. A bot that does not get its avatar within 90 s stops with `no avatar within 90 s` |
| No `[MP]` ghosts at all on the client | `rep_msgs=0` in the `[sync] ghosts` line = no `Replication`: is the host ship in the GUI Players list with a ship (authority), is the session Running |
| Stuck in the host's ship after the load | Look for `takeover:` lines; sit in the pilot seat (hint); send the log |
| `start-server-lan.ps1` says `UNKNOWN (could not read the rules)` | Normal without admin rights for some profiles; use the printed commands in an elevated PowerShell, test the join from PC B |
| Join says `name is bound to another player` after updating to M3-24 | Expected once: the new identity does not own the old row. GUI Players > old row > Kick (if online) > **Release name**, then join again (sitting 3, step 3.0.4) |
| `start-server-lan.ps1 -Check` says `covered only by another rule` | Some other rule opens the port but no rule is named `X4MP game TCP/UDP` / `X4MP admin HTTP`, so `-Check` cannot tell which allow rule PC B uses. Run the printed `New-NetFirewallRule` lines (elevated) to add the named rules. (Step 3.5 does not depend on them: its block rule wins over any allow rule.) |
| `install.ps1` warns `The cloud file provider is not running` | OneDrive (files on demand) is stopped and `content.xml` cannot be read. The install itself worked; start OneDrive and run it again, or enable `x4native` and `x4mp` in X4 > Settings > Extensions |
| PC B cannot connect | `Test-NetConnection <PC A address> -Port 47780` on PC B; the three firewall rules on PC A; same network (not "guest") |
| X4 crashes or Game Over | Quit, **collect the logs**, note the last step and the clock time |
| `collect-logs.ps1` says no lines | The launch option `-debug all -logfile x4mp_s4.log` is missing |
| `install.ps1` refuses | The sitting-0 kit is still installed: `install-spike.ps1 -Restore` or `-RemoveTestExtensions` |

## Sending results

Zips `out\session4\logs-<label>-<time>.zip` (game log `x4mp_s4.log`, `x4native\`, the mod's per-PC folder `%LocalAppData%\X4MP\` (`logs\`, `x4mp.json`, ...; never `player.key`) incl. `x4mp-lines.txt` and `sync-report.txt`, server and FakeNode logs; never saves, passwords, `launch.json` or the database); your notes with clock times; ratings; the `sync-report.ps1` output; screenshots of anything odd.

## Quick reference

| What | Where |
|---|---|
| Scripts | `tools\session4\`: `install.ps1`, `uninstall.ps1`, `start-fake-authority.ps1 [-Wingmen N] [-HostStand x,y,z]`, `start-fake-clients.ps1 [-Wingmen N] [-Target name]`, `start-server-lan.ps1 [-Check]`, `upload-save.ps1`, `make-client-kit.ps1`, `collect-logs.ps1 -Label`, `sync-report.ps1 [-Log \| -Zip]`, `savescan.ps1` |
| Admin GUI | `http://<server PC>:47790` (password file `out\session4\admin-password.txt`) |
| Mod log | `%LocalAppData%\X4MP\logs\x4mp.log` (`[sync]`, `[perf]`, `takeover:`, `ghost`, `avatars:`, `janitor:`, `selfship:`, `authority:`) |
| Game log | `Documents\Egosoft\X4\<id>\x4mp_s4.log` |
| Ports | TCP 47780, UDP 47781, HTTP 47790 |
| Targets (`sync-report.ps1`) | path error p95 < 50 m (< 10 m steady below 300 m/s), display latency <= 200 ms, mod main-thread p95 < 0.2 ms, < 20 kB/s per client, < 10 log lines/s, 0 ghost respawns |
