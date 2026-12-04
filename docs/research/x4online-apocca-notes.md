# X4Online (apocca build): reference study

Source: `references/x4online-apocca/` (a 67 MB Windows app, "X4Online" v0.2.3, .NET 8 single-file bundle, snapshot
dated 2026-12-04, plus the project's public website and a README-only GitHub page). **Reference only, no license. X4MP
must not copy code.** Everything below is paraphrased. The exe was never run: the bundle manifest was parsed by a small
script, the app assembly was only string-scanned (no IL decompiled), and the embedded mod (a zip inside the assembly)
was unpacked as text to `references/x4online-apocca/extracted/mod/` (git-ignored). Paths below are relative to that
folder. Context: a second, independent full-multiplayer attempt for X4 9.00, closest relative of our own design.

## 1. What it is

A **full multiplayer implementation**, not a launcher for someone else's mod. It is a WPF + WebView2 desktop app
(the "bridge") plus its own X4 extension (`x4_online`, id `x4_online`, content version 100, `save="false"`,
`sync="false"`, dependency 9.00) plus a native DLL (`x4online_pipe.dll`) shipped inside that extension.
No relation found to `references/unofficially-online`, `references/lith7ium` or `references/neresco`: no string, path,
faction id or script name in the bundle matches those. It is also not built on X4Native (no X4Native files, no
`x4native` references); it ships its own Lua-module DLL (section 3).

Public claims (website FAQ):
- Up to 8 players, one host plus seven friends, one shared galaxy, each player their own faction (money, ships, stations,
  research, licences, exploration, diplomacy, custom name and look). Early on-foot play (meet on stations, dock at
  others' ships). Join a running game (everyone pauses briefly). Public or password-protected private sessions, server
  list, global chat.
- Limits: Windows and **Steam X4 only** (GOG/Epic refused), X4 **9.00** only (the app warns "made for build 634655";
  our pin is 611726, so their target is a newer 9.00 build). SETA disabled; pause is shared; only the host saves and
  terraforms; story missions host-only (others play sandbox); no boarding or claiming of others' ships/stations, dock only.
  "No anti-cheat". Passwords are hashed server-side, no email. App self-updates from the project's releases with signed
  updates (ECDSA seen in the assembly) and says it is not code-signed for SmartScreen. Early development, backups advised.
- Public GitHub page holds only a README (3 commits, no license shown); the source is not published. Binary distribution.

## 2. Bundle contents

Single-file bundle (header v6, 232 entries). Only one app assembly: `X4Online.dll` (1.4 MB, managed, net8.0, no
third-party NuGet except ILLink and `System.Security.Cryptography.ProtectedData`). The other 231 entries are the .NET 8
runtime and WPF/WinForms/WebView2 framework assemblies and native WPF/WebView2 DLLs. The `includedFrameworks` runtime
config means the app is self-contained (hence 67 MB). No loose lua/xml/json files in the bundle itself. The WebView2 UI
loads from a virtual host (`https://app.x4online/`), so the web front end is embedded in the assembly too.

The mod is embedded in the assembly as a zip (about 170 text files plus the native DLL and a catalog pair):
- `content.xml`, `index/macros.xml` (3 custom mine macros), `x4online_autoload.txt` (a Lua boot list, section 3).
- `md/` 55 scripts: `x4online_{authority,puppets,world,sync,state,orders,orderdefs,orderschema,docking,stations,money,
  share,diplo,dipkeep,embassy,story,rooms,slots,join,known,progress,wrecks,loot,mining,kills,births,crew,rescue,
  deploy,away,audit,alerts,identity,settings,plans,...}.xml` plus patched copies of vanilla `conversations`,
  `diplomacy`, `job_helper`, `notifications`.
- `lua/` 19 files (`.txt` extension, loaded by `require`): boot, puppets, rules, pause, chat, colours, join, slots,
  menu, logo, details, universe, txlog, crew, settings, avatars, map, plans, stationset (~6.7k lines).
- `aiscripts/` 84 files: patched copies of vanilla order, fight, move, trade, mining, build and interrupt scripts plus
  new ones (`order.mpt.puppet`, `lib.x4o.respond.owner`, `order.fight.attack.object.player`, ...).
- `libraries/` characters, factions, themes, wares, equipmentmods. Catalog `subst_01.cat/.dat` (see 3).

## 3. How it hooks X4 (the interesting part)

Three layers, all local to the machine; X4 never opens a network socket itself.

1. **Lua UI layer plus MD.** Lua boot files are `require`d from `x4online_autoload.txt`; Lua talks to MD by
   `AddUITriggeredEvent("X4Online", control, value)` and MD back to Lua by `raise_lua_event`. State pushed per frame on
   `SetScript("onUpdate")`, capped at 1000 messages per frame, with a "gate" that stops queuing into MD if MD lags.
2. **Catalog substitution to get Lua loaded.** `subst_01.cat/.dat` replaces vanilla `ui/addons/ego_debug/ui.xml`
   with one that additionally loads their own `x4online_wire.lua` and `x4online.lua` (an 87 KB Lua bridge plus a
   10 KB wire codec). So their Lua runs in the UI "menus" environment without an extension-level `ui.xml`.
3. **Native Lua module `x4online_pipe.dll`.** Loaded from Lua by `package.loadlib(path, "luaopen_x4online_pipe")`
   (fallbacks: `require` with a patched `package.cpath`, then `ffi.load`), which is why Protected UI Mode must be off.
   It is a Lua C module that imports the game's own `lua51_64.dll` API and implements the **named-pipe client**
   (`\\.\pipe\...`, X4 is the client, the app is the `NamedPipeServerStream`, ACL-restricted). Besides IPC it
   **pattern-scans X4.exe and installs inline hooks**: it logs byte-signature hits ("hookable N of M",
   "another X4 version" when a signature fails), and hooks the save path (save hook, "save guard" that rewrites released
   strings/lists/tables as empty after a save lists them), the order system (`CreateOrder3`/`RemoveOrder2` journalling,
   record/replay), the dock owner check, turret target selection, player-colour tables, an engine "segment guard" that
   turns aside a NULL read that would close X4, and a periodic validity walk of MD script value chains. It has crash
   dump and `dumps.log` support, and a windows hook (`SetWindowsHookExW`). This is the "changes X4 in memory" in the FAQ.
   It only ships built-in signatures for one build, hence "may stop working until the app updates after an X4 patch".
   No process injection from the app: no `OpenProcess`/`WriteProcessMemory` imports; the game loads the DLL itself.

The app starts X4 via `steam://rungameid/392160`, finds the install from the Steam registry and libraries, copies the
extension into `extensions/`, switches it on in the game's `extensions.xml`-style settings, and flips Protected UI Mode
off in `config.xml` (asks first). It passes `--pipe`/`--gameport`/`--master` style options to its own host logic.

Wire format over the pipe is **text**: pipe-separated records (`game|slots|...`, `game|hostlost|...`) for control, and
a hand-rolled **base64-like 64-character alphabet** for fixed-width fields for ship state. One ship state is about 39
characters: global id (4), x/y/z (5 each, 0.01 m step), yaw/pitch/roll (2 each, 12-bit angle), velocity (3 each, 0.1 m/s),
hull and shield (2 each), 1 flag char (travel, boost, docked, parked, destroyed, player); a state packet is a 4-char
sequence, 6-char timestamp in ms, then sector-grouped ship lists. Strings are used because LuaJIT FFI struct passing was
avoided; Lua-to-MD events carry strings.

## 4. Network and server model

- **Master server** (central, TLS WebSocket, own port ~47800, path `/x4online`, `/x4online/relay`) holds accounts,
  server list, global chat, update manifest, ticketed upload for game logs and joiner saves, and a **relay** for sessions.
- **Game link** is TCP, host port 47801, opened with an own **UPnP IGD (SOAP), NAT-PMP and PCP** client that falls back
  to a manual-forwarding guide, firewall diagnosis (PowerShell `Get-NetFirewall*`), and CGNAT detection. If the port can't
  be opened the host "hosts over master": the master relays joiner legs (`link peer (relay)`).
- Transport security: connections encrypted (AES-GCM in the assembly), updates signed. One TCP stream per peer;
  no UDP seen.
- **Topology**: the host's X4 is the universe authority. Each remote player is a **slot** (up to 7 reserved factions
  `mp_proxy`..`mp_proxy7` defined in the mod's `libraries/factions.xml`, with player colour, free licences); remote ships
  are **puppets** (AI ships on an `order.mpt.puppet` order, kept in sync from state packets; `md/x4online_authority.xml`
  keeps a per-object owner table). Clients also run a full game on the merged save; "authority" decides who simulates what.
- **Saves**: the app does the heavy lifting. On join, the joiner's player data (map, encyclopedia, blueprints, inventory,
  stats, ships, stations) is **merged into the host's save** by rewriting the gzipped save XML (`galaxy.xml`, markers like
  `X4OSLOTS1:`, `$loadSlot`); the joiner downloads the merged save through the relay (gzipped, chunked, max size and
  KB/s shown) and loads it; on leave the slot's ships, stations and objects are **removed** from the universe and the game
  saves ("Slot N is empty now: X ships, Y stations, Z objects removed"). A boot save `mpt_f21_boot` is used to start a
  game from the startmenu via `LoadGame`. Autosaves are overwritten, hence the backup warning.

