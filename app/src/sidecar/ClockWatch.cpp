// SPDX-License-Identifier: MPL-2.0
#include "sidecar/ClockWatch.hpp"

#include <exception>
#include <string>
#include <utility>

#include <glibmm/main.h>
#include <nlohmann/json.hpp>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
namespace {

constexpr unsigned kEverySeconds = 10;

// 0 for a right clock, and for an answer that can't be read.
int64_t AheadOf(const std::string& answer) {
  const nlohmann::json clock = nlohmann::json::parse(answer, nullptr, false);
  if (!clock.is_object()) return 0;
  const auto wrong = clock.find("wrong");
  if (wrong == clock.end() || !wrong->is_boolean() || !wrong->get<bool>()) return 0;
  const auto ahead = clock.find("device_ahead_ms");
  return ahead != clock.end() && ahead->is_number_integer() ? ahead->get<int64_t>() : 0;
}

}  // namespace

ClockWatch::ClockWatch(Host& host, std::function<void(int64_t)> changed)
    : host_(host), changed_(std::move(changed)) {
  attached_ = host_.signal_sidecar().connect([this] { Read(); });
}

ClockWatch::~ClockWatch() {
  *alive_ = false;
  attached_.disconnect();
  timer_.disconnect();
}

void ClockWatch::SetShown(bool shown) {
  if (shown == timer_.connected()) return;
  if (!shown) {
    timer_.disconnect();
    return;
  }
  timer_ = Glib::signal_timeout().connect_seconds(
      [this] {
        Read();
        return true;
      },
      kEverySeconds);
  Read();
}

void ClockWatch::Read() {
  const auto sidecar = host_.attached().sidecar;
  if (!sidecar) {
    Heard(0);
    return;
  }
  host_.loops().worker([this, alive = alive_, sidecar, main = host_.loops().main] {
    int64_t ahead = 0;
    try {
      ahead = AheadOf(sidecar->deviceClock());
    } catch (const std::exception&) {
      // a sidecar that is closing measures nothing
    }
    main([this, alive, ahead] {
      if (*alive) Heard(ahead);
    });
  });
}

void ClockWatch::Heard(int64_t aheadMillis) {
  if (aheadMillis == ahead_) return;
  ahead_ = aheadMillis;
  changed_(aheadMillis);
}

}  // namespace urnw::sidecar
