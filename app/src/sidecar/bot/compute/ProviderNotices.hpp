// Tells the desktop that a model provider charged past a budget (T60), whichever page is in
// sight: a choice may wait, or calls go on that nobody expected. A click opens the provider's
// page, and answers nothing. It follows them for as long as the shell is open.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <string>

#include "sidecar/Following.hpp"
#include "sidecar/Notices.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ProviderNotices {
 public:
  ProviderNotices(Host& host, Notices& notices);

 private:
  void Tell(const urnet::SidecarModelProvidersSnapshot& snapshot);

  Notices& notices_;
  std::map<std::string, std::string> told_;  // the notice each provider was told with
  Following<urnet::SidecarModelProvidersViewController, urnet::SidecarModelProvidersSnapshot>
      following_;
};

}  // namespace urnw::sidecar::bot
