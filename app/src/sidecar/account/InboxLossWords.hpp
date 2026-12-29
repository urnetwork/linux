// What a removal, a change of a role or a sign-out may take along for good (InboxLoss.hpp),
// in words. No GTK, so that its test reads them without a display.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// What it is, a SidecarInboxKind* value. `name` is a project's, "" where it isn't known.
std::string InboxLossName(const std::string& kind, const std::string& name = {});
// What becomes of it, and what to do first. `keys` is a SidecarInboxKeys* value.
std::string InboxLossWords(const std::string& kind, const std::string& keys);
// Each of them on lines of its own, for a page that has text alone.
std::vector<std::string> InboxLossLines(
    const std::optional<urnet::SidecarInboxKeysLossList>& losses);

}  // namespace urnw::sidecar::account
