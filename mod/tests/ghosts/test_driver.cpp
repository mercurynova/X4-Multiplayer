// GhostDriver over a fake game (M3-10): spawn + dress + inert, movement against the analytic track, velocity hints, hide / show, sector
// changes (a cross-sector move lands within 1 m), parked label, pushed ghosts, validity, throttles, clearance, removal rules, adoption
// after a reload (no duplicates), 20 reloads.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <tuple>

#include <catch2/catch_test_macros.hpp>

#include "rig.h"

using namespace x4mp;
using namespace x4mp::test;

namespace {
double dist(const Vec3& a, const Vec3& b) { return ghost::distance(a, b); }
}  // namespace

TEST_CASE("a player ship becomes a dressed, inert ghost under the team faction", "[ghosts][driver]") {
  Rig r;
  r.add(11, circle_track(1000, 150), Rig::info(11, 2, "Pax", 2));
  r.run(1.0);
  REQUIRE(r.world.objs.size() == 1);
  const FakeObj& o = r.world.objs.begin()->second;
  CHECK(o.owner == "x4mp_team_1");
  CHECK(o.macro == "ship_arg_s_fighter_01_a_macro");
  CHECK(o.name == "[MP] Pax");  // dressed (MD) with the label
  CHECK(o.min_hull == 100);     // Q11: indestructible locally
  CHECK(o.inert);
  CHECK(o.sector == 9001);
  // registry (stash side) knows it
  REQUIRE(r.driver->registries().ghosts.size() == 1);
  const auto* e = r.driver->registries().ghosts.find(11);
  REQUIRE(e != nullptr);
  CHECK(e->local_id == o.id);
  const auto* n = r.driver->registries().netmap.find_net(11);
  REQUIRE(n != nullptr);
  CHECK(n->kind == ghost::NetKind::Ghost);
  CHECK(r.driver->counters().spawned == 1);
}

TEST_CASE("M3-28 inert_once: ActivateObject(false) runs once at the spawn, never re-asserted (default: every 5 s)", "[ghosts][driver][m328]") {
  {
    Rig r;
    r.add(11, circle_track(1000, 150), Rig::info(11, 2, "Pax", 2));
    r.run(20.0);
    CHECK(r.world.inert_calls >= 3);  // spawn + the 5 s re-asserts
  }
  {
    GhostConfig cfg;
    cfg.inert_once = true;
    Rig r(cfg);
    r.add(11, circle_track(1000, 150), Rig::info(11, 2, "Pax", 2));
    r.run(20.0);
    CHECK(r.world.inert_calls == 1);  // the spawn only
    CHECK(r.world.objs.begin()->second.inert);
  }
}

TEST_CASE("the ghost follows the analytic track (path error well under 2 m)", "[ghosts][driver]") {
  for (const auto& [name, track, bound] : {std::tuple{"circle", circle_track(1500, 250), 0.5}, std::tuple{"line", line_track(300), 0.5},
                                           std::tuple{"accel", accel_track(20, 450), 0.5}}) {
    CAPTURE(name);
    Rig r;
    r.add(11, track, Rig::info(11, 2, "Pax", 2));
    r.run(3.0);  // warm-up
    REQUIRE(r.world.objs.size() == 1);
    double worst = 0;
    int n = 0;
    for (int i = 0; i < 600; ++i) {
      (void)r.step();
      const auto v = r.driver->views();
      REQUIRE(v.size() == 1);
      const FakeObj& o = r.world.objs.begin()->second;
      const TrackPoint tp = track(r.track_time_s(v[0].represented_t_us));
      worst = std::max(worst, dist(o.pose.pos, tp.pos));
      ++n;
    }
    CHECK(worst < bound);
    CHECK(n == 600);
  }
}

TEST_CASE("velocity hints go out at 5 Hz with the speed of the path (S13.2 mode c)", "[ghosts][driver]") {
  Rig r;
  r.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  const int before = r.world.hints_total;
  r.run(10.0);
  const int sent = r.world.hints_total - before;
  CHECK(sent >= 45);
  CHECK(sent <= 55);
  REQUIRE(r.world.only() != nullptr);
  REQUIRE(r.world.only()->has_velocity);
  CHECK(std::abs(ghost::length(r.world.only()->velocity) - 300.0) < 3.0);
  // one batch per frame at most
  for (const auto& b : r.world.hint_log) CHECK(b.size() <= 1);
}

TEST_CASE("a parked ghost gets one zero hint, then a rare re-assert", "[ghosts][driver]") {
  Rig r;
  r.add(11, [](double) { return TrackPoint{}; }, Rig::info(11, 2, "Pax", 2));
  r.run(12.0);
  CHECK(r.world.hints_total <= 8);
}

