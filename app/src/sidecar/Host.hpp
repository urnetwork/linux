// The app's one sidecar, for the shell and every screen: which sign-in it belongs
// to, whether the shell is open, the attached Sidecar, and the thread its
// controllers run on. A desktop attaches to `ur daemon` (DESIGN.md §18.4,
// sidecar plan/DESKTOP-DAEMON.md) through the sdk's SidecarDaemon, which finds,
// starts and follows it: the app holds no key, no token and no state of its own,
// so it needs no key store, and nothing to do at a wake or a clock change, which
// the daemon follows itself.
//
// One Host for the app's life, on SdkHost's session, and one SidecarDaemon for
// each sign-in. A sign-in, a sign-out or another server closes what belonged to
// the one before it, and everything asked of it answers nobody. Screens never
// open, close or keep a Sidecar: they take a controller through Screen::Hold.
//
// Whether the shell is open, its badges, the migration bar, Settings' rows and
// where a link lands are the sdk's shell controller's (DESIGN-UI.md Tabs, UI-86).
// It opens on the Api, before there is a sidecar, and is told of each sign-in, of
// the window coming back and of the sidecar attached. The shell shows only to
// somebody signed in, and only as read since they signed in.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <sigc++/sigc++.h>

#include "OrderedWorker.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/ShellState.hpp"

namespace urnet {
class Api;
class Sidecar;
}  // namespace urnet

namespace urnw {
class SdkHost;
}

namespace urnw::sidecar {

// What a controller opens on: the sidecar attached for this sign-in, or none, and
// the member's Api with it.
struct Attached {
  std::shared_ptr<const urnet::Sidecar> sidecar;
  std::shared_ptr<const urnet::Api> api;
};

class Host {
 public:
  explicit Host(SdkHost& sdk);
  ~Host();

  Host(const Host&) = delete;
  Host& operator=(const Host&) = delete;

  // SdkHost's auth epoch while signed in, or nullopt.
  void SetSignIn(std::optional<uint64_t> epoch);
  // Looks for what is not there now: Retry, and the window coming to the front. The
  // server is asked again whether this network has the sidecar.
  void Retry();
  // The rest of what may be done where there is no sidecar (ShellState::action).
  // Each answers in the state.
  void Restart();
  void Pair();
  // The app's own tunnel may have another device, which forwards for the sidecar.
  void DeviceChanged();
  // Where `link` lands (a notification's name for a place, as "needs_you").
  void Land(const std::string& link, std::function<void(const Landing&)> then);
  // Advanced Mode, which adds Developer to Account's list.
  void SetDeveloperRow(bool on);

  const ShellState& state() const { return state_; }
  // For a controller's opener, on loops().worker.
  const Attached& attached() const { return attached_; }
  // The Api in use, or none: for a controller that opens before there is a sidecar,
  // on loops().worker.
  std::function<urnet::Api()> api() const;
  // Who is signed in, for a controller that has to be told (its SetMember): the network,
  // and the member of it, or its own user. On loops().worker, as api().
  struct Member {
    std::string networkId;
    std::string memberId;
  };
  std::function<std::optional<Member>()> member() const;
  // Where every controller runs, and how it comes back to the main loop.
  const Loops& loops() const { return loops_; }

  // What the app's window does for a screen: it shows the list of the network's devices,
  // and signs this app in to another of the person's networks, in place of the one now.
  struct Window {
    std::function<void()> showDevices;
    std::function<void(const std::string& byJwt)> switchNetwork;
  };
  void SetWindow(Window window) { window_ = std::move(window); }
  const Window& window() const { return window_; }

  // The state changed.
  sigc::signal<void()>& signal_state() { return stateChanged_; }
  // Another sidecar is attached, or none: a controller belongs to the one before.
  sigc::signal<void()>& signal_sidecar() { return sidecarChanged_; }

#ifdef UR_DEVELOPER_SHELL
  // A developer's build may open the shell before its network has it (the
  // Developer page, the preview harness). A released app has no such switch.
  void SetDeveloperShell(bool on);
  // Opens the shell on `state` with nobody signed in (Area.hpp AddPreview).
  void ShowPreview(ShellState state);
#endif

 private:
  class Daemon;
  class Shell;
  struct Reading;

  void ReadShell(bool ask);
  void SetOpen(ShellState state, bool open);
  void OpenDaemon();
  void CloseDaemon();
  void OnRead(Reading reading);
  void Publish(ShellState state);

  SdkHost& sdk_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::shared_ptr<OrderedWorker> worker_ = std::make_shared<OrderedWorker>();
  Loops loops_;
  std::shared_ptr<Shell> shell_;
  std::optional<uint64_t> signIn_;
  // one read of the shell at a time: what is asked meanwhile is one more
  bool reading_ = false;
  bool readAgain_ = false;
  bool askAgain_ = false;
  std::shared_ptr<Daemon> daemon_;  // while the shell is open
  Attached attached_;
  ShellState state_;
  Window window_;
  sigc::signal<void()> stateChanged_;
  sigc::signal<void()> sidecarChanged_;
};

}  // namespace urnw::sidecar
