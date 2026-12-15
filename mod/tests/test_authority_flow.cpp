#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

#include "core/crypto/crypto.h"
#include "core/session/session.h"
#include "features/authority/authority_data.h"
#include "features/authority/authority_flow.h"
#include "features/join/join_json.h"

using namespace x4mp::features::auth;
namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {
struct TempDir {
  fs::path path;
  TempDir() {
    path = fs::temp_directory_path() / ("x4mp-auth-test-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    fs::create_directories(path);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};
void write_file(const fs::path& p, const std::string& bytes) {
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}
const std::string kGz = std::string("\x1f\x8b\x08\x00 rest of a gzip", 18);
}  // namespace

TEST_CASE("MdCollector collects sectors, the end marker and the ship", "[authority]") {
  MdCollector c;
  CHECK(c.add("G;cluster_01_sector001_macro|cluster_01_macro|Argon Prime|argon|1.5|0|-2|cluster_02_sector001_macro;"
              "cluster_02_sector001_macro|cluster_02_macro|Gate Two||0|0|0|cluster_01_sector001_macro,cluster_09_sector001_macro"));
  CHECK_FALSE(c.complete());
  CHECK(c.add("P;ship_arg_s_fighter_01_a_macro|Hawk|ABC-123|cluster_01_sector001_macro|ship_s|player"));
  CHECK(c.add("E;2"));
  CHECK(c.complete());
  REQUIRE(c.sectors().size() == 2);
  CHECK(c.sectors()[0].name == "Argon Prime");
  CHECK(c.sectors()[0].x == 1.5f);
  CHECK(c.sectors()[0].z == -2.0f);
  CHECK(c.sectors()[1].owner.empty());
  CHECK(c.sectors()[1].gates.size() == 2);
  REQUIRE(c.ship());
  CHECK(c.ship()->idcode == "ABC-123");
}

TEST_CASE("MdCollector: the ship-only answer is a P record or an N marker", "[authority]") {
  MdCollector none;
  CHECK_FALSE(none.no_ship_seen());
  CHECK(none.add("N;"));
  CHECK(none.no_ship_seen());
  CHECK_FALSE(none.ship().has_value());
  CHECK_FALSE(none.complete());

  MdCollector late;
  CHECK(late.add("P;ship_bor_s_fighter_01_a_macro|Hawk|ABC-123|cluster_01_sector001_macro|ship_s|player"));
  CHECK_FALSE(late.no_ship_seen());
  REQUIRE(late.ship());
  CHECK(late.ship()->macro == "ship_bor_s_fighter_01_a_macro");
}

TEST_CASE("MdCollector drops malformed records and refuses junk", "[authority]") {
  MdCollector c;
  CHECK_FALSE(c.add(""));
  CHECK_FALSE(c.add("X;1"));
  CHECK_FALSE(c.add("E;abc"));
  CHECK(c.add("G;too|few|fields;ok_macro|c|n|o|0|0|0|"));
  CHECK(c.sectors().size() == 1);
  CHECK(c.dropped_records() == 1);
  CHECK(c.add("E;5"));
  CHECK_FALSE(c.complete());  // the count does not match
}

TEST_CASE("build_plan indexes sectors, dedupes links and interns strings", "[authority]") {
  MdCollector c;
  c.add("G;a_macro|ca|A|argon|0|0|0|b_macro;b_macro|cb|B|argon|1|1|1|a_macro,c_macro;c_macro|cc|C|teladi|2|2|2|");
  c.add("E;3");
  c.add("P;ship_macro|Ship|ID-1|b_macro|ship_m|player");
  const auto plan = build_plan(c);
  REQUIRE(plan.sectors.size() == 3);
  CHECK(plan.sectors[0].index == 1);
  CHECK(plan.sectors[2].index == 3);
  CHECK(plan.links.size() == 2);  // a-b (seen twice) and b-c
  CHECK(plan.ship_sector == 2);
  CHECK(plan.player_faction_ref != 0);
  // F33: the table depends on the galaxy only, never on which ship the player flies (a re-hosted session keeps the server's table; an index the
  // plan gave to the ship macro could already name another macro there, and the server keeps the old one)
  CHECK(std::none_of(plan.strings.begin(), plan.strings.end(), [](const auto& s) { return s.value == "ship_macro"; }));
  CHECK(plan.sectors[0].owner_ref == plan.sectors[1].owner_ref);
  CHECK(plan.sectors[0].owner_ref != plan.sectors[2].owner_ref);
  // string indices are unique and 1-based
  for (std::size_t i = 0; i < plan.strings.size(); ++i) CHECK(plan.strings[i].index == i + 1);
  CHECK(build_plan(MdCollector{}).sectors.empty());
}

TEST_CASE("build_plan indexes sectors by the rank of the SORTED macro, whatever order MD enumerated them in (M3-09)", "[authority]") {
  MdCollector c;
  c.add("G;c_macro|cc|C|teladi|2|2|2|a_macro;a_macro|ca|A|argon|0|0|0|c_macro;b_macro|cb|B|argon|1|1|1|");
  c.add("E;3");
  c.add("P;ship_macro|Ship|ID-1|c_macro|ship_m|player");
  const auto plan = build_plan(c);
  REQUIRE(plan.sectors.size() == 3);
  CHECK(plan.sectors[0].macro == "a_macro");
  CHECK(plan.sectors[0].index == 1);
  CHECK(plan.sectors[1].macro == "b_macro");
  CHECK(plan.sectors[2].macro == "c_macro");
  CHECK(plan.sectors[2].index == 3);
  CHECK(plan.ship_sector == 3);
  REQUIRE(plan.links.size() == 1);  // a-c, from either side
  CHECK(std::min(plan.links[0].from, plan.links[0].to) == 1);
  CHECK(std::max(plan.links[0].from, plan.links[0].to) == 3);
}

TEST_CASE("SaveFileWatcher waits until the file stops changing and can be opened", "[authority]") {
  TempDir dir;
  const auto file = dir.path / "x4mp_ckpt_0000000000000001.xml.gz";
  SaveFileWatcher w(file, 1000ms);
  const auto t0 = SaveFileWatcher::Clock::now();
  CHECK_FALSE(w.poll(t0));  // no file yet (the MD event fires before the game even created it)

  write_file(file, kGz);
  CHECK_FALSE(w.poll(t0 + 100ms));   // first sight
  CHECK_FALSE(w.poll(t0 + 600ms));   // stable, but not for long enough
  const std::string grown = kGz + "more data written by the game";
  write_file(file, grown);
  CHECK_FALSE(w.poll(t0 + 1200ms));  // changed again: the clock restarts
  CHECK_FALSE(w.poll(t0 + 2000ms));  // 800 ms stable
  CHECK(w.poll(t0 + 2300ms));        // 1100 ms stable
  CHECK(w.complete());
  CHECK(w.size() == grown.size());
}

TEST_CASE("SaveFileWatcher refuses a file that is not a gzip", "[authority]") {
  TempDir dir;
  const auto file = dir.path / "x4mp_ckpt_0000000000000002.xml.gz";
  write_file(file, "<savegame/>");
  SaveFileWatcher w(file, 0ms);
  const auto t0 = SaveFileWatcher::Clock::now();
  CHECK_FALSE(w.poll(t0));
  CHECK_FALSE(w.poll(t0 + 10ms));
  CHECK_FALSE(w.complete());
}

TEST_CASE("checkpoint save names", "[authority]") {
  CHECK(checkpoint_save_name(0x0123456789abcdefull) == "x4mp_ckpt_0123456789abcdef");
  CHECK(is_checkpoint_save_name("x4mp_ckpt_0123456789abcdef"));
  CHECK_FALSE(is_checkpoint_save_name("x4mp_ckpt_0123456789ABCDEF"));
  CHECK_FALSE(is_checkpoint_save_name("x4mp_ckpt_0123"));
  CHECK_FALSE(is_checkpoint_save_name("save_001"));
  CHECK_FALSE(is_checkpoint_save_name("x4mp_0123456789ab"));
  CHECK_FALSE(is_checkpoint_save_name("../x4mp_ckpt_0123456789abcdef"));
}

TEST_CASE("record_and_trim keeps the newest two checkpoint saves and never touches other files", "[authority]") {
  TempDir dir;
  const auto saves = dir.path / "saves";
  fs::create_directories(saves);
  const auto ledger = dir.path / "authority-saves.json";
  write_file(saves / "save_001.xml.gz", kGz);
  write_file(saves / "quicksave.xml.gz", kGz);
  write_file(saves / "x4mp_ckpt_ffffffffffffffff.xml.gz", kGz);  // looks like ours but was never recorded: untouched

  std::vector<std::string> names;
  for (std::uint64_t i = 1; i <= 4; ++i) {
    names.push_back(checkpoint_save_name(i));
    write_file(saves / (names.back() + ".xml.gz"), kGz);
    const auto removed = record_and_trim(ledger, saves, names.back(), 2);
    if (i <= 2) CHECK(removed.empty());
    if (i == 3) CHECK(removed == std::vector<std::string>{names[0]});
    if (i == 4) CHECK(removed == std::vector<std::string>{names[1]});
  }
  CHECK_FALSE(fs::exists(saves / (names[0] + ".xml.gz")));
  CHECK_FALSE(fs::exists(saves / (names[1] + ".xml.gz")));
  CHECK(fs::exists(saves / (names[2] + ".xml.gz")));
  CHECK(fs::exists(saves / (names[3] + ".xml.gz")));
  CHECK(fs::exists(saves / "save_001.xml.gz"));
  CHECK(fs::exists(saves / "quicksave.xml.gz"));
  CHECK(fs::exists(saves / "x4mp_ckpt_ffffffffffffffff.xml.gz"));
  CHECK(load_ledger(ledger) == std::vector<std::string>{names[2], names[3]});
}

TEST_CASE("a tampered ledger cannot make the janitor delete a foreign file", "[authority]") {
  TempDir dir;
  const auto saves = dir.path / "saves";
  fs::create_directories(saves);
  write_file(saves / "save_001.xml.gz", kGz);
  const auto ledger = dir.path / "authority-saves.json";
  write_file(ledger, R"({"v":1,"saves":["save_001","../save_001","x4mp_ckpt_0000000000000001","x4mp_ckpt_0000000000000002","x4mp_ckpt_0000000000000003"]})");
  CHECK(load_ledger(ledger).size() == 3);  // only valid names survive loading
  const auto removed = record_and_trim(ledger, saves, checkpoint_save_name(4), 2);
  CHECK(removed.size() == 2);
  CHECK(fs::exists(saves / "save_001.xml.gz"));
}

TEST_CASE("AuthorityState round-trips and tolerates garbage", "[authority]") {
  AuthorityState s;
  s.next_net_id = 7;
  s.spawned = true;
  s.host_net_id = 5;
  s.strings_sent = true;
  s.string_count = 12;
  s.string_floor = 18;
  s.checkpoints = 3;
  s.loaded_sha.assign(32, 0xAB);
  const auto back = AuthorityState::from_json(s.to_json());
  CHECK(back.next_net_id == 7);
  CHECK(back.spawned);
  CHECK(back.host_net_id == 5);  // M3-14: the host ship's net id survives a reload
  CHECK(back.strings_sent);
  CHECK(back.string_count == 12);
  CHECK(back.string_floor == 18);  // F33: survives the DLL reload between AuthorityAssign and the checkpoint
  CHECK(AuthorityState::from_json("{}").string_floor == 0);
  CHECK(back.checkpoints == 3);
  CHECK(back.loaded_sha == s.loaded_sha);

  const auto bad = AuthorityState::from_json("not json");
  CHECK(bad.next_net_id == 1);
  CHECK_FALSE(bad.spawned);
  CHECK(bad.host_net_id == 0);
  CHECK(AuthorityState::from_json(R"({"host_net_id":4294967295})").host_net_id == 0);  // the reserved id is never kept
  CHECK(bad.loaded_sha.empty());
  CHECK(AuthorityState::from_json(R"({"next_net_id":0,"loaded_sha":"abcd"})").next_net_id == 1);
  CHECK(AuthorityState::from_json(R"({"loaded_sha":"abcd"})").loaded_sha.empty());  // wrong length
}

TEST_CASE("the join payload carries the authority role, the admin password and the loaded-save seam", "[authority]") {
  const std::string sha(64, 'a');
  const auto r = x4mp::features::join::parse_join(
      R"({"v":1,"address":"127.0.0.1:47780","name":"Host","password":"","team":"auto","role":"authority","admin_password":"pw","loaded_save_sha256":")" + sha + R"("})");
  REQUIRE(r);
  CHECK(r->want_authority);
  CHECK(r->admin_password == "pw");
  CHECK(r->loaded_save_sha256.size() == 32);

  const auto plain = x4mp::features::join::parse_join(R"({"v":1,"address":"127.0.0.1","name":"P","loaded_save_sha256":"zz"})");
  REQUIRE(plain);
  CHECK_FALSE(plain->want_authority);
  CHECK(plain->loaded_save_sha256.empty());
}

TEST_CASE("F1c: forget_loaded_sha leaves no loaded-save claim for the next fresh join", "[authority][f1c]") {
  x4mp::session::MemoryStash stash;
  AuthorityState s;
  s.next_net_id = 9;
  s.loaded_sha.assign(32, 0xCD);
  stash.put(kStashKey, s.to_json());
  REQUIRE(AuthorityFlow::stored_loaded_sha(stash).size() == 32);  // what a join from the start menu used to send as loaded_save_sha256
  AuthorityFlow::forget_loaded_sha(stash);
  CHECK(AuthorityFlow::stored_loaded_sha(stash).empty());
  CHECK(AuthorityState::from_json(stash.get(kStashKey).value_or("")).next_net_id == 9);  // the rest of the authority state is kept
}

namespace {
std::vector<x4mp::authority::StringDesc> plan_strings(std::uint32_t n) {
  std::vector<x4mp::authority::StringDesc> v;
  for (std::uint32_t i = 1; i <= n; ++i) v.push_back({i, 0, "faction_" + std::to_string(i)});
  return v;
}
}  // namespace

TEST_CASE("F33: AuthorityAssign raises the floor, it survives the reload, and strings land above the server's table", "[authority]") {
  AuthorityState s;
  CHECK_FALSE(note_server_string_floor(s, 1));           // an empty server table: nothing to do
  CHECK_FALSE(note_server_string_floor(s, 0xFFFFFFFFu));  // the "unset" marker
  CHECK(note_server_string_floor(s, 19));                 // the server holds 1..18
  CHECK(s.string_floor == 18);
  CHECK(s.string_count == 18);
  CHECK(note_server_string_floor(s, 5));                  // never lowers
  CHECK(s.string_floor == 18);

  // the save load reloads the DLL between AuthorityAssign and the checkpoint: the flow restarts from the stash
  AuthorityState restored = AuthorityState::from_json(s.to_json());
  CHECK(restored.string_floor == 18);

  // the 17-string plan resolves against the (here still empty) known table above the floor, then the self-spawn macro is appended: it must clear the server's 18 entries
  GalaxyPlan plan;
  plan.strings = plan_strings(17);
  const auto sent = resolve_plan_strings(restored, plan);
  CHECK(restored.strings_sent);
  CHECK(sent.size() == 17);
  CHECK(sent.front().index == 19);  // above the server's 1..18
  CHECK(restored.string_count == 35);
  restored.string_count = 18;
  restored.known_strings.clear();
  std::vector<x4mp::authority::StringDesc> last;
  const auto send = [&](const std::vector<x4mp::authority::StringDesc>& add) {
    last = add;
    return true;
  };
  CHECK(append_string(restored.known_strings, restored.string_count, 1, "ship_arg_s_fighter_01_a_macro", send) == 19);
  CHECK(last.at(0).index == 19);
  CHECK(append_string(restored.known_strings, restored.string_count, 0, "x4mp_team_9", send) == 20);  // an avatar faction, same book
}

TEST_CASE("F33b: the known strings survive a DLL reload, so a known value is never sent again", "[authority]") {
  AuthorityState s;
  GalaxyPlan plan3;
  plan3.strings = plan_strings(3);
  (void)resolve_plan_strings(s, plan3);
  int sends = 0;
  const auto send = [&](const std::vector<x4mp::authority::StringDesc>&) {
    ++sends;
    return true;
  };
  CHECK(append_string(s.known_strings, s.string_count, 1, "avatar_macro", send) == 4);
  CHECK(sends == 1);
  AuthorityState reloaded = AuthorityState::from_json(s.to_json());  // the save load's DLL reload
  REQUIRE(reloaded.known_strings.size() == 4);
  CHECK(append_string(reloaded.known_strings, reloaded.string_count, 1, "avatar_macro", send) == 4);  // ship macro / avatar share the lookup
  CHECK(append_string(reloaded.known_strings, reloaded.string_count, 0, "faction_2", send) == 2);
  CHECK(sends == 1);
  CHECK(reloaded.string_count == 4);
  // the same value of another kind is another string
  CHECK(append_string(reloaded.known_strings, reloaded.string_count, 0, "avatar_macro", send) == 5);
  CHECK(sends == 2);
  // an old stash and garbage entries are tolerated
  CHECK(AuthorityState::from_json(R"({"string_count":3})").known_strings.empty());
  CHECK(AuthorityState::from_json(R"({"known_strings":[1,{"k":0,"v":"a","i":0},{"k":0,"v":"","i":2},{"k":0,"v":"b","i":2}]})").known_strings.size() == 1);
}

TEST_CASE("F33 follow-up: a failed StringTableAdd gives no reference (the self-spawn retries) and a later send succeeds", "[authority]") {
  std::vector<KnownString> known;
  std::uint32_t count = 18;
  int attempts = 0;
  bool link_ok = false;
  std::vector<x4mp::authority::StringDesc> last;
  const auto send = [&](const std::vector<x4mp::authority::StringDesc>& add) {
    ++attempts;
    if (!link_ok) return false;
    last = add;
    return true;
  };
  const std::string macro = "ship_arg_s_fighter_01_a_macro";
  CHECK(append_string(known, count, 1, macro, send) == 0);  // send failed: 0 = "do not spawn yet"
  CHECK(count == 18);
  CHECK(known.empty());
  CHECK(append_string(known, count, 1, macro, send) == 0);  // the next frame retries, still nothing recorded
  CHECK(attempts == 2);
  link_ok = true;
  CHECK(append_string(known, count, 1, macro, send) == 19);
  CHECK(count == 19);
  REQUIRE(last.size() == 1);
  CHECK(last[0].index == 19);
  CHECK(last[0].value == macro);
  CHECK(append_string(known, count, 1, macro, send) == 19);  // known now: no second send
  CHECK(attempts == 3);
  CHECK(append_string(known, count, 1, "", send) == 0);  // an empty value is never a reference
}

namespace {
GalaxyPlan make_plan() {
  GalaxyPlan plan;
  plan.strings = {{1, 0, "player"}, {2, 0, "argon"}, {3, 0, "teladi"}};
  plan.player_faction_ref = 1;
  x4mp::authority::SectorDesc a;
  a.index = 1;
  a.owner_ref = 2;
  x4mp::authority::SectorDesc b;
  b.index = 2;
  b.owner_ref = 3;
  x4mp::authority::SectorDesc c;
  c.index = 3;  // unowned
  plan.sectors = {a, b, c};
  return plan;
}
}  // namespace

TEST_CASE("F33b: with an empty server table the plan keeps its own indices 1..N and sends them all", "[authority]") {
  AuthorityState s;
  auto plan = make_plan();
  const auto sent = resolve_plan_strings(s, plan);
  REQUIRE(sent.size() == 3);
  for (std::uint32_t i = 0; i < 3; ++i) {
    CHECK(sent[i].index == i + 1);
    CHECK(plan.strings[i].index == i + 1);
  }
  CHECK(plan.player_faction_ref == 1);
  CHECK(plan.sectors[0].owner_ref == 2);
  CHECK(plan.sectors[1].owner_ref == 3);
  CHECK(plan.sectors[2].owner_ref == 0);
  CHECK(s.string_count == 3);
  CHECK(s.known_strings.size() == 3);
  // asking again sends nothing
  auto again = make_plan();
  CHECK(resolve_plan_strings(s, again).empty());
}

TEST_CASE("F33b: a restored server table reuses known indices, appends new values above it and remaps every ref", "[authority]") {
  AuthorityState s;
  // the server holds: 1 player, 2 argon is NOT there; index 2 holds "paranid", index 3 holds "argon", teladi is new, 7 is an avatar macro
  for (const x4mp::authority::StringDesc& e : std::vector<x4mp::authority::StringDesc>{{1, 0, "player"}, {2, 0, "paranid"}, {3, 0, "argon"}, {7, 1, "ship_x_macro"}}) {
    CHECK(merge_server_string(s, e));
  }
  CHECK(s.string_count == 7);
  auto plan = make_plan();  // player 1, argon 2, teladi 3
  const auto sent = resolve_plan_strings(s, plan);
  REQUIRE(sent.size() == 1);  // only teladi is new
  CHECK(sent[0].index == 8);
  CHECK(sent[0].value == "teladi");
  CHECK(plan.player_faction_ref == 1);
  CHECK(plan.sectors[0].owner_ref == 3);  // argon moved from 2 to the server's 3
  CHECK(plan.sectors[1].owner_ref == 8);  // teladi above the table
  CHECK(plan.sectors[2].owner_ref == 0);
  CHECK(plan.strings[1].index == 3);
  CHECK(s.string_count == 8);
  for (const auto& e : sent) CHECK(e.index > 7);  // nothing is sent at an index the server holds

  // the server's player index differs too
  AuthorityState t;
  CHECK(merge_server_string(t, {4, 0, "player"}));
  auto plan2 = make_plan();
  (void)resolve_plan_strings(t, plan2);
  CHECK(plan2.player_faction_ref == 4);
  // a kind is part of the key: a macro named "argon" is not the faction
  AuthorityState u;
  CHECK(merge_server_string(u, {1, 1, "argon"}));
  auto plan3 = make_plan();
  const auto sent3 = resolve_plan_strings(u, plan3);
  CHECK(sent3.size() == 3);
  CHECK(sent3.front().index == 2);
}

TEST_CASE("F33b: the server's table chunks merge (first value per index wins), raise the counter and survive the stash", "[authority]") {
  AuthorityState s;
  const auto chunk1 = x4mp::authority::encode_string_table_add({{1, 0, "player"}, {2, 0, "argon"}});
  const auto chunk2 = x4mp::authority::encode_string_table_add({{2, 0, "other"}, {5, 1, "m"}, {0, 0, "bad"}});
  for (const auto& chunk : {chunk1, chunk2}) {
    for (const auto& e : x4mp::authority::parse_string_table_add(chunk)) (void)merge_server_string(s, e);
  }
  REQUIRE(s.known_strings.size() == 3);
  CHECK(find_known_string(s.known_strings, 0, "argon") == 2);
  CHECK(find_known_string(s.known_strings, 0, "other") == 0);  // index 2 kept its first value
  CHECK(s.string_count == 5);
  CHECK(x4mp::authority::parse_string_table_add(std::vector<std::uint8_t>{1, 2, 3}).empty());  // garbage is ignored
  const auto reloaded = AuthorityState::from_json(s.to_json());
  CHECK(reloaded.string_count == 5);
  REQUIRE(reloaded.known_strings.size() == 3);
  CHECK(find_known_string(reloaded.known_strings, 1, "m") == 5);
}
