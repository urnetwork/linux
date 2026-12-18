// SPDX-License-Identifier: MPL-2.0
#include "KillSwitchNotice.hpp"

#include <gtk/gtk.h>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"

namespace urnw {
namespace {

// The slow-internet pill's frame (SlowInternetPill.cpp kPillCss): black,
// square corners and its 35% amber outline. The 1 px border is
// inside the bounds, so with it the words sit 10 px from each side and 4 from
// the top and bottom, and the notice is 30 px tall, as the pill is. The words
// are the pill label's: 14 semibold amber. Two priorities above the
// application's sheet, as the pill's own, and the notice pill's roles as the
// pill's: black in dark as it was, the raised #E9EBEF in light.
constexpr const char* kNoticeCss = R"CSS(
.ur-kill-switch-notice {
  background-color: $pillFill; border: 1px solid alpha($amber, .35); border-radius: 0;
  min-height: 22px; padding: 3px 9px;
}
.ur-kill-switch-notice-label { color: $amber; font-size: 14px; font-weight: 600; }
)CSS";

void EnsureNoticeCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  theme::AddStylesheet(kNoticeCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
}

}  // namespace

KillSwitchNotice::KillSwitchNotice() {
  // One element to assistive tech: a status readout, named by what it says.
  // The role can only be set before the accessible state is first touched.
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  EnsureNoticeCss();
  set_layout_manager(Gtk::BinLayout::create());
  set_valign(Gtk::Align::CENTER);
  // at the right end of the column it shares with the pill
  set_halign(Gtk::Align::END);
  // nothing to show until the page says so
  set_visible(false);

  frame_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
  frame_->add_css_class("ur-kill-switch-notice");
  kit::MarkDecorative(*frame_);
  frame_->set_parent(*this);
  // the whole words: they are the notice's narrowest width as well as its
  // widest, so it never asks the header for more than it shows
  const Glib::ustring words = T_("kill_switch_notice", "Kill switch is on");
  label_ = Gtk::make_managed<Gtk::Label>(words);
  label_->add_css_class("ur-kill-switch-notice-label");
  label_->set_valign(Gtk::Align::CENTER);
  frame_->append(*label_);
  kit::SetAccessibleLabel(*this, words);
}

void KillSwitchNotice::SetSystemStop(bool systemStop) {
  if (systemStop == systemStop_) return;
  systemStop_ = systemStop;
  if (systemStop) {
    label_->set_text(T_("system_stop_notice_outside_app", "VPN turned off outside the app"));
    kit::SetAccessibleLabel(*this, T_("system_stop_notice_outside_app_accessibility",
                                      "VPN turned off outside the app. Connect to turn it back "
                                      "on."));
  } else {
    const Glib::ustring words = T_("kill_switch_notice", "Kill switch is on");
    label_->set_text(words);
    kit::SetAccessibleLabel(*this, words);
  }
}

KillSwitchNotice::~KillSwitchNotice() {
  if (frame_) frame_->unparent();
}

}  // namespace urnw
