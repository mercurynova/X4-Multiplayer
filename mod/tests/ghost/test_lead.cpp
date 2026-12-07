// Sender stamps that LEAD the receiver clock (the server's PlayerSampleClock stamps up to ~0.25 s ahead): the render time is now - delay,
// the newest sample is at now + lead, so the ring must reach back delay + lead (+ margin) or the oldest sample is shown statically (PoseState::Early).
#include <cstdio>

#include <catch2/catch_test_macros.hpp>

#include "sim.h"

using namespace x4mp::test;

namespace {
SimResult run_lead(double lead_ms, double ramp_ms_per_s) {
  NetModel net;
  net.base_ms = 15;
  net.jitter_ms = 0;
  net.lead_ms = lead_ms;
  net.lead_ramp_ms_per_s = ramp_ms_per_s;
  SimOptions opt;
  opt.duration_s = 30.0;
  opt.cfg.default_delay_us = 250'000;  // a fast stream with enough arrival jitter sits at its 250 ms ceiling: pin it there
  opt.cfg.min_delay_us = 250'000;
  return run_track(circle_track(3000, 265), net, opt);
}
void print(const char* name, const SimResult& r) {
  std::printf("[ghost-lead] %-22s | [sync] err p50/p95/max=%.2f/%.2f/%.2f steady_p95=%.2f extrap=%llu held=%llu snaps=%llu | TRUE(render t) p50/p95/max=%.2f/%.2f/%.2f | "
              "early=%llu of %llu | delay %lld..%lld ms\n",
              name, r.report.err_p50, r.report.err_p95, r.report.err_max, r.report.err_steady_p95,
              static_cast<unsigned long long>(r.report.extrapolated_frames), static_cast<unsigned long long>(r.report.held_frames),
              static_cast<unsigned long long>(r.report.snaps), r.true_render_p50, r.true_render_p95, r.true_render_max,
              static_cast<unsigned long long>(r.early_frames), static_cast<unsigned long long>(r.report.frames),
              static_cast<long long>(r.delay_min_us / 1000), static_cast<long long>(r.delay_max_us / 1000));
  std::fflush(stdout);
}
}  // namespace

TEST_CASE("lead exploration (prints)", "[ghost][lead][.explore]") {
  for (double lead : {0.0, 100.0, 150.0, 200.0, 250.0}) {
    char name[48];
    std::snprintf(name, sizeof name, "const lead %.0f ms", lead);
    print(name, run_lead(lead, 0.0));
  }
  print("ramp 40ms/s 0..250", run_lead(250.0, 40.0));
}

TEST_CASE("stamps 250 ms ahead of the receiver clock never reach the Early state", "[ghost][lead]") {
  // 20 Hz, ~265 m/s on a gentle turn, delay pinned at 250 ms, sender stamps 250 ms ahead: the ring has to reach back delay + lead = 500 ms.
  // With kRing = 8 (350 ms) the render time fell before the oldest sample on ~100 % of frames (steady error ~24 m).
  const SimResult r = run_lead(250.0, 0.0);
  print("regression lead 250", r);
  CHECK(r.early_frames == 0);
  CHECK(r.report.early_frames == 0);
  CHECK(r.report.err_steady_p95 < 10.0);
  CHECK(r.true_steady_p95 < 10.0);
  CHECK(r.true_render_p95 < 10.0);
}

TEST_CASE("a lead that ramps 0 -> 250 ms and snaps back never reaches the Early state", "[ghost][lead]") {
  const SimResult r = run_lead(250.0, 40.0);
  print("regression ramp", r);
  CHECK(r.early_frames == 0);
  CHECK(r.report.err_steady_p95 < 10.0);
  CHECK(r.true_render_p95 < 10.0);
}

TEST_CASE("early frames are counted and printed at the end of the [sync] line", "[ghost][lead]") {
  x4mp::ghost::SyncReport rep;
  rep.frames = 10;
  rep.early_frames = 3;
  const std::string line = x4mp::ghost::format_sync_line(7, rep);
  CHECK(line.find("held=0 early=3") != std::string::npos);
  CHECK(line.rfind("early=3") == line.size() - 7);
}

// A client frame stall (a loaded CI runner, a save, a window drag) is not a path error of the interpolator: after 1.5 s freezes of the render loop on a
// 3 km turn at 265 m/s the displayed pose still matches the track. (HostSimM3 sync-report flake, 4th occurrence 2026-12-04: the windows with 22-37 m
// p95 were the ones where the client rendered 147-216 instead of ~292 frames; the interpolator is clean here, so sync-report.ps1 now skips such windows.)
TEST_CASE("a client frame stall leaves no path error in the interpolator", "[ghost][stall]") {
  NetModel net;
  net.base_ms = 15;
  SimOptions opt;
  opt.duration_s = 30.0;
  opt.stall_at_s = {8.0, 14.0, 20.0};
  opt.stall_len_s = 1.5;
  const SimResult r = run_track(circle_track(3000, 265), net, opt);
  print("stall 1.5 s x3", r);
  CHECK(r.true_render_max < 3.0);
  CHECK(r.report.err_max < 3.0);
}
