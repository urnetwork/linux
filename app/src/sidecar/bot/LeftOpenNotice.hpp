// Tells the desktop once a week that work is left open (T72), where the person turned that on
// in Bot's settings. It has two counts and no title of a thread, as a locked screen shows it
// too. A click opens the list, T35. It follows the week for as long as the shell is open.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Following.hpp"
#include "sidecar/Notices.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class LeftOpenNotice {
 public:
  LeftOpenNotice(Host& host, Notices& notices);

 private:
  void Tell(const urnet::SidecarLeftOpenNoticeSnapshot& snapshot);

  Notices& notices_;
  Following<urnet::SidecarLeftOpenNoticeViewController, urnet::SidecarLeftOpenNoticeSnapshot>
      following_;
};

}  // namespace urnw::sidecar::bot
