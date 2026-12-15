# M3 exit run sheet (two PCs, one sitting, ~2.5 h)

Written 2026-12-15. One ordered pass over every in-game check that still blocks the M3 exit report (backlog X2), plus the
"later" items whose fixes are in and can be checked on the way. Each step points at its full text in
[in-game-session-4.md](in-game-session-4.md) (abbreviated **S4** below); this sheet only fixes the order, so that one
setup and one session cover everything. **Alice** = PC A (server + authority), **Bob** = PC B (client).

| Step | Covers (backlog) | S4 section |
|---|---|---|
| 0 | setup | START HERE 1-4, 9-11 |
| 1 | F30, F30b | Session-tooling re-checks 1-2 |
| 2 | F27, F28 (client rejoin) | F28 + F32 re-check 1; Session-tooling 6 |
| 3 | F23b (speed readout) | F23b speed readout |
| 4 | F21, F32, F34 | M3-33 check 2-5; F28 + F32 re-check 4 |
| 5 | K7, F28 (re-host), F33 | Session-tooling 5; F28 + F32 re-check 2; 634655 smoke test step 4 |
| 6 | F33b | 634655 smoke test, "F33b re-test" |
| 7 | F28 (save without avatar) | F28 + F32 re-check 3 |
| 8 | criterion 13 (UDP fallback) | Sitting 3, step 3.5 (K4 block rule) |
| 9 | K8, F29, K9, F31, low-FPS alert | Session-tooling 3, 4, 7 |
| 10 | logs | Sending results |

## 0. Setup (both PCs, ~20 min)

1. **Pull main on both PCs first** (it must contain the F23b HUD speed line and every fix above), then S4 START HERE
   steps 1-4: save backup, launch options `-debug all -logfile x4mp_s4.log`, `mod\build.ps1`, `tools\session4\install.ps1`
   (Bob: a fresh `make-client-kit.ps1` zip from Alice).
2. Sync both PC clocks (elevated `w32tm /resync`), start OBS on both with a seconds clock in view, note the start times.
3. Keep a notes file with the **clock time** of every Disconnect, join, re-host, ride and anything odd.

## 1. Server tooling, Alice alone (~10 min)

S4 Session-tooling re-checks **1** (stale publish is rebuilt, banner hash = `git rev-parse --short=10 HEAD`) and **2**
(session without a save: the notice appears while X4 sits in the main menu). Then stop that session and start the real one:
`tools\session4\start-server-lan.ps1 -SaveName save_004`, Alice hosts.

## 2. Bob joins, leaves and rejoins (~10 min)

1. Bob joins `<Alice>:47780` and flies a minute. **F27:** the server log has no `policy violation "PlayerShip"` /
   `"PlayerState"` (`PhaseDenied`) at his join.
2. **F28 client rejoin:** S4 "F28 + F32 re-check" step 1 (Disconnect, 15 s, fresh join; `takeover: avatar granted`,
   Alice's `unknown_net_id` stays flat). F27 again at this rejoin.

## 3. Speed readout (F23b, new, ~15 min)

S4 "F23b speed readout". In short: target the other player's `[MP]` ship; the HUD line under the connection status shows
its real speed. Compare it with the other player's own speedometer at normal speed, in travel mode above 1000 m/s, during
a hard brake and right after a gate. Also try the vanilla **match speed** below 1000 m/s and say whether it is usable for
flying side by side.

## 4. Superhighways and sector changes (F21, F32, F34, ~25 min)

1. S4 "M3-33 check" steps 2-4: Alice rides a superhighway while Bob watches the map; then swap. Note whether the marker
   flashes and where; send Alice's `selfship: superhighway entry signalled by ...` lines (step 3).
2. S4 "F28 + F32 re-check" step 4: the superhighway ring, 4-5 sector changes each way, the watcher on the map. No icon
   flicker; `engine_moved` must not jump by 20+ at a sector change.
3. M3-33 step 5 regressions: fast flight / boost / travel drive is never hidden; gate jump; local highway.
4. **F34**, during all of the above: grep both logs for `engine_cell_offset`. It may rise (those read-backs are now
   ignored); what matters is that **no ship visibly jumps** while it rises. Note the clock time if one does.

## 5. Planned leave and re-host (K7, F28, F33, ~15 min)

1. Alice opens Multiplayer, notes where Disconnect is and presses it (planned leave). **K7:** the notice
   "Saving the universe before leaving..." appears below Back; the buttons do not move.
2. Alice re-hosts from the leave checkpoint while Bob stays connected: S4 "F28 + F32 re-check" step 2 (`1 of 1 avatar
   record(s) kept`, Bob's avatar moves on Alice's map without Bob reconnecting).
3. **F33:** on Bob, `[MP] Alice` has **her** ship type (the Boron fighter of the 2026-12-07 run, not Bob's Argon one);
   target it and compare with what Alice flies.
4. Repeat once with Alice leaving by **Esc > Quit** (F28 step 2, last sentence).

## 6. String table across a re-host (F33b, ~10 min)

S4 634655 smoke test, "F33b re-test": make a sector change owner (or start with a different owner set), planned leave,
Bob takes over as the authority. Check owner names on the map, the host ship ghost type, `Conflicts` stays 0 in the
server log, and `authority: the server's string table was merged` in the new authority's log. Swap back afterwards
(Alice re-hosts) so Alice is the authority for the rest.

## 7. Authority loads a save that has no avatar (F28, ~5 min)

S4 "F28 + F32 re-check" step 3: Alice loads a plain start save as the authority while Bob flies; Bob gets a fresh avatar
(`lost its avatar to a world rollback`), no `unknown_net_id` growth.

## 8. UDP fallback (criterion 13, ~5 min)

S4 Sitting 3 step 3.5 with the new **block rule** lines that `start-server-lan.ps1 -Check` prints: within ~3 s the GUI
shows Bob on **TCP** and he stays connected; remove the rule, UDP returns within ~30 s.

## 9. Server-side checks (K8, F29, K9, F31, low-FPS alert, ~15 min)

S4 Session-tooling re-checks **7** (optional: only if Alice's X4 can be held below 15 FPS for 30 s), then **3** (close
Alice's X4; the GUI grace countdown; change `Session.AuthorityGraceSeconds` while it counts), then **4** (Ctrl+C the
server while the session is AuthorityLost, start it again: history shows `Ended`, the restart hint is there).

## 10. Logs

Quit X4 on both PCs, `tools\session4\collect-logs.ps1 -Label m3x-a` (Alice) / `-Label m3x-b` (Bob), `sync-report.ps1` on
both, then send: both zips, the server log, the recordings' file names and start times, and the notes with clock times.
Ratings 1-5 for: ghost smoothness, map markers, speed readout usefulness.

If a step fails, note it, keep going with the next one (each step stands on its own after step 2), and say which step
number failed. The lead writes the results into `docs/spikes/` and the backlog, then the M3 exit report.
