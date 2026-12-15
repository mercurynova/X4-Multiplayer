// M3-11 avatars: the pure plan/binder/records logic and the AvatarDirector over a fake world (no game, no session).
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <map>
#include <set>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "features/avatars/avatar_director.h"
#include "features/avatars/avatar_hub.h"
#include "features/avatars/avatar_plan.h"
#include "features/avatars/avatar_wire.h"

using namespace x4mp::features::avatars;
namespace auth = x4mp::authority;

namespace {

struct FakeObj {
  std::string macro, owner, name, idcode;
  std::uint64_t sector = 0;
  Pose pose;
  bool active = true;
};

// A fake world + session behind IAvatarEnv. Component ids change on renumber() like on a save load.
struct FakeEnv final : IAvatarEnv {
  bool ready = true, factions = true, net = true, enumeration = true;
  std::map<std::uint64_t, FakeObj> objs;
  std::uint64_t next_id = 5000;
  std::uint64_t player_ship = 1;  // never removable
  HostPlace host{900, {1000, 0, 2000, 0.5, 0, 0}};
  std::map<std::string, std::uint64_t> sector_by_macro{{"sec_a", 900}, {"sec_b", 901}};
  std::map<std::string, std::uint16_t> index_by_macro{{"sec_a", 1}, {"sec_b", 2}};
  std::map<std::uint16_t, std::string> macro_by_index{{1, "sec_a"}, {2, "sec_b"}};
  int spawn_fail_budget = 0;
  std::uint32_t next_net = 1;
  double gt = 5000.0;

  struct SafeAsk { std::uint32_t seq; std::uint64_t sector; Pose wanted; double radius; };
  struct DressAsk { std::uint32_t seq; std::uint64_t id; std::string name; StarterSpec starter; int min_hull; };
  std::vector<SafeAsk> safe_asks;
  std::vector<DressAsk> dress_asks;
  std::vector<std::vector<auth::SpawnEntity>> spawns_sent;
  std::vector<std::pair<std::uint32_t, std::uint16_t>> controllers;
  struct OwnerSent { std::uint32_t net; std::uint16_t team; std::string faction; };
  std::vector<OwnerSent> owners_sent;
  int set_owner_calls = 0;
  bool owner_fails = false;
  std::vector<std::vector<VelHint>> velocities;
  std::vector<std::uint64_t> removed;
  std::string saved;
  std::vector<std::string> logs;
  int spawn_calls = 0;
  std::map<std::string, std::uint32_t> strings;

  bool game_ready() override { return ready; }
  bool factions_ready() override { return factions; }
  std::string faction_of_team(std::uint16_t team) override { return team == 0 ? "" : "x4mp_team_" + std::to_string(team); }
  std::optional<HostPlace> host_place() override { return host; }
  std::uint64_t sector_id_of_index(std::uint16_t i) override {
    const auto it = macro_by_index.find(i);
    return it == macro_by_index.end() ? 0 : sector_by_macro[it->second];
  }
  std::uint64_t sector_id_of_macro(const std::string& m) override {
    const auto it = sector_by_macro.find(m);
    return it == sector_by_macro.end() ? 0 : it->second;
  }
  std::string sector_macro_of_id(std::uint64_t id) override {
    for (const auto& [m, i] : sector_by_macro) {
      if (i == id) return m;
    }
    return {};
  }
  std::uint16_t sector_index_of_macro(const std::string& m) override {
    const auto it = index_by_macro.find(m);
    return it == index_by_macro.end() ? 0 : it->second;
  }
  std::uint64_t spawn(const std::string& macro, std::uint64_t sector, const Pose& pose, const std::string& owner) override {
    ++spawn_calls;
    if (spawn_fail_budget > 0) {
      --spawn_fail_budget;
      return 0;
    }
    const auto id = next_id++;
    objs[id] = {macro, owner, "", "IDC-" + std::to_string(id % 997), sector, pose, true};
    return id;
  }
  void activate(std::uint64_t id, bool a) override {
    if (auto it = objs.find(id); it != objs.end()) it->second.active = a;
  }
  bool set_owner(std::uint64_t id, const std::string& f) override {
    ++set_owner_calls;
    if (owner_fails || !objs.count(id)) return false;
    objs[id].owner = f;
    return true;
  }
  bool send_owner(std::uint32_t n, std::uint16_t t, const std::string& f) override {
    owners_sent.push_back({n, t, f});
    return true;
  }
  bool report_active = false;  // M3-28: the fake game offers an isactive read-back
  std::optional<bool> is_active(std::uint64_t id) override {
    if (!report_active || !objs.count(id)) return std::nullopt;
    return objs[id].active;
  }
  bool valid(std::uint64_t id) override { return objs.count(id) != 0; }
  std::string idcode(std::uint64_t id) override { return objs.count(id) ? objs[id].idcode : ""; }
  bool read_pose(std::uint64_t id, std::uint64_t& sector, Pose& pose) override {
    const auto it = objs.find(id);
    if (it == objs.end()) return false;
    sector = it->second.sector;
    pose = it->second.pose;
    return true;
  }
  std::set<std::uint64_t> highway;  // M3-34: ships the fake game has in a highway context
  bool in_highway(std::uint64_t id) override { return highway.count(id) != 0; }
  bool set_pose(std::uint64_t id, std::uint64_t sector, const Pose& pose) override {
    const auto it = objs.find(id);
    if (it == objs.end()) return false;
    it->second.sector = sector;
    it->second.pose = pose;
    pose_log.push_back({id, sector, pose});
    return true;
  }
  struct PoseSet { std::uint64_t id; std::uint64_t sector; Pose pose; };
  std::vector<PoseSet> pose_log;  // every set_pose, in order (M3-31)
  bool remove(std::uint64_t id) override {
    if (id == player_ship || !objs.count(id)) return false;
    objs.erase(id);
    removed.push_back(id);
    return true;
  }
  std::optional<std::vector<Candidate>> team_candidates() override {
    if (!enumeration) return std::nullopt;
    std::vector<Candidate> out;
    for (const auto& [id, o] : objs) {
      if (o.owner.rfind("x4mp_team_", 0) == 0) out.push_back({id, o.idcode, o.name, o.owner, o.pose});
    }
    return out;
  }
  void ask_safepos(std::uint32_t seq, std::uint64_t sector, const Pose& w, double r) override { safe_asks.push_back({seq, sector, w, r}); }
  void ask_dress(std::uint32_t seq, std::uint64_t id, const std::string& name, const StarterSpec& st, int mh) override {
    dress_asks.push_back({seq, id, name, st, mh});
    if (auto it = objs.find(id); it != objs.end()) it->second.name = name;  // MD would do this
  }
  void send_velocity(const std::vector<VelHint>& h) override { velocities.push_back(h); }
  std::vector<std::string> speed_log;  // F23b: every publish_speeds() payload
  void publish_speeds(std::string_view json) override { speed_log.emplace_back(json); }
  bool net_ready() override { return net; }
  std::uint32_t alloc_net_id() override { return next_net++; }
  std::uint32_t string_ref(StrKind k, const std::string& v) override {
    const std::string key = std::to_string(static_cast<int>(k)) + v;
    if (!strings.count(key)) strings[key] = static_cast<std::uint32_t>(strings.size() + 1);
    return strings[key];
  }
  double game_time() override { return gt; }
  bool send_spawn(const std::vector<auth::SpawnEntity>& e, double) override {
    spawns_sent.push_back(e);
    return true;
  }
  bool send_controller(std::uint32_t n, std::uint16_t p) override {
    controllers.emplace_back(n, p);
    return true;
  }
  void save_records(const std::string& t) override { saved = t; }
  void log(LogLevel, const std::string& t) override { logs.push_back(t); }

