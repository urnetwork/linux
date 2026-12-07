// SPDX-License-Identifier: MPL-2.0
#include "KillSwitchNotice.hpp"

#include <gtk/gtk.h>

#include "I18n.hpp"
#include "PaneKit.hpp"

namespace urnw {
namespace {

// The slow-internet pill's frame (SlowInternetPill.cpp kPillCss): black,
// square corners and the island's 35% amber outline. The 1 px border is
// inside the bounds, so with it the words sit 10 px from each side and 4 from
// the top and bottom, and the notice is 30 px tall, as the pill is. The words
// are the pill label's: 14 semibold amber. Two priorities above the
// application's sheet, as the pill's own. It keeps these colors in both
// schemes, as the pill does.
constexpr const char* kNoticeCss = R"CSS(
.ur-kill-switch-notice {
  background-color: #000000; border: 1px solid alpha(#F5C242, .35); border-radius: 0;
  min-height: 22px; padding: 3px 9px;
}
.ur-kill-switch-notice-label { color: #F5C242; font-size: 14px; font-weight: 600; }
)CSS";

void EnsureNoticeCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  GtkCssProvider* provider = gtk_css_provider_new();
  gtk_css_provider_load_from_string(provider, kNoticeCss);
  gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                             GTK_STYLE_PROVIDER(provider),
                                             GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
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

KillSwitchNotice::~KillSwitchNotice() {
  if (frame_) frame_->unparent();
}

}  // namespace urnw
