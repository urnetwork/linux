// URnetwork's service on this computer, in the app (owner decision 1233): the banner
// that says what it needs, and the one dialog that installs, starts or updates it. It
// follows the web app's extension banner (mmm ConnectExtensionStatus.jsx): the same
// words stand at the top of a page, and come up as a dialog when the person presses
// something that needs the service. Both go by themselves once it is there.
//
// The state, the steps and the choice for each system are the sdk's
// LinuxServiceViewController; the words are ServiceWords.hpp's. Without the service
// nothing asks for a password: the system's password window follows only the
// dialog's own button.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

#include "SdkHost.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw {

class ServiceSetup : public sigc::trackable {
 public:
  // What the window does for it.
  struct Window {
    // shows where the app is updated
    std::function<void()> updateApp;
    std::function<void()> quit;
    // asks the service again now
    std::function<void()> look;
  };
  ServiceSetup(Gtk::Window& parent, const std::string& appVersion, Window window);
  ~ServiceSetup();

  ServiceSetup(const ServiceSetup&) = delete;
  ServiceSetup& operator=(const ServiceSetup&) = delete;

  // How the control session stands (SdkHost::SetServiceSessionHandler).
  void NoteSession(const SdkHost::ServiceSession& session);

  // Whether an act that the person has just pressed for can go on. False brings the
  // dialog in its place; afterwards they press again. `need` is a
  // urnet::LinuxServiceNeed*.
  bool Require(const std::string& need);

  // The banner of a page that needs `need`. The page's (Gtk::make_managed); hidden
  // while nothing is missing.
  Gtk::Widget* MakeBanner(const std::string& need);
  // Whether it shows, so that nothing else says the same.
  bool Shows(const std::string& need) const;

  const urnet::LinuxServiceSnapshot& snapshot() const { return snapshot_; }
  sigc::signal<void()>& signal_changed() { return changed_; }

  // The banner's button.
  void Press(const std::string& need);
  // The dialog's button, and its end.
  void Act();
  void Dismiss();

#ifdef UR_DEVELOPER_SHELL
  // A snapshot of the preview harness in the controller's place.
  void ShowSample(const urnet::LinuxServiceSnapshot& snapshot);
#endif

 private:
  class Banner;
  class Dialog;

  void Read();
  void Show();

  Gtk::Window& parent_;
  const Window window_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  urnet::LinuxServiceViewController service_;
  urnet::Sub sub_;
  urnet::LinuxServiceSnapshot snapshot_;
  bool sample_ = false;
  sigc::signal<void()> changed_;
  std::unique_ptr<Dialog> dialog_;
  sigc::connection looks_;
};

}  // namespace urnw
