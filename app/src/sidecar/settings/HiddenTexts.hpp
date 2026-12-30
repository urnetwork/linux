// What a removed device erased of the conversations with agents (D-UI-102). Nobody can check
// that erasure, so the texts are hidden and not deleted, and the person is asked, for each
// device: keep them erased, or show them again. All of them on a page that Other devices and
// Sessions lead to, one message in a sheet from its thread.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "sidecar/Following.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

using HiddenTextsController = urnet::SidecarHiddenTextsViewController;
using HiddenTextsSnapshot = urnet::SidecarHiddenTextsSnapshot;

inline constexpr char kHiddenTexts[] = "hidden_texts";

// The row that leads to the page. `tellsUnread` where the place also says that it couldn't be
// read, and `retry` then reads again.
class HiddenTextsDoor : public Gtk::Box {
 public:
  HiddenTextsDoor();
  void Show(const HiddenTextsSnapshot* snapshot, bool tellsUnread, std::function<void()> open,
            std::function<void()> retry = {});

 private:
  KeyedGroup row_;
  MessageCard unread_;
};

// The sheet of one hidden message, from its row of a thread. Held by the screen of the thread.
class HiddenTextsReview {
 public:
  HiddenTextsReview();
  ~HiddenTextsReview();
  // `entryIds` as the thread's row has them.
  void Open(Gtk::Widget& over, Host& host, const std::string& entryIds);

 private:
  class Body;

  void Draw(const HiddenTextsSnapshot* snapshot);
  void Close();

  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::unique_ptr<LiveSheet> sheet_;
  Body* body_ = nullptr;
  std::optional<Following<HiddenTextsController, HiddenTextsSnapshot>> following_;
  int number_ = 0;  // of the sheet that is open
};

}  // namespace urnw::sidecar::settings
