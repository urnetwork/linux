// The referral panel the onboarding "Refer friends" step and the Account
// "Refer and earn" page share (android ReferralGoldPanel): ONE implementation,
// so the two surfaces cannot drift in wording, numbers or the crowned state.
// It draws the referral controller's snapshot as the balance store relays it
// (urnet::ReferralSnapshot): the code's load state, the counts, the cap and
// the bonus. Nothing here hardcodes or computes a figure.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <gtkmm.h>
#include <urnetwork_sdk.hpp>

namespace urnw {

// The onboarding CSS vocabulary (ur-onb-*) these pieces are styled with.
// Idempotent; every constructor below calls it.
void EnsureOnboardingCss();

// The referral king-frog panel (android ReferralGoldPanel): a gold-washed
// surface with a pulsing aura, the frog, the copy, the code pill and share,
// then the 6px referral progress bar with "joined / cap" under it, then the
// status line. Crowned (heading + congrats) as soon as the network has one
// referral. The element order is android's; every platform mirrors it.
class ReferralPanel : public Gtk::Box {
 public:
  ReferralPanel();
  ~ReferralPanel() override;
  // Draws the snapshot as it is; an empty one (no session) draws no code.
  void Update(const urnet::ReferralSnapshot& referral);
  // Try again under a failed code read.
  std::function<void()> on_retry;

 protected:
  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

 private:
  void Draw(const Cairo::RefPtr<Cairo::Context>& cr, double w, double h);
  // The breath ticks only while the panel is on screen, from map to unmap (a
  // page switch, the window hidden to the tray). A tick left running kept its
  // window's frame clock busy for the life of the process.
  void StartBreath();
  void StopBreath();

  Gtk::Label heading_;
  Gtk::Label detail_;
  Gtk::Box* codePill_ = nullptr;
  Gtk::Label code_;
  Gtk::Button* copy_ = nullptr;
  Gtk::Button* share_ = nullptr;
  Gtk::Label codeFailed_;
  Gtk::Button* retry_ = nullptr;
  Gtk::DrawingArea* progressBar_ = nullptr;
  Gtk::Label progressCount_;
  double progressFraction_ = 0;
  Gtk::Label status_;
  std::string referralCode_;
  bool crowned_ = false;
  double breath_ = 0.5;
  double start_ = 0;
  guint tick_ = 0;
  sigc::connection mapped_;
  sigc::connection unmapped_;
};

}  // namespace urnw
