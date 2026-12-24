// What an approval that a run waits for holds and does, in the app's words, as its page has
// it (settings/ApprovalLines.hpp, decision 1161): for its card in the run, and for its place
// in the transcript once it was decided. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/settings/ApprovalLines.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

struct ApprovalParts {
  std::string name;  // of the act, "" for one without words
  std::vector<settings::ApprovalSentence> meanings;
  std::vector<settings::ApprovalSentence> warnings;
  std::vector<settings::ApprovalLine> lines;
  std::vector<settings::ApprovalSentence> reasons;  // why this device can't approve it
};

// None where the parts don't hold all of it. The core's own text stands there then, whole.
std::optional<ApprovalParts> PartsOf(const urnet::SidecarApprovalDetail& detail);
std::optional<ApprovalParts> PartsOf(const urnet::SidecarThreadApprovalView& approval);

// All that they say, to tell one request from another; "" for none.
std::string DigestOf(const std::optional<ApprovalParts>& parts);

class ApprovalPartsBox : public Gtk::Box {
 public:
  ApprovalPartsBox();
  void Show(const std::optional<ApprovalParts>& parts);  // hidden for none

 private:
  settings::ApprovalSentences meanings_;
  settings::ApprovalSentences warnings_{true};
  Gtk::Box lines_{Gtk::Orientation::VERTICAL, 0};
  settings::ApprovalSentences reasons_;
  std::string shown_;
};

}  // namespace urnw::sidecar::bot
