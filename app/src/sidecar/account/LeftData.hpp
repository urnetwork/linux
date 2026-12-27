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
#include "sidecar/KitControls.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/LeftDataFlow.hpp"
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
  void Show(LeftDataFlow::Phase phase, const LeftHere& left, Presses presses);

 private:
  void AddWords(bool done, bool failed, const LeftHere& left);

  ActSheet sheet_;
  std::function<void(const std::string& id, bool chosen)> choose_;
  // of the words that stand in the sheet now
  Group* networks_ = nullptr;
  Why* urToo_ = nullptr;
};

class LeftDataOffer {
 public:
  // `daemon` opens one for nobody's sign-in, off the main loop, or none where somebody is.
  LeftDataOffer(Loops loops, std::function<urnet::SidecarDaemon()> daemon);

  LeftDataOffer(const LeftDataOffer&) = delete;
  LeftDataOffer& operator=(const LeftDataOffer&) = delete;

  // Under everything else of the sign-in page.
  Gtk::Widget& widget() { return *box_; }
  void SetSignedOut(bool signedOut) { flow_.SetSignedOut(signedOut); }
  void Look() { flow_.Look(); }

 private:
  void AskLeft(uint64_t call);
  void AskErase(uint64_t call, const std::vector<std::string>& ids);
  void Draw();

  const Loops loops_;
  const std::function<urnet::SidecarDaemon()> daemon_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  // stays when the button goes, so what is said over it stays too
  Gtk::Box* box_ = nullptr;
  Gtk::Button* button_ = nullptr;
  LeftDataFlow flow_;
  std::unique_ptr<LeftDataQuestion> question_;
};

}  // namespace urnw::sidecar::account
