#include "core/ghost/interpolator.h"

#include <algorithm>
#include <cmath>

namespace x4mp::ghost {

// ---------------------------------------------------------------------------------------------
// DelayController
// ---------------------------------------------------------------------------------------------

void DelayController::on_sample(std::int64_t arrival_us, std::int64_t sample_t_us, std::int64_t sample_dt_us) noexcept {
  d_[head_] = arrival_us - sample_t_us;
  head_ = (head_ + 1) % kWin;
  if (n_ < kWin) ++n_;
  // M3-33: the MEDIAN of the last 16 intervals (a stall is one outlier, not a new rate). Gaps above slow_interval_max_us are not a stream rate at
  // all: a stationary ghost only gets a keyframe every few seconds (extrapolating a ship at rest is exact), a hidden one 1 Hz.
  if (sample_dt_us > 0 && sample_dt_us <= cfg_.slow_interval_max_us) {
    iv_[iv_head_] = std::max<std::int64_t>(sample_dt_us, 10'000);
    iv_head_ = (iv_head_ + 1) % kIv;
    if (iv_n_ < kIv) ++iv_n_;
    if (iv_n_ >= 3) {
      std::array<std::int64_t, kIv> m;
      std::copy_n(iv_.begin(), iv_n_, m.begin());
      const auto mid = m.begin() + static_cast<std::ptrdiff_t>(iv_n_ / 2);
      std::nth_element(m.begin(), mid, m.begin() + static_cast<std::ptrdiff_t>(iv_n_));
      interval_us_ = static_cast<double>(*mid);
    }
  }
  const double interval_part = 1.5 * interval_us_;
  // a slow stream may use more than max_delay_us: its own interval (+ 100 ms), at most max_interval_delay_us; a fast one keeps 250 ms
  const double hi_d = std::max(static_cast<double>(cfg_.max_delay_us), std::min(static_cast<double>(cfg_.max_interval_delay_us), interval_part + 100'000.0));
  const std::int64_t hi = static_cast<std::int64_t>(hi_d);
  if (!cfg_.adaptive_delay) {
    target_us_ = cfg_.default_delay_us;
    return;
  }
  if (n_ < 16) {
    // not enough samples for the jitter yet: the default, or the interval if that is longer
    target_us_ = std::clamp<std::int64_t>(std::max(cfg_.default_delay_us, static_cast<std::int64_t>(iv_n_ >= 3 ? interval_part : 0.0)), cfg_.min_delay_us, hi);
    return;
  }
  std::array<std::int64_t, kWin> tmp;
  std::copy_n(d_.begin(), n_, tmp.begin());
  const std::int64_t lo = *std::min_element(tmp.begin(), tmp.begin() + static_cast<std::ptrdiff_t>(n_));
  for (std::size_t i = 0; i < n_; ++i) tmp[i] -= lo;
  const std::size_t rank = static_cast<std::size_t>(0.95 * static_cast<double>(n_ - 1) + 0.5);
  std::nth_element(tmp.begin(), tmp.begin() + static_cast<std::ptrdiff_t>(rank), tmp.begin() + static_cast<std::ptrdiff_t>(n_));
  jitter_p95_us_ = static_cast<double>(tmp[rank]);
  const double want = interval_part + 2.0 * jitter_p95_us_;
  target_us_ = std::clamp<std::int64_t>(static_cast<std::int64_t>(want), cfg_.min_delay_us, hi);
}

void DelayController::step(std::int64_t dt_us) noexcept {
  if (dt_us <= 0) return;
  if (current_us_ < target_us_) {
    // up to 100 ms per second; 500 ms per second while far below the target (a slow stream: better a short slow-motion than extrapolation)
    const std::int64_t rise = (target_us_ - current_us_ > 250'000) ? dt_us / 2 : dt_us / 10;
    current_us_ = std::min(target_us_, current_us_ + rise);
  } else if (current_us_ > target_us_) {
    // down to 10 ms per second; 100 ms per second while more than 250 ms above the target (a slow stream that became fast again)
    const std::int64_t fall = (current_us_ - target_us_ > 250'000) ? dt_us / 10 : dt_us / 100;
    current_us_ = std::max(target_us_, current_us_ - fall);
  }
  current_us_ = std::clamp(current_us_, cfg_.min_delay_us, std::max(cfg_.max_delay_us, cfg_.max_interval_delay_us));
}

// ---------------------------------------------------------------------------------------------
// Interpolator
// ---------------------------------------------------------------------------------------------

bool Interpolator::discontinuity(const Sample& a, const Sample& b) noexcept {
  return (b.flags & kTeleport) || a.sector != b.sector || ((a.flags | b.flags) & kHidden);
}

void Interpolator::push(const Sample& s, std::int64_t arrival_us) noexcept {
  if (arrival_us != 0) {
    const std::int64_t dt = (have_push_ && s.t_us > last_push_t_us_) ? s.t_us - last_push_t_us_ : 0;
    delay_.on_sample(arrival_us, s.t_us, dt);
  }
  // Sorted insert; equal time replaces; older than a full ring is dropped.
  std::size_t i = n_;
  while (i > 0 && ring_[i - 1].s.t_us > s.t_us) --i;
  if (i > 0 && ring_[i - 1].s.t_us == s.t_us) {
    ring_[i - 1] = {s, euler_to_quat(s.rot)};
  } else {
    if (n_ == kRing) {
      if (i == 0) return;
      for (std::size_t k = 1; k < n_; ++k) ring_[k - 1] = ring_[k];
      --i;
      --n_;
    }
    for (std::size_t k = n_; k > i; --k) ring_[k] = ring_[k - 1];
    ring_[i] = {s, euler_to_quat(s.rot)};
    ++n_;
  }
  if (!have_push_ || s.t_us > last_push_t_us_) last_push_t_us_ = s.t_us;
  have_push_ = true;
  stats_.on_source_sample(s.t_us, s.sector, s.flags, s.pos);
}

void Interpolator::apply_state(std::int64_t t_us, std::uint16_t flags, std::uint8_t hull, std::uint8_t shield) noexcept {
  for (std::size_t k = n_; k > 0; --k) {
    Sample& s = ring_[k - 1].s;
    if (s.t_us <= t_us) {
      s.flags = flags;
      s.hull = hull;
      s.shield = shield;
      return;
    }
  }
  if (n_ > 0) {  // the state change predates everything we hold: apply to the oldest
    Sample& s = ring_[0].s;
    s.flags = flags;
    s.hull = hull;
    s.shield = shield;
  }
}

Interpolator::Raw Interpolator::evaluate(std::int64_t t) const noexcept {
  Raw r;
  if (n_ == 0) return r;

  auto fill_static = [&](const Node& nd, PoseState st) {
    r.state = st;
    r.sector = nd.s.sector;
    r.flags = nd.s.flags;
    r.hull = nd.s.hull;
    r.shield = nd.s.shield;
    r.pos = nd.s.pos;
    r.rot = nd.s.rot;
    r.vel = {};
    r.speed = length(nd.s.vel);
    r.governing_t_us = nd.s.t_us;
    r.governing_flags = nd.s.flags;
    r.represented_t_us = nd.s.t_us;
  };

  if (t < ring_[0].s.t_us) {
    fill_static(ring_[0], PoseState::Early);
    return r;
  }
  std::size_t i = n_ - 1;
  while (i > 0 && ring_[i].s.t_us > t) --i;  // last sample with t_us <= t
  const Node& a = ring_[i];

  // The pose of sample `i` carried on past its own time: linear extrapolation for at most extrap_cap, then held, stale after stale_us.
  auto extrapolate = [&](std::size_t idx) {
    const Node& n0 = ring_[idx];
    const std::int64_t age = t - n0.s.t_us;
    fill_static(n0, PoseState::Interpolating);
    r.represented_t_us = t;
    if (age <= 0) return;
    const std::int64_t capped = std::min(age, cfg_.extrap_cap_us);
    const double cap_s = static_cast<double>(capped) / 1e6;
    Vec3 vel = n0.s.vel;
    const bool have_prev_seg = idx >= 1 && !discontinuity(ring_[idx - 1].s, n0.s) && n0.s.t_us > ring_[idx - 1].s.t_us;
    const double prev_dt_s = have_prev_seg ? static_cast<double>(n0.s.t_us - ring_[idx - 1].s.t_us) / 1e6 : 0.0;
    // Velocity unknown (the sender gave none on two samples in a row): fall back to the finite difference. A sender that reports
    // velocity and says it has stopped is believed.
    // M3-34 (Finding 22): only over a gap that can be a stream's own interval (<= slow_interval_max_us). Over seconds (a resting ship's keyframes, a spawn
    // placeholder followed by the real pose) the difference is not a velocity: the (0,0,0) placeholder of a re-hosted authority's ship and its real pose
    // 7 s later gave 28 km/s, and the ghost was held 14 km beyond the real spot until a later keyframe replaced the pair.
    if (length(vel) < 1e-9 && have_prev_seg && length(ring_[idx - 1].s.vel) < 1e-9 && prev_dt_s * 1e6 <= static_cast<double>(cfg_.slow_interval_max_us)) {
      vel = (n0.s.pos - ring_[idx - 1].s.pos) * (1.0 / prev_dt_s);
    }
    r.pos = n0.s.pos + vel * cap_s;
    r.speed = length(vel);
    // The heading is carried on at the previous segment's angular rate only for a MOVING ship on a stream-rate segment. A ship that reports no velocity
    // (at rest, turning in place) sends rotation-only entries and then nothing until its next keyframe: continuing its last turn rate for the 500 ms
    // cap and then holding the overshoot showed a heading up to ~1.5 rad past the real one for up to 5 s (HostSimM3 turn-in-place flake, 2026-10-20: a
    // 0.3 rad turn after 2.0 rad read -1.23). Such a ghost holds the newest real heading.
    // M3-36: gated on a real speed (vel includes the finite-difference fallback, so mm jitter of a ship turning in place must not pass), the
    // extrapolation time is limited to angular_extrap_cap and the angle to angular_extrap_max_rad, and once the position is Held the heading
    // eases back to the newest real one (a moving ship that turns and then stalls used to hold the overshoot up to stale_us).
    if (have_prev_seg && length(vel) > cfg_.angular_extrap_min_speed_mps && prev_dt_s * 1e6 <= static_cast<double>(cfg_.slow_interval_max_us)) {
      double te_us = static_cast<double>(std::min(age, cfg_.angular_extrap_cap_us));
      if (age > cfg_.extrap_cap_us) {
        const double ease = 1.0 - static_cast<double>(age - cfg_.extrap_cap_us) / static_cast<double>(cfg_.angular_extrap_cap_us);
        te_us *= ease > 0.0 ? ease : 0.0;
      }
      double f = te_us / 1e6 / prev_dt_s;
      const double step_rad = 2.0 * std::acos(std::min(1.0, std::abs(dot(ring_[idx - 1].q, n0.q))));
      if (step_rad * f > cfg_.angular_extrap_max_rad) f = cfg_.angular_extrap_max_rad / step_rad;
      if (f > 0.0) r.rot = quat_to_euler(slerp(ring_[idx - 1].q, n0.q, 1.0 + f));
    }
    if (age > cfg_.stale_us) {
      r.state = PoseState::Stale;
      r.vel = {};
    } else if (age > cfg_.extrap_cap_us) {
      r.state = PoseState::Held;
      r.vel = {};
    } else {
      r.state = PoseState::Extrapolating;
      r.vel = vel;
    }
    r.represented_t_us = n0.s.t_us + capped;
  };

  if (i + 1 < n_) {
    const Node& b = ring_[i + 1];
    if (discontinuity(a.s, b.s)) {
      // M3-31: hold the earlier sample's pose until the new one is reached, then snap. The hold is the SAME pose the render showed before this
      // sample arrived (the capped extrapolation, or hidden once stale): going back to the raw earlier sample made a silent gap (a superhighway)
      // end with a jump back to the old pose and sector before the move to the new one.
      extrapolate(i);
      if (r.state == PoseState::Extrapolating) r.state = PoseState::Interpolating;
      r.vel = {};
      return r;
    }
    const double seg_s = static_cast<double>(b.s.t_us - a.s.t_us) / 1e6;
    const double u = static_cast<double>(t - a.s.t_us) / static_cast<double>(b.s.t_us - a.s.t_us);
    fill_static(a, PoseState::Interpolating);
    const bool no_vel = length(a.s.vel) < 1e-6 && length(b.s.vel) < 1e-6;
    r.pos = no_vel ? a.s.pos + (b.s.pos - a.s.pos) * u : hermite(a.s.pos, a.s.vel, b.s.pos, b.s.vel, seg_s, u);
    r.rot = quat_to_euler(slerp(a.q, b.q, u));
    r.vel = a.s.vel + (b.s.vel - a.s.vel) * u;
    r.speed = length(r.vel);
    if (no_vel) {
      r.vel = (b.s.pos - a.s.pos) * (1.0 / seg_s);
      r.speed = length(r.vel);
    }
    r.flags = a.s.flags;
    r.represented_t_us = t;
    return r;
  }

  // Past (or exactly at) the newest sample.
  extrapolate(n_ - 1);
  return r;
}

RenderPose Interpolator::render(std::int64_t now_us) noexcept {
  RenderPose out;
  std::int64_t dt_real = 0;
  if (last_now_us_ != 0 && now_us > last_now_us_) dt_real = std::min<std::int64_t>(now_us - last_now_us_, 1'000'000);
  last_now_us_ = now_us;
  delay_.step(dt_real);

  const std::int64_t t = now_us - delay_.current_us();
  out.render_t_us = t;
  const Raw r = evaluate(t);
  if (r.state == PoseState::Empty) return out;

  const bool hidden = (r.flags & kHidden) != 0 || r.state == PoseState::Stale;
  bool snap = false;
  if (!have_prev_) {
    snap = true;
  } else {
    if (r.sector != prev_.sector) snap = true;
    if (r.governing_t_us != prev_.governing_t_us && (r.governing_flags & kTeleport)) snap = true;
    if (hidden != prev_hidden_) snap = true;
    if (!snap) {
      double dt_t = static_cast<double>(t - prev_render_t_us_) / 1e6;
      if (dt_t < 0) dt_t = 0;
      const Vec3 err = r.pos - (prev_.pos + prev_.vel * dt_t);
      const double e = length(err);
      const double limit = std::max(cfg_.snap_min_m, std::max(r.speed, prev_.speed) * cfg_.snap_speed_s);
      if (e > limit) snap = true;
      else if (e > cfg_.blend_deadband_m) offset_ = offset_ - err;
    }
  }
  if (snap) {
    offset_ = {};
  } else if (dt_real > 0) {
    const double k = 1.0 - static_cast<double>(dt_real) / static_cast<double>(cfg_.blend_us);
    offset_ = offset_ * (k > 0 ? k : 0.0);
  }

  out.state = r.state;
  out.sector = r.sector;
  out.pos = r.pos + offset_;
  out.rot = r.rot;
  out.flags = r.flags;
  out.hull = r.hull;
  out.shield = r.shield;
  out.snapped = snap;
  out.hidden = hidden;
  out.speed_mps = r.speed;
  out.represented_t_us = r.represented_t_us;

  if (!hidden) {
    stats_.on_render(now_us, t, r.represented_t_us, r.sector, out.pos, r.speed);
    stats_.count_frame(snap && have_prev_, r.state == PoseState::Extrapolating, r.state == PoseState::Held, r.state == PoseState::Early);
  }
  prev_ = r;
  prev_render_t_us_ = t;
  prev_hidden_ = hidden;
  have_prev_ = true;
  return out;
}

}  // namespace x4mp::ghost
