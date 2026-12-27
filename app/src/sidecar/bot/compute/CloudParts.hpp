// What a machine in the person's own cloud is made of there, what a delete left behind, and
// the way back from AWS's console by hand. What costs money, what may still be there and
// what may be done is the sdk's to say. A part's name is the cloud's own word.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// "Its disk with your data", "" for a part that this version has no word for.
std::string CloudPartWords(const std::string& kind);
// "Dec 24" of "2026-12-24", which is how the sdk writes the day of a price list.
std::string CloudDay(const std::string& date);

// A titled card of parts. Hidden without any.
class CloudPartsCard : public Column {
 public:
  CloudPartsCard();
  // What the machine has now.
  void ShowParts(const std::string& cloud,
                 const std::optional<urnet::SidecarCloudPartList>& parts);
  // What is still there after a delete, and what of it costs money.
  void ShowLeft(const std::string& cloud, const std::optional<urnet::SidecarCloudPartList>& left);

 private:
  Gtk::Label* title_ = nullptr;
  KeyedGroup rows_;
};

// A quiet button, and the field that it opens: the link of AWS's own page, where that didn't
// open the app. The link is a secret of a few minutes, so nothing learns or keeps it.
class CloudLink : public Gtk::Box {
 public:
  explicit CloudLink(std::function<void(const std::string& link)> hand);
  void Show(bool can, const std::string& errorId);

 private:
  Gtk::Button* opens_ = nullptr;
  Gtk::Box form_{Gtk::Orientation::VERTICAL, 8};
  account::LineField link_;
};

}  // namespace urnw::sidecar::bot
