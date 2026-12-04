# Other X4 multiplayer mods: comparison and what X4MP takes from them

Study of 2026-12-04. Four third-party projects, each with its own notes file. **Ideas only** (ADR-055): no code from
any of them goes into X4MP. Everything here is paraphrase.

| Folder | Notes | License | Source? | Model |
|---|---|---|---|---|
| `references/lith7ium/` | [lith7ium-notes.md](lith7ium-notes.md) | PolyForm Noncommercial 1.0.0 | yes (Python, Lua, small C) | 2 players, host-authoritative, guest sees host NPCs as replicas; frozen at 7.5.0 |
| `references/unofficially-online/` | [unofficially-online-notes.md](unofficially-online-notes.md) | PolyForm Noncommercial 1.0.0 | yes (Python, Lua, C, Rust) | successor of lith7ium: deterministic lockstep, every player simulates the whole universe, native gate DLL patches X4.exe, 2-4 clients |
| `references/neresco/` | [neresco-notes.md](neresco-notes.md) | none | docs + Lua/MD only; native parts binary | Linux LAN, host universe + same-save clients, ghosts; `old-mod` is a later snapshot of the same project |
| `references/x4online-apocca/` | [x4online-apocca-notes.md](x4online-apocca-notes.md) | none | binary app; mod text unpacked | Windows, host's save merged with each joiner's, puppet AI ships in proxy factions, central master server |

PolyForm Noncommercial is not GPL-compatible, so it cannot enter a GPL-3.0 repo whatever our own use is. If one piece is
ever worth taking as code, ask that project's owner for a GPL-3.0 grant of that piece (their LICENSING.md names the way).

## 1. What the others confirm about our design

- **Single authority + ghosts is the right base.** neresco tried binding same-save local ships to host ships and dropped
  it (population divergence: 218 of 268 outliers bound to a wrong ship ~117 km away). lith7ium's replicas hit limits on NPC
  fire, velocity, wrecks and independent station sim, which is why its successor moved to lockstep. Lockstep in turn needs
  bit-identical saves, DLC parity, a ~192 MB hot-join package and has no desync recovery.
- **A save is the only reproducible world.** The same new-game seed gives different universes (1,381 vs 1,382 stations);
  a loaded save re-rolls AI waits, MD delays and runtime ids. Our server-held checkpoint handoff is the robust choice, and an
  authority restart is not bit-continuous (expected; ADR-053/054 already treat it that way).
- **Save merging is fragile** (x4online-apocca rewrites the host save per joiner); our team factions + one authority avoid it.
- **Typed protocol** removes the framing bugs neresco hit with hand-framed text lines.

## 2. Candidate work for X4MP (not yet planned; the lead turns these into tasks)

| # | Idea | From | Our item |
|---|---|---|---|
| C1 | **Per-client ghost budget**: X4's object id map fills at ~2.5M (`AutoIDMap::Insert(): ID map is full`); never spawn universe-wide ghosts | neresco | ghost spawning, M4 scale |
| C2 | Test a **fixed-delay interpolation baseline** (sender clock, offset = min(arrival - source), render 150 ms behind, freeze at 350 ms, reset on gap > 0.75 s or jump > 10 km + v*dt) against our adaptive delay | lith7ium | F9 / F9b |
| C3 | **Ping replies carry "time since the socket was last empty"** so frame stalls don't read as jitter (their delay flapped on a 40 ms link without it) | unofficially-online | F9b, HostSimM3 jitter |
| C4 | Treat HostSimM3 10-19 m steady-flight outliers as likely timing noise: lith7ium's quiet floor is 1-2 m and it saw the same highway jumps without a cause; a bounded corrective velocity `min(|err|/tau, vmax)` is neresco's smoothing form | lith7ium, neresco | HostSimM3 path-error flake |
| C5 | Own-ship / ghost correction vocabulary: smooth (tau 150 ms), snap only past 20 m or 20 deg, reset on dock/undock/zone/highway change; prediction lead fades to 0 above 1200 m/s | unofficially-online | ghost Early frames, F32 |
| C6 | **Velocity frame quirk**: MD `set_object_velocity` takes sector-frame velocity, the getter returns component-local; apply only with an aligned parent | lith7ium | F23b/F23c velocity hints |
| C7 | **SETA by unanimity**: runs only while every player asks; being hit, travel drive or leaving the seat cancels for all. SETA scales the time step (max 6x, 2.5 s ramp up, 0.5 s down) | unofficially-online | SETA open question |
| C8 | **On-foot avatar**: spawn an NPC figure and re-issue the NPC walk order a few times a second (teleporting per sample restarts the animation and slides); figures without a post don't open doors. Never key presence off the controlled ship (lith7ium timed out when it was 0 on foot) | unofficially-online, lith7ium | M3b/M3c (ADR-046) |
| C9 | **Graphics config leaks into the sim**: `effectdistance` creates real components by distance; pin it on the authority (and log it). `lodfactor` is draw-only | unofficially-online | authority setup, selftest |
| C10 | **Money lives on the faction account**; a faction without `<account>` gets a dummy account with a random balance; containers with their own account divert payments | unofficially-online | team factions, wallets (ADR-047/048) |
| C11 | **Idempotent intents**: mark the request id pending before the engine change, replay the stored result on retry, mark ambiguous outcomes UNCERTAIN; queued MD actions re-check identity, owner, sector and age at execution | lith7ium | credit/trade intents (M5) |
| C12 | **Stock MD assumes one player** (kill rewards, notices, active mission waypoint, menu-open checks, autosave); the human authority's open map, Pause or F5 can disturb MD | unofficially-online | authority hardening |
| C13 | Combat event limits: attack events throttled ~1/s, damage events carry no source, bullets can't be steered; "the pilot's machine owns its health" | lith7ium | combat design (M4+) |
| C14 | DLC parity from `<patch extension=...>` in the save header (Ventures only shows in `<history>`); extension set is fixed at launch | unofficially-online | mod management (ADR-044) |
| C15 | Pruning guard: gate any removal on "full snapshot received and link alive" and one player-ship protection set (a docked player reads 0 from `GetPlayerControlledShipID`) | neresco | janitor, takeover |
| C16 | `NewMultiplayerGame`-style calls from a menu handler crash unless deferred ~0.1 s; `IsSaveListLoadingComplete()` is not a menu-ready signal | neresco | join flow |

## 3. X4 build 634655 (2 Dec 2026 hotfix)

unofficially-online documents it: 3 of ~82k functions changed, `configversion` 4 to 5, and a privacy-policy notice in the
start menu that Escape does not close (OK clears `privacypolicychanged` in the user config). X4MP moved its pin to
634655 on 2026-12-04 with an X4Native built from the upstream 634655 commit (backlog E20; E21 swaps in the official release).
