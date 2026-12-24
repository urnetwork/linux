// What is left open (T35): what waits on the person, on others, and what was closed or
// dropped of late. One item opens beside the list, and what a Finish (T36), a Drop (T37)
// or a Restore does and takes away is reviewed there, every line of it, before it is
// made. The controller says what may be done with each and when it can be made. GTK main
// loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/SeenToEnd.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/QuestionParts.hpp"
#include "sidecar/bot/WaitCards.hpp"
#include "sidecar/bot/compute/PlanParts.hpp"
#include "sidecar/bot/compute/ProviderParts.hpp"
#include "sidecar/bot/git/PersonWait.hpp"

namespace urnw::sidecar::bot {

// What finishing an item of a kind is called: a question is answered, a problem fixed.
std::string FinishWords(const std::string& kind);

class LeftOpenScreen final
    : public BotScreen<urnet::SidecarLeftOpenViewController, urnet::SidecarLeftOpenSnapshot> {
 public:
  // The route of T36 names an item, which opens over the list (LeftOpenItemOf).
  LeftOpenScreen(const ScreenContext& context, BotLinkPtr link);
  ~LeftOpenScreen() override;

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const urnet::SidecarLeftOpenSnapshot& sample,
                  const std::optional<urnet::SidecarDeliveriesSnapshot>& deliveries = {});
#endif

 protected:
  void Draw(const urnet::SidecarLeftOpenSnapshot* snapshot) override;
  void OnInner() override { rows_.RedrawRows(); }

 private:
  using RowT = urnet::SidecarLeftOpenRow;
  using Effect = urnet::SidecarLeftOpenEffect;
  using Review = urnet::SidecarLeftOpenReview;

  void MakeItem();
  void MakeReview();
  void DrawHead();
  void DrawRow(Row& row, const RowT& value);
  void DrawItem();
  void DrawReview();
  void ShowMoreOfReview();
  void DrawEffect(Gtk::Widget& card, const Effect& effect);
  void DrawFoot();
  Glib::ustring GroupName(const std::string& key) const;
  // The draft that shows, in the editor: none but for one that this device has.
  std::optional<Route> DraftRoute() const;
  void ReadDevice();
  // the review that shows, or null
  const Review* review() const;

  const LeftOpenItem asked_;
  bool opened_ = false;                                  // the item that was asked for
  std::optional<urnet::SidecarLeftOpenSnapshot> shown_;  // without its rows
  std::map<std::string, std::string> groupNames_;
  std::string query_;
  std::string group_;
  int64_t outcome_ = 0;
  std::string device_;  // this one, without its dashes; "" until it is read
  bool deviceAsked_ = false;

  // the list
  WindowedList<RowT> rows_;
  Column head_;
  PlanRequests requests_;
  WaitCards waits_;
  ProviderCards* providers_ = nullptr;
  PersonWait person_{[this] { context().open(GitRoute(true)); }};
  MessageCard said_;
  KeyedGroup kept_;  // folders with unsaved work, on a page of their own
  Gtk::SearchEntry* search_ = nullptr;
  Filters* groups_ = nullptr;
  MessageCard none_;
  KeyedGroup batches_;
  HeadRead read_;

  // an item
  Gtk::Label* untrusted_ = nullptr;
  Gtk::Label* title_ = nullptr;
  MessageCard dropped_;  // what became of an action that the person dropped
  FactsCard facts_;
  MessageCard held_;
  Gtk::Label* runsTitle_ = nullptr;
  KeyedGroup runs_;
  KeyedGroup paths_;
  MessageCard gone_;

  // a review
  WindowedList<Effect> effects_;
  Column reviewHead_;
  Gtk::Label* reviewUntrusted_ = nullptr;
  Gtk::Label* reviewTitle_ = nullptr;
  FactsCard counts_;
  Gtk::Box notes_{Gtk::Orientation::VERTICAL, 8};
  std::string notesDigest_;
  Choice* practice_ = nullptr;
  QuestionParts question_;
  AnswerField* answer_ = nullptr;
  Group changes_;
  Row* closePull_ = nullptr;
  Row* always_ = nullptr;
  Gtk::SearchEntry* searchReview_ = nullptr;
  Filters* kinds_ = nullptr;
  std::string reviewQuery_;
  std::string reviewKey_;
  HeadRead reviewRead_;
  // The yes under it waits until all that it does was in view, commands included.
  Gtk::Overlay reviewCover_;
  Gtk::Button* reviewMore_ = nullptr;
  SeenToEnd seen_;
  bool reviewIsWhole_ = false;  // not limited to some of its rows

  // the open page's
  Gtk::Box footBox_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label footSaid_;
  Foot foot_;
  Foot more_;
  bool footShown_ = false;
  sigc::connection minute_;
};

}  // namespace urnw::sidecar::bot