## 5. Feature coverage seen in MD (what they synchronise)

Money, ship purchases and new ships, trading with others' stations (patched `trade.*` and `order.trade.*`), mining
and loot, kills and wrecks, births (ship creation), crew, rescue, docking, rooms/on-foot presence, diplomacy and
embassy (own conversations), story gating, research/plans, "known" objects (exploration), alerts and notifications,
chat window, avatars/logo/colours, pause handling (shared via `Pause()` with an expect/hold flag), audit and trace logs,
and a settings/rules screen. Order sync uses an order definition and schema table (`orderdefs`, `orderschema`) so any
player order can be serialised.

## 6. API discoveries (NEW or KNOWN versus `docs/x4-api-notes.md`)

| Item | Status |
|---|---|
| `package.loadlib` of a native DLL needs Protected UI Mode off | KNOWN (x4-api-notes 3.1, 5.4) |
| Lua to MD `AddUITriggeredEvent`, MD to Lua `raise_lua_event` | KNOWN (3.4) |
| X4 as named-pipe client to an external app (SirNukes pattern, here own DLL) | KNOWN (5.4) |
| Replacing a vanilla file via `subst_NN.cat/.dat` (here `ego_debug/ui.xml`) to get a UI Lua file loaded | NEW (we only use extension `ui.xml`/X4Native) |
| Faction defined in an extension `libraries/factions.xml` as a "proxy" for remote players (7 slots, shared colour, free licences) | NEW (we planned `x4mp_team_1..8`; same mechanism, worth comparing) |
| `IsGamePaused()` and Lua `Pause()` for shared pause | NEW |
| `GetConfigSetting("autosave")`, `GetAutosaveIntervalOption`, `IsStartmenu`, `GetStartmenuParam` | NEW (autosave/save-list/`LoadGame` exports KNOWN, 2.9) |
| `getElapsedTime()`, `GetNPCBlackboard(...)` in UI Lua; `RemovePerson`, `AbortMission`, `StartResearch`, `SetAllowedWeaponSystems`, `SetOrderSyncPointID`, fleet-unit subordinate calls, `DropCargo` | NEW to our notes (all are vanilla cdefs, so within our 2066-signature set) |
| Inline hooks via signature scan of X4.exe on a pinned build, with self-test and "another X4 version" failure mode | KNOWN as the X4Native version_db idea (1.8); useful confirmation |
| A "segment guard"/"save guard" (engine NULL read, released-after-save containers) | NEW as a hazard report: both hint at engine crash modes when mutating or saving a modified universe |

