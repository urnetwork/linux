// ReferralsPage — the "Refer and earn" page, reached from the Account
// destination's Referrals row (the android/apple Referrals screen; windows
// ReferralsPage). One pane:
//
//   1. the SHARED gold king-frog panel (ReferralPanel.hpp) — the one the
//      onboarding "Refer friends" step shows, so the wording, the bonus figure
//      and the crowned state cannot drift between the two surfaces. The code
//      with copy and share, and the referral progress bar with its "joined /
//      cap" count, live in the panel (android ReferralsScreen shows the panel
//      alone; only the onboarding step adds the progress card above it).
//   2. the figures: total referrals and the referral points earned
//      (payout_linked_account).
//   3. the referral network: who referred THIS network, set or unlinked in
//      the sheet that used to live on Account's pane B.
//
// Every referral figure and the referral network are the referral
// controller's (urnet::ReferralCodeViewController, owner 2026-12-08: "Fix
// now, through the SDK"), through the balance store: the page draws its
// snapshot on every change and asks it to read, look up, link and unlink.
// Nothing here hardcodes or works out a figure. The one API read the page owns
// (the referral points) follows the Account page's six-state contract and its
// 20 s watchdog (AccountFlow).
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>
#include <urnetwork_sdk.hpp>

#include "AccountPage.hpp"  // AccountFlow + AccountFieldState (the shared contract)
#include "PaneKit.hpp"
#include "ReferralRoyalty.hpp"
#include "SdkHost.hpp"
#include "SubscriptionBalance.hpp"

namespace urnw {

class ReferralPanel;
class ReferralNetworkSheet;

class ReferralsPage : public Gtk::Box {
 public:
  ReferralsPage(SdkHost& host, SubscriptionBalanceStore& balance);
  ~ReferralsPage() override;

  // nav-select + auth-change load: the referral controller reads the code and
  // looks the referral network up, and the points come from the API. Bumps
  // the stale-async epoch first.
  void Load();
  // The store moved (its referral snapshot among it): repaint the card, the
  // total, the referral network and an open sheet. Called from the window's
  // balance relay.
  void OnBalanceChanged();
  // Drop everything that described the signed-out network.
  void ResetForSignOut();
  // --preview-ui: no API reads; every field settles on its no-session state.
  void SetPreviewMode(bool on);
  void ShowPreviewState();

  std::function<void()> on_back;  // the header's "‹ Account"
  std::function<bool()> sheet_open;
  std::function<void(bool open)> on_sheet_open_changed;
  std::function<void(const Glib::ustring& message, bool error)> on_snackbar;

 private:
  void BuildPane();
  bool CanCallApi();
  // the card, the total and the referral network row, from the store's
  // referral snapshot (an empty one without a session)
  void ApplyReferral();
  void LoadPoints();
  void ApplyPoints(AccountFieldState state, double points);
  void ApplyReferralNetworkValue(AccountFieldState state, const std::string& name);
  void SettleNoSession();

  Gtk::Window* RootWindow();
  bool BeginSheet(const char* what);
  void EndSheet();
  void WireSheet(Gtk::Window& sheet);
  void ShowReferralNetworkSheet();

  SdkHost& host_;
  SubscriptionBalanceStore& balance_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  kit::Pane pane_;
  ReferralPanel* panel_ = nullptr;
  Gtk::Label* totalValue_ = nullptr;
  Gtk::Label* pointsValue_ = nullptr;
  Gtk::Button* totalRetry_ = nullptr;   // shown only on a failed read
  Gtk::Button* pointsRetry_ = nullptr;
  kit::PaneTwoLineRowButton referralNetworkRow_;
  // no referral network linked: the row is the "Add referral code" action
  Gtk::Button* addReferralCode_ = nullptr;

  AccountFlow pointsFlow_;
  bool previewMode_ = false;
  bool sheetShowing_ = false;
  std::unique_ptr<ReferralNetworkSheet> referralSheet_;
};

}  // namespace urnw