  // a save load: every id changes, positions and idcodes stay
  void renumber() {
    std::map<std::uint64_t, FakeObj> n;
    for (auto& [id, o] : objs) n[id + 70000] = o;
    objs = std::move(n);
  }
  [[nodiscard]] std::size_t count_owned(const std::string& owner) const {
    return static_cast<std::size_t>(std::count_if(objs.begin(), objs.end(), [&](const auto& kv) { return kv.second.owner == owner; }));
  }
};

RosterIn roster_with(std::initializer_list<std::pair<int, std::pair<const char*, int>>> players, bool full = true) {
  RosterIn r;
  r.full = full;
  for (const auto& [id, np] : players) {
    RosterRow row;
    row.id = static_cast<std::uint16_t>(id);
    row.name = np.first;
    row.team = static_cast<std::uint16_t>(np.second);
    r.players.push_back(row);
  }
  return r;
}

PlayerShipReq request(int player) {
  PlayerShipReq q;
  q.player_id = static_cast<std::uint16_t>(player);
  q.ship_macro = "ship_arg_s_fighter_01_a_macro";
  return q;
}

struct Clock {
  double t = 0;
};

void run(AvatarDirector& d, Clock& c, double seconds) {
  const int frames = static_cast<int>(seconds * 60);
  for (int i = 0; i < frames; ++i) {
    c.t += 1.0 / 60.0;
    d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
  }
}

// provisions player `p` (team t) completely: request, step, MD answers with `safe`
std::uint64_t provision(AvatarDirector& d, FakeEnv& env, Clock& c, int p, int team, const char* name) {
  d.on_roster(roster_with({{p, {name, team}}}, false));
  d.on_player_ship(request(p));
  run(d, c, 0.1);
  REQUIRE_FALSE(env.safe_asks.empty());
  d.on_safepos(env.safe_asks.back().seq, true, {env.safe_asks.back().wanted.x + 1, env.safe_asks.back().wanted.y, env.safe_asks.back().wanted.z, 0, 0, 0});
  run(d, c, 0.1);
  const auto v = d.views();
  const auto it = std::find_if(v.begin(), v.end(), [&](const auto& x) { return x.rec.player_id == p; });
  REQUIRE(it != v.end());
  REQUIRE(it->local_id != 0);
  return it->local_id;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------
TEST_CASE("avatars.plan: settings and the single starter resolution", "[avatars]") {
  AvatarSettings s;
  CHECK(resolve_starter(s, 1).macro == "ship_arg_s_fighter_01_a_macro");
  CHECK(resolve_starter(s, 1).basic_loadout);
  CHECK(resolve_starter(s, 1).loadout.empty());
  CHECK(s.apply("Avatars.StarterShipMacro", "ship_par_s_fighter_01_a_macro"));
  CHECK(s.apply("Avatars.StarterLoadout", "scenario_basic_fighter"));
  const auto st = resolve_starter(s, 2);
  CHECK(st.macro == "ship_par_s_fighter_01_a_macro");
  CHECK(st.loadout == "scenario_basic_fighter");
  CHECK_FALSE(st.basic_loadout);
  CHECK(s.apply("Avatars.StarterShipMacro", "Bad Macro!"));  // invalid -> back to the default
  CHECK(resolve_starter(s, 1).macro == "ship_arg_s_fighter_01_a_macro");
  CHECK(s.apply("Avatars.SpawnOffsetMeters", "450"));
  CHECK(s.spawn_offset_m == 450.0);
  CHECK(s.apply("Avatars.SpawnOffsetMeters", "7"));  // below the range
  CHECK(s.spawn_offset_m == kDefaultSpawnOffsetM);
  CHECK_FALSE(s.apply("Mods.Whatever", "x"));
}

TEST_CASE("avatars.plan: names, placement and kinds", "[avatars]") {
  CHECK(avatar_name("Alice") == "[MP] Alice");
  CHECK(avatar_name("") == "[MP] Player");
  CHECK(avatar_name(std::string(100, 'x')).size() == kAvatarNamePrefix.size() + 48);
  const Pose host{100, 50, -20, 1, 0, 0};
  std::set<std::pair<int, int>> spots;
  for (std::uint16_t p = 1; p <= 8; ++p) {
    const Pose a = place_near(host, 300, p);
    const double dx = a.x - host.x, dz = a.z - host.z;
    const double d = std::sqrt(dx * dx + dz * dz);
    CHECK(d >= 299.9);
    CHECK(d <= 600.1);
    spots.insert({static_cast<int>(a.x), static_cast<int>(a.z)});
  }
  CHECK(spots.size() == 8);
  CHECK(ship_kind_of_macro("ship_arg_s_fighter_01_a_macro") == 2);
  CHECK(ship_kind_of_macro("ship_arg_m_trans_container_01_a_macro") == 3);
  CHECK(ship_kind_of_macro("ship_arg_xl_carrier_01_a_macro") == 5);
  CHECK(ship_kind_of_macro("ship_arg_xs_spacesuit_01_a_macro") == 1);
}

TEST_CASE("avatars.plan: records round trip and tolerate garbage", "[avatars]") {
  Record r;
  r.player_id = 3;
  r.team = 2;
  r.net_id = 17;
  r.name = "[MP] Bob|x";
  r.macro = "ship_arg_s_fighter_01_a_macro";
  r.idcode = "ABC-123";
  r.owner = "x4mp_team_2";
  r.sector_macro = "sec_a";
  r.pose = {1.5, -2.25, 3000, 0.1, 0.2, 0.3};
  r.online = true;
  auto text = records_to_text({r});
  text += "A|bad line\nA|0|1|1|0|m|i|o|s|0|0|0|0|0|0|n\n";
  const auto parsed = records_from_text(text);
  REQUIRE(parsed.header_ok);
  CHECK(parsed.bad_lines == 2);
  REQUIRE(parsed.records.size() == 1);
  Record expect = r;
  expect.name = "[MP] Bobx";  // '|' is not allowed inside a field
  CHECK(parsed.records[0] == expect);
  CHECK_FALSE(records_from_text("something else\nA|1").header_ok);
}

TEST_CASE("avatars.binder: idcode match after ids changed, nearest, never twice", "[avatars]") {
  const auto rec = [](int p, const char* idc, Pose pose) {
    Record r;
    r.player_id = static_cast<std::uint16_t>(p);
    r.name = "[MP] P" + std::to_string(p);
    r.owner = "x4mp_team_1";
    r.idcode = idc;
    r.pose = pose;
    return r;
  };
  const auto cand = [](std::uint64_t id, const char* idc, const char* name, Pose pose, const char* owner = "x4mp_team_1") {
    return Candidate{id, idc, name, owner, pose};
  };
  SECTION("by idcode, other objects ignored") {
    const auto res = bind_records({rec(1, "AAA-111", {}), rec(2, "BBB-222", {})},
                                  {cand(9, "BBB-222", "[MP] P2", {}), cand(8, "AAA-111", "[MP] P1", {}), cand(7, "ZZZ", "[MP] P3", {})});
    REQUIRE(res.bound.size() == 2);
    CHECK(res.bound[0] == std::pair<std::size_t, std::uint64_t>{0, 8});
    CHECK(res.bound[1] == std::pair<std::size_t, std::uint64_t>{1, 9});
    CHECK(res.lost.empty());
    CHECK(res.strays == std::vector<std::uint64_t>{7});
  }
  SECTION("two candidates with the same idcode: the nearest wins, the other is a stray") {
    const auto res = bind_records({rec(1, "AAA-111", {100, 0, 0, 0, 0, 0})},
                                  {cand(8, "AAA-111", "[MP] P1", {5000, 0, 0, 0, 0, 0}), cand(9, "AAA-111", "[MP] P1", {101, 0, 0, 0, 0, 0})});
    REQUIRE(res.bound.size() == 1);
    CHECK(res.bound[0].second == 9);
    CHECK(res.strays == std::vector<std::uint64_t>{8});
  }
  SECTION("the name was never applied: idcode alone binds; name alone binds too") {
    const auto res = bind_records({rec(1, "AAA-111", {}), rec(2, "BBB-222", {})},
                                  {cand(8, "AAA-111", "Argon Elite", {}), cand(9, "OTHER", "[MP] P2", {})});
    CHECK(res.bound.size() == 2);
  }
  SECTION("a wrong owner never binds; nothing found = lost") {
    const auto res = bind_records({rec(1, "AAA-111", {})}, {cand(8, "AAA-111", "[MP] P1", {}, "player")});
    CHECK(res.bound.empty());
    CHECK(res.lost == std::vector<std::size_t>{0});
  }
}

// ---------------------------------------------------------------------------------------------------------------------------
TEST_CASE("avatars.director: provisioning on PlayerShip", "[avatars]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));

  SECTION("waits for the team factions, then asks for a safe spot and spawns there") {
    env.factions = false;
    d.on_player_ship(request(2));
    run(d, c, 0.5);
    CHECK(env.safe_asks.empty());
    CHECK(env.spawn_calls == 0);
    env.factions = true;
    run(d, c, 0.1);
    REQUIRE(env.safe_asks.size() == 1);
    CHECK(env.safe_asks[0].sector == 900);  // the host's sector
    CHECK(env.safe_asks[0].radius == AvatarDirector::kSafePosRadiusM);
    const double dx = env.safe_asks[0].wanted.x - env.host.pose.x, dz = env.safe_asks[0].wanted.z - env.host.pose.z;
    CHECK(std::sqrt(dx * dx + dz * dz) >= 299.9);
    d.on_safepos(env.safe_asks[0].seq, true, {env.safe_asks[0].wanted.x + 40, 0, env.safe_asks[0].wanted.z, 0, 0, 0});
    run(d, c, 0.1);
    REQUIRE(env.spawn_calls == 1);
    const auto& obj = env.objs.begin()->second;
    CHECK(obj.owner == "x4mp_team_1");
    CHECK(obj.macro == "ship_arg_s_fighter_01_a_macro");
    CHECK_FALSE(obj.active);  // inert
    CHECK(obj.pose.x == env.safe_asks[0].wanted.x + 40);  // the MD safe position, not the raw offset
    REQUIRE(env.dress_asks.size() == 1);
    CHECK(env.dress_asks[0].name == "[MP] Alice");
    CHECK(env.dress_asks[0].min_hull == 100);
    CHECK(env.dress_asks[0].starter.basic_loadout);  // early-game loadout, never the spawn default
    REQUIRE(env.spawns_sent.size() == 1);
    const auto& e = env.spawns_sent[0][0];
    CHECK(e.origin == auth::SpawnOrigin::PlayerShip);
    CHECK(e.controller_player == 2);
    CHECK(e.owner_player == 2);
    CHECK(e.owner_team == 1);
    CHECK(e.name == "[MP] Alice");
    CHECK(e.net_id == 1);
    CHECK(e.sector == 1);
    CHECK(e.kind == auth::SpawnKind::ShipS);
    CHECK_FALSE(e.idcode.empty());
  }

  SECTION("the configured starter macro and loadout are used") {
    AvatarSettings s;
    s.apply("Avatars.StarterShipMacro", "ship_par_s_fighter_01_a_macro");
    s.apply("Avatars.StarterLoadout", "scenario_basic_fighter");
    d.set_settings(s);
    provision(d, env, c, 2, 1, "Alice");
    CHECK(env.objs.begin()->second.macro == "ship_par_s_fighter_01_a_macro");
    CHECK(env.dress_asks.at(0).starter.loadout == "scenario_basic_fighter");
    CHECK_FALSE(env.dress_asks.at(0).starter.basic_loadout);
  }

  SECTION("no MD answer: after the timeout it spawns at the wanted spot") {
    d.on_player_ship(request(2));
    run(d, c, 0.2);
    REQUIRE(env.safe_asks.size() == 1);
    run(d, c, AvatarDirector::kSafePosTimeoutS + 0.5);
    CHECK(env.spawn_calls == 1);
    CHECK(d.stats().safepos_timeouts == 1);
  }

  SECTION("a failing spawn is retried a bounded number of times") {
    env.spawn_fail_budget = 100;
    d.on_player_ship(request(2));
    run(d, c, 0.2);
    d.on_safepos(env.safe_asks[0].seq, true, env.safe_asks[0].wanted);
    run(d, c, 60);
    CHECK(env.spawn_calls == AvatarDirector::kMaxSpawnTries);
    CHECK(env.objs.empty());
    CHECK(env.spawns_sent.empty());
  }

  SECTION("the same player asking again gets the SAME avatar (refresh, no second ship)") {
    const auto id = provision(d, env, c, 2, 1, "Alice");
    REQUIRE(env.spawns_sent.size() == 1);
    d.on_player_ship(request(2));
    run(d, c, 0.2);
    CHECK(env.spawn_calls == 1);
    CHECK(env.objs.size() == 1);
    REQUIRE(env.spawns_sent.size() == 2);
    CHECK(env.spawns_sent[1][0].net_id == env.spawns_sent[0][0].net_id);
    CHECK(env.spawns_sent[1][0].controller_player == 2);
    CHECK(d.views()[0].local_id == id);
  }

  SECTION("two players get two ships, two net ids, different spots") {
    d.on_roster(roster_with({{3, {"Bob", 2}}}, false));
    provision(d, env, c, 2, 1, "Alice");
    provision(d, env, c, 3, 2, "Bob");
    CHECK(env.objs.size() == 2);
    CHECK(env.count_owned("x4mp_team_1") == 1);
    CHECK(env.count_owned("x4mp_team_2") == 1);
    CHECK(env.spawns_sent[0][0].net_id != env.spawns_sent[1][0].net_id);
  }
}

TEST_CASE("avatars.director: driving from relayed PlayerState, velocity hint, parking", "[avatars]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");
  const auto net = env.spawns_sent.at(0).at(0).net_id;

  // 100 m/s along +x in sector 1 (index 1 = sec_a = 900), 20 Hz states, server time = c.t
  std::uint16_t feed_sector = 1;
  const auto feed = [&](double secs) {
    const int frames = static_cast<int>(secs * 60);
    for (int i = 0; i < frames; ++i) {
      c.t += 1.0 / 60.0;
      if (i % 3 == 0) {
        PlayerStateIn s;
        s.net_id = net;
        s.sector = feed_sector;
        s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
        s.pose = {2000 + 100.0 * c.t, 0, 0, 0, 0, 0};
        d.on_player_state(s, s.sample_time_us);
      }
      d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
    }
  };
  feed(3.0);
  CHECK(env.objs[id].sector == 900);
  const double expected = 2000 + 100.0 * (c.t - 0.15);  // interpolation delay ~100..150 ms
  CHECK(std::fabs(env.objs[id].pose.x - expected) < 25.0);
  CHECK(d.stats().set_pose_calls > 100);
  REQUIRE_FALSE(env.velocities.empty());
  CHECK(env.velocities.back().at(0).id == id);
  CHECK(std::fabs(env.velocities.back().at(0).vx - 100.0) < 15.0);
  // about 5 hint batches per second
  CHECK(env.velocities.size() >= 10);
  CHECK(env.velocities.size() <= 20);

  SECTION("a gate jump moves it to the other sector") {
    PlayerStateIn s;
    s.net_id = net;
    s.sector = 2;
    s.flags = x4mp::ghost::kTeleport;
    s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6) + 50'000;
    s.pose = {10, 0, 0, 0, 0, 0};
    d.on_player_state(s, s.sample_time_us);
    feed_sector = 2;
    feed(1.0);
    CHECK(env.objs[id].sector == 901);
    CHECK(d.views()[0].rec.sector_macro == "sec_b");
  }

