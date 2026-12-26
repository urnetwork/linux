// What removed devices had deleted of the person's logins and mail (D-UI-102). No device can
// tell whether the person did that or whoever had the device, so nothing of it is gone: they
// are asked once for each device, on a page that Other devices and Burner lead to while there
// is something to answer.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

using RemovedDeletionsController = urnet::SidecarRemovedDeletionsViewController;
using RemovedDeletionsSnapshot = urnet::SidecarRemovedDeletionsSnapshot;

inline constexpr char kRemovedDeletions[] = "removed_deletions";

// The row that leads there. `tellsUnread` where the page also says that it couldn't be read.
class RemovedDeletionsRow : public KeyedGroup {
 public:
  void Show(const RemovedDeletionsSnapshot* snapshot, bool tellsUnread, std::function<void()> open);
};

// What came of the last answer; "" where there is nothing to say.
std::string RemovedDeletionsNotice(const RemovedDeletionsSnapshot& snapshot);

}  // namespace urnw::sidecar::settings