TEST_CASE("a gate jump places the ghost in the new sector within 1 m", "[ghosts][driver][sector]") {
  Rig r;
  const auto track = gate_track(250, 12.0);
  r.add(11, track, Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  REQUIRE(r.world.objs.size() == 1);
  std::uint64_t last_sector = r.world.objs.begin()->second.sector;
  int changes = 0;
  int checked = 0;
  for (int i = 0; i < 60 * 40; ++i) {
    (void)r.step();
    const auto v = r.driver->views();
    const FakeObj& o = r.world.objs.begin()->second;
    const TrackPoint tp = track(r.track_time_s(v[0].represented_t_us));
    REQUIRE(r.world.objs.size() == 1);  // a sector change is a move, never a respawn
    if (o.sector != last_sector) {
      ++changes;
      last_sector = o.sector;
      CHECK(o.sector == 9000 + tp.sector);                 // the sector of the represented sample
      CHECK(dist(o.pose.pos, tp.pos) < 1.0);               // sector-LOCAL position, not a leftover of the old sector
    }
    // (the up-to-50 ms before a jump hold the last sample: the held pose is not the track at the render time)
    const double into = std::fmod(r.track_time_s(v[0].represented_t_us), 12.0);
    if (o.sector == 9000u + tp.sector && into < 11.9) {
      CHECK(dist(o.pose.pos, tp.pos) < 1.0);
      ++checked;
    }
  }
  CHECK(changes >= 2);  // 40 s of 12 s segments: jumps at ~12, 24, 36 s
  CHECK(checked > 2000);
  CHECK(r.driver->counters().spawned == 1);
  CHECK(r.driver->counters().respawned == 0);
  CHECK(r.driver->counters().sector_changes == static_cast<std::uint64_t>(changes));
}

TEST_CASE("the Hidden flag removes the ghost and the end of it shows it again", "[ghosts][driver][hide]") {
  Rig r;
  r.add(11, line_track(100), Rig::info(11, 2, "Pax", 2));
  r.flags_for = [](std::uint32_t, double t) -> std::uint16_t { return (t >= 5.0 && t < 8.0) ? ghost::kHidden : 0; };
  r.run(4.0);
  REQUIRE(r.world.objs.size() == 1);
  const std::uint64_t first_id = r.world.objs.begin()->first;
  r.run(3.0);  // the hidden window reaches the render time
  CHECK(r.world.objs.empty());
  CHECK(r.driver->registries().ghosts.size() == 0);
  CHECK(r.driver->size() == 1);  // the record stays
  CHECK(r.world.removed_ids.size() == 1);
  CHECK(r.world.removed_ids[0] == first_id);
  r.run(3.0);
  REQUIRE(r.world.objs.size() == 1);
  CHECK(r.world.objs.begin()->first != first_id);
  CHECK(r.world.objs.begin()->second.name == "[MP] Pax");
  CHECK(r.driver->counters().hidden == 1);
  CHECK(r.driver->counters().shown == 1);
  CHECK(r.driver->counters().respawned == 0);  // a deliberate hide is not a respawn
}

TEST_CASE("a parked ghost is labelled offline and relabelled when its player returns", "[ghosts][driver][label]") {
  Rig r;
  r.add(11, [](double) { return TrackPoint{}; }, Rig::info(11, 2, "[MP] Pax", 0));  // parked avatar: controller 0, name as the server sends it
  r.run(1.0);
  REQUIRE(r.world.only() != nullptr);
  CHECK(r.world.only()->name == "[MP] Pax (offline)");
  const std::uint64_t id = r.world.only()->id;
  r.driver->on_change(11, std::nullopt, std::uint16_t{2}, std::nullopt, std::nullopt);  // the player joined: controller = 2
  r.run(0.5);
  CHECK(r.world.only()->name == "[MP] Pax");
  CHECK(r.world.only()->id == id);  // renamed, not respawned
  r.driver->on_change(11, std::nullopt, std::uint16_t{0}, std::nullopt, std::nullopt);  // left again
  r.run(0.5);
  CHECK(r.world.only()->name == "[MP] Pax (offline)");
  CHECK(GhostDriver::make_label("", 7, 7) == "[MP] Player7");
  CHECK(GhostDriver::make_label("Pax (offline)", 3, 3) == "[MP] Pax");
}

TEST_CASE("a pushed ghost is put back on its path", "[ghosts][driver][solid]") {
  Rig r;
  r.add(11, line_track(0.0), Rig::info(11, 2, "Pax", 2));  // parked pose on a line track (speed 0)
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  const std::uint64_t id = r.world.only()->id;
  const Vec3 home = r.world.only()->pose.pos;
  r.world.objs[id].pose.pos = home + Vec3{10, 0, 0};  // the player bumps it
  r.run(0.5);
  CHECK(dist(r.world.objs[id].pose.pos, home) < 0.01);  // back within parked_set_interval
  // a moving ghost is re-placed every frame
  Rig m;
  m.add(11, line_track(100), Rig::info(11, 2, "Pax", 2));
  m.run(2.0);
  const int places0 = m.world.only()->places;
  m.run(1.0);
  CHECK(m.world.only()->places - places0 >= 55);
}

TEST_CASE("a lost dress is repeated until the name is there", "[ghosts][driver][dress]") {
  Rig r;
  r.world.dress_applies = false;  // MD did not get the event
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(8.0);
  REQUIRE(r.world.only() != nullptr);
  CHECK(r.world.only()->name != "[MP] Pax");
  CHECK(r.driver->counters().redressed >= 1);
  r.world.dress_applies = true;
  r.run(7.0);
  CHECK(r.world.only()->name == "[MP] Pax");
}

TEST_CASE("an object the game lost respawns, and a ghost that keeps dying is throttled", "[ghosts][driver][valid]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  r.world.objs.clear();  // destroyed by a local NPC despite the minimum hull: the id is no longer valid
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  CHECK(r.driver->counters().invalid_dropped == 1);
  CHECK(r.driver->counters().respawned == 1);
  for (int k = 0; k < 4; ++k) {
    if (const auto* e = r.driver->registries().ghosts.find(11)) r.world.objs[e->local_id].wrecked = true;  // the wreck stays behind, the ghost id is dropped
    r.run(1.5);
  }
  CHECK(r.driver->counters().respawned <= 3);  // respawn_burst = 3 per 30 s
  CHECK(r.driver->counters().invalid_dropped >= 3);
}

TEST_CASE("spawn failures back off, a missing faction is an error and never a null owner", "[ghosts][driver][spawn]") {
  Rig r;
  r.world.fail_spawns = 2;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(1.0);
  CHECK(r.world.objs.empty());
  CHECK(r.world.spawn_calls == 1);  // backing off for 2 s
  r.run(2.5);
  CHECK(r.world.spawn_calls == 2);
  r.run(2.5);
  REQUIRE(r.world.only() != nullptr);
  CHECK(r.driver->counters().spawn_failed == 2);

  Rig f;
  f.world.factions = {"player", "x4mp_team_2"};
  f.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2, "x4mp_team_1"));
  f.run(5.0);
  CHECK(f.world.objs.empty());
  CHECK(f.world.spawn_calls == 0);
  CHECK(f.driver->counters().faction_missing >= 2);
  f.world.factions.insert("x4mp_team_1");  // M3-08's library appears
  f.run(3.0);
  CHECK(f.world.objs.size() == 1);

  Rig e;
  e.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2, ""));  // no owner at all
  e.run(3.0);
  CHECK(e.world.objs.empty());
  CHECK(e.world.spawn_calls == 0);
}