  SECTION("leaving parks it: controller 0, no more driving, stays where it is") {
    const Pose where = env.objs[id].pose;
    RosterIn gone;
    gone.removed = {2};
    d.on_roster(gone);
    REQUIRE(env.controllers.size() == 1);
    CHECK(env.controllers[0] == std::pair<std::uint32_t, std::uint16_t>{net, 0});
    const auto calls = d.stats().set_pose_calls;
    PlayerStateIn s;  // a late state after the leave is ignored
    s.net_id = net;
    s.sector = 1;
    s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
    s.pose = {99999, 0, 0, 0, 0, 0};
    d.on_player_state(s, s.sample_time_us);
    run(d, c, 1.0);
    CHECK(d.stats().set_pose_calls == calls);
    CHECK(env.objs[id].pose.x == where.x);
    CHECK(d.views()[0].rec.online == false);
    // something pushes the parked ship: it is snapped back
    env.objs[id].pose.x += 40;
    run(d, c, 1.5);
    CHECK(std::fabs(env.objs[id].pose.x - where.x) < 0.01);
    CHECK(d.stats().repairs >= 1);
    // the rejoin: PlayerShip again -> same ship, controller restored
    d.on_player_ship(request(2));
    run(d, c, 0.2);
    CHECK(env.objs.size() == 1);
    CHECK(env.spawns_sent.back()[0].controller_player == 2);
  }

  SECTION("leaving queues exactly one zero-velocity hint and the parked ship is not repaired again and again (M3-20)") {
    const std::size_t before = env.velocities.size();
    RosterIn gone;
    gone.removed = {2};
    d.on_roster(gone);
    run(d, c, 3.0);
    int zero_hints = 0, nonzero_after = 0;
    for (std::size_t i = before; i < env.velocities.size(); ++i) {
      for (const auto& h : env.velocities[i]) {
        if (h.id != id) continue;
        if (h.vx == 0 && h.vy == 0 && h.vz == 0) ++zero_hints;
        else ++nonzero_after;
      }
    }
    CHECK(zero_hints == 1);
    CHECK(nonzero_after == 0);
    // the game keeps moving a ship that has a velocity; with the zero hint it only settles within the tolerance: no repair
    env.objs[id].pose.x += 1.0;
    run(d, c, 3.0);
    CHECK(d.stats().repairs == 0);
    // a real push is snapped back once and stops again (one more zero hint), the counter stays at 1
    env.objs[id].pose.x += 40;
    run(d, c, 3.0);
    CHECK(d.stats().repairs == 1);
    int zero_after_repair = 0;
    for (std::size_t i = before; i < env.velocities.size(); ++i) {
      for (const auto& h : env.velocities[i]) zero_after_repair += (h.id == id && h.vx == 0 && h.vy == 0 && h.vz == 0) ? 1 : 0;
    }
    CHECK(zero_after_repair == 2);
  }

  SECTION("F23b: a parked avatar stays in the speed readout as 0 m/s (not gated), well past the stale time") {
    RosterIn gone;
    gone.removed = {2};
    d.on_roster(gone);
    run(d, c, 4.0);
    REQUIRE_FALSE(env.speed_log.empty());
    const std::string& j = env.speed_log.back();
    CHECK(j.find("\"s\":0,") != std::string::npos);
    CHECK(j.find("\"g\":0") != std::string::npos);
    CHECK(j.find("\"id\":\"" + std::to_string(id) + "\"") != std::string::npos);
  }

  SECTION("a node in its resume grace is suspended, not parked") {
    RosterIn r;
    RosterRow row;
    row.id = 2;
    row.name = "Alice";
    row.team = 1;
    row.online = false;
    r.players = {row};
    d.on_roster(r);
    CHECK(env.controllers.empty());
    CHECK(d.views()[0].suspended);
    const auto calls = d.stats().set_pose_calls;
    feed(0.5);
    CHECK(d.stats().set_pose_calls == calls);
    row.online = true;
    r.players = {row};
    d.on_roster(r);
    feed(0.5);
    CHECK(d.stats().set_pose_calls > calls);
  }

  SECTION("a full roster without the player parks it") {
    d.on_roster(roster_with({{9, {"Zed", 1}}}));
    CHECK(env.controllers.size() == 1);
  }
}

TEST_CASE("avatars.director: EntityDespawn{Removed} goes through the guarded remove", "[avatars]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");
  const auto net = env.spawns_sent.at(0).at(0).net_id;

  SECTION("other reasons and unknown ids are ignored") {
    d.on_despawn({{{net, 2}, {9999, kDespawnRemoved}}});
    CHECK(env.objs.count(id) == 1);
    CHECK(env.removed.empty());
  }
  SECTION("Removed removes the avatar's ship and forgets it") {
    d.on_despawn({{{net, kDespawnRemoved}}});
    CHECK(env.objs.count(id) == 0);
    CHECK(env.removed == std::vector<std::uint64_t>{id});
    CHECK(d.size() == 0);
  }
  SECTION("when the guard refuses (it is the player's ship) nothing is removed") {
    env.player_ship = id;  // pretend this ship is the player's own
    d.on_despawn({{{net, kDespawnRemoved}}});
    CHECK(env.objs.count(id) == 1);
    CHECK(d.stats().remove_refused == 1);
  }
}

TEST_CASE("avatars.director: rebind after a save load, no duplicates", "[avatars]") {
  FakeEnv env;
  std::string saved;
  std::uint64_t id = 0;
  std::uint32_t net = 0;
  {
    AvatarDirector d(env);
    Clock c;
    d.on_roster(roster_with({{2, {"Alice", 1}}, {3, {"Bob", 2}}}));
    id = provision(d, env, c, 2, 1, "Alice");
    provision(d, env, c, 3, 2, "Bob");
    net = env.spawns_sent.at(0).at(0).net_id;
    RosterIn gone;
    gone.removed = {3};
    d.on_roster(gone);
    d.persist_now();
    saved = env.saved;
    REQUIRE(env.objs.size() == 2);
  }
  const auto spawns_before = env.spawn_calls;

  SECTION("every id changed: the binder finds both ships by idcode") {
    env.renumber();
    env.spawns_sent.clear();
    AvatarDirector d2(env);
    d2.load_records(records_from_text(saved).records);
    CHECK(d2.rebind_pending());
    Clock c;
    run(d2, c, 0.5);
    CHECK_FALSE(d2.rebind_pending());
    CHECK(env.spawn_calls == spawns_before);  // nothing respawned
    CHECK(env.objs.size() == 2);
    const auto views = d2.views();
    REQUIRE(views.size() == 2);
    for (const auto& v : views) {
      CHECK(v.stage == AvatarDirector::Stage::Live);
      CHECK(env.objs.count(v.local_id) == 1);
      CHECK(v.local_id >= 70000);
    }
    CHECK(d2.stats().bound == 2);
    // both are announced again (the server may have lost its mirror), the parked one with controller 0
    REQUIRE(env.spawns_sent.size() == 2);
    std::map<std::uint32_t, std::uint16_t> ctrl;
    for (const auto& m : env.spawns_sent) ctrl[m[0].net_id] = m[0].controller_player;
    CHECK(ctrl.at(net) == 2);  // Alice was connected when the records were written (the roster parks her if she is gone)
    CHECK(ctrl.size() == 2);
    for (const auto& [n, p] : ctrl) {
      if (n != net) CHECK(p == 0);  // Bob was parked
    }
  }

  SECTION("the registry kept the ids (same universe): adopted after the idcode and name check") {
    AvatarDirector d2(env);
    const auto views_before = env.objs;
    std::vector<std::pair<std::uint16_t, std::uint64_t>> hints;
    for (const auto& [oid, o] : views_before) hints.emplace_back(o.owner == "x4mp_team_1" ? 2 : 3, oid);
    d2.load_records(records_from_text(saved).records, hints);
    Clock c;
    run(d2, c, 0.5);
    CHECK(env.spawn_calls == spawns_before);
    CHECK(d2.stats().bound == 2);
    bool alice = false;
    for (const auto& v : d2.views()) alice = alice || (v.rec.player_id == 2 && v.local_id == id);
    CHECK(alice);
  }

  SECTION("a ship that disappeared is respawned once at its last pose, same net id") {
    env.objs.erase(id);
    env.renumber();
    env.spawns_sent.clear();
    AvatarDirector d2(env);
    d2.load_records(records_from_text(saved).records);
    Clock c;
    run(d2, c, 0.5);
    CHECK(d2.stats().lost == 1);
    REQUIRE_FALSE(env.safe_asks.empty());
    d2.on_safepos(env.safe_asks.back().seq, true, env.safe_asks.back().wanted);
    run(d2, c, 0.5);
    CHECK(env.spawn_calls == spawns_before + 1);
    CHECK(env.objs.size() == 2);
    bool found = false;
    for (const auto& m : env.spawns_sent) found = found || m[0].net_id == net;
    CHECK(found);
  }

  SECTION("the listing is unavailable: nothing is respawned") {
    env.enumeration = false;
    const auto asks_before = env.safe_asks.size();
    AvatarDirector d2(env);
    d2.load_records(records_from_text(saved).records);
    Clock c;
    run(d2, c, 5);
    CHECK(env.spawn_calls == spawns_before);
    CHECK(env.safe_asks.size() == asks_before);
  }
}

