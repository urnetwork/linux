// The last group of Storage: storage on this computer that isn't in use. An earlier
// sign-in left it, it is the old device's from before this one started over, it is the one
// this device used until its person went back to an older one, or another person's who
// signed in here (owner decisions 1245 and 1255). It names nobody, since
// whoever is signed in now may be somebody else. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

class LeftStorage {
 public:
  // At the end of `into`. `deletes` gets the key of what the person said goes for good, and
  // `uses` the device that they press to go back to (account/TakeBackScreen.cpp).
  LeftStorage(Column& into, std::function<void(const std::string& key)> deletes,
              std::function<void(const std::string& device)> uses);

  // Hidden for null, and where nothing was left.
  void Show(const urnet::SidecarKeptStorageSnapshot* snapshot);
  // Where it begins, for a page that asks something before it.
  Gtk::Widget& title() { return *title_; }

 private:
  void DrawRow(Row& row, const urnet::SidecarKeptStorageRow& storage);
  void AskDelete(const urnet::SidecarKeptStorageRow& storage);

  Column& over_;
  const std::function<void(const std::string& key)> deletes_;
  const std::function<void(const std::string& device)> uses_;
  Gtk::Label* title_ = nullptr;
  KeyedGroup own_;
  Gtk::Label* startedOwn_ = nullptr;
  // on a card of their own, so that what is said of them is of no other row
  KeyedGroup theirs_;
  Gtk::Label* person_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
urnet::SidecarKeptStorageSnapshot SampleLeftStorage();
#endif

}  // namespace urnw::sidecar::storage
