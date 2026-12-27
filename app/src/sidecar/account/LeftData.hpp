// "Erase this device's data" under the sign-in page, for whoever may have no way back to what
// earlier sign-ins left here (owner decision 1471). It names nobody and is no notice.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// The question, by itself: the previews show it too.
class LeftDataQuestion {
 public:
  explicit LeftDataQuestion(Gtk::Widget& over) : sheet_(over) {}
  struct Presses {
    std::function<void()> erase;
    std::function<void()> cancel;
    std::function<void(const std::string& id, bool chosen)> choose;
  };
  // Whether there is a question to show, or what became of one.
  static bool Shows(const urnet::SidecarLeftDataSnapshot* now);
  void Show(const urnet::SidecarLeftDataSnapshot* now, Presses presses);

 private:
  void AddWords(bool done, bool failed, const std::vector<urnet::SidecarLeftDataRow>& rows);

  ActSheet sheet_;
  std::function<void(const std::string& id, bool chosen)> choose_;
  // of the words that stand in the sheet now
  Group* networks_ = nullptr;
  Why* urToo_ = nullptr;
};

class LeftDataOffer {
 public:
  explicit LeftDataOffer(Host& host);

  LeftDataOffer(const LeftDataOffer&) = delete;
  LeftDataOffer& operator=(const LeftDataOffer&) = delete;

  // Under everything else of the sign-in page.
  Gtk::Widget& widget() { return *box_; }
  // Whether the sign-in page shows: the sdk looks again by itself while it does.
  void SetShown(bool shown);

 private:
  using Controller = urnet::SidecarLeftDataViewController;
  void Draw(const urnet::SidecarLeftDataSnapshot* now);

  Host& host_;
  // stays when the button goes, so what is said over it stays too
  Gtk::Box* box_ = nullptr;
  Gtk::Button* button_ = nullptr;
  std::unique_ptr<LeftDataQuestion> question_;
  bool shown_ = false;
  bool opened_ = false;
  // last, so it closes while what it draws still stands
  ControllerHolder<Controller, urnet::SidecarLeftDataSnapshot> holder_;
};

}  // namespace urnw::sidecar::account
