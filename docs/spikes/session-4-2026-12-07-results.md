# Session 4, 634655 smoke test (backlog E20, 2026-12-07, 15:26-15:48 local)

Script: [in-game-session-4.md](../in-game-session-4.md) "634655 smoke test". Main `c9e7831`. PC A = server + X4 authority **Alice**,
PC B = X4 client **Bob** over Tailscale (rtt ~13 ms). Logs (local, git-ignored): `out/session4/logs-e20-20261207-154855.zip` (Alice + server log
`server-20261207.log`), Bob's `logs-e20-20261207-154814.zip`; a readiness-only pair `logs-smoke1-*` (X4 started and quit at the main menu).
Mod log times are UTC, local = UTC-5; the server log is local.

## Results

| Check | Verdict | Evidence (local time) |
|---|---|---|
| Build pin, mod load (both PCs) | **PASS** | hello `game build pin 900-634655`, `build check: supported`, X4Native resolved 2067/2067 functions; no `REFUSING TO START` |
| Privacy-policy notice | not shown on either PC | user note |
| Bob joins | **PASS** | 15:41:09 join, 29.6 MB checkpoint downloaded and verified in 2.1 s, takeover done in 1.33 s |
| Ghosts both ways, flight | **PASS** | Bob's `[sync]` of Alice 15:43:30-15:45:30: err p95 0.2-3.5 m, max 8.1 m, snaps 0, respawns 0 |
| Target-info speed of the ghost | jumps 326 -> 0 -> random (15:44) | position was right at the same time: only the readout (velocity hint), known **F23b** |
| Display latency | p95 ~240 ms | unchanged, known **F9** |
| Chat | **PASS** | both ways (`chat: sent` on both PCs) |
| Planned leave + re-host | **PASS** | Disconnect 15:46:24, checkpoint stored 15:46:29, re-host 15:46:47, Bob's avatar rebound by idcode `WXV-264` 15:47:19, Alice's ghost back at her spot, no flash at the origin |
| Ship type of Alice's ghost after the re-host | **FAIL, new F33** | before: `macro=ship_bor_s_fighter_01_a_macro` (net 28); after: `macro=ship_arg_s_fighter_01_a_macro` (net 29, Bob's ship type) while Alice's log reports `ship_bor_s_fighter_01_a_macro`; user confirmed an Argon fighter on screen |
| Mod frame cost | **PASS** | mod p95 ~0.04 ms |

## Findings

- **F33** (new): after an authority re-host, the self-spawn of the authority's ship carries the wrong macro (another player's ship
  type). Suspect: the string table. The checkpoint manifest appends avatar macros (`authority_flow.cpp`, manifest `ref()` with
  `++top`) and the late self-spawn appends its macro (`late_ship_macro_ref`); after the reload the index sent for the self-spawn
  resolves to the avatar's macro.
- **F34** (new): the engine guard pulls ghosts / avatars back from 200-390 km, with repeated **round** distances (`256000.0`,
  `320000.0`, and `202385.8 m` on both PCs). Bob, ghost of Alice: 15:42:44-15:42:55, ~920 corrections in 10 s. Alice, avatar of Bob:
  15:43:05-15:45:58, including every 5 s while Bob was parked (speed 0, last hint 0 m/s, `highway context no`). Not explained by F32
  (no sector change, no speed). Either the guard reads the pose in another frame, or the engine snaps the inert object to fixed
  points. Not noticed on screen.
- Minor: Alice's first two joins (15:39:40, 15:39:51) were refused `authentication failed` (admin password typo); Bob's quit shows
  on the server as `SocketLost` (no leave line in his log).