## 7. Lessons for X4MP

- **Validates our core split**: a bridge app, X4 as a local-IPC client, a master server for accounts/list/relay. Our server
  plus X4Native plan replaces their custom named-pipe DLL and keeps hooks to version_db; note their DLL needed in-engine
  inline hooks for orders/save/dock and colours, so expect similar gaps in M2 to M5 and budget for them.
- **Save-merge is their big product risk and our main alternative.** Their approach (rewrite the host save XML per join
  and per leave) is heavy, build-fragile and makes "everyone pauses while you load"; our authority-simulates plus
  per-team faction model (ADR-049) should keep joins live. Their leave path (purge slot objects, resave) is a useful list
  of what a player's footprint is.
- **Fixed-width text wire for ship state** is simple but wasteful: about 39 chars per ship against our binary
  FlatBuffers/UDP plan. Their quantisation steps (0.01 m position, 12-bit angles, 0.1 m/s velocity, hull and shield in
  2.5 percent steps) are a sane precision budget for ghosts.
- **Reserved proxy factions** (7 pre-declared) show the faction-slot approach is viable at 8 players; ours uses up to 8.
- **Port handling is worth copying as a feature, not code**: UPnP, NAT-PMP and PCP plus firewall diagnostics plus a
  relay fallback when CGNAT blocks it. Our TCP 47780 / UDP 47781 plan needs the same fallback story.
- **Self-contained bridge UX** (find Steam X4, install the mod, flip Protected UI, launch via Steam) is what players
  expect; our docs should specify the same (see `docs/mod-management.md`). Their Steam-only requirement is a simplification
  we can match.
- **Their disabled list is a scoping hint**: no SETA, shared pause, host-only save, host-only story, no boarding or claiming.
  Compare with our decisions (ADR-037 story played together per team).
- They target a newer 9.00 build than our pin (634655 vs 611726); expect the Lua/MD surface to be stable but any
  signature-based native hook to change, so keep our version_db self-test.

## 8. Security observations about the binary (not run)

- Unsigned third-party executable that **asks the user to disable X4's Protected UI Mode** and loads a native DLL that
  inline-hooks the game process; treat as high trust. The DLL also installs `SetWindowsHookExW` (purpose not determined
  from strings) and can write crash dumps.
- Self-updating (downloads and installs new releases; updates signed, key not verified by us). Opens router ports via
  UPnP/NAT-PMP/PCP, runs PowerShell to read firewall state, and uploads game logs and saves to a central server with
  upload tickets. A hardcoded master-server address is embedded in the assembly (not recorded here).
- No evidence in strings of credential theft or process injection from the app; a full audit would need disassembly,
  which we did not do. Do not run it on a machine with anything of value.
