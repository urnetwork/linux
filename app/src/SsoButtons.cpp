// SPDX-License-Identifier: MPL-2.0
#include "SsoButtons.hpp"

#include <gtk/gtk.h>

#include <algorithm>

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

SsoButtonStack::SsoButtonStack(int spacing) : Gtk::Box(Gtk::Orientation::VERTICAL, spacing) {
  for (const sso::Provider provider : sso::kStackOrder) {
    Gtk::Button* button = MakeSsoButton(provider);
    button->signal_clicked().connect([this, provider] {
      if (on_press) on_press(provider);
    });
    append(*button);
    buttons_.emplace_back(provider, button);
  }
}

void SsoButtonStack::Apply(const std::vector<std::string>& stack) {
  const std::vector<sso::Provider> shown = sso::StackProviders(stack);
  // the shown buttons in the stack's order, each after the one before it
  GtkWidget* previous = nullptr;
  for (const sso::Provider provider : shown) {
    for (const auto& entry : buttons_) {
      if (entry.first != provider) continue;
      GtkWidget* widget = GTK_WIDGET(entry.second->gobj());
      gtk_box_reorder_child_after(gobj(), widget, previous);
      previous = widget;
    }
  }
  for (const auto& entry : buttons_) {
    entry.second->set_visible(std::find(shown.begin(), shown.end(), entry.first) != shown.end());
  }
  set_visible(!shown.empty());
}

std::vector<Gtk::Button*> SsoButtonStack::Buttons() const {
  std::vector<Gtk::Button*> out;
  for (const auto& entry : buttons_) out.push_back(entry.second);
  return out;
}

}  // namespace urnw
