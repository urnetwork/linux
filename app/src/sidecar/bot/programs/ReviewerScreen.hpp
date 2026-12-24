// Who reads a run's work before it is delivered (T69): on or off, and which model. What a
// choice comes to is whole on a page of its own before it is saved: what the reviewer
// sees, the most a check costs, and its provider's text. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"

namespace urnw::sidecar::bot {

class ReviewerScreen final
    : public BotScreen<urnet::SidecarReviewerViewController, urnet::SidecarReviewerSnapshot> {
 public:
  // By the route: a program's, an agent's or the default, or one for a template that isn't
  // installed, which is handed to BotLink::takesReviewer and saved by nobody here.
  ReviewerScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarReviewerSnapshot* snapshot) override;

 private:
  void Choose(const std::string& model);
  void DrawChoice();
  void DrawTerms(const urnet::SidecarReviewerTerms& terms);
  void PickModel();

  std::optional<urnet::SidecarReviewerSnapshot> shown_;
  std::string picked_;       // on another page: what it comes to is asked on the way back
  bool handedOver_ = false;  // a template's, once
  std::string termsShown_;

  Column content_;
  ReadBox read_{content_, 2};
  KeyedGroup choice_;
  FailedLine problem_;
  Column terms_;
  ReviewAsks asks_;
  ReviewFoot foot_;
  sigc::connection back_;
};

}  // namespace urnw::sidecar::bot
