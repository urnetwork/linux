// Tells the desktop that an agent's result did not pass its review and waits for the person
// (T71), whichever page is in sight: it is held for a short time only. It names nothing of the
// result, as a locked screen shows it too. A click opens what needs the person, and answers
// nothing. It follows them for as long as the shell is open.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>

#include "sidecar/Following.hpp"
#include "sidecar/Notices.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class DeliveryNotices {
 public:
  DeliveryNotices(Host& host, Notices& notices);

 private:
  void Tell(const urnet::SidecarDeliveriesSnapshot& snapshot);

  Notices& notices_;
  int64_t told_ = 0;    // the last one told, which rises with each new result
  bool shown_ = false;
  Following<urnet::SidecarDeliveriesViewController, urnet::SidecarDeliveriesSnapshot> following_;
};

}  // namespace urnw::sidecar::bot
