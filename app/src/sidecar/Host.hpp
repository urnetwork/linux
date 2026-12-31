// The app's one sidecar, for the shell and every screen. The sdk's host has all of it, one for
// the app's life (SdkHost::desktop()): which sign-in it belongs to, the hold on the daemon,
// which runs in this app's own process, the shell with its badges and rows, the Sidecar, the
// account's own sign-in, and what ends one. This class reads its snapshot at each change and
// draws it, and has nothing to do at a wake or a clock change. Screens never open, close or
// keep a Sidecar: they take a controller through Screen::Hold.
//
// The shell shows only to somebody the window has signed in, and only as read since then.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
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
class SidecarDesktopHost;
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
  // Retry, wherever it stands. The server is asked again whether this network has the sidecar.
  void Retry();
  // The rest of what may be done where there is no sidecar (ShellState::action).
  // Each answers in the state.
  void Restart();
  void Pair();
  // Opens this computer's keys, as the person pressed it: "" has their key store open them,
  // which may ask in a window of its own, else `pass` is what they typed.
  void Unlock(std::string pass);
  // The window came to the front, or left it: what was mended meanwhile was mended while it was
  // away, and the shell's icons are followed only in front.
  void SetForeground(bool on);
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
  // The question before this computer is signed out (account/SignOutAsk.hpp): also where
  // the daemon has no sidecar. A false handle where nobody is there to ask.
  std::function<urnet::SidecarSignOutViewController()> SignOutOpener() const;
  // Whether the account has no sign-in of its own yet, none until it was read (MainWindow tells
  // it): a Team's plan is sold to nobody without one.
  void SetGuest(std::optional<bool> guest);
  std::optional<bool> guest() const { return guest_; }
  sigc::signal<void()>& signal_guest() { return guestChanged_; }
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
  // What the sdk's host says of the sign-in itself, also where there is no shell.
  struct SignIn {
    // the account's own calls wait for its sign-in: the pages that need it ask for it in their
    // content's place (Screen::ShowHostState)
    bool needsAccount = false;
    // a SidecarAccountNotice* value: the server ended the account's sign-in, and this computer
    // stays signed in
    std::string accountNotice;
    // this computer is being cleared of a network that the person deleted, and its id
    bool erasing = false;
    std::string deletedNetworkId;
    // the app signs its person out now, without a question; 0 for no
    int64_t signOut = 0;
    // a SidecarSignOutNotice* value for the sign-in page, and the name that goes with it
    std::string signOutNotice;
    std::string signOutName;

    bool operator==(const SignIn& other) const {
      return needsAccount == other.needsAccount && accountNotice == other.accountNotice &&
             erasing == other.erasing && deletedNetworkId == other.deletedNetworkId &&
             signOut == other.signOut && signOutNotice == other.signOutNotice &&
             signOutName == other.signOutName;
    }
  };
  const SignIn& signInSaid() const { return signInSaid_; }
  sigc::signal<void()>& signal_sign_in() { return signInChanged_; }
  bool needsAccountSignIn() const { return signInSaid_.needsAccount; }
  // The person closed the account's notice, or the sign-in page has said the sign-out's.
  void DismissAccountNotice();
  void SignOutNoticeSeen();
  // The sdk's host itself, for a page outside the shell; null where the sdk made none.
  const std::shared_ptr<const urnet::SidecarDesktopHost>& desktop() const;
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
    // Whether this computer has the network's key and its words aren't known to be saved,
    // and the page that saves them.
    std::function<void(std::function<void(bool atRisk)> then)> keyAtRisk;
    std::function<void()> backUpKey;
    // The rows of the person's own pages that come and go, by the sdk's ids: those on the page
    // Account, which reads nothing of a sidecar itself. None while they aren't known.
    std::function<void(const std::vector<std::string>& ids)> accountPageRows;
    // The network has another name now, by a claim or a decision: it is shown everywhere,
    // and the sign-in, which has the name in it, is read again.
    std::function<void(const std::string& name)> nameChanged;
    // The form that changes the name, on the page Account.
    std::function<void()> editName;
    // The Storage page: of a computer that is out of the network, the one that reads and
    // exports what it still keeps.
    std::function<void()> showStorage;
  };
  void SetWindow(Window window) { window_ = std::move(window); }
  const Window& window() const { return window_; }

  // What the compute balance's bars draw (ComputeBar.hpp), for the balance's page, which
  // begins with the same. Null before the window gave it.
  void SetComputeBar(ComputeBarSource* bar) { computeBar_ = bar; }
  ComputeBarSource* computeBar() const { return computeBar_; }

  // The daemon looks again for what keeps a readable sign-in.
  void CheckReadableSignIns();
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
  // A test's stand-in for the sidecar that a read would attach (tests/SidecarPress.hpp).
  void AttachForTests(Attached attached) {
    attached_ = std::move(attached);
    sidecarChanged_.emit();
  }
  // The same for `ur daemon` itself and the sign-out's question, which the sdk's host opens.
  void DaemonForTests(std::function<void(const UseDaemon&)> daemon,
                      std::function<urnet::SidecarSignOutViewController()> signOut) {
    testDaemon_ = std::move(daemon);
    testSignOut_ = std::move(signOut);
  }
#endif

 private:
  struct Reading;
  class Reader;

  void Read();
  void OnRead(Reading reading);
  void Close();
  void Publish(ShellState state);
  // `act` on the open hold on the daemon, on the worker, and not where there is none.
  void Act(std::function<void(const urnet::SidecarDaemon&)> act);

#ifdef UR_DEVELOPER_SHELL
  std::function<void(const UseDaemon&)> testDaemon_;
  std::function<urnet::SidecarSignOutViewController()> testSignOut_;
#endif
  SdkHost& sdk_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::shared_ptr<OrderedWorker> worker_ = std::make_shared<OrderedWorker>();
  Loops loops_;
  std::shared_ptr<Reader> reader_;
  std::optional<uint64_t> signIn_;
  std::optional<bool> guest_;
  AccountSteps accountSteps_;
  SignIn signInSaid_;
  sigc::signal<void()> signInChanged_;
  sigc::signal<void()> guestChanged_;
  ToConfirm toConfirm_;
  sigc::signal<void()> toConfirmChanged_;
  // one read at a time: what is asked meanwhile is one more
  bool reading_ = false;
  bool readAgain_ = false;
  Attached attached_;
  ShellState state_;
  Window window_;
  ComputeBarSource* computeBar_ = nullptr;
  sigc::signal<void()> stateChanged_;
  sigc::signal<void()> sidecarChanged_;
};

}  // namespace urnw::sidecar