TEST_CASE("nothing is spawned while the sector is not mapped", "[ghosts][driver][sector]") {
  Rig r;
  r.world.sectors.clear();
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  CHECK(r.world.objs.empty());
  CHECK(r.driver->counters().unmapped_frames > 50);
  r.world.sectors[1] = 9001;
  r.run(0.5);
  CHECK(r.world.objs.size() == 1);
}

TEST_CASE("a ghost never spawns onto the local player's ship", "[ghosts][driver][clearance]") {
  Rig r;
  r.add(11, [](double) { return TrackPoint{}; }, Rig::info(11, 2, "Pax", 2));
  r.world.local_present = true;
  r.world.local_sector = 9001;
  r.world.local_pos = {10, 5, 0};  // 11 m from the ghost's pose (0,0,0)
  r.run(3.0);
  CHECK(r.world.objs.empty());
  CHECK(r.driver->counters().deferred_clearance >= 2);
  CHECK(r.world.remove_calls == 0);  // and the player's ship was not touched
  r.world.local_pos = {500, 0, 0};
  r.run(1.0);
  CHECK(r.world.objs.size() == 1);
}

TEST_CASE("removal rules: only ghosts we spawned, never a guarded id", "[ghosts][driver][remove]") {
  Rig r;
  FakeObj unrelated;  // an NPC ship that happens to exist: nobody may touch it
  unrelated.id = 77;
  unrelated.name = "NPC";
  unrelated.owner = "argon";
  r.world.objs[77] = unrelated;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.add(12, circle_track(1200, 100), Rig::info(12, 3, "Pia", 3));
  r.run(2.0);
  CHECK(r.world.objs.size() == 3);
  r.driver->on_despawn(11, DespawnKind::Remove);
  r.run(0.2);
  CHECK(r.world.objs.size() == 2);
  CHECK(r.driver->size() == 1);
  CHECK(r.driver->registries().ghosts.size() == 1);
  CHECK(r.world.objs.count(77) == 1);
  r.driver->remove_all();
  r.run(0.2);
  CHECK(r.world.objs.size() == 1);
  CHECK(r.world.objs.count(77) == 1);
  CHECK(r.driver->size() == 0);
  CHECK(r.driver->registries().empty());
  for (const std::uint64_t id : r.world.removed_ids) CHECK(id != 77);

  // the world refuses (the id is guarded): the driver forgets the id and does not retry
  Rig g;
  g.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  g.run(2.0);
  REQUIRE(g.world.only() != nullptr);
  g.world.guarded.insert(g.world.only()->id);
  g.flags_for = [](std::uint32_t, double) -> std::uint16_t { return ghost::kHidden; };
  g.run(3.0);
  CHECK(g.driver->counters().blocked_removals == 1);
  CHECK(g.world.remove_calls == 1);
}

TEST_CASE("the own ship is never a ghost", "[ghosts][driver]") {
  Rig r;
  CHECK_FALSE(r.driver->on_spawn(Rig::info(11, 1, "Me", 1), r.now));  // controller == self
  CHECK_FALSE(r.driver->on_spawn(Rig::info(12, 1, "Me", 0), r.now));  // my parked avatar
  CHECK(r.driver->size() == 0);
  CHECK(r.driver->on_spawn(Rig::info(13, 2, "Pax", 0), r.now));  // somebody else's parked avatar
  CHECK(r.driver->size() == 1);
}

TEST_CASE("a refreshed spawn does not duplicate the ghost", "[ghosts][driver]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  for (int i = 0; i < 5; ++i) r.driver->on_spawn(Rig::info(11, 2, "Pax", 2), r.now);  // a resume re-sends every spawn
  r.run(1.0);
  CHECK(r.world.objs.size() == 1);
  CHECK(r.driver->size() == 1);
  CHECK(r.world.spawn_calls == 1);
}

TEST_CASE("a silent ghost (parked, or a quiet link) stays where it is; the server removes ghosts, silence does not", "[ghosts][driver][stale]") {
  Rig r;
  r.add(11, line_track(50), Rig::info(11, 2, "Pax", 2));
  r.run(3.0);
  REQUIRE(r.world.only() != nullptr);
  r.drop_sample = [&](std::uint32_t, double t) { return t > 3.0 && t < 40.0; };
  r.run(36.0);  // > 30 s without a sample reaching the interpolator
  CHECK(r.world.objs.size() == 1);
  CHECK(r.driver->counters().hidden == 0);
  r.run(6.0);
  CHECK(r.world.objs.size() == 1);
  CHECK(r.driver->counters().respawned == 0);
}

TEST_CASE("the spawn state is used when no Replication sample ever arrives", "[ghosts][driver][fallback]") {
  Rig r;
  InitialState st;
  st.sector = 2;
  st.pos = {100, 0, 200};
  r.tracks.clear();
  r.driver->on_spawn(Rig::info(11, 2, "Pax", 0), r.now, st);  // parked avatar, no samples at all
  r.run(0.5);
  CHECK(r.world.objs.empty());  // not yet: Replication normally follows within a moment
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  CHECK(r.world.only()->sector == 9002);
  CHECK(dist(r.world.only()->pose.pos, {100, 0, 200}) < 0.1);
  CHECK(r.world.only()->name == "[MP] Pax (offline)");
}

