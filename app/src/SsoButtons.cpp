// SPDX-License-Identifier: MPL-2.0
#include "SsoButtons.hpp"

#include <gtk/gtk.h>

#include "BrandIcons.hpp"
#include "I18n.hpp"

namespace urnw {
namespace {

// The provider's mark (BrandIcons.cpp draws each).
BrandIcon::Kind MarkFor(sso::Provider provider) {
  switch (provider) {
    case sso::Provider::Google: return BrandIcon::Kind::Google;
    case sso::Provider::Apple: return BrandIcon::Kind::Apple;
    case sso::Provider::Microsoft: return BrandIcon::Kind::Microsoft;
    case sso::Provider::X: return BrandIcon::Kind::X;
  }
  return BrandIcon::Kind::Google;
}

}  // namespace

Gtk::Button* MakeSsoButton(sso::Provider provider) {
  const sso::ButtonText text = sso::ButtonLabel(provider);
  const Glib::ustring label = T_(text.key, text.english);
  auto* button = Gtk::make_managed<Gtk::Button>();
  button->add_css_class("ur-btn");
  button->add_css_class("ur-btn-secondary");
  button->add_css_class("ur-sso-btn");
  button->set_hexpand(true);
  // the mark immediately left of the label, the two centred as one group
  auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, kSsoMarkGapPx);
  content->set_halign(Gtk::Align::CENTER);
  content->append(*Gtk::make_managed<BrandIcon>(MarkFor(provider), kSsoMarkPx));
  content->append(*Gtk::make_managed<Gtk::Label>(label));
  button->set_child(*content);
  // the content is a mark and a label, not a string: name it for a11y
  gtk_accessible_update_property(GTK_ACCESSIBLE(button->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                 label.c_str(), -1);
  return button;
}

Glib::ustring SsoOffLine(sso::Provider provider) {
  return Format(T_("sign_in_method_off",
                   "Sign-in with {} is off right now. Use another sign-in of your account, or "
                   "write to support@ur.io."),
                sso::ProviderName(provider));
}

namespace {

// Greys the button of a service the server switched off, or ends that. It stays
// sensitive, and a screen reader hears why it is grey.
void SetSsoOff(Gtk::Button& button, sso::Provider provider, bool off) {
  GtkAccessible* accessible = GTK_ACCESSIBLE(button.gobj());
  if (off) {
    button.add_css_class("ur-sso-off");
    gtk_accessible_update_property(accessible, GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                   SsoOffLine(provider).c_str(), -1);
  } else {
    button.remove_css_class("ur-sso-off");
    gtk_accessible_reset_property(accessible, GTK_ACCESSIBLE_PROPERTY_DESCRIPTION);
  }
}

}  // namespace

SsoButtonStack::SsoButtonStack(int spacing) : Gtk::Box(Gtk::Orientation::VERTICAL, spacing) {
  for (const sso::Provider provider : sso::kStackOrder) {
    Gtk::Button* button = MakeSsoButton(provider);
    button->signal_clicked().connect([this, provider] {
      const std::optional<sso::Row> row = sso::RowOf(rows_, provider);
      const auto& press = row && row->off ? on_off_press : on_press;
      if (press) press(provider);
    });
    append(*button);
    buttons_.emplace_back(provider, button);
  }
}

void SsoButtonStack::Apply(const std::vector<sso::Row>& rows) {
  rows_ = rows;
  // the shown buttons in the stack's order, each after the one before it
  GtkWidget* previous = nullptr;
  for (const sso::Row& row : rows_) {
    for (const auto& entry : buttons_) {
      if (entry.first != row.provider) continue;
      GtkWidget* widget = GTK_WIDGET(entry.second->gobj());
      gtk_box_reorder_child_after(gobj(), widget, previous);
      previous = widget;
    }
  }
  for (const auto& entry : buttons_) {
    const std::optional<sso::Row> row = sso::RowOf(rows_, entry.first);
    entry.second->set_visible(row.has_value());
    SetSsoOff(*entry.second, entry.first, row && row->off);
  }
  set_visible(!rows_.empty());
}

std::vector<Gtk::Button*> SsoButtonStack::Buttons() const {
  std::vector<Gtk::Button*> out;
  for (const auto& entry : buttons_) out.push_back(entry.second);
  return out;
}

}  // namespace urnw