TEST_CASE("avatars.director: a destroyed ship is respawned and the snapshot lists the avatars with current poses", "[avatars]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");
  env.objs[id].pose.x = 4242;
  const auto snap = d.snapshot();
  REQUIRE(snap.size() == 1);
  CHECK(snap[0].pose.x == 4242);
  CHECK(snap[0].owner == "x4mp_team_1");
  CHECK(snap[0].sector_macro == "sec_a");
  CHECK(snap[0].online);
  env.objs.erase(id);
  run(d, c, 1.5);
  REQUIRE_FALSE(env.safe_asks.empty());
  d.on_safepos(env.safe_asks.back().seq, true, env.safe_asks.back().wanted);
  run(d, c, 0.5);
  CHECK(env.objs.size() == 1);
  CHECK(d.stats().respawned == 1);
}

TEST_CASE("avatars.director: no avatar before the authority is connected and the sector table exists", "[avatars]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  d.on_player_ship(request(2));
  env.ready = false;
  run(d, c, 1);
  CHECK(env.spawn_calls == 0);
  env.ready = true;
  env.net = false;
  run(d, c, 1);
  CHECK(env.safe_asks.empty());
  env.net = true;
  run(d, c, 0.2);
  CHECK(env.safe_asks.size() == 1);
}

TEST_CASE("avatars.director: a player moving team re-owns the avatar (M3-18)", "[avatars]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  env.dress_asks.clear();
  CHECK(env.owners_sent.empty());

  SECTION("the roster's new team: SetComponentOwner once, one EntityChange, record + persist follow, ship stays inert and unmoved") {
    const auto pose = env.objs[id].pose;
    d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
    run(d, c, 0.5);
    CHECK(env.objs[id].owner == "x4mp_team_2");
    CHECK(env.set_owner_calls == 1);
    CHECK_FALSE(env.objs[id].active);
    CHECK(env.objs[id].name == "[MP] Alice");
    CHECK(env.objs[id].pose.x == pose.x);
    REQUIRE(env.owners_sent.size() == 1);
    CHECK(env.owners_sent[0].net == net);
    CHECK(env.owners_sent[0].team == 2);
    CHECK(env.owners_sent[0].faction == "x4mp_team_2");
    CHECK(d.views()[0].rec.team == 2);
    CHECK(d.views()[0].rec.owner == "x4mp_team_2");
    CHECK(d.stats().reowned == 1);
    CHECK(env.spawn_calls == 1);  // never a second ship
    CHECK(env.removed.empty());
    d.persist_now();
    CHECK(records_from_text(env.saved).records.at(0).owner == "x4mp_team_2");
    // the same roster again changes nothing
    d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
    run(d, c, 3);
    CHECK(env.set_owner_calls == 1);
    CHECK(env.owners_sent.size() == 1);
  }

  SECTION("a failing game call is retried, the change is sent only after it worked") {
    env.owner_fails = true;
    d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
    run(d, c, 5);
    CHECK(env.set_owner_calls >= 2);
    CHECK(env.owners_sent.empty());
    env.owner_fails = false;
    run(d, c, 3);
    CHECK(env.objs[id].owner == "x4mp_team_2");
    CHECK(env.owners_sent.size() == 1);
  }

  SECTION("waits for the team factions") {
    env.factions = false;
    d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
    run(d, c, 3);
    CHECK(env.set_owner_calls == 0);
    env.factions = true;
    run(d, c, 3);
    CHECK(env.objs[id].owner == "x4mp_team_2");
    CHECK(env.owners_sent.size() == 1);
  }

  SECTION("a rebind after a save load finds the ship under the new faction (record written after the move)") {
    d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
    run(d, c, 0.5);
    d.persist_now();
    const std::string saved = env.saved;
    env.renumber();
    AvatarDirector d2(env);
    d2.load_records(records_from_text(saved).records);
    run(d2, c, 0.5);
    CHECK(d2.stats().bound == 1);
    CHECK(env.spawn_calls == 1);
  }

  SECTION("a rebind where the ship wears the new faction but the record is old: found through the pending team") {
    d.persist_now();
    const std::string saved = env.saved;  // team 1
    env.objs[id].owner = "x4mp_team_2";   // the move was applied in game, the record write never happened
    env.renumber();
    AvatarDirector d2(env);
    d2.on_roster(roster_with({{2, {"Alice", 1}}}));
    d2.load_records(records_from_text(saved).records);
    d2.on_roster(roster_with({{2, {"Alice", 2}}}, false));
    run(d2, c, 0.5);
    CHECK(d2.stats().bound == 1);
    CHECK(d2.stats().lost == 0);
    CHECK(env.spawn_calls == 1);
  }

  SECTION("a lost avatar of a moved player is respawned under the new team") {
    d.persist_now();
    const std::string saved = env.saved;
    env.objs.erase(id);
    AvatarDirector d2(env);
    d2.on_roster(roster_with({{2, {"Alice", 2}}}));
    d2.load_records(records_from_text(saved).records);
    run(d2, c, 0.5);
    REQUIRE_FALSE(env.safe_asks.empty());
    d2.on_safepos(env.safe_asks.back().seq, true, env.safe_asks.back().wanted);
    run(d2, c, 0.5);
    CHECK(env.count_owned("x4mp_team_2") == 1);
    CHECK(env.count_owned("x4mp_team_1") == 0);
  }
}

// ---- M3-28 map fog experiment switches --------------------------------------------------------------------------------------------------------------
TEST_CASE("avatars.plan (M3-28): inert_reassert_due only throttles with the switch, and needs a read-back that says active", "[avatars][m328]") {
  CHECK(inert_reassert_due(false, std::nullopt, 10, 9));  // today: the director's 5 s period decides
  CHECK(inert_reassert_due(false, false, 10, 9));
  CHECK_FALSE(inert_reassert_due(true, std::nullopt, 1000, 0));  // no read-back: never
  CHECK_FALSE(inert_reassert_due(true, false, 1000, 0));         // the ship is inactive: nothing to do
  CHECK_FALSE(inert_reassert_due(true, true, 20, 0));            // active but re-asserted less than 30 s ago
  CHECK(inert_reassert_due(true, true, 31, 0));
  CHECK_FALSE(inert_reassert_due(true, true, 40, 31));
}

TEST_CASE("avatars.director (M3-28): avatars_inert_once stops the 5 s ActivateObject(false) re-assert", "[avatars][m328]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");

  SECTION("default: an avatar pushed active is made inert again within 5 s") {
    env.objs[id].active = true;
    run(d, c, 6);
    CHECK_FALSE(env.objs[id].active);
  }
  SECTION("switch on, no read-back: never re-asserted") {
    d.set_diag({false, true});
    env.objs[id].active = true;
    run(d, c, 120);
    CHECK(env.objs[id].active);
  }
  SECTION("switch on with a read-back: re-asserted only after the ship shows active, and at most every 30 s") {
    d.set_diag({false, true});
    env.report_active = true;
    run(d, c, 25);  // inactive: nothing to do
    CHECK_FALSE(env.objs[id].active);
    env.objs[id].active = true;
    run(d, c, 3);  // active, but the last call (spawn) is < 30 s ago
    CHECK(env.objs[id].active);
    run(d, c, 10);
    CHECK_FALSE(env.objs[id].active);
  }
}

TEST_CASE("avatars.director (M3-28): team_move_respawn replaces the ship under the new faction at the same pose, one avatar, same net id", "[avatars][m328]") {
  FakeEnv env;
  AvatarDirector d(env);
  d.set_diag({true, false});
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");
  run(d, c, 0.5);
  REQUIRE(env.spawns_sent.size() == 1);
  const auto net = env.spawns_sent[0][0].net_id;
  const auto old_idcode = env.objs[id].idcode;
  const auto pose = env.objs[id].pose;
  const auto sector = env.objs[id].sector;
  const auto spawns_before = env.spawn_calls;

  d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
  run(d, c, 1);

  REQUIRE(env.removed.size() == 1);
  CHECK(env.removed[0] == id);
  CHECK(env.spawn_calls == spawns_before + 1);
  CHECK(env.set_owner_calls == 0);  // never the native re-own
  CHECK(env.objs.size() == 1);      // exactly one avatar in the world
  CHECK(env.count_owned("x4mp_team_2") == 1);
  CHECK(env.count_owned("x4mp_team_1") == 0);
  const auto& obj = env.objs.begin()->second;
  CHECK(obj.sector == sector);
  CHECK(obj.pose.x == pose.x);
  CHECK(obj.pose.y == pose.y);
  CHECK(obj.pose.z == pose.z);
  CHECK_FALSE(obj.active);
  CHECK(obj.name == "[MP] Alice");  // dressed again
  CHECK(obj.idcode != old_idcode);
  CHECK(env.owners_sent.empty());  // no EntityChange: the refreshing EntitySpawn carries the new owner
  REQUIRE(env.spawns_sent.size() == 2);
  CHECK(env.spawns_sent[1][0].net_id == net);
  CHECK(env.spawns_sent[1][0].owner_team == 2);
  CHECK(env.spawns_sent[1][0].idcode == obj.idcode);
  const auto views = d.views();
  REQUIRE(views.size() == 1);
  CHECK(views[0].rec.team == 2);
  CHECK(views[0].rec.owner == "x4mp_team_2");
  CHECK(views[0].rec.idcode == obj.idcode);
  CHECK(views[0].rec.net_id == net);
  CHECK(d.stats().team_respawned == 1);
  CHECK(d.stats().reowned == 0);
  d.persist_now();
  const auto rec = records_from_text(env.saved).records.at(0);
  CHECK(rec.owner == "x4mp_team_2");
  CHECK(rec.idcode == obj.idcode);
  // the same roster again does nothing more
  d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
  run(d, c, 3);
  CHECK(env.removed.size() == 1);
  CHECK(env.spawn_calls == spawns_before + 1);
}

