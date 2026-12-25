// "Your account was deleted", in the sign-in page's place on a computer that still has its
// data and keys (S19, owner decisions 1170, 1172 and 1181). It offers one thing, to erase
// them here, and says first what goes that is saved nowhere else. Nothing is erased without
// the person's press.
//
// The app keeps which network a sign-in ended with, for its next starts too, until the page
// says that it is erased. While nobody is signed in, the pane asks the sidecar's daemon of it:
// the person's own `ur` where that runs, else the services in this app, which start only where
// this computer still has something of that network.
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

// The network whose account or Team was deleted, by the sign-in that the server ended with it.
struct KeptNetwork {
  std::string id;  // "" for none
  std::string name;
};
KeptNetwork KeptDeletedNetwork();
void KeepDeletedNetwork(const KeptNetwork& network);

// The controller with the daemon it stands on, which is no sign-in's: they close together.
class SignedOutNetwork {
 public:
  SignedOutNetwork() = default;
  SignedOutNetwork(urnet::SidecarDaemon daemon, urnet::SidecarDeletedNetworkViewController controller)
      : daemon_(std::move(daemon)), controller_(std::move(controller)) {}
  explicit operator bool() const { return static_cast<bool>(controller_); }

  urnet::Sub addListener(std::function<void()> listener) const {
    return controller_.addListener(std::move(listener));
  }
  std::optional<urnet::SidecarDeletedNetworkSnapshot> getSnapshot() const {
    return controller_.getSnapshot();
  }
  void start() const { controller_.start(); }
  void stop() const { controller_.stop(); }
  // The page first: an erase under way goes on, and the services end after it.
  void close() const {
    controller_.close();
    daemon_.close();
  }
  void erase(const std::string& key) const { controller_.erase(key); }
  void dismiss(const std::string& key) const { controller_.dismiss(key); }

 private:
  urnet::SidecarDaemon daemon_;
  urnet::SidecarDeletedNetworkViewController controller_;
};

class DeletedNetworkPane {
 public:
  // `daemon` opens one for nobody's sign-in, off the main loop. `changed` hears when the page
  // has something to say, and when it is done.
  DeletedNetworkPane(Host& host, std::function<urnet::SidecarDaemon()> daemon,
                     std::function<void()> changed);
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

  Notices notices_;
  const std::function<urnet::SidecarDaemon()> daemon_;
  const std::function<void()> changed_;
  const std::unique_ptr<DeletedNetworkScreen> screen_;
  bool signedOut_ = false;
  std::string networkId_;  // whose page is open
  bool shows_ = false;
  // last, so it closes while what it draws still stands
  ControllerHolder<SignedOutNetwork, urnet::SidecarDeletedNetworkSnapshot> holder_;
};

}  // namespace urnw::sidecar::account
