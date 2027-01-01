// What a run waits for the person to decide, over its composer (T1): what it would do
// and asks approval for, a delivery its review held (T70), a plan's limit (T23), a
// notice to read (T22), and its questions (T32). Each shows whole what is decided, and
// its controller says what may be done about it.
//
// A card keeps its widgets while what it asks is the same, so the focus and what is
// typed stay in it whatever else arrives. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/bot/BotParts.hpp"

namespace urnet {
struct SidecarAgentApproval;
struct SidecarDelivery;
struct SidecarRunQuestion;
struct SidecarRunRequest;
struct SidecarRunRequestService;
struct SidecarThreadApprovalView;
struct SidecarThreadRequestView;
}  // namespace urnet

namespace urnw::sidecar::bot {

// What the person may answer. An answer names the version that was shown.
struct CardActions {
  std::function<void(const std::string& key, int64_t version, const std::string& decision)> decide;
  // whether the system can ask for this computer's password; false brings the dialog that
  // sets it up in the act's place
  std::function<bool()> canAskPassword;

  std::function<void(const std::string& key, int64_t revision)> sendDelivery;
  std::function<void(const std::string& key, int64_t revision)> refuseDelivery;
  std::function<void(const std::string& text)> showDelivery;  // the whole request
  // empty where the card stands in that run already
  std::function<void(const std::string& runId)> openRun;

  std::function<void(const std::string& key, const std::string& option)> choose;
  std::function<void(const std::string& key, bool confirmed)> confirm;
  std::function<void(const std::string& key, const std::string& text)> setText;
  std::function<void(const std::string& key)> sendText;
  std::function<void(const std::string& key)> cancel;
  std::function<void(const std::string& key)> readNotice;
  std::function<void(const std::string& key)> seeTiers;  // who can read the work (T86)
  std::function<void(const std::string& plan, bool wait)> setAlwaysWait;
  // the connected services, with what the agent asks for chosen
  std::function<void(const urnet::SidecarRunRequestService& asked)> openService;
  // the page of one of the person's own provider keys
  std::function<void(const std::string& key)> openKey;
  // the compute balance, for a call that nothing was left to pay: it answers nothing, so
  // the question stays for the person's Retry. Empty where the choice is another's
  std::function<void()> addCredit;
  // the page of the settings that wait since a device was removed, which answers nothing
  std::function<void()> openToConfirm;

  std::function<void(const std::string& key, int64_t part, int64_t option, bool chosen)> choosePart;
  std::function<void(const std::string& key, int64_t part, bool chosen, const std::string& text)>
      setOther;
  std::function<void(const std::string& key)> sendAnswer;
  std::function<void(const std::string& key)> sendRecommended;
};

class RunCards : public CardStack {
 public:
  explicit RunCards(CardActions actions);

  // Each of these between Begin and End, in the order they stand. A card not set again
  // goes. End answers whether one came that wasn't there.
  void Begin();
  void Show(const urnet::SidecarAgentApproval& approval);
  void Show(const urnet::SidecarDelivery& delivery);
  // One that this device may not decide: what is asked, whole, and where to decide.
  void Show(const urnet::SidecarThreadApprovalView& elsewhere);
  void Show(const urnet::SidecarThreadRequestView& elsewhere);
  void Show(const urnet::SidecarRunRequest& request);
  void Show(const urnet::SidecarRunQuestion& question);
  bool End();
  size_t count() const { return cards_.size(); }

 private:
  template <typename Card, typename Value>
  void Place(const std::string& key, const Value& value);

  const CardActions actions_;
  std::vector<std::pair<std::string, Gtk::Widget*>> cards_;
  std::vector<std::pair<std::string, Gtk::Widget*>> kept_;
  bool came_ = false;
};

// Under the approvals that say a device was offline when the person went on here: from
// now on nothing waits for them because of that. It answers none of the cards.
class StopAskingRow : public Gtk::Box {
 public:
  explicit StopAskingRow(std::function<void()> stop);
  void Show(const std::string& stopAskingId);  // the thread's, "" for no such row

 private:
  FailedLine failed_;
  Gtk::Button* stop_ = nullptr;
};

}  // namespace urnw::sidecar::bot
