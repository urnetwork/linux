// SPDX-License-Identifier: MPL-2.0
#include "AccountSignInGate.hpp"

#include <utility>

#include "I18n.hpp"

namespace urnw {

namespace {
Gtk::Label* MakeText(const Glib::ustring& text, const char* style) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(style);
  label->set_wrap(true);
  label->set_justify(Gtk::Justification::CENTER);
  label->set_max_width_chars(48);
  return label;
}
}  // namespace

AccountSignInGate::AccountSignInGate(Gtk::Widget& page, std::function<void()> signIn,
                                     std::function<void()> signOut)
    : page_(page) {
  set_expand(true);
  card_.set_margin(24);
  card_.set_halign(Gtk::Align::CENTER);
  card_.set_valign(Gtk::Align::CENTER);
  card_.append(*MakeText(T_("account_sign_in_title", "Sign in to your account"),
                         "ur-step-heading"));
  card_.append(*MakeText(
      T_("account_sign_in_body",
         "Sign in again to see or change your account. This device stays connected, and you stay "
         "signed in to your account until you close the app."),
      "dim-label"));
  auto* open = Gtk::make_managed<Gtk::Button>(T_("sign_in", "Sign in"));
  open->add_css_class("suggested-action");
  open->set_halign(Gtk::Align::CENTER);
  open->signal_clicked().connect([signIn = std::move(signIn)] { signIn(); });
  card_.append(*open);
  if (signOut) {
    auto* leave = Gtk::make_managed<Gtk::Button>(T_("sign_out", "Sign out"));
    leave->add_css_class("ur-quiet-link");
    leave->set_halign(Gtk::Align::CENTER);
    leave->signal_clicked().connect([signOut = std::move(signOut)] { signOut(); });
    card_.append(*leave);
  }
  add(page_);
  add(card_);
  set_visible_child(page_);
}

void AccountSignInGate::SetNeeded(bool needed) {
  set_visible_child(needed ? static_cast<Gtk::Widget&>(card_) : page_);
}

}  // namespace urnw