TEST_CASE("at most two spawns per frame", "[ghosts][driver][budget]") {
  Rig r;
  for (std::uint32_t n = 1; n <= 7; ++n) r.add(n, circle_track(1000.0 + 50.0 * n, 150), Rig::info(n, static_cast<std::uint16_t>(n + 1), "P" + std::to_string(n), static_cast<std::uint16_t>(n + 1)));
  int max_spawns = 0;
  for (int i = 0; i < 400; ++i) max_spawns = std::max(max_spawns, r.step().spawns);
  CHECK(max_spawns <= 2);
  CHECK(r.world.objs.size() == 7);
}

TEST_CASE("an owner change from the server re-owns the object", "[ghosts][driver]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(1.0);
  r.driver->on_change(11, std::nullopt, std::nullopt, std::string("x4mp_team_2"), std::uint16_t{2});
  r.run(0.5);
  CHECK(r.world.only()->owner == "x4mp_team_2");
  CHECK(r.world.owner_calls == 1);
}

// ---------------------------------------------------------------------------------------------------------------------------
// reload / save-load adoption
// ---------------------------------------------------------------------------------------------------------------------------
namespace {
// What the feature does at shutdown + init: save the stash, build a new driver, restore, adopt (needs the universe: same world).
void reload(Rig& r) {
  r.driver->save(r.stash);
  r.make_driver();
  const auto meta = r.stash.get("ghost.meta");
  REQUIRE(meta.has_value());
  REQUIRE(r.driver->restore(*meta, r.now));
  // the Replication streams of the new incarnation start empty; the server's fresh delivery re-sends the spawns
  r.next_sample_s.clear();
  for (auto& [net, tr] : r.tracks) r.next_sample_s[net] = static_cast<double>(r.now - r.base_us) / 1e6;
  r.driver->adopt(r.stash, r.now);
}
}  // namespace

TEST_CASE("reloadui: the ghosts are adopted from the stash, no second spawn", "[ghosts][driver][adopt]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.add(12, line_track(120), Rig::info(12, 3, "Pia", 3));
  r.run(3.0);
  REQUIRE(r.world.objs.size() == 2);
  const auto ids = r.world.objs;
  reload(r);
  CHECK(r.driver->counters().adopted == 2);
  r.run(3.0);
  CHECK(r.world.objs.size() == 2);
  CHECK(r.world.spawn_calls == 2);
  CHECK(r.world.removed_ids.empty());
  for (const auto& [id, o] : ids) CHECK(r.world.objs.count(id) == 1);
  CHECK(r.driver->registries().ghosts.size() == 2);
  // the ghosts keep moving after the adoption
  const Vec3 p0 = r.world.objs.begin()->second.pose.pos;
  r.run(1.0);
  CHECK(dist(p0, r.world.objs.begin()->second.pose.pos) > 1.0);
}

TEST_CASE("20 reloads: 0 leaks, 0 duplicates", "[ghosts][driver][adopt][reload]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.add(12, line_track(120), Rig::info(12, 3, "Pia", 3));
  r.add(13, [](double) { return TrackPoint{}; }, Rig::info(13, 4, "Bob", 0));
  r.run(3.0);
  REQUIRE(r.world.objs.size() == 3);
  for (int i = 0; i < 20; ++i) {
    reload(r);
    r.run(1.0);
    REQUIRE(r.world.objs.size() == 3);
  }
  CHECK(r.world.spawn_calls == 3);
  CHECK(r.world.removed_ids.empty());
  CHECK(r.driver->registries().ghosts.size() == 3);
  CHECK(r.driver->size() == 3);
}

TEST_CASE("save load: ids changed, the ghosts are found again by idcode", "[ghosts][driver][adopt][idcode]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(3.0);
  REQUIRE(r.world.objs.size() == 1);
  // the "save load": every object gets a new id (X4 renumbers components), idcode / name / owner stay
  FakeObj o = r.world.objs.begin()->second;
  r.world.objs.clear();
  o.id = 424242;
  r.world.objs[o.id] = o;
  // an unrelated object now sits at the OLD id: it must be left alone
  FakeObj other;
  other.id = 5000;
  other.name = "NPC freighter";
  other.owner = "argon";
  other.idcode = "ZZZ-999";
  r.world.objs[5000] = other;
  reload(r);
  CHECK(r.driver->counters().adopted == 1);
  r.run(2.0);
  CHECK(r.world.spawn_calls == 1);
  CHECK(r.world.objs.size() == 2);
  CHECK(r.world.objs.count(424242) == 1);
  CHECK(r.world.objs.count(5000) == 1);
  CHECK(r.world.objs[5000].name == "NPC freighter");  // never touched
  CHECK(r.world.removed_ids.empty());
  CHECK(r.driver->registries().ghosts.find(11)->local_id == 424242);
}

TEST_CASE("after a reload a vanished ghost respawns from its samples", "[ghosts][driver][adopt]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(3.0);
  REQUIRE(r.world.objs.size() == 1);
  r.world.objs.clear();  // the new universe has no such object
  reload(r);
  CHECK(r.driver->counters().adopted == 0);
  r.run(3.0);
  CHECK(r.world.objs.size() == 1);
  CHECK(r.world.spawn_calls == 2);
  // the string-table / macro data came back with the record
  CHECK(r.world.only()->macro == "ship_arg_s_fighter_01_a_macro");
  CHECK(r.world.only()->owner == "x4mp_team_1");
}

TEST_CASE("a corrupt stash adopts nothing and leaves foreign objects alone", "[ghosts][driver][adopt]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.run(3.0);
  r.driver->save(r.stash);
  r.stash.m["ghost.registries"] = "garbage";
  r.make_driver();
  REQUIRE(r.driver->restore(*r.stash.get("ghost.meta"), r.now));
  r.next_sample_s[11] = static_cast<double>(r.now - r.base_us) / 1e6;
  r.driver->adopt(r.stash, r.now);
  // the registry blob is unusable: the ghost is found by its idcode instead, no duplicate
  r.run(3.0);
  CHECK(r.world.objs.size() == 1);
  CHECK(r.world.spawn_calls == 1);

  Rig b;
  CHECK_FALSE(b.driver->restore("not a meta file", b.now));
  CHECK_FALSE(b.driver->restore("x4gm 1\nG\t1\t2\n", b.now));
  CHECK(b.driver->size() == 0);
}

TEST_CASE("session end removes every ghost and clears the registry", "[ghosts][driver][remove]") {
  Rig r;
  r.add(11, circle_track(1000, 100), Rig::info(11, 2, "Pax", 2));
  r.add(12, line_track(100), Rig::info(12, 3, "Pia", 3));
  r.run(2.0);
  REQUIRE(r.world.objs.size() == 2);
  r.driver->remove_all();
  r.run(0.1);
  CHECK(r.world.objs.empty());
  CHECK(r.driver->registries().empty());
  CHECK(r.driver->size() == 0);
  // the stash no longer lists them either
  r.driver->save(r.stash);
  Rig b;
  b.world = r.world;
  REQUIRE(b.driver->restore(*r.stash.get("ghost.meta"), b.now));
  CHECK(b.driver->size() == 0);
}

TEST_CASE("sync lines carry the player name and the path error", "[ghosts][driver][sync]") {
  Rig r;
  r.add(11, circle_track(1000, 150), Rig::info(11, 2, "Pax", 2));
  r.run(8.0);
  const auto lines = r.driver->take_sync_lines();
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].rfind("[sync] player=Pax net=11 ", 0) == 0);
  CHECK(lines[0].find("err_p50/p95/max=") != std::string::npos);
  CHECK(lines[0].find("lat_p95=") != std::string::npos);
}

namespace {
// Runs the rig at 60 fps with the fake engine integrating the velocity hints between two frames; returns the worst distance between the object and
// the pose the driver placed on the previous frame, measured right before each placement (what the engine did to it in between).
double worst_engine_drift(Rig& r, double seconds) {
  double worst = 0;
  const std::int64_t end = r.now + static_cast<std::int64_t>(seconds * 1e6);
  while (r.now < end) {
    const FakeObj* before = r.world.only();
    const Vec3 placed = before ? before->pose.pos : Vec3{};
    r.world.engine_step(1.0 / 60.0);
    if (r.world.only() != nullptr) worst = std::max(worst, dist(r.world.only()->pose.pos, placed));
    (void)r.step();
  }
  return worst;
}
}  // namespace

TEST_CASE("M3-34: at travel speed the velocity hint is zero, the engine cannot fly the object between two placements; below the cap the hint stays (Finding 23)", "[ghosts][driver][m334]") {
  // 4.8 km/s: the engine would carry the ghost 80 m between two 60 fps placements and further between the 5 Hz hints
  Rig fast;
  fast.add(11, line_track(4800), Rig::info(11, 2, "Pax", 2));
  fast.run(2.0);
  const double drift = worst_engine_drift(fast, 3.0);
  REQUIRE(fast.world.only() != nullptr);
  CHECK(drift < 1.0);
  CHECK(ghost::length(fast.world.only()->velocity) == 0.0);
  CHECK(fast.driver->counters().engine_moved == 0);

  // the old behaviour (diag.hints_all_speeds) really did hand the engine the speed
  GhostConfig legacy;
  legacy.hints_all_speeds = true;
  Rig old(legacy);
  old.add(11, line_track(4800), Rig::info(11, 2, "Pax", 2));
  old.run(2.0);
  const double old_drift = worst_engine_drift(old, 3.0);
  CHECK(old_drift > 50.0);

  // below the cap the hint still carries the speed (the target info)
  Rig slow;
  slow.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  slow.run(3.0);
  REQUIRE(slow.world.only() != nullptr);
  CHECK(std::abs(ghost::length(slow.world.only()->velocity) - 300.0) < 3.0);

  // diag.hints_off: never a hint
  GhostConfig off;
  off.hints_off = true;
  Rig none(off);
  none.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  none.run(3.0);
  CHECK(none.world.hints_total == 0);
}

TEST_CASE("M3-34: the engine guard puts back an object the engine moved (a highway capture), zeroes its velocity and says so", "[ghosts][driver][m334]") {
  // a parked ghost that the "engine" carries 286 km away every step while it is in a highway context (the 286 km repair of the two-PC run)
  Rig r;
  r.add(11, line_track(0.0), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  const std::uint64_t id = r.world.only()->id;
  const Vec3 home = r.world.only()->pose.pos;
  r.world.carry_m = 286'216.7;
  r.world.highway_ids.insert(id);
  r.world.objs[id].velocity = {500, 0, 0};  // it carries a stale velocity too
  r.world.objs[id].has_velocity = true;
  r.world.engine_step(1.0 / 60.0);
  CHECK(dist(r.world.objs[id].pose.pos, home) > 286'000.0);
  for (int i = 0; i < 20 && r.driver->counters().engine_moved == 0; ++i) {  // the guard reads every 200 ms (every frame once it hit)
    (void)r.step();
    if (r.driver->counters().engine_moved == 0) r.world.engine_step(1.0 / 60.0);
  }
  r.world.highway_ids.erase(id);  // the capture is over
  CHECK(dist(r.world.objs[id].pose.pos, home) < 0.01);                   // back on the very frame the guard read it
  CHECK(ghost::length(r.world.objs[id].velocity) == 0.0);                 // and stopped
  CHECK(r.driver->counters().engine_moved == 1);
  CHECK(r.driver->counters().engine_highway == 1);
  bool logged = false;
  for (const auto& l : r.all_logs) logged = logged || l.find("ghost engine guard: net=11") != std::string::npos;
  CHECK(logged);

  // with the guard off the object stays displaced until the parked re-assert (<= 250 ms), and nothing is counted
  GhostConfig cfg;
  cfg.engine_guard = false;
  Rig off(cfg);
  off.add(11, line_track(0.0), Rig::info(11, 2, "Pax", 2));
  off.run(2.0);
  const std::uint64_t oid = off.world.only()->id;
  off.world.objs[oid].pose.pos = off.world.objs[oid].pose.pos + Vec3{286'000, 0, 0};
  (void)off.step();
  CHECK(dist(off.world.objs[oid].pose.pos, home) > 285'000.0);
  CHECK(off.driver->counters().engine_moved == 0);
  CHECK(off.world.read_calls == 0);
}

TEST_CASE("F34: a read-back off by whole 64 km zone cells is a frame mismatch: counted and logged, not an engine move", "[ghosts][driver][f34]") {
  // 2026-12-07: 90509.7 = 64 km x sqrt(2), 202385.8 = sqrt(10), 320000.0 = 5 cells, steadily, the ghost never seen to move
  Rig r;
  r.add(11, line_track(0.0), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  const std::uint64_t id = r.world.only()->id;
  for (int i = 0; i < 40; ++i) {
    r.world.objs[id].pose.pos = r.world.objs[id].pose.pos + Vec3{64'000.0 * 3, 64'000.0, 0};
    (void)r.step();
  }
  CHECK(r.driver->counters().engine_cell_offset >= 1);
  CHECK(r.driver->counters().engine_moved == 0);
  bool logged = false;
  for (const auto& l : r.all_logs) logged = logged || l.find("whole number of 64000 m zone cells") != std::string::npos;
  CHECK(logged);
  // a displacement that is NOT a whole number of cells is still an engine move
  for (int i = 0; i < 40 && r.driver->counters().engine_moved == 0; ++i) {
    r.world.objs[id].pose.pos = r.world.objs[id].pose.pos + Vec3{286'216.7, 0, 0};
    (void)r.step();
  }
  CHECK(r.driver->counters().engine_moved >= 1);
}

TEST_CASE("F34: a MOVING ghost read back whole cells off plus tens of metres of lag is still a cell offset, not an engine move", "[ghosts][driver][f34]") {
  Rig r;
  r.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  const std::uint64_t id = r.world.only()->id;
  for (int i = 0; i < 40; ++i) {
    r.world.objs[id].pose.pos = r.world.objs[id].pose.pos + Vec3{64'000.0 * 3 + 60.0, 64'000.0, 0};  // 3+1 cells and 60 m of lag (> the old 5 m grid tolerance)
    (void)r.step();
  }
  CHECK(r.driver->counters().engine_cell_offset >= 1);
  CHECK(r.driver->counters().engine_moved == 0);
}

TEST_CASE("F34: a cell-offset log line does not mute the diagnostic line of a real engine move within the log interval", "[ghosts][driver][f34]") {
  Rig r;
  r.add(11, line_track(0.0), Rig::info(11, 2, "Pax", 2));
  r.run(2.0);
  REQUIRE(r.world.only() != nullptr);
  const std::uint64_t id = r.world.only()->id;
  for (int i = 0; i < 40 && r.driver->counters().engine_cell_offset == 0; ++i) {
    r.world.objs[id].pose.pos = r.world.objs[id].pose.pos + Vec3{64'000.0 * 3, 64'000.0, 0};
    (void)r.step();
  }
  REQUIRE(r.driver->counters().engine_cell_offset >= 1);
  for (int i = 0; i < 40 && r.driver->counters().engine_moved == 0; ++i) {  // well inside the 5 s log interval
    r.world.objs[id].pose.pos = r.world.objs[id].pose.pos + Vec3{286'216.7, 0, 0};
    (void)r.step();
  }
  REQUIRE(r.driver->counters().engine_moved >= 1);
  bool move_logged = false;
  for (const auto& l : r.all_logs) move_logged = move_logged || l.find("the game moved our object") != std::string::npos;
  CHECK(move_logged);
}

TEST_CASE("M3-34: a re-hosted authority's ghost spawns without any sample, shows nothing until the real pose, then holds exactly that pose (Finding 22)", "[ghosts][driver][m334]") {
  // The spawn carries no state (the server withholds a pose-less self-spawn); the first Replication entry is the real pose; then only keyframes
  // of the resting ship arrive, every 15 s, with ever-newer times and the SAME pose. The ghost must never be anywhere else.
  Rig r;
  const Vec3 real{201'290.0, 64.0, -640.0};
  r.tracks.clear();
  r.driver->on_spawn(Rig::info(15, 11, "[MP] Alice", 11), r.now, std::nullopt);
  for (int i = 0; i < 90; ++i) (void)r.step();
  CHECK(r.world.objs.empty());  // no pose, no object (not at the sector origin)
  const std::int64_t t0 = r.now;
  TrackPoint tp;
  tp.pos = real;
  tp.sector = 2;
  double worst = 0;
  for (int k = 0; k < 8; ++k) {  // 2 minutes
    r.ingest(15, tp, t0 + k * 15'000'000, r.now);
    for (int i = 0; i < 60 * 15; ++i) {
      (void)r.step();
      if (const FakeObj* o = r.world.only()) worst = std::max(worst, dist(o->pose.pos, real));
    }
  }
  REQUIRE(r.world.only() != nullptr);
  CHECK(worst < 0.05);
  CHECK(r.world.only()->places <= 60 * 120 / 15 + 8);  // parked: re-asserted every 250 ms at most, never moved around
}

namespace {
// Cruises at `v0` for `cruise_s`, then decelerates at `decel` m/s^2 to a stop.
Track brake_track(double v0, double cruise_s, double decel) {
  return [=](double t) {
    TrackPoint p;
    const Vec3 dir{0.6, 0.0, 0.8};
    double s, v;
    if (t < cruise_s) {
      s = v0 * t;
      v = v0;
    } else {
      const double tb = std::min(t - cruise_s, v0 / decel);
      s = v0 * cruise_s + v0 * tb - 0.5 * decel * tb * tb;
      v = v0 - decel * tb;
    }
    p.pos = dir * s;
    p.vel = dir * v;
    p.rot = {0.6435, 0.0, 0.0};
    return p;
  };
}
}  // namespace

TEST_CASE("F23c: a hard brake zeroes the velocity hint (the map extrapolates from it); a gentle slow-down keeps it", "[ghosts][driver][f23c]") {
  // 300 m/s -> 0 in 2 s (150 m/s^2): every hint is at least one hint period stale, so the map icon would overshoot
  Rig hard;
  hard.add(11, brake_track(300, 3.0, 150), Rig::info(11, 2, "Pax", 2));
  hard.run(3.0);
  REQUIRE(hard.world.only() != nullptr);
  CHECK(ghost::length(hard.world.only()->velocity) > 250.0);  // cruising: the hint carries the speed
  hard.run(1.0);                                              // half-way through the brake
  CHECK(ghost::length(hard.world.only()->velocity) == 0.0);
  for (int i = 0; i < 20; ++i) {                              // and it stays zero for the whole brake, whatever the phase of the 5 Hz hint
    hard.run(0.05);
    CHECK(ghost::length(hard.world.only()->velocity) == 0.0);
  }

  // a gentle slow-down (5 m/s^2) keeps the hint
  Rig gentle;
  gentle.add(11, brake_track(300, 3.0, 5), Rig::info(11, 2, "Pax", 2));
  gentle.run(4.0);
  REQUIRE(gentle.world.only() != nullptr);
  CHECK(ghost::length(gentle.world.only()->velocity) > 280.0);

  // the threshold is the config knob: with it raised the hard brake keeps its (stale) hint
  GhostConfig lax;
  lax.hint_max_decel_mps2 = 1.0e9;
  Rig old(lax);
  old.add(11, brake_track(300, 3.0, 150), Rig::info(11, 2, "Pax", 2));
  old.run(4.0);
  CHECK(ghost::length(old.world.only()->velocity) > 100.0);
}

namespace {
// Cruises at `v0` in sector 1, jumps through a gate at `t_jump` (sector 2, Teleport on the first 20 Hz sample) and flies there at `v_burst` until
// `t_burst_end`, then at `v0` again (a superhighway crossing and its exit).
Track highway_track(double v0, double t_jump, double v_burst, double t_burst_end) {
  return [=](double t) {
    TrackPoint p;
    const Vec3 dir{0.0, 0.0, 1.0};
    double s;
    double v;
    if (t < t_jump) {
      s = v0 * t;
      v = v0;
      p.sector = 1;
    } else if (t < t_burst_end) {
      s = v_burst * (t - t_jump);
      v = v_burst;
      p.sector = 2;
      if (t - t_jump < 0.05) p.flags |= kTeleport;
    } else {
      s = v_burst * (t_burst_end - t_jump) + v0 * (t - t_burst_end);
      v = v0;
      p.sector = 2;
    }
    p.pos = dir * s;
    p.vel = dir * v;
    return p;
  };
}
}  // namespace

TEST_CASE("F32: a sector change zeroes the outstanding hint at once and no hint goes out until the speed gate has seen calm, real data", "[ghosts][driver][f32]") {
  Rig r;
  const double t_jump = 6.0;
  r.add(11, highway_track(300, t_jump, 300, 1e9), Rig::info(11, 2, "Pax", 2));  // the speed itself does not change: only the placement jumps
  r.run(3.0);
  REQUIRE(r.world.only() != nullptr);
  CHECK(ghost::length(r.world.only()->velocity) > 250.0);  // cruising below the cap: the hint carries the speed
  bool changed = false;
  double since_change_s = 0;
  double first_hint_after = -1;
  std::uint64_t last_sector = r.world.only()->sector;
  for (int i = 0; i < 60 * 8; ++i) {
    (void)r.step();
    const FakeObj* o = r.world.only();
    REQUIRE(o != nullptr);
    if (!changed && o->sector != last_sector) changed = true;
    if (!changed) continue;
    since_change_s += 1.0 / 60.0;
    const bool hinted = ghost::length(o->velocity) > 1.0;
    if (since_change_s < 0.5) {
      CHECK_FALSE(hinted);  // the old velocity must not carry the object on, and the new one needs the settle time
    } else if (hinted && first_hint_after < 0) {
      first_hint_after = since_change_s;
    }
  }
  REQUIRE(changed);
  CHECK(first_hint_after > 0.0);  // real data after the jump: the hint is back
  CHECK(first_hint_after < 1.5);
}

TEST_CASE("F32: after a burst at superhighway speed no hint goes out until the rendered speed has been calm for the settle time", "[ghosts][driver][f32]") {
  Rig r;
  const double t_jump = 4.0, t_end = 6.0;
  const auto track = highway_track(300, t_jump, 9000, t_end);
  r.add(11, track, Rig::info(11, 2, "Pax", 2));
  r.run(3.0);
  double worst_during_calm_window = 0;
  double first_hint_after_burst = -1;
  for (int i = 0; i < 60 * 8; ++i) {
    (void)r.step();
    const auto v = r.driver->views();
    if (v.empty() || r.world.only() == nullptr) continue;
    const double rendered_t = r.track_time_s(v[0].represented_t_us);
    const double hint = ghost::length(r.world.only()->velocity);
    if (rendered_t > t_jump + 0.2 && rendered_t < t_end) CHECK(hint == 0.0);  // travel speed: never a hint
    if (rendered_t >= t_end + 0.05 && rendered_t < t_end + 0.6) worst_during_calm_window = std::max(worst_during_calm_window, hint);
    if (rendered_t >= t_end + 0.05 && hint > 1.0 && first_hint_after_burst < 0) first_hint_after_burst = rendered_t - t_end;
  }
  CHECK(worst_during_calm_window == 0.0);  // the first slow samples after the burst are the first: no hint inside the settle time
  CHECK(first_hint_after_burst > 0.6);
  CHECK(first_hint_after_burst < 2.0);
}

namespace {
bool hinted_now(Rig& r) { return r.world.only() != nullptr && ghost::length(r.world.only()->velocity) > 1.0; }
}  // namespace

TEST_CASE("F32: a ghost created by a spawn message (not restored) builds its hint gate from the config", "[ghosts][driver][f32]") {
  GhostConfig cfg;
  cfg.hint_settle_us = 3'000'000;  // not the 0.6 s default
  Rig r(cfg);
  r.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  double first_hint_s = -1, t = 0;
  for (int i = 0; i < 60 * 8; ++i) {
    (void)r.step();
    t += 1.0 / 60.0;
    if (first_hint_s < 0 && hinted_now(r)) first_hint_s = t;
  }
  CHECK(first_hint_s > 2.9);  // the default gate would have let the first hint out after about 0.6 s
  CHECK(first_hint_s < 5.0);
}

TEST_CASE("F32: an engine guard hit restarts the calm period: no hint before the settle time, even after guard_hot_us is over", "[ghosts][driver][f32]") {
  GhostConfig cfg;
  cfg.guard_hot_us = 100'000;  // the hot window is over long before the settle time
  cfg.hint_settle_us = 1'500'000;
  Rig r(cfg);
  r.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  r.run(5.0);
  REQUIRE(hinted_now(r));  // cruising below the cap: the hint carries the speed
  const std::uint64_t id = r.world.only()->id;
  int guard = 0;
  while (r.driver->counters().engine_moved == 0 && guard++ < 30) {  // the game keeps moving our object until the 5 Hz guard has read it
    r.world.objs[id].pose.pos = r.world.objs[id].pose.pos + Vec3{5000, 0, 0};
    (void)r.step();
  }
  REQUIRE(r.driver->counters().engine_moved >= 1);
  const std::int64_t hit_us = r.now;
  bool early_hint = false;
  double first_hint_after_s = -1;
  for (int i = 0; i < 60 * 5; ++i) {
    (void)r.step();
    const double since_s = static_cast<double>(r.now - hit_us) / 1e6;
    if (hinted_now(r)) {
      if (since_s < 1.4) early_hint = true;
      if (first_hint_after_s < 0) first_hint_after_s = since_s;
    }
  }
  CHECK_FALSE(early_hint);
  CHECK(first_hint_after_s >= 1.4);  // and the hint does come back once the data is calm again
  CHECK(first_hint_after_s < 4.0);
}

// F23b: the HUD gets the TRUE replicated speed even where the velocity hint is gated to zero.
namespace {
double last_published_speed(const FakeWorld& w, int* gated = nullptr, std::string* name = nullptr) {
  if (w.speed_log.empty()) return -1.0;
  const std::string& j = w.speed_log.back();
  const auto s = j.find("\"s\":");
  if (s == std::string::npos) return -1.0;
  if (gated) *gated = j.find("\"g\":1") != std::string::npos ? 1 : 0;
  if (name) {
    const auto n = j.find("\"n\":\"");
    *name = j.substr(n + 5, j.find('"', n + 5) - (n + 5));
  }
  return std::atof(j.c_str() + s + 4);
}
}  // namespace

TEST_CASE("F23b: the published speed is the replicated one: 4800 m/s with the hint zero is flagged gated, 300 m/s with a hint is not", "[ghosts][driver][f23b]") {
  Rig fast;
  fast.add(11, line_track(4800), Rig::info(11, 2, "Pax", 2));
  fast.run(3.0);
  REQUIRE(fast.world.only() != nullptr);
  CHECK(ghost::length(fast.world.only()->velocity) == 0.0);  // the hint stays gated, as before
  int gated = -1;
  std::string who;
  const double sp = last_published_speed(fast.world, &gated, &who);
  CHECK(std::abs(sp - 4800.0) < 100.0);
  CHECK(gated == 1);
  CHECK(who == "Pax");

  Rig slow;
  slow.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  slow.run(3.0);
  REQUIRE(slow.world.only() != nullptr);
  CHECK(std::abs(ghost::length(slow.world.only()->velocity) - 300.0) < 3.0);
  const double sp2 = last_published_speed(slow.world, &gated);
  CHECK(std::abs(sp2 - 300.0) < 10.0);
  CHECK(gated == 0);
}

TEST_CASE("F23b: a standing (parked) ghost stays in the speed readout as 0 m/s past the stale time", "[ghosts][driver][f23b]") {
  Rig r;
  r.add(11, line_track(0.0), Rig::info(11, 2, "Pax", 2));
  r.run(5.0);
  REQUIRE_FALSE(r.world.speed_log.empty());
  int gated = -1;
  std::string who;
  CHECK(last_published_speed(r.world, &gated, &who) == 0.0);
  CHECK(gated == 0);
  CHECK(who == "Pax");
  const std::size_t n = r.world.speed_log.size();
  r.run(3.0);  // the heartbeat keeps repeating it: the entry did not go stale
  CHECK(r.world.speed_log.size() > n);
  CHECK(last_published_speed(r.world) == 0.0);
}

TEST_CASE("F23b: the speed readout is rate limited and quiet at a steady speed", "[ghosts][driver][f23b]") {
  Rig r;
  r.add(11, line_track(300), Rig::info(11, 2, "Pax", 2));
  r.run(3.0);
  const std::size_t before = r.world.speed_log.size();
  r.run(10.0);  // steady speed: only the 2 s heartbeat
  const std::size_t sent = r.world.speed_log.size() - before;
  CHECK(sent <= 7);
  CHECK(sent >= 3);
  // the hint rate is not touched
  const int hints = r.world.hints_total;
  r.run(2.0);
  CHECK(r.world.hints_total - hints >= 8);
}