TEST_CASE("avatars.director (M3-28): team_move_respawn that cannot spawn leaves the retry path to bring the avatar back under the new team", "[avatars][m328]") {
  FakeEnv env;
  AvatarDirector d(env);
  d.set_diag({true, false});
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  provision(d, env, c, 2, 1, "Alice");
  env.spawn_fail_budget = 1;
  d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
  run(d, c, 1);
  CHECK(env.objs.empty());
  run(d, c, 4);  // kRetryS later: Wanted -> safe position question
  REQUIRE_FALSE(env.safe_asks.empty());
  d.on_safepos(env.safe_asks.back().seq, true, env.safe_asks.back().wanted);
  run(d, c, 0.5);
  CHECK(env.objs.size() == 1);
  CHECK(env.count_owned("x4mp_team_2") == 1);
}

TEST_CASE("avatars.director (M3-28): without the switch a team move still re-owns natively", "[avatars][m328]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");
  d.on_roster(roster_with({{2, {"Alice", 2}}}, false));
  run(d, c, 1);
  CHECK(env.set_owner_calls == 1);
  CHECK(env.removed.empty());
  CHECK(env.objs.count(id) == 1);
}

// ---- M3-22: which avatars exist in a loaded universe is decided by the loaded SAVE (checkpoint ledger), not by the process or the session id -----------------
TEST_CASE("avatars.plan: the checkpoint ledger round trips; the old format has an empty ledger", "[avatars][m322]") {
  Lineage l;
  l.ledger.push_back({"aa11", {"AAA-111", "BBB-222"}});
  l.ledger.push_back({"bb22", {}});
  const auto parsed = records_from_text(records_to_text({}, l));
  REQUIRE(parsed.header_ok);
  CHECK(parsed.lineage == l);
  CHECK(parsed.bad_lines == 0);
  const auto old = records_from_text("x4av 1\n");
  CHECK(old.header_ok);
  CHECK(old.lineage.ledger.empty());
}

TEST_CASE("avatars.director: a loaded save keeps exactly the avatars its checkpoint listed; a plain save keeps none (M3-22)", "[avatars][m322]") {
  FakeEnv env;
  std::string saved;
  std::uint64_t id2 = 0, id3 = 0;
  {
    AvatarDirector d(env);
    Clock c;
    d.on_roster(roster_with({{2, {"Alice", 1}}, {3, {"Bob", 2}}}));
    id2 = provision(d, env, c, 2, 1, "Alice");
    id3 = provision(d, env, c, 3, 2, "Bob");
    const auto snap = d.snapshot();
    REQUIRE(snap.size() == 2);
    // the checkpoint "ck1" lists only Alice; Bob joined after it
    std::string alice_code;
    for (const auto& r : snap) {
      if (r.player_id == 2) alice_code = r.idcode;
    }
    d.on_checkpoint_stored("ck1", {alice_code});
    d.persist_now();
    saved = env.saved;
  }
  REQUIRE(id2 != 0);
  REQUIRE(id3 != 0);
  const auto has_log = [&](const std::string& part) {
    return std::any_of(env.logs.begin(), env.logs.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
  };
  // a new process (a restarted game and / or a restarted server: nothing but the file survives)
  const auto restore = [&](AvatarDirector& d) {
    const auto parsed = records_from_text(saved);
    d.set_lineage(parsed.lineage);
    d.load_records(parsed.records);
    REQUIRE(d.size() == 2);
  };

  SECTION("server restart, same session, the newest checkpoint is loaded: its manifest's avatars are kept and rebound, nothing is spawned") {
    env.renumber();
    const auto spawns_before = env.spawn_calls;
    AvatarDirector d(env);
    restore(d);
    d.on_loaded_save("ck1");
    REQUIRE(d.size() == 1);
    CHECK(d.views().at(0).rec.player_id == 2);
    CHECK(d.rebind_pending());
    CHECK(has_log("1 of 2 avatar record(s) kept"));
    d.new_universe();
    Clock c;
    run(d, c, 0.5);
    CHECK_FALSE(d.rebind_pending());
    CHECK(d.stats().bound == 1);
    CHECK(env.spawn_calls == spawns_before);  // no second ship
  }
  SECTION("loading the plain start save keeps none") {
    AvatarDirector d(env);
    restore(d);
    d.on_loaded_save("plain-start-save");
    CHECK(d.size() == 0);
    CHECK_FALSE(d.rebind_pending());
    CHECK(has_log("0 of 2 avatar record(s) kept"));
    CHECK(records_from_text(env.saved).records.empty());
    CHECK(records_from_text(env.saved).lineage.ledger.size() == 1);  // the ledger itself survives
  }
  SECTION("a records file of the old format keeps nothing on a load, everything without one") {
    AvatarDirector d(env);
    d.load_records(records_from_text(saved).records);  // no ledger, like an old file
    d.on_loaded_save("ck1");
    CHECK(d.size() == 0);
    AvatarDirector d2(env);
    d2.load_records(records_from_text(saved).records);
    CHECK(d2.size() == 2);  // a kept universe
  }
  SECTION("a kept universe (stash reload, resumed welcome) keeps every record") {
    AvatarDirector d(env);
    restore(d);
    CHECK(d.size() == 2);
    CHECK(d.rebind_pending());
  }
  SECTION("a session that starts from a plain save provisions only on a PlayerShip request") {
    AvatarDirector d(env);
    restore(d);
    const auto asks_before = env.safe_asks.size();
    d.on_loaded_save("plain-start-save");
    d.new_universe();
    Clock c;
    run(d, c, 1.0);
    CHECK(d.size() == 0);
    CHECK(env.safe_asks.size() == asks_before);
    d.on_roster(roster_with({{2, {"Alice", 1}}}));
    provision(d, env, c, 2, 1, "Alice");
    CHECK(d.size() == 1);
  }
  SECTION("the ledger keeps the newest checkpoints only") {
    AvatarDirector d(env);
    restore(d);
    for (int i = 0; i < 12; ++i) d.on_checkpoint_stored("c" + std::to_string(i), {});
    CHECK(d.lineage().ledger.size() == Lineage::kMaxLedger);
    CHECK(d.lineage().ledger.back().sha == "c11");
  }
}

// ---------------------------------------------------------------------------------------------------------------------------
// M3-31 (Finding 18): a superhighway exit. The client sends no state while it is inside the highway (its sector is not in the sector map), then
// a teleport state in a new sector. The authority's avatar must stop (zero velocity hint, no drift across a sector edge), stay put through the
// gap and move exactly once to the new sector: no return to the old pose/sector in between.
TEST_CASE("avatars.director (M3-31): a superhighway gap then a teleport state moves the avatar exactly once", "[avatars][m331]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  const auto push = [&](std::uint16_t sector, std::uint16_t flags, double x) {
    PlayerStateIn s;
    s.net_id = net;
    s.sector = sector;
    s.flags = flags;
    s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
    s.pose = {x, 0, 0, 0, 0, 0};
    d.on_player_state(s, s.sample_time_us);
  };
  // flying at 900 m/s towards the highway ring (20 Hz states), in sector index 1
  for (int i = 0; i < 180; ++i) {
    c.t += 1.0 / 60.0;
    if (i % 3 == 0) push(1, 0, 2000 + 900.0 * c.t);
    d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
  }
  REQUIRE(env.objs[id].sector == 900);
  REQUIRE_FALSE(env.velocities.empty());
  REQUIRE(std::fabs(env.velocities.back().at(0).vx - 900.0) < 200.0);  // M3-34: below the 1000 m/s hint cap (1500 here before)
  const Pose entry_pose = env.objs[id].pose;

  // inside the highway: no states at all (the ship's sector is not in the map)
  const std::size_t gap_start = env.pose_log.size();
  const std::size_t hints_before = env.velocities.size();
  run(d, c, 9.0);
  // the avatar stopped within ~1.2 s: from then on no hint carries a speed
  for (std::size_t i = hints_before + 6; i < env.velocities.size(); ++i) {
    for (const auto& h : env.velocities[i]) {
      CHECK(h.vx == 0);
      CHECK(h.vy == 0);
      CHECK(h.vz == 0);
    }
  }
  // it never left the sector and stays near the entry pose (at most the 500 ms extrapolation ahead)
  for (std::size_t i = gap_start; i < env.pose_log.size(); ++i) {
    CHECK(env.pose_log[i].sector == 900);
    CHECK(std::fabs(env.pose_log[i].pose.x - entry_pose.x) < 1000.0);
  }
  const Pose held = env.objs[id].pose;

  // the exit: a teleport state in sector index 2, then normal flight
  const std::size_t exit_start = env.pose_log.size();
  push(2, x4mp::ghost::kTeleport, 500);
  for (int i = 0; i < 90; ++i) {
    c.t += 1.0 / 60.0;
    if (i % 3 == 0) push(2, 0, 500 + 300.0 * (i / 60.0));
    d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
  }
  CHECK(env.objs[id].sector == 901);
  int changes = 0;
  std::uint64_t prev = 900;
  bool seen_new = false;
  for (std::size_t i = exit_start; i < env.pose_log.size(); ++i) {
    if (env.pose_log[i].sector != prev) ++changes;
    prev = env.pose_log[i].sector;
    if (env.pose_log[i].sector == 901) {
      seen_new = true;
    } else {
      CHECK_FALSE(seen_new);                                     // never back to the old sector after the move
      CHECK(std::fabs(env.pose_log[i].pose.x - held.x) < 1.0);  // and until then only the held pose
    }
  }
  CHECK(changes == 1);
}

