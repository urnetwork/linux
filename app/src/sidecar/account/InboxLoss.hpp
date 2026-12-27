// What a removal, a change of a role or a sign-out may take along for good: the keys of a
// shared inbox or of the Team's record, and what the leaving devices moved into a project.
// Which they are and whether the act waits for a yes of its own is the sdk's
// (SidecarInboxKeysLoss). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// What it is, a SidecarInboxKind* value. `name` is a project's, "" where it isn't known.
std::string InboxLossName(const std::string& kind, const std::string& name = {});
// What becomes of it, and what to do first. `keys` is a SidecarInboxKeys* value.
std::string InboxLossWords(const std::string& kind, const std::string& keys);
// Each of them on lines of its own, for a page that has text alone.
std::vector<std::string> InboxLossLines(
    const std::optional<urnet::SidecarInboxKeysLossList>& losses);

// The yes that an act waits for. `words` says what the person agrees to.
struct LosesAsk {
  bool asks = false;
  bool loses = false;
  std::string words;
  std::function<void(bool loses)> set;
};
// Nothing without any.
void AddInboxLoss(Gtk::Box& into, const std::optional<urnet::SidecarInboxKeysLossList>& losses,
                 LosesAsk ask);
// Names the ones that are shown, for a sheet that is filled once for each question.
std::string InboxLossMark(const std::optional<urnet::SidecarInboxKeysLossList>& losses);

}  // namespace urnw::sidecar::account
