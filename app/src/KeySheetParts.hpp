// What the Top 200 screen (SnFleetClaimScreen) and the Convert to TAO screen
// (BittensorConvertScreen) are both built from: the sheet's scrolling column, a
// wrapped line, the one primary button with its spinner, and a quiet link.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include "PaneKit.hpp"

namespace urnw::key_sheet {

inline constexpr int kWidth = 480;
inline constexpr int kMaxHeight = 640;

inline Gtk::Label* MakeLine(const Glib::ustring& text, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  return label;
}

// Text the user copies out exactly: an address or a command. Monospace, wrapped
// anywhere, selectable.
inline Gtk::Label* MakeCode() {
  auto* label = MakeLine({}, "monospace");
  label->set_wrap_mode(Pango::WrapMode::CHAR);
  label->set_selectable(true);
  return label;
}

inline Gtk::Button* MakeLink(const Glib::ustring& text) {
  auto* button = Gtk::make_managed<Gtk::Button>(text);
  button->add_css_class("flat");
  button->add_css_class("ur-key-link");
  button->set_halign(Gtk::Align::START);
  return button;
}

// The one primary button: its label, and a spinner while the SDK works.
struct WorkButton {
  Gtk::Button* root = nullptr;
  Gtk::Label* label = nullptr;
  Gtk::Spinner* spinner = nullptr;

  void Set(const Glib::ustring& text, bool enabled, bool busy) const {
    label->set_text(text);
    kit::SetAccessibleLabel(*root, text);
    root->set_sensitive(enabled && !busy);
    spinner->set_visible(busy);
    spinner->set_spinning(busy);
    root->set_visible(!text.empty());
  }
};
inline WorkButton MakeWorkButton() {
  WorkButton button;
  button.root = Gtk::make_managed<Gtk::Button>();
  button.root->add_css_class("ur-pane-primary");
  button.root->set_hexpand(true);
  auto* inside = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  inside->set_halign(Gtk::Align::CENTER);
  button.label = Gtk::make_managed<Gtk::Label>();
  button.label->set_wrap(true);
  button.label->set_justify(Gtk::Justification::CENTER);
  inside->append(*button.label);
  button.spinner = Gtk::make_managed<Gtk::Spinner>();
  button.spinner->set_halign(Gtk::Align::CENTER);
  button.spinner->set_valign(Gtk::Align::CENTER);
  inside->append(*button.spinner);
  button.root->set_child(*inside);
  return button;
}

// Gives the window its scrolling column. It hides on close: the page that
// presented it drops it then (EarningsPage::PresentSheet).
inline Gtk::Box* MakeColumn(Gtk::Window& window) {
  window.set_default_size(kWidth, -1);
  window.set_hide_on_close(true);
  auto* column = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  column->set_margin(24);
  column->set_size_request(kWidth, -1);
  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_propagate_natural_height(true);
  scroller->set_max_content_height(kMaxHeight);
  scroller->set_child(*column);
  window.set_child(*scroller);
  return column;
}

}  // namespace urnw::key_sheet