TEST_CASE("avatars.director (M3-31): a hidden driven avatar that the game pushed away is put back", "[avatars][m331]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  for (int i = 0; i < 120; ++i) {
    c.t += 1.0 / 60.0;
    if (i % 3 == 0) {
      PlayerStateIn s;
      s.net_id = net;
      s.sector = 1;
      s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
      s.pose = {2000 + 800.0 * c.t, 0, 0, 0, 0, 0};
      d.on_player_state(s, s.sample_time_us);
    }
    d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
  }
  // the player goes Hidden (in the highway, sector known): the ship stays
  PlayerStateIn h;
  h.net_id = net;
  h.sector = 1;
  h.flags = x4mp::ghost::kHidden;
  h.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
  h.pose = {3600, 0, 0, 0, 0, 0};
  d.on_player_state(h, h.sample_time_us);
  run(d, c, 1.0);
  const Pose held = env.objs[id].pose;
  // the engine pushes it across the sector edge: it is put back
  env.objs[id].sector = 901;
  env.objs[id].pose.x += 900;
  run(d, c, 2.5);
  CHECK(env.objs[id].sector == 900);
  CHECK(std::fabs(env.objs[id].pose.x - held.x) < 3.0);
  CHECK(d.stats().repairs >= 1);
}

// M3-32 (Finding 21): the authority's own game stalls for ~3 s (seen at a client's superhighway transit: fps 26 over a 5 s window) and the states that
// queued up in the gap are processed in one batch. Their stamps are correct; the old rule (|stamp - arrival| > 2 s) took them for a wrong clock and
// stamped the whole batch with one arrival time (equal times replace each other: one sample left, a jump instead of the flight).
TEST_CASE("avatars.director (M3-32): a stall of the authority's frames is not mistaken for a wrong sender clock", "[avatars][m332]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  const auto push = [&](double x, double stamp_t, double arrival_t) {
    PlayerStateIn s;
    s.net_id = net;
    s.sector = 1;
    s.sample_time_us = static_cast<std::int64_t>(stamp_t * 1e6);
    s.pose = {x, 0, 0, 0, 0, 0};
    d.on_player_state(s, static_cast<std::int64_t>(arrival_t * 1e6));
  };
  for (int i = 0; i < 120; ++i) {
    c.t += 1.0 / 60.0;
    if (i % 3 == 0) push(2000 + 300.0 * c.t, c.t, c.t);
    d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
  }
  // the frame gap: 3.2 s without a step, 64 states (20 Hz) queued meanwhile, processed together at the first frame after it
  const double gap_start = c.t;
  c.t += 3.2;
  for (int i = 0; i < 64; ++i) push(2000 + 300.0 * (gap_start + i * 0.05), gap_start + i * 0.05, c.t);
  d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
  CHECK_FALSE(std::any_of(env.logs.begin(), env.logs.end(), [](const std::string& l) { return l.find("not stamped with the server clock") != std::string::npos; }));
  // the avatar shows where the newest of the batch is (the flight's end), not a collapsed sample
  run(d, c, 1.0);
  CHECK(std::fabs(env.objs[id].pose.x - (2000 + 300.0 * (gap_start + 63 * 0.05))) < 400.0);

  // a sender whose clock really is off (constant 30 s) is still caught and stamped with arrival times
  FakeEnv env2;
  AvatarDirector d2(env2);
  Clock c2;
  d2.on_roster(roster_with({{2, {"Bob", 1}}}));
  provision(d2, env2, c2, 2, 1, "Bob");
  const auto net2 = env2.spawns_sent.at(0).at(0).net_id;
  for (int i = 0; i < 30; ++i) {
    c2.t += 1.0 / 60.0;
    PlayerStateIn s;
    s.net_id = net2;
    s.sector = 1;
    s.sample_time_us = static_cast<std::int64_t>((c2.t + 30.0) * 1e6);
    s.pose = {2000, 0, 0, 0, 0, 0};
    d2.on_player_state(s, static_cast<std::int64_t>(c2.t * 1e6));
    d2.step(c2.t, static_cast<std::int64_t>(c2.t * 1e6));
  }
  CHECK(std::any_of(env2.logs.begin(), env2.logs.end(), [](const std::string& l) { return l.find("not stamped with the server clock") != std::string::npos; }));
}

namespace {
// Flies player 2's avatar at `speed` m/s along x for `seconds` (20 Hz states, 60 fps frames).
void fly(AvatarDirector& d, FakeEnv& env, Clock& c, std::uint32_t net, double speed, double seconds, std::uint16_t flags = 0) {
  (void)env;
  const int frames = static_cast<int>(seconds * 60);
  for (int i = 0; i < frames; ++i) {
    c.t += 1.0 / 60.0;
    if (i % 3 == 0) {
      PlayerStateIn s;
      s.net_id = net;
      s.sector = 1;
      s.flags = flags;
      s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
      s.pose = {2000 + speed * c.t, 0, 0, 0, 0, 0};
      d.on_player_state(s, s.sample_time_us);
    }
    d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
  }
}
double max_hint_speed(const FakeEnv& env, std::size_t from = 0) {
  double m = 0;
  for (std::size_t i = from; i < env.velocities.size(); ++i) {
    for (const auto& h : env.velocities[i]) m = std::max(m, std::sqrt(h.vx * h.vx + h.vy * h.vy + h.vz * h.vz));
  }
  return m;
}
}  // namespace

TEST_CASE("avatars.director (M3-34): the velocity hint is zero above 1000 m/s (the engine flew the inert ship with it), diag switches go back or off", "[avatars][m334]") {
  {  // below the cap: the hint carries the speed (the target info)
    FakeEnv env;
    AvatarDirector d(env);
    Clock c;
    d.on_roster(roster_with({{2, {"Bob", 1}}}));
    provision(d, env, c, 2, 1, "Bob");
    const auto net = env.spawns_sent.at(0).at(0).net_id;
    fly(d, env, c, net, 400.0, 3.0);
    REQUIRE_FALSE(env.velocities.empty());
    CHECK(std::sqrt(env.velocities.back().at(0).vx * env.velocities.back().at(0).vx) == Catch::Approx(400.0).margin(8.0));
  }
  {  // travel speed: never a non-zero hint
    FakeEnv env;
    AvatarDirector d(env);
    Clock c;
    d.on_roster(roster_with({{2, {"Bob", 1}}}));
    provision(d, env, c, 2, 1, "Bob");
    const auto net = env.spawns_sent.at(0).at(0).net_id;
    fly(d, env, c, net, 4800.0, 3.0);
    CHECK(max_hint_speed(env) == 0.0);
  }
  {  // diag.hints_all_speeds: the old behaviour
    FakeEnv env;
    AvatarDirector d(env);
    DirectorDiag dd;
    dd.hints_all_speeds = true;
    d.set_diag(dd);
    Clock c;
    d.on_roster(roster_with({{2, {"Bob", 1}}}));
    provision(d, env, c, 2, 1, "Bob");
    const auto net = env.spawns_sent.at(0).at(0).net_id;
    fly(d, env, c, net, 4800.0, 3.0);
    CHECK(max_hint_speed(env) > 4000.0);
  }
  {  // diag.hints_off: no hint at all
    FakeEnv env;
    AvatarDirector d(env);
    DirectorDiag dd;
    dd.hints_off = true;
    d.set_diag(dd);
    Clock c;
    d.on_roster(roster_with({{2, {"Bob", 1}}}));
    provision(d, env, c, 2, 1, "Bob");
    const auto net = env.spawns_sent.at(0).at(0).net_id;
    fly(d, env, c, net, 400.0, 3.0);
    CHECK(env.velocities.empty());
  }
}

namespace {
// Flies along x at `speed` in `sector` (index) for `seconds`, continuing the position of the previous call (20 Hz states, 60 fps frames).
struct Flight {
  AvatarDirector& d;
  Clock& c;
  std::uint32_t net;
  double x = 2000;
  void go(double speed, double seconds, std::uint16_t sector) {
    const int frames = static_cast<int>(seconds * 60);
    for (int i = 0; i < frames; ++i) {
      c.t += 1.0 / 60.0;
      x += speed / 60.0;
      if (i % 3 == 0) {
        PlayerStateIn s;
        s.net_id = net;
        s.sector = sector;
        s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
        s.pose = {x, 0, 0, 0, 0, 0};
        d.on_player_state(s, s.sample_time_us);
      }
      d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
    }
  }
};
bool any_nonzero_hint(const FakeEnv& env, std::size_t from) { return max_hint_speed(env, from) > 0.0; }
}  // namespace

TEST_CASE("avatars.director (F32): a sector change zeroes the outstanding hint at once and sends no hint until the gate has seen calm, real data", "[avatars][f32]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  Flight f{d, c, net};
  f.go(400.0, 3.0, 1);
  REQUIRE(max_hint_speed(env) > 300.0);  // cruising below the cap: the hint carries the speed

  // the avatar changes sector (the ring superhighway's sector crossing) while still flying at 400 m/s: step until the game object is in the new sector
  int guard = 0;
  while (env.objs[id].sector != 901 && guard++ < 120) f.go(400.0, 1.0 / 60.0, 2);
  REQUIRE(env.objs[id].sector == 901);
  const auto at_change = env.velocities.size();
  bool zero_now = false;
  for (std::size_t i = at_change > 0 ? at_change - 1 : 0; i < env.velocities.size(); ++i) {
    for (const auto& h : env.velocities[i]) zero_now = zero_now || (h.vx == 0 && h.vy == 0 && h.vz == 0);
  }
  CHECK(zero_now);  // the velocity of the last hint must not carry the avatar on into the new sector (the old code waited for the next 5 Hz tick)
  f.go(400.0, 0.4, 2);
  CHECK_FALSE(any_nonzero_hint(env, at_change));  // inside the settle time (0.6 s): no hint
  f.go(400.0, 1.5, 2);
  CHECK(any_nonzero_hint(env, at_change));  // real data after the jump: the hint is back
}

TEST_CASE("avatars.director (F32): after a burst at travel speed no hint goes out until the speed has been calm and valid for the settle time", "[avatars][f32]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  Flight f{d, c, net};
  f.go(400.0, 2.0, 1);
  f.go(9000.0, 0.5, 2);  // superhighway speed after the sector change
  const auto after_burst = env.velocities.size();
  CHECK(max_hint_speed(env, after_burst) == 0.0);
  f.go(400.0, 0.3, 2);  // the ship is out of the highway: the first valid samples are slow, but they are the first
  CHECK_FALSE(any_nonzero_hint(env, after_burst));
  f.go(400.0, 1.5, 2);
  CHECK(any_nonzero_hint(env, after_burst));
}

