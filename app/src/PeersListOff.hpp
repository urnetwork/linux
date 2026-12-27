// In place of the list and the count of the person's other devices, where their network has
// more of them than the platform lists live (urnet::PeerViewController getListOff): nothing is
// known then of who is online, so it says why and opens the devices page.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <utility>

#include <gtkmm.h>

#include "I18n.hpp"

namespace urnw {

inline Glib::ustring PeersListOffText() {
  return T_("network_peers_list_off", "Your network has too many devices to show here.");
}

inline Gtk::Box* MakePeersListOff(std::function<void()> openDevices) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  box->set_margin(12);
  auto* text = Gtk::make_managed<Gtk::Label>(PeersListOffText());
  text->set_xalign(0);
  text->set_wrap(true);
  text->add_css_class("ur-body");
  box->append(*text);
  auto* open = Gtk::make_managed<Gtk::Button>(T_("manage_devices", "Manage devices"));
  open->add_css_class("flat");
  open->set_halign(Gtk::Align::START);
  open->signal_clicked().connect([run = std::move(openDevices)] {
    if (run) run();
  });
  box->append(*open);
  return box;
}

}  // namespace urnw
