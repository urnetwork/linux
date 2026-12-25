// A change that is reviewed before it is made (sdk sidecar_review.go): what the person
// accepts, each with the whole of its text and a switch under it; why the last step
// didn't go through; and the one button, which reviews what was entered and then makes
// the change that is on the screen. Used by the pages of a program (T14 to T18), of
// templates and of skills, and by the reviewer's (T69). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/SeenToEnd.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnet {
struct SidecarReview;
struct SidecarReviewAsk;
}  // namespace urnet

namespace urnw::sidecar::bot {

// Why a review or its act stopped (SidecarReviewProblem*). "" for nothing.
std::string ReviewProblemWords(const std::string& problem, const std::string& device = {});
// Whether what is entered can still be changed: nothing is under review or done.
bool ReviewsForm(const urnet::SidecarReview* review);

// What is accepted by itself, each on a card of its own. One whose text couldn't be read
// has no switch: nobody can accept what they were not shown. Hidden without any.
class ReviewAsks : public Gtk::Box {
 public:
  struct Acts {
    // of the review that is on the screen
    std::function<void(int64_t version, const std::string& key, bool accepted)> accept;
    std::function<void()> retry;  // reads the texts again
  };
  explicit ReviewAsks(Acts acts);
  void Show(const urnet::SidecarReview* review);

 private:
  Gtk::Widget* MakeAsk(const urnet::SidecarReviewAsk& ask);

  const Acts acts_;
  int64_t version_ = 0;
  std::string digest_;
  std::vector<std::pair<std::string, Row*>> switches_;
  Gtk::Box cards_{Gtk::Orientation::VERTICAL, 16};
  MessageCard unread_;
  Gtk::Box pending_{Gtk::Orientation::VERTICAL, 0};
};

// The foot of a page or a sheet that is reviewed first. Where the words are another's, or
// say what it costs and who sees what, the act waits until their end was on the screen
// (decision 1155). Review never does.
class ReviewFoot : public Gtk::Box {
 public:
  struct Acts {
    std::function<void()> review;
    std::function<void(int64_t version)> act;
  };
  // `read` is of the page around it, and null where the act waits for nothing.
  explicit ReviewFoot(Acts acts, const SeenToEnd* read = nullptr);
  // `act` names the change, "Trust" or "Save", and `danger` is for one that ends
  // something. False where there is nothing to press: it waits elsewhere, or is done.
  bool Show(const urnet::SidecarReview* review, const Glib::ustring& act, bool danger = false);
  // The same in a sheet, after Show: `said` is all that the act agrees to, without what the
  // person sets there. The act's own press asks the sheet's isRead().
  void HoldIn(Sheet& sheet, const urnet::SidecarReview* review, const std::string& said);
  // Its one button, or null.
  Gtk::Button* primary() const { return foot_.primary(); }

 private:
  const Acts acts_;
  const SeenToEnd* const read_;
  int64_t version_ = 0;
  FailedLine problem_;
  Foot foot_;
};

}  // namespace urnw::sidecar::bot