TEST_CASE("avatars.director (M3-34): a hold (the player's ship went hidden) zeroes the velocity in the same frame, not at the next 5 Hz tick", "[avatars][m334]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  fly(d, env, c, net, 600.0, 3.0);
  REQUIRE(max_hint_speed(env) > 500.0);
  // the ship disappears into a highway: a Hidden sample at the flight's end; walk the frames and stop at the first one that holds the avatar
  PlayerStateIn h;
  h.net_id = net;
  h.sector = 1;
  h.flags = x4mp::ghost::kHidden;
  h.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
  h.pose = {2000 + 600.0 * c.t, 0, 0, 0, 0, 0};
  d.on_player_state(h, h.sample_time_us);
  bool held = false;
  for (int i = 0; i < 90 && !held; ++i) {
    const std::size_t hints_before = env.velocities.size();
    c.t += 1.0 / 60.0;
    d.step(c.t, static_cast<std::int64_t>(c.t * 1e6));
    held = d.views().at(0).holding;
    if (held) {
      // the very step that starts the hold sends the zero velocity (it used to wait for the next 5 Hz tick: up to 200 ms of flight at 600 m/s)
      bool zero_out = false;
      for (std::size_t k = hints_before; k < env.velocities.size(); ++k) {
        for (const auto& hh : env.velocities[k]) zero_out = zero_out || (hh.id == id && hh.vx == 0 && hh.vy == 0 && hh.vz == 0);
      }
      CHECK(zero_out);
    }
  }
  REQUIRE(held);
}

TEST_CASE("avatars.director (M3-34): the engine guard puts back a held avatar within 0.3 s and a driven one that the game moved, and says so", "[avatars][m334]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  fly(d, env, c, net, 600.0, 3.0);
  // a hidden hold, then the engine carries the held ship 286 km away (a highway capture)
  PlayerStateIn h;
  h.net_id = net;
  h.sector = 1;
  h.flags = x4mp::ghost::kHidden;
  h.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
  h.pose = {2000 + 600.0 * c.t, 0, 0, 0, 0, 0};
  d.on_player_state(h, h.sample_time_us);
  run(d, c, 0.6);
  const Pose held = env.objs[id].pose;
  env.objs[id].pose.x += 286'216.7;
  env.highway.insert(id);
  run(d, c, 0.3);
  CHECK(std::fabs(env.objs[id].pose.x - held.x) < 3.0);  // the old guard looked once a second
  CHECK(d.stats().repairs >= 1);
  CHECK(d.stats().engine_highway >= 1);
  env.highway.erase(id);

  // a driven avatar: the game moves it 5 km sideways between two placements; the guard counts it, logs it and forces the next placement
  FakeEnv env2;
  AvatarDirector d2(env2);
  Clock c2;
  d2.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id2 = provision(d2, env2, c2, 2, 1, "Bob");
  const auto net2 = env2.spawns_sent.at(0).at(0).net_id;
  fly(d2, env2, c2, net2, 300.0, 3.0);
  env2.highway.insert(id2);
  for (int i = 0; i < 30; ++i) {  // the engine keeps carrying it away between frames; the guard samples every 200 ms and every frame once it hit
    env2.objs[id2].pose.y += 5000.0;
    fly(d2, env2, c2, net2, 300.0, 0.02);
  }
  CHECK(d2.stats().engine_moved >= 1);
  CHECK(std::any_of(env2.logs.begin(), env2.logs.end(), [](const std::string& l) { return l.find("avatars: engine guard:") != std::string::npos && l.find("highway context YES") != std::string::npos; }));
  env2.highway.erase(id2);
  fly(d2, env2, c2, net2, 300.0, 0.5);
  CHECK(std::fabs(env2.objs[id2].pose.y) < 50.0);  // back on the flight path

  // diag.engine_guard_off: the old once-a-second check (a push is still repaired, later) and no evidence counters
  FakeEnv env3;
  AvatarDirector d3(env3);
  DirectorDiag dd;
  dd.engine_guard_off = true;
  d3.set_diag(dd);
  Clock c3;
  d3.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id3 = provision(d3, env3, c3, 2, 1, "Bob");
  const auto net3 = env3.spawns_sent.at(0).at(0).net_id;
  fly(d3, env3, c3, net3, 300.0, 3.0);
  for (int i = 0; i < 30; ++i) {
    env3.objs[id3].pose.y += 5000.0;
    fly(d3, env3, c3, net3, 300.0, 0.02);
  }
  CHECK(d3.stats().engine_moved == 0);
}

// F34 (2026-12-07): the game read the avatar back 64 km x sqrt(n) away (320000.0 m, 202385.8 m ...), steadily, while nothing moved on screen. A whole-cell
// offset is a frame mismatch of the read: counted and logged, but no repair state (no calm restart, no velocity zeroing); a real 5 km move still counts.
TEST_CASE("avatars.director (F34): a read-back off by whole 64 km zone cells is not an engine move", "[avatars][f34]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  fly(d, env, c, net, 300.0, 3.0);
  for (int i = 0; i < 30; ++i) {
    env.objs[id].pose.x += 320'000.0;                 // 5 cells
    env.objs[id].pose.y += (i % 2) ? 64'000.0 : 0.0;  // sqrt(26) x 64 km on alternate frames
    fly(d, env, c, net, 300.0, 0.02);
  }
  CHECK(d.stats().engine_moved == 0);
  CHECK(d.stats().engine_cell_offset >= 1);
  CHECK(std::any_of(env.logs.begin(), env.logs.end(), [](const std::string& l) { return l.find("whole number of 64000 m zone cells") != std::string::npos; }));
  // a genuine displacement is still caught
  for (int i = 0; i < 30; ++i) {
    env.objs[id].pose.y += 5000.0;
    fly(d, env, c, net, 300.0, 0.02);
  }
  CHECK(d.stats().engine_moved >= 1);
}

// F34 review: the grid tolerance follows the guard tolerance (30 m + speed x 0.3 s), so a MOVING avatar read back whole cells off plus lag still counts as a cell offset
TEST_CASE("avatars.director (F34): a moving avatar read back whole cells off plus tens of metres of lag is a cell offset, not an engine move", "[avatars][f34]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  fly(d, env, c, net, 300.0, 3.0);
  for (int i = 0; i < 30; ++i) {
    env.objs[id].pose.x += 320'000.0 + 60.0;  // 5 cells and 60 m of lag
    env.objs[id].pose.y += (i % 2) ? 64'000.0 : 0.0;
    fly(d, env, c, net, 300.0, 0.02);
  }
  CHECK(d.stats().engine_moved == 0);
  CHECK(d.stats().engine_cell_offset >= 1);
}

TEST_CASE("avatars.director (F34): a cell-offset log line does not mute the line of a real engine move within the log interval", "[avatars][f34]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  fly(d, env, c, net, 300.0, 3.0);
  for (int i = 0; i < 30 && d.stats().engine_cell_offset == 0; ++i) {
    env.objs[id].pose.x += 320'000.0;
    fly(d, env, c, net, 300.0, 0.02);
  }
  REQUIRE(d.stats().engine_cell_offset >= 1);
  for (int i = 0; i < 30 && d.stats().engine_moved == 0; ++i) {
    env.objs[id].pose.y += 5000.0;
    fly(d, env, c, net, 300.0, 0.02);
  }
  REQUIRE(d.stats().engine_moved >= 1);
  CHECK(std::any_of(env.logs.begin(), env.logs.end(), [](const std::string& l) { return l.find("avatars: engine guard:") != std::string::npos && l.find("the game moved it") != std::string::npos; }));
}

// ---------------------------------------------------------------------------------------------------------------------------
// F28 review: a repeated PlayerShip (the server re-asks on a slow bind) must not wipe the motion state of an avatar that is already online.
TEST_CASE("avatars.director (F28): a repeated PlayerShip of an online avatar refreshes the answer without wiping its motion", "[avatars][f28]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Alice");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  for (int i = 0; i < 30; ++i) {
    c.t += 0.05;
    PlayerStateIn s;
    s.net_id = net;
    s.sector = 1;
    s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
    s.pose = {2000 + 100.0 * c.t, 0, 0, 0, 0, 0};
    d.on_player_state(s, s.sample_time_us);
  }
  const auto samples_before = d.views()[0].samples;
  REQUIRE(samples_before == 30);
  const auto announced_before = env.spawns_sent.size();

  d.on_player_ship(request(2));  // the second, third ... request of a slow bind
  CHECK(d.views()[0].samples == samples_before);  // the motion state survived
  run(d, c, 0.2);
  CHECK(d.views()[0].local_id == id);
  CHECK(env.spawns_sent.size() == announced_before + 1);  // the answer went out again
  CHECK(env.spawns_sent.back().at(0).controller_player == 2);
}

TEST_CASE("avatars.director (F28): a PlayerShip of a parked avatar starts its motion state afresh", "[avatars][f28]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  provision(d, env, c, 2, 1, "Alice");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  PlayerStateIn s;
  s.net_id = net;
  s.sector = 1;
  s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
  s.pose = {2000, 0, 0, 0, 0, 0};
  d.on_player_state(s, s.sample_time_us);
  REQUIRE(d.views()[0].samples == 1);
  RosterIn gone;
  gone.removed.push_back(2);
  d.on_roster(gone);  // the player left: the avatar is parked
  REQUIRE_FALSE(d.views()[0].rec.online);
  d.on_roster(roster_with({{2, {"Alice", 1}}}, false));
  d.on_player_ship(request(2));
  CHECK(d.views()[0].samples == 0);
  CHECK(d.views()[0].rec.online);
}

TEST_CASE("avatars.director (F28): a checkpoint whose upload never finished leaves the ledger again", "[avatars][f28]") {
  FakeEnv env;
  AvatarDirector d(env);
  d.on_checkpoint_stored("ck1", {"A"});
  d.on_checkpoint_pending("ck2", {"B"});
  d.on_checkpoint_dropped("ck2");
  REQUIRE(d.lineage().ledger.size() == 1);
  CHECK(d.lineage().ledger[0].sha == "ck1");
  d.on_checkpoint_dropped("unknown");  // no such entry: nothing changes
  d.on_checkpoint_dropped("");
  CHECK(d.lineage().ledger.size() == 1);

  SECTION("failed uploads do not evict the real checkpoints") {
    for (int i = 0; i < 20; ++i) {
      const auto sha = "f" + std::to_string(i);
      d.on_checkpoint_pending(sha, {});
      d.on_checkpoint_dropped(sha);
    }
    REQUIRE(d.lineage().ledger.size() == 1);
    CHECK(d.lineage().ledger[0].sha == "ck1");
  }
}

