// "Your account was deleted", in the sign-in page's place on a computer that still has its
// data and keys (S19, owner decisions 1170, 1172 and 1181). It offers one thing, to erase
// them here, and says first what goes that is saved nowhere else. Nothing is erased without
// the person's press.
//
// The sdk's host keeps which network ended here, for the app's next starts too, until it is
// erased, and asks the person's own `ur` where that runs, else the services in this app, which
// start only where this computer still has something of that network.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

class DeletedNetworkScreen : public Screen {
 public:
  explicit DeletedNetworkScreen(const ScreenContext& context);
  void Draw(const urnet::SidecarDeletedNetworkSnapshot& now);
#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const urnet::SidecarDeletedNetworkSnapshot& sample) { Draw(sample); }
#endif

  // with the snapshot's key, so that no press means another network than the one shown
  std::function<void(const std::string& key)> onErase;
  std::function<void(const std::string& key)> onDismiss;

 private:
  Gtk::Label* name_ = nullptr;
  Gtk::Label* text_ = nullptr;
  Foot foot_;
  bool hasFoot_ = false;
};

class DeletedNetworkPane {
 public:
  using Controller = urnet::SidecarDeletedNetworkViewController;
  // `changed` hears when the page has something to say, and when it is done.
  DeletedNetworkPane(Host& host, std::function<void()> changed);
  ~DeletedNetworkPane();

  DeletedNetworkPane(const DeletedNetworkPane&) = delete;
  DeletedNetworkPane& operator=(const DeletedNetworkPane&) = delete;

  Gtk::Widget& page() { return *screen_; }
  bool shows() const { return shows_; }
  // Nobody is signed in, or somebody is again.
  void SetSignedOut(bool signedOut);
  // Whether the window shows.
  void SetShown(bool shown) { holder_.SetShown(shown); }

 private:
  void Draw(const urnet::SidecarDeletedNetworkSnapshot* now);

  Host& host_;
  Notices notices_;
  const std::function<void()> changed_;
  const std::unique_ptr<DeletedNetworkScreen> screen_;
  bool signedOut_ = false;
  bool shows_ = false;
  // last, so it closes while what it draws still stands
  ControllerHolder<Controller, urnet::SidecarDeletedNetworkSnapshot> holder_;
};

}  // namespace urnw::sidecar::account
