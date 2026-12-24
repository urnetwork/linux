// The Top 200 screen: one tap claims a spot in the subnet's Top 200 for the whole
// network, and this shows where that claim stands (sdk SnFleetClaimViewController).
// It draws the newest snapshot of SnFleetClaimHost and calls its actions: every
// state, text, button and date is the SDK's, and nothing here derives one from
// another field.
//
// Top to bottom: the title and texts of the state, the progress of the devices
// that sign, the btcli command or the address a text names, the one button, this
// device's own place in the spot, and the funds disclaimer once.
//
// The key of the spot never comes near it. Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

#include "KeySheetParts.hpp"
#include "SnFleetClaimHost.hpp"

namespace urnw {

class SnFleetClaimScreen : public Gtk::Window {
 public:
  explicit SnFleetClaimScreen(SnFleetClaimHost& host);
  ~SnFleetClaimScreen() override;

  // The host's mirror changed: draw it.
  void Apply();
  // How the wallet step goes, under the approval's texts: what to do in the
  // browser, or why it failed. "" for nothing.
  void SetWalletNote(const Glib::ustring& text, bool failed);

  // The actions this screen leaves to the page.
  std::function<void()> on_set_up_payouts;
  std::function<void()> on_see_board;
  std::function<void()> on_sign_in_wallet;
  std::function<void(const std::string& url)> on_open_link;

 private:
  void OnAction();
  void OnDeviceAction();
  void ConfirmLeave();
  void CopyCommand();
  void CopyAddress();
  void ApplyAction(const urnet::SnFleetClaimSnapshot& claim);
  void ApplyDevice(const urnet::SnFleetClaimSnapshot& claim);

  SnFleetClaimHost& host_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  GtkWidget* leaveDialog_ = nullptr;  // weak: the dialog while it is up
  bool commandCopied_ = false;
  sigc::connection commandCopiedReset_;
  sigc::connection addressCopiedReset_;
  Glib::ustring walletNote_;

  Gtk::Box* column_ = nullptr;
  Gtk::Box* skeleton_ = nullptr;
  Gtk::Label* title_ = nullptr;
  Gtk::Label* body_ = nullptr;
  Gtk::ProgressBar* progress_ = nullptr;
  Gtk::Label* detail_ = nullptr;
  Gtk::Label* command_ = nullptr;
  Gtk::Label* address_ = nullptr;
  Gtk::Button* copyAddress_ = nullptr;
  Gtk::Box* warning_ = nullptr;
  Gtk::Label* warningText_ = nullptr;
  Gtk::Label* stillToUpdate_ = nullptr;
  Gtk::Label* walletLine_ = nullptr;
  key_sheet::WorkButton action_;
  Gtk::Button* guide_ = nullptr;
  Gtk::Box* device_ = nullptr;
  Gtk::Label* deviceText_ = nullptr;
  Gtk::Button* deviceAction_ = nullptr;
  Gtk::Spinner* deviceSpinner_ = nullptr;
  Gtk::Box* disclaimer_ = nullptr;
};

}  // namespace urnw
