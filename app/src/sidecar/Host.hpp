// The app's one sidecar, for the shell and every screen: which sign-in it belongs
// to, whether the shell is open, the attached Sidecar, and the thread its
// controllers run on. The daemon runs in this app's own process (DESIGN.md §18.4,
// sidecar plan/INAPP.md): the sdk's SidecarDaemon starts it where none runs, and
// attaches to it over its socket as it does to the person's own `ur daemon`, which
// it uses where that runs already. So this file holds no key and no state, and has
// nothing to do at a wake or a clock change, which the daemon follows itself. It is
// the process's and not a sign-in's: it ends with the app (SdkHost::EndSidecar).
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
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <sigc++/sigc++.h>

#include "OrderedWorker.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Navigation.hpp"
#include "sidecar/ShellState.hpp"

namespace Gtk {
class Widget;
}

namespace urnet {
class Api;
class Sidecar;
class Device;
class SidecarDaemon;
class SidecarSignOutViewController;
}  // namespace urnet

namespace urnw {
class SdkHost;
}

namespace urnw::sidecar {

class ComputeBarSource;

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
  // Opens this computer's keys, as the person pressed it: "" has their key store open them,
  // which may ask in a window of its own, else `pass` is what they typed.
  void Unlock(std::string pass);
  // Erases what this computer keeps of a network whose deletion the person confirmed here,
  // before they are signed out. `then` hears once, on the main loop, the refusal's code: ""
  // where nothing is left, and see EraseRules.hpp.
  void EraseDeletedNetwork(const std::string& networkId,
                           std::function<void(const std::string& code)> then);
  // The app's own tunnel may have another device, which forwards for the sidecar.
  void DeviceChanged();
  // Whether the window shows. The shell's icons are followed only while it does.
  void SetShown(bool shown);
  // Where `link` lands (a notification's name for a place, as "needs_you").
  void Land(const std::string& link, std::function<void(const Landing&)> then);
  // Advanced Mode, which adds Developer to Account's list.
  void SetDeveloperRow(bool on);

  std::optional<uint64_t> signIn() const { return signIn_; }
  const ShellState& state() const { return state_; }
  // For a controller's opener, on loops().worker.
  const Attached& attached() const { return attached_; }
  // The Api in use, or none: for a controller that opens before there is a sidecar,
  // on loops().worker.
  std::function<urnet::Api()> api() const;
  // `ur daemon` itself, for a controller that opens while no sidecar is attached, as with
  // lost keys: `use` gets it, and is not called where there is none. On loops().worker.
  using UseDaemon = std::function<void(const urnet::SidecarDaemon&)>;
  std::function<void(const UseDaemon& use)> daemon() const;
  // The background service's own device, for a controller that asks it something: `use` gets
  // it, and is not called while there is none. Nothing in `use` may call back into the app.
  // On loops().worker.
  using UseDevice = std::function<void(const urnet::Device&)>;
  std::function<void(const UseDevice& use)> device() const;
  // Who is signed in, for a controller that has to be told (its SetMember): the network,
  // and the member of it, or its own user. On loops().worker, as api().
  struct Member {
    std::string networkId;
    std::string memberId;
  };
  std::function<std::optional<Member>()> member() const;
  // The question before this computer is signed out (account/SignOutAsk.hpp): also where
  // the daemon has no sidecar. A false handle where nobody is there to ask.
  std::function<urnet::SidecarSignOutViewController()> SignOutOpener() const;
  // What the app itself knows of the person's account and a payment depends on
  // (MainWindow tells it).
  struct Account {
    std::optional<bool> guest;  // none until it was read
    std::string proStore;       // the family of the store that Pro is paid in, "" for none
    // when each store renews Pro, in milliseconds; none until it was read
    std::optional<std::map<std::string, int64_t>> proRenewals;

    bool operator==(const Account& other) const {
      return guest == other.guest && proStore == other.proStore && proRenewals == other.proRenewals;
    }
  };
  void SetAccount(Account account);
  const Account& account() const { return account_; }
  sigc::signal<void()>& signal_account() { return accountChanged_; }
  // The settings that wait for the person since a device of theirs was removed, as they are
  // followed while the shell is open (settings/ToConfirm.hpp): how many, and whether the
  // Bot's models wait for them, all or those that run elsewhere.
  struct ToConfirm {
    int64_t count = 0;
    bool models = false;
    bool remoteModels = false;
    // whether the page has something to say, if only of what isn't used any more
    bool any = false;

