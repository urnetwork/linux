// What Lasting approvals and the page of the assistants say alike of one that stands.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

// One line of an approval's page: a sentence, or a name over what stands there.
struct LastingLine {
  std::string title;
  std::string note;
};

// Why this device can't take it back, "" where it can.
std::string LastingBlocked(const urnet::SidecarStandingApproval& approval);
// What came of a Take back. One that isn't known never reads as done.
std::string LastingOutcome(const std::string& id, const urnet::SidecarStandingApproval* approval);
// Where and when it was approved.
LastingLine ApprovedLine(const urnet::SidecarStandingApproval& approval);

}  // namespace urnw::sidecar::settings
