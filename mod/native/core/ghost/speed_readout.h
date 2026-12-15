#pragma once
// core/ghost: SpeedReadout, the replicated speed of the inert objects (ghosts, avatars) for OUR OWN UI (F23b).
//
// The velocity hint that makes the game's target info show a speed is gated (HintGate: zero above 1000 m/s, for 0.6 s after any jump, while braking hard),
// because a non-zero hint at those times lets the engine fly the object away (Findings 23 / 23c / 32). The target info therefore shows 0 m/s at travel
// speed. Players need the other player's TRUE speed to match speed and fly together, so the speed the mod already knows (the rendered, replicated one) is
// published to Lua, which shows it on the HUD line when the player's target is one of these objects.
//
//   set()   per object, any rate (every frame is fine): local component id, the player's name, the replicated speed, whether the hint is currently zero
//           although the object moves ("gated"). The speed is smoothed (exponential, ema_tau_s) so frame noise does not show.
//   poll()  at most every interval_s: a one-line JSON payload (a view of an internal buffer, valid until the next poll) only when something changed beyond the threshold (an entry joined, left or was renamed,
//           the gated flag flipped, a speed moved by more than max(min_delta_mps, min_delta_frac of it)), or every heartbeat_s while there are entries (so
//           the Lua side can tell "unchanged" from "native stopped"). An entry not set for stale_s is dropped (hidden / removed objects).
//
// Pure C++, no game calls. Steady state: no allocation at all (the payload buffer and the published copy keep their capacity; the ghost perf test counts).
//   payload {"v":1,"src":"ghost|avatar","t":[{"id":"<local component id>","n":"Alice","s":1240,"g":0|1},...]}   an empty "t" = nothing left

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace x4mp::ghost {

struct SpeedReadoutConfig {
  double interval_s = 0.2;      // poll() rate limit (5 Hz)
  double min_delta_mps = 1.0;   // a speed must move by at least this ...
  double min_delta_frac = 0.01; // ... and by this fraction of the published value to count as a change
  double heartbeat_s = 2.0;     // republish an unchanged, non-empty set this often
  double stale_s = 1.0;         // an entry not set for this long is gone
  double ema_tau_s = 0.25;      // smoothing time constant
};

class SpeedReadout {
 public:
  explicit SpeedReadout(std::string_view src, SpeedReadoutConfig cfg = {}) : src_(src), cfg_(cfg) { entries_.reserve(16); published_.reserve(16); }

  // t_s: any monotonic clock, seconds. A leading "[MP] " is cut from the name.
  void set(double t_s, std::uint64_t id, std::string_view name, double speed_mps, bool gated) {
    if (id == 0) return;
    constexpr std::string_view kPrefix = "[MP] ";
    if (name.substr(0, kPrefix.size()) == kPrefix) name.remove_prefix(kPrefix.size());
    if (!(speed_mps >= 0.0) || std::isinf(speed_mps)) speed_mps = 0.0;
    Entry* e = find(entries_, id);
    if (!e) {
      entries_.push_back({id, std::string(name), speed_mps, t_s, gated});
      return;
    }
    if (e->name != name) e->name.assign(name);
    const double dt = t_s - e->t_s;
    const double a = (dt <= 0.0) ? 1.0 : std::min(1.0, dt / cfg_.ema_tau_s);
    e->speed += (speed_mps - e->speed) * a;
    e->t_s = t_s;
    e->gated = gated;
  }

  // Forget one object at once (it was removed / hidden); the next poll publishes the change.
  void erase(std::uint64_t id) {
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.id == id; }), entries_.end());
  }

  // Everything is gone (session end): the next poll publishes an empty set if anything was published.
  void clear() { entries_.clear(); }

  // A non-empty view = a payload to send now (valid until the next poll); empty = nothing to send.
  std::string_view poll(double t_s) {
    if (have_polled_ && t_s >= last_poll_s_ && t_s - last_poll_s_ < cfg_.interval_s) return {};
    have_polled_ = true;
    last_poll_s_ = t_s;
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Entry& e) { return t_s >= e.t_s && t_s - e.t_s > cfg_.stale_s; }), entries_.end());
    bool changed = entries_.size() != published_.size();
    for (std::size_t i = 0; i < entries_.size() && !changed; ++i) {
      const Entry& e = entries_[i];
      const Entry* p = find(published_, e.id);
      if (!p || p->name != e.name || p->gated != e.gated) {
        changed = true;
      } else {
        const double limit = std::max(cfg_.min_delta_mps, cfg_.min_delta_frac * p->speed);
        changed = std::fabs(e.speed - p->speed) >= limit;
      }
    }
    const bool heartbeat = !changed && !entries_.empty() && (t_s < last_publish_s_ || t_s - last_publish_s_ >= cfg_.heartbeat_s);
    if (!changed && !heartbeat) return {};
    last_publish_s_ = t_s;
    published_ = entries_;
    build(json_);
    return json_;
  }

  [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
  [[nodiscard]] double speed_of(std::uint64_t id) const noexcept {
    const Entry* e = find(entries_, id);
    return e ? e->speed : 0.0;
  }

 private:
  struct Entry {
    std::uint64_t id = 0;
    std::string name;
    double speed = 0;
    double t_s = 0;
    bool gated = false;
  };

  static Entry* find(std::vector<Entry>& v, std::uint64_t id) {
    for (Entry& e : v) if (e.id == id) return &e;
    return nullptr;
  }
  static const Entry* find(const std::vector<Entry>& v, std::uint64_t id) {
    for (const Entry& e : v) if (e.id == id) return &e;
    return nullptr;
  }

  static void append_escaped(std::string& out, std::string_view s) {
    for (const char ch : s) {
      const auto c = static_cast<unsigned char>(ch);
      if (ch == '"' || ch == '\\') { out += '\\'; out += ch; }
      else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
      else out += ch;  // UTF-8 bytes pass through
    }
  }

  void build(std::string& json) const {
    json.clear();
    json += "{\"v\":1,\"src\":\"";
    json += src_;
    json += "\",\"t\":[";
    bool first = true;
    for (const Entry& e : entries_) {
      if (!first) json += ',';
      first = false;
      char b[64];
      std::snprintf(b, sizeof b, "{\"id\":\"%llu\",\"n\":\"", static_cast<unsigned long long>(e.id));
      json += b;
      append_escaped(json, e.name);
      std::snprintf(b, sizeof b, "\",\"s\":%lld,\"g\":%d}", static_cast<long long>(std::llround(e.speed)), e.gated ? 1 : 0);
      json += b;
    }
    json += "]}";
  }

  std::string src_;
  SpeedReadoutConfig cfg_;
  std::vector<Entry> entries_, published_;
  std::string json_;
  bool have_polled_ = false;
  double last_poll_s_ = 0, last_publish_s_ = 0;
};

}  // namespace x4mp::ghost
