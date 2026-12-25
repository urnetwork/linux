// The person's own instructions, which every agent reads (T34). What is typed is the
// controller's draft, on this device alone until it is saved; a text that was saved
// elsewhere meanwhile stands beside it, whole, and neither writes over the other. GTK
// main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>

#include "sidecar/bot/BotScreen.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class InstructionsScreen final : public BotScreen<urnet::SidecarAgentInstructionsViewController,
                                                  urnet::SidecarAgentInstructionsSnapshot> {
 public:
  InstructionsScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarAgentInstructionsSnapshot* snapshot) override;

 private:
  HeadRead read_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 8};
  AnswerField* text_ = nullptr;
  bool isTyped_ = false;  // and not a draft yet
  Gtk::Label* size_ = nullptr;
  FailedLine failed_;
  Gtk::Label* newerNote_ = nullptr;
  CodeText* newer_ = nullptr;
};

}  // namespace urnw::sidecar::bot
