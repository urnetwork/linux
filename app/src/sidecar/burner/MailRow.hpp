// A message in a list of mail (B3, B4, B14, B20), and in a search's results (B5): who
// it says it is from, what it is about, how it starts, and one line of what the
// receiver knows of it. A code in it copies with a press.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/Page.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

class MailRow : public Gtk::Box {
 public:
  MailRow();

  std::function<void(const std::string& key)> onOpen;
  std::function<void(const std::string& key)> onNotSpam;

  // `day` is what it stands under (SidecarDay*, or a month), and `heading` is that
  // day's name over the first row of it, "" over the others.
  void Show(const urnet::SidecarMailRow& row, const std::string& day, const std::string& heading,
            bool chosen);
  const std::string& key() const { return key_; }

 private:
  std::string key_;
  Gtk::Label heading_;
  Gtk::Button open_;
  SenderCircle circle_;
  Gtk::Label sender_;
  Gtk::Image flag_;
  Gtk::Label time_;
  Gtk::Box dot_;
  Gtk::Label subject_;
  Gtk::Label snippet_;
  Gtk::Label facts_;
  Gtk::Box acts_{Gtk::Orientation::HORIZONTAL, 8};
  CodeChip code_;
  Gtk::Button* notSpam_ = nullptr;
};

// Messages on one card, for a page that shows a few of them.
class MailCard : public Gtk::Box {
 public:
  MailCard();
  std::function<void(const std::string& key)> onOpen;
  void Show(const std::vector<urnet::SidecarMailRow>& rows);

 private:
  Drawn<std::vector<std::pair<std::string, int64_t>>> drawn_;
};

// The mail that has arrived and that the mailbox can't take in yet, over the list's own rows.
// There is no such message to open until it was let in: its rows are text, quieter than the
// list's, with no press, no menu and no unread mark. Nothing of it shows where none waits.
class WaitingMail : public Gtk::Box {
 public:
  WaitingMail();
  void Show(const std::vector<urnet::SidecarMailRow>& rows, bool more);

 private:
  KeyedGroup rows_;
  Gtk::Label* more_ = nullptr;
};

}  // namespace urnw::sidecar::burner
