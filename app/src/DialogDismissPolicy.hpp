// When a click outside a dialog closes it (mmm/DESIGNSTYLE.md "Dialogs close
// with a click outside or Escape"), as pure rules: the press begins and ends
// outside with the main button, it is a click and not a drag, and it is
// neither the click that opened the dialog nor the one that only brought the
// app to the front. Ui.cpp feeds it the raw events (CloseOnDismiss).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace urnw::dismiss {

// A press this soon after the app came back to the front is the click that
// brought it there.
inline constexpr int64_t kReturnMs = 300;
// The focus moving between two windows of the app leaves none active for a
// moment; a gap this short is not a return from another app.
inline constexpr int64_t kHandOverMs = 300;

// One open dialog. Times are milliseconds of one monotonic clock.
class OutsideClick {
 public:
  // The dialog appeared; `active` is whether the app has the focus. A press
  // within `openingMs` (the double-click time) belongs to the opening click.
  void Shown(bool active, int64_t openingMs, int64_t now) {
    *this = OutsideClick{};
    ignoreUntil_ = now + openingMs;
    active_ = active;
  }

  // The app gained or lost the focus.
  void Active(bool active, int64_t now) {
    if (active == active_) return;
    active_ = active;
    if (!active) {
      leftAt_ = now;
    } else if (!HandedOver(now)) {
      ignoreUntil_ = std::max(ignoreUntil_, now + kReturnMs);
    }
  }

  // A button or a finger went down. Any other press ends one under way.
  void Press(bool outside, bool primary, double x, double y, int64_t now) {
    const bool inFront = active_ || HandedOver(now);
    pressed_ = !down_ && outside && primary && inFront && ignoreUntil_ <= now;
    down_ = true;
    x_ = x;
    y_ = y;
  }

  // It went up: whether that click closes the dialog.
  bool Release(bool outside, double x, double y, double dragPx) {
    const bool still = std::abs(x - x_) <= dragPx && std::abs(y - y_) <= dragPx;
    const bool click = pressed_ && outside && still;
    Cancel();
    return click;
  }

  // The gesture was taken away.
  void Cancel() { pressed_ = down_ = false; }

 private:
  bool HandedOver(int64_t now) const { return leftAt_ != kNever && now - leftAt_ <= kHandOverMs; }

  static constexpr int64_t kNever = std::numeric_limits<int64_t>::min();

  bool active_ = false;
  int64_t leftAt_ = kNever;
  int64_t ignoreUntil_ = 0;
  bool down_ = false;
  bool pressed_ = false;
  double x_ = 0;
  double y_ = 0;
};

}  // namespace urnw::dismiss
