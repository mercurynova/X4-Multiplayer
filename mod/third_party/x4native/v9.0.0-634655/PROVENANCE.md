# Provenance of this X4Native copy

**Self-built, NOT an official release.** Built by us from upstream commit $sha
(eg3r/X4Native, "Update for v9.00-634655", 2026-12-04) because upstream had not tagged or published
a release for X4 9.00 build 634655 (Steam build 27093066, 2026-12-02) when this was vendored (2026-12-04).

**Replace this folder with the official 9.0.0-634655 release when it is published** (backlog row in docs/backlog.md).

## How it was built

- Source: git clone https://github.com/eg3r/X4Native then git checkout 6819c485a2e23c1c2bb959371002c1cd5651e29e, LF line endings (core.autocrlf false).
- Toolchain: Visual Studio 2022 Build Tools (MSVC 17.x, x64), CMake 3.31 (the bundled one), generator "Visual Studio 17 2022".
- Commands: cmake --preset default then cmake --build build --config RelWithDebInfo. RelWithDebInfo is the configuration
  upstream's release workflow (.github/workflows/release.yml) builds; the PDBs are not vendored.
- Packaging: copied the way that workflow does it: extension/{content.xml, ui.xml, ui/*.lua, md/x4native_main.xml,
  t/0001-L044.xml}, native/x4native_64.dll, native/x4native_core.dll, native/version_db/*.json, and sdk/ (headers, no examples).
  (The upstream workflow omits the two extra ui/*.lua files; we ship them as in the 611726 vendoring because ui.xml references them.)
- Line endings: sdk/ and the extension text files (.xml, .lua) are CRLF, as in the official 611726 release zips (built on a Windows
  checkout); LICENSE and native/version_db/*.json are the raw git (LF) bytes. .gitattributes here sets -text so the hashes hold.
- native/version_db/*.json are byte-identical to the files committed upstream at that commit (verified).
- The two DLLs are our own build; they are not byte-identical to what upstream will publish.

## Differences from the vendored v9.0.0-611726

- Upstream commit 6819c485a2 itself: version_db gains build key 900-634655; five functions appended to
  x4_game_func_list.inc / x4_game_func_table.h; x4_game_types.h, x4_manual_types.h, x4_md_events.h, x4_game_class_ids.inc,
  x4_internal_func_list.inc updated.
- Upstream also moved on since the 611726 tag, so this build also carries: new SDK header x4n_save.h (per-save extension data) and the
  matching save_* members of X4NativeAPI (they consume the trailing _reserved pad; existing members keep their offsets);
  x4n::stash::get(key, uint32_t* out_size) renamed to x4n::stash::get_raw (a call to the old overload now silently picks the typed
  get<T>); hook re-install fix in x4n_hooks.h; new Ship helpers in x4n_ship.h; Lua UI changes.