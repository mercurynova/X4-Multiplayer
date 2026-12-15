// core/ghost SpeedReadout (F23b): the rate / threshold publisher of the replicated speeds for the HUD.
#include <catch2/catch_test_macros.hpp>

#include <string>

#include "core/ghost/speed_readout.h"

using x4mp::ghost::SpeedReadout;
using x4mp::ghost::SpeedReadoutConfig;

namespace {
SpeedReadoutConfig plain() {
  SpeedReadoutConfig c;
  c.ema_tau_s = 1e-9;  // no smoothing: the exact value goes through
  c.interval_s = 0.125;  // the tests step in binary fractions of a second (0.25), so no comparison is at the mercy of rounding
  return c;
}
}  // namespace

TEST_CASE("SpeedReadout: the first poll with an entry publishes the payload, an empty set publishes nothing", "[ghost][speedreadout]") {
  SpeedReadout r("ghost", plain());
  std::string j;
  const auto poll = [&](double t) { j = std::string(r.poll(t)); return !j.empty(); };
  CHECK_FALSE(poll(0.0));
  r.set(0.0, 42, "[MP] Alice", 1240.4, false);
  REQUIRE(poll(0.25));
  CHECK(j == R"({"v":1,"src":"ghost","t":[{"id":"42","n":"Alice","s":1240,"g":0}]})");
}

TEST_CASE("SpeedReadout: at most one publish per interval, and only when something changed beyond the threshold", "[ghost][speedreadout]") {
  SpeedReadout r("avatar", plain());
  std::string j;
  const auto poll = [&](double t) { j = std::string(r.poll(t)); return !j.empty(); };
  r.set(0.0, 7, "Bob", 100.0, false);
  REQUIRE(poll(0.0));
  r.set(0.0625, 7, "Bob", 300.0, false);
  CHECK_FALSE(poll(0.0625));  // inside the interval
  r.set(0.25, 7, "Bob", 100.4, false);
  CHECK_FALSE(poll(0.25));  // below max(1 m/s, 1 %)
  r.set(0.5, 7, "Bob", 102.5, false);
  REQUIRE(poll(0.5));  // 2.5 m/s >= max(1, 1.0)
  CHECK(j.find("\"s\":103") != std::string::npos);
  r.set(0.75, 7, "Bob", 4000.0, false);
  poll(0.75);
  r.set(1.0, 7, "Bob", 4030.0, false);
  CHECK_FALSE(poll(1.0));  // 30 m/s is under 1 % of 4000
  r.set(1.25, 7, "Bob", 4041.0, false);
  CHECK(poll(1.25));
}

TEST_CASE("SpeedReadout: a flipped gated flag, a rename, a new or a vanished entry publish at once", "[ghost][speedreadout]") {
  SpeedReadout r("ghost", plain());
  std::string j;
  const auto poll = [&](double t) { j = std::string(r.poll(t)); return !j.empty(); };
  r.set(0.0, 1, "A", 50.0, false);
  REQUIRE(poll(0.0));
  r.set(0.25, 1, "A", 50.0, true);
  REQUIRE(poll(0.25));
  CHECK(j.find("\"g\":1") != std::string::npos);
  r.set(0.5, 1, "A2", 50.0, true);
  REQUIRE(poll(0.5));
  r.set(0.75, 1, "A2", 50.0, true);
  r.set(0.75, 2, "B", 0.0, false);
  REQUIRE(poll(0.75));
  r.erase(2);
  r.set(1.0, 1, "A2", 50.0, true);
  REQUIRE(poll(1.0));
  CHECK(j.find("\"id\":\"2\"") == std::string::npos);
}

TEST_CASE("SpeedReadout: an unchanged set is repeated as a heartbeat, an entry that is not set any more goes stale and an empty set is published once", "[ghost][speedreadout]") {
  SpeedReadout r("ghost", plain());
  std::string j;
  const auto poll = [&](double t) { j = std::string(r.poll(t)); return !j.empty(); };
  r.set(0.0, 1, "A", 50.0, false);
  REQUIRE(poll(0.0));
  int publishes = 0;
  for (double t = 0.25; t < 2.0; t += 0.25) {
    r.set(t, 1, "A", 50.0, false);
    if (poll(t)) ++publishes;
  }
  CHECK(publishes == 0);
  r.set(2.0, 1, "A", 50.0, false);
  CHECK(poll(2.0));  // heartbeat after heartbeat_s
  // nothing sets it any more: stale after 1 s, one empty payload, then silence
  CHECK_FALSE(poll(2.5));
  REQUIRE(poll(3.25));
  CHECK(j == R"({"v":1,"src":"ghost","t":[]})");
  CHECK_FALSE(poll(3.5));
  CHECK_FALSE(poll(9.0));
}

TEST_CASE("SpeedReadout: the speed is smoothed, bad input is harmless and names are escaped", "[ghost][speedreadout]") {
  SpeedReadout r("ghost");  // default smoothing
  r.set(0.0, 1, "A", 0.0, false);
  r.set(0.05, 1, "A", 1000.0, false);
  CHECK(r.speed_of(1) > 100.0);
  CHECK(r.speed_of(1) < 300.0);  // one 50 ms frame of a 250 ms time constant
  r.set(0.125, 0, "ignored", 5.0, false);  // id 0 is no object
  CHECK(r.size() == 1);
  r.set(0.125, 2, "Q\"\\\n", -3.0, false);
  CHECK(r.speed_of(2) == 0.0);
  std::string j;
  const auto poll = [&](double t) { j = std::string(r.poll(t)); return !j.empty(); };
  REQUIRE(poll(0.25));
  const std::string expected = std::string("\"n\":\"Q\\\"\\\\\\") + "u000a\"";  // split so the compiler sees no universal-character-name
  CHECK(j.find(expected) != std::string::npos);
}