TEST_CASE("avatars.director (F28 review 2): pending ledger entries never evict confirmed ones; stored confirms; a drop only removes a pending entry", "[avatars][f28]") {
  FakeEnv env;
  AvatarDirector d(env);
  for (int i = 0; i < 8; ++i) d.on_checkpoint_stored("c" + std::to_string(i), {});
  REQUIRE(d.lineage().ledger.size() == Lineage::kMaxLedger);

  SECTION("a pending entry at the cap evicts nothing; at most two are kept") {
    d.on_checkpoint_pending("p1", {"A"});
    CHECK(d.lineage().ledger.size() == Lineage::kMaxLedger + 1);
    CHECK(d.lineage().ledger.front().sha == "c0");
    d.on_checkpoint_pending("p2", {});
    d.on_checkpoint_pending("p3", {});  // replaces the oldest pending (p1)
    CHECK(d.lineage().ledger.size() == Lineage::kMaxLedger + Lineage::kMaxPending);
    CHECK(d.lineage().ledger.front().sha == "c0");
    const auto pend = std::count_if(d.lineage().ledger.begin(), d.lineage().ledger.end(), [](const CheckpointNote& n) { return n.pending; });
    CHECK(pend == 2);
    CHECK(std::none_of(d.lineage().ledger.begin(), d.lineage().ledger.end(), [](const CheckpointNote& n) { return n.sha == "p1"; }));
  }
  SECTION("a definitive failure drops only the pending entry; the confirmed ones stay") {
    d.on_checkpoint_pending("p1", {});
    d.on_checkpoint_dropped("c3");  // confirmed: never dropped
    CHECK(d.lineage().ledger.size() == Lineage::kMaxLedger + 1);
    d.on_checkpoint_dropped("p1");
    CHECK(d.lineage().ledger.size() == Lineage::kMaxLedger);
    CHECK(d.lineage().ledger.front().sha == "c0");
  }
  SECTION("the stored answer confirms the pending entry, then the normal cap applies") {
    d.on_checkpoint_pending("p1", {"A"});
    d.on_checkpoint_stored("p1", {"A"});
    CHECK(d.lineage().ledger.size() == Lineage::kMaxLedger);
    CHECK(d.lineage().ledger.back().sha == "p1");
    CHECK_FALSE(d.lineage().ledger.back().pending);
    CHECK(d.lineage().ledger.front().sha == "c1");  // c0 was evicted by the confirmation
  }
  SECTION("a pending note of a checkpoint that is already confirmed changes nothing") {
    d.on_checkpoint_pending("c7", {});
    CHECK(d.lineage().ledger.size() == Lineage::kMaxLedger);
    CHECK_FALSE(d.lineage().ledger.back().pending);
  }
}

TEST_CASE("avatars.director (F28 review 2): a loaded save matches a pending checkpoint like a confirmed one", "[avatars][f28]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  provision(d, env, c, 2, 1, "Alice");
  const auto snap = d.snapshot();
  REQUIRE(snap.size() == 1);
  d.on_checkpoint_pending("pend", {snap[0].idcode});
  d.on_loaded_save("pend");
  CHECK(d.size() == 1);  // kept: the pending checkpoint may well have been stored
  d.on_loaded_save("other");
  CHECK(d.size() == 0);
}

TEST_CASE("avatars.plan (F28 review 2): the pending flag round trips; a ledger line without it reads as confirmed", "[avatars][f28]") {
  Lineage l;
  l.ledger.push_back({"aa11", {"AAA-111"}, false});
  l.ledger.push_back({"bb22", {"BBB-222", "CCC-333"}, true});
  const auto parsed = records_from_text(records_to_text({}, l));
  CHECK(parsed.bad_lines == 0);
  CHECK(parsed.lineage == l);
  const auto old = records_from_text("x4av 2\nC|aa11|AAA-111\n");
  REQUIRE(old.lineage.ledger.size() == 1);
  CHECK_FALSE(old.lineage.ledger[0].pending);
  CHECK(old.bad_lines == 0);
}

TEST_CASE("avatars.director (F28 review 2): a PlayerShip after more than 2 s without states resets the motion state of a still-online avatar", "[avatars][f28]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Alice", 1}}}));
  provision(d, env, c, 2, 1, "Alice");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  PlayerStateIn s;
  s.net_id = net;
  s.sector = 1;
  s.sample_time_us = static_cast<std::int64_t>(c.t * 1e6);
  s.pose = {2000, 0, 0, 0, 0, 0};
  d.on_player_state(s, s.sample_time_us);
  REQUIRE(d.views()[0].samples == 1);

  run(d, c, 1.0);
  d.on_player_ship(request(2));  // states were flowing a second ago: the motion survives
  CHECK(d.views()[0].samples == 1);

  run(d, c, 3.0);  // the player reconnected before the roster marked them offline: no state for 3 s
  REQUIRE(d.views()[0].rec.online);
  d.on_player_ship(request(2));
  CHECK(d.views()[0].samples == 0);
}

TEST_CASE("avatars.hub (F28): note_checkpoint_dropped queues a CheckpointDropped lineage event in order", "[avatars][f28]") {
  auto& hub = x4mp::features::avatars::avatar_hub();
  hub.reset();
  hub.note_checkpoint("abc", {"A"});
  hub.note_checkpoint_dropped("abc");
  const auto in = hub.take_inputs();
  REQUIRE(in.lineage.size() == 2);
  using K = x4mp::features::avatars::HubInputs::LineageEvent::Kind;
  CHECK(in.lineage[0].kind == K::Checkpoint);
  CHECK(in.lineage[1].kind == K::CheckpointDropped);
  CHECK(in.lineage[1].text == "abc");
  hub.reset();
}

TEST_CASE("avatars.hub (F28 review 2): note_checkpoint_pending queues a CheckpointPending event before the confirming Checkpoint", "[avatars][f28]") {
  auto& hub = x4mp::features::avatars::avatar_hub();
  hub.reset();
  hub.note_checkpoint_pending("abc", {"A"});
  hub.note_checkpoint("abc", {"A"});
  const auto in = hub.take_inputs();
  REQUIRE(in.lineage.size() == 2);
  using K = x4mp::features::avatars::HubInputs::LineageEvent::Kind;
  CHECK(in.lineage[0].kind == K::CheckpointPending);
  CHECK(in.lineage[1].kind == K::Checkpoint);
  hub.reset();
}

TEST_CASE("avatars.director (F32): an engine guard hit restarts the calm period: no non-zero hint before the settle time", "[avatars][f32]") {
  FakeEnv env;
  AvatarDirector d(env);
  Clock c;
  d.on_roster(roster_with({{2, {"Bob", 1}}}));
  const auto id = provision(d, env, c, 2, 1, "Bob");
  const auto net = env.spawns_sent.at(0).at(0).net_id;
  Flight f{d, c, net};
  f.go(400.0, 3.0, 1);
  REQUIRE(max_hint_speed(env) > 300.0);
  int guard = 0;
  while (d.stats().engine_moved == 0 && guard++ < 60) {
    env.objs[id].pose.y += 5000.0;  // the game keeps moving it until the guard sampled it
    f.go(400.0, 1.0 / 60.0, 1);
  }
  REQUIRE(d.stats().engine_moved >= 1);
  const auto at_hit = env.velocities.size();
  f.go(400.0, 0.4, 1);
  CHECK_FALSE(any_nonzero_hint(env, at_hit));  // inside the settle time (0.6 s)
  f.go(400.0, 1.5, 1);
  CHECK(any_nonzero_hint(env, at_hit));
}

TEST_CASE("avatars.director (F23b): the HUD gets the replicated speed at travel speed (hint zero, flagged gated) and with hints off", "[avatars][f23b]") {
  const auto speed_of = [](const FakeEnv& env, int& gated, std::string& who) {
    REQUIRE_FALSE(env.speed_log.empty());
    const std::string& j = env.speed_log.back();
    gated = j.find("\"g\":1") != std::string::npos ? 1 : 0;
    const auto n = j.find("\"n\":\"");
    who = j.substr(n + 5, j.find('"', n + 5) - (n + 5));
    return std::atof(j.c_str() + j.find("\"s\":") + 4);
  };
  {  // travel speed: the hint is zero, the readout still says 4800
    FakeEnv env;
    AvatarDirector d(env);
    Clock c;
    d.on_roster(roster_with({{2, {"Bob", 1}}}));
    provision(d, env, c, 2, 1, "Bob");
    const auto net = env.spawns_sent.at(0).at(0).net_id;
    fly(d, env, c, net, 4800.0, 3.0);
    CHECK(max_hint_speed(env) == 0.0);
    int gated = -1;
    std::string who;
    CHECK(std::fabs(speed_of(env, gated, who) - 4800.0) < 150.0);
    CHECK(gated == 1);
    CHECK(who == "Bob");
  }
  {  // below the cap: hinted, not gated
    FakeEnv env;
    AvatarDirector d(env);
    Clock c;
    d.on_roster(roster_with({{2, {"Bob", 1}}}));
    provision(d, env, c, 2, 1, "Bob");
    const auto net = env.spawns_sent.at(0).at(0).net_id;
    fly(d, env, c, net, 400.0, 3.0);
    int gated = -1;
    std::string who;
    CHECK(std::fabs(speed_of(env, gated, who) - 400.0) < 15.0);
    CHECK(gated == 0);
    const std::size_t n = env.speed_log.size();
    CHECK(n <= 20);  // 3 s: changes while accelerating plus the heartbeat, never every frame (180 frames)
  }
  {  // diag.hints_off: the readout does not depend on the hint
    FakeEnv env;
    AvatarDirector d(env);
    DirectorDiag dd;
    dd.hints_off = true;
    d.set_diag(dd);
    Clock c;
    d.on_roster(roster_with({{2, {"Bob", 1}}}));
    provision(d, env, c, 2, 1, "Bob");
    const auto net = env.spawns_sent.at(0).at(0).net_id;
    fly(d, env, c, net, 400.0, 3.0);
    CHECK(env.velocities.empty());
    int gated = -1;
    std::string who;
    CHECK(std::fabs(speed_of(env, gated, who) - 400.0) < 15.0);
  }
}
