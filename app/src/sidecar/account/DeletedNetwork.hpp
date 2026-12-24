// "Your account was deleted", in the sign-in page's place on a computer that still has its
// data and keys (S19, owner decisions 1170, 1172 and 1181). It offers one thing, to erase
// them here, and says first what goes that is saved nowhere else. Nothing is erased without
// the person's press.
//
// While nobody is signed in, the pane asks the sidecar's daemon that runs on this computer,
// in this app or as the person's own `ur`, whether the server told it that its account or
// Team is gone. It starts none, and where none runs nothing shows.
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

// The controller with the sidecar it stands on, which is no sign-in's: they close together.
class SignedOutNetwork {
 public:
  SignedOutNetwork() = default;
  SignedOutNetwork(urnet::Sidecar sidecar, urnet::SidecarDeletedNetworkViewController controller)
      : sidecar_(std::move(sidecar)), controller_(std::move(controller)) {}
  explicit operator bool() const { return static_cast<bool>(controller_); }

  urnet::Sub addListener(std::function<void()> listener) const {
    return controller_.addListener(std::move(listener));
  }
  std::optional<urnet::SidecarDeletedNetworkSnapshot> getSnapshot() const {
    return controller_.getSnapshot();
  }
  void start() const { controller_.start(); }
  void stop() const { controller_.stop(); }
  void close() const {
    controller_.close();
    sidecar_.close();
  }
  void erase(const std::string& key) const { controller_.erase(key); }
  void dismiss(const std::string& key) const { controller_.dismiss(key); }

 private:
  urnet::Sidecar sidecar_;
  urnet::SidecarDeletedNetworkViewController controller_;
};

class DeletedNetworkPane {
 public:
  // `changed` hears when the page has something to say, and when it is done.
  DeletedNetworkPane(Host& host, std::function<void()> changed);
  ~DeletedNetworkPane();

  DeletedNetworkPane(const DeletedNetworkPane&) = delete;
  DeletedNetworkPane& operator=(const DeletedNetworkPane&) = delete;

  Gtk::Widget& page() { return *screen_; }
  bool shows() const { return shows_; }
  // Nobody is signed in, or somebody is again. `networkName` is that of the sign-in which
  // the server has just ended with its account, "" where none is known.
  void SetSignedOut(bool signedOut, const std::string& networkName);
  // Whether the window shows.
  void SetShown(bool shown) { holder_.SetShown(shown); }

 private:
  void Draw(const urnet::SidecarDeletedNetworkSnapshot* now);

  Notices notices_;
  const std::function<void()> changed_;
  const std::unique_ptr<DeletedNetworkScreen> screen_;
  bool signedOut_ = false;
  bool shows_ = false;
  // last, so it closes while what it draws still stands
  ControllerHolder<SignedOutNetwork, urnet::SidecarDeletedNetworkSnapshot> holder_;
};

}  // namespace urnw::sidecar::account
