// Tells the desktop as a program's run ends, for the programs the person asked it of
// (T14, "Tell me when it finishes"). It follows them for as long as the shell is open.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Following.hpp"
#include "sidecar/Notices.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ProgramNotices {
 public:
  ProgramNotices(Host& host, Notices& notices);

 private:
  void Tell(const urnet::SidecarProgramNoticesSnapshot& snapshot);

  Notices& notices_;
  Following<urnet::SidecarProgramNoticesViewController, urnet::SidecarProgramNoticesSnapshot>
      following_;
};

}  // namespace urnw::sidecar::bot