    bool operator==(const ToConfirm& other) const {
      return count == other.count && models == other.models &&
             remoteModels == other.remoteModels && any == other.any;
    }
  };
  void SetToConfirm(const ToConfirm& waits) {
    if (waits == toConfirm_) return;
    toConfirm_ = waits;
    toConfirmChanged_.emit();
  }
  const ToConfirm& toConfirm() const { return toConfirm_; }
  sigc::signal<void()>& signal_to_confirm() { return toConfirmChanged_; }
  // What the app does of its own on the way of a payment: a guest adds a sign-in, and
  // their account is read again.
  enum class AccountSignInFor { Pages, Buying, Paygo };
  struct AccountSteps {
    std::function<void(std::function<void(bool added)> then)> addSignIn;
    std::function<void()> read;
    // the account's own sign-in (AccountSignIn.hpp); `then` hears whether it was kept
    std::function<void(AccountSignInFor why, std::function<void(bool kept)> then)> signIn;
  };
  void SetAccountSteps(AccountSteps steps) { accountSteps_ = std::move(steps); }
  void AddSignIn(std::function<void(bool added)> then) {
    if (accountSteps_.addSignIn) {
      accountSteps_.addSignIn(std::move(then));
    } else {
      then(false);
    }
  }
  void SignInToAccount(AccountSignInFor why = AccountSignInFor::Pages,
                       std::function<void(bool kept)> then = {}) {
    if (accountSteps_.signIn) {
      accountSteps_.signIn(why, std::move(then));
    } else if (then) {
      then(false);
    }
  }
  // Whether the account's own calls wait for that sign-in: the pages that need them ask
  // for it in their content's place (Screen::ShowHostState).
  void SetNeedsAccountSignIn(bool needs) {
    if (needs == needsAccountSignIn_) return;
    needsAccountSignIn_ = needs;
    stateChanged_.emit();
  }
  bool needsAccountSignIn() const { return needsAccountSignIn_; }
  void ReadAccount() {
    if (accountSteps_.read) accountSteps_.read();
  }
  // Where every controller runs, and how it comes back to the main loop.
  const Loops& loops() const { return loops_; }

  // What the app's window does for a screen: it shows the list of the network's devices,
  // and signs this app in to another of the person's networks, in place of the one now.
  // The person is asked first about what this computer would lose, and may have `stayed`.
  // Where the sign-in went through, `arrive` says which page of Account opens there. It
  // runs after the screen that gave it is gone.
  struct Window {
    std::function<void()> showDevices;
    std::function<void(const std::string& byJwt, std::function<void()> stayed,
                       std::function<std::vector<Route>()> arrive)>
        switchNetwork;
    // Whether an act that asks for this computer's password can go on. False brings the
    // dialog that sets it up in its place (ServiceSetup.hpp).
    std::function<bool()> passwordWindow;
    // the same as a banner, for a page with such acts
    std::function<Gtk::Widget*()> passwordBanner;
    // The Team in use is being deleted from its page, by this sign-in: called as it is
    // confirmed. `gone` hears from the sdk's thread, also after the page went: what this
    // computer keeps of the Team goes, and then this sign-in, never one made since. `failed`
    // is the page's own.
    struct TeamDeletion {
      std::function<void(const std::string& networkId)> gone;
      std::function<void()> failed;
    };
    std::function<TeamDeletion()> deleteTeam;
    // The person leaves the Team in use, called `team`, from its page: called as they confirm
    // it. What it gives hears from the sdk's thread that they left, also after the page went:
    // this sign-in ends, never one made since, and this computer keeps all that it has.
    std::function<std::function<void(const std::string& networkId)>(const std::string& team)>
        leaveTeam;
    // Whether this computer has the network's key and its words aren't known to be saved,
    // and the page that saves them.
    std::function<void(std::function<void(bool atRisk)> then)> keyAtRisk;
    std::function<void()> backUpKey;
    // The rows of the person's own pages that come and go, by the sdk's ids: those on the page
    // Account, which reads nothing of a sidecar itself. None while they aren't known.
    std::function<void(const std::vector<std::string>& ids)> accountPageRows;
  };
  void SetWindow(Window window) { window_ = std::move(window); }
  const Window& window() const { return window_; }

  // What the compute balance's bars draw (ComputeBar.hpp), for the balance's page, which
  // begins with the same. Null before the window gave it.
  void SetComputeBar(ComputeBarSource* bar) { computeBar_ = bar; }
  ComputeBarSource* computeBar() const { return computeBar_; }

  // The state changed.
  sigc::signal<void()>& signal_state() { return stateChanged_; }
  // Another sidecar is attached, or none: a controller belongs to the one before.
  sigc::signal<void()>& signal_sidecar() { return sidecarChanged_; }

#ifdef UR_DEVELOPER_SHELL
  // A developer's build may open the shell before its network has it (the
  // Developer page, the preview harness). A released app has no such switch.
  void SetDeveloperShell(bool on);
  // Opens the shell on `state` with nobody signed in (Area.hpp AddPreview), or closes it.
  void ShowPreview(ShellState state, bool open = true);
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
  Account account_;
  AccountSteps accountSteps_;
  bool needsAccountSignIn_ = false;
  sigc::signal<void()> accountChanged_;
  ToConfirm toConfirm_;
  sigc::signal<void()> toConfirmChanged_;
  // one read of the shell at a time: what is asked meanwhile is one more
  bool reading_ = false;
  bool readAgain_ = false;
  bool askAgain_ = false;
  std::shared_ptr<Daemon> daemon_;  // while the shell is open
  Attached attached_;
  ShellState state_;
  Window window_;
  ComputeBarSource* computeBar_ = nullptr;
  sigc::signal<void()> stateChanged_;
  sigc::signal<void()> sidecarChanged_;
};

}  // namespace urnw::sidecar
