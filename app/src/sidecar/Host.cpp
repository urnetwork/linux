// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Host.hpp"

#include <atomic>
#include <exception>
#include <utility>

#include "ApiKeysPresentation.hpp"
#include "ClientEvents.hpp"
#include "ExternalLaunch.hpp"
#include "SdkHost.hpp"
#include "Ui.hpp"
#include "sidecar/EraseRules.hpp"
#include "sidecar/LimitWords.hpp"
#include "sidecar/StateWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
namespace {

// The page of a sign-in that ur runs, on one of the sdk's threads. Without it no service, cloud
// or plan can be connected. The sdk's plain call: a sign-in that is under way can outlive the
// Sidecar, and with it a callback that is kept there.
void OpenSignInPagesOf(const urnet::Sidecar& sidecar) {
  urnet_sidecar_set_page_opener(
      sidecar.handle(),
      +[](void*, const char* url) { return url != nullptr && ext_launch::OpenSignInPage(url); },
      nullptr);
}

}  // namespace

// The sdk's shell controller over the Api in use, and the sidecar it reads for its
// badges and bar. The worker's alone.
class Host::Shell {
 public:
  Shell(std::function<urnet::Api()> api, std::function<void()> changed)
      : api_(std::move(api)), changed_(std::move(changed)) {}

  // Whether the shell is open now, with the rest of it in `state`. `ask` asks the
  // server again, whose answer is a change.
  bool Read(bool ask, ShellState& state) {
    try {
      if (!Ready()) return false;
      if (ask) controller_.refreshAvailability();
      // exact as a sign-in ends or is replaced; the snapshot read after it is of
      // the same one
      if (!controller_.isOpen()) return false;
      const auto snapshot = controller_.getSnapshot();
      if (!snapshot || !snapshot->open) return false;
      TakeShell(state, *snapshot);
      state.deviceLimit = LimitText(snapshot->device_limit);
      return true;
    } catch (const std::exception&) {
      return false;
    }
  }

  Landing Land(const std::string& link) {
    Landing landing;
    try {
      if (!Ready()) return landing;
      if (const auto lands = controller_.land(link)) {
        landing.tab = lands->tab_id;
        if (lands->screen_ids) landing.screens = *lands->screen_ids;
      }
    } catch (const std::exception&) {
    }
    return landing;
  }

  void SetDeveloper(bool on) {
    developer_ = on;
    try {
      if (controller_) controller_.setDeveloperShell(on);
    } catch (const std::exception&) {
    }
  }

  // Hidden, the sdk asks nobody what moves the icons.
  void SetShown(bool shown) {
    shown_ = shown;
    try {
      if (controller_) controller_.setForeground(shown);
    } catch (const std::exception&) {
    }
  }

  void Attach(std::shared_ptr<const urnet::Sidecar> sidecar) {
    sidecar_ = std::move(sidecar);
    GiveSidecar();
  }

  void Close() {
    changes_ = urnet::Sub();
    try {
      if (controller_) controller_.close();
    } catch (const std::exception&) {
    }
    controller_ = urnet::SidecarShellViewController();
  }

 private:
  // The controller belongs to one Api: another server has another.
  bool Ready() {
    const urnet::Api api = api_();
    if (!api) return false;
    if (controller_ && controller_.readsApi(api)) return true;
    Close();
    controller_ = api.openSidecarShellViewController();
    if (!controller_) return false;
    changes_ = controller_.addListener(changed_);
#ifdef UR_DEVELOPER_SHELL
    controller_.setBuild(/*developer_switch_allowed=*/true, /*test_channel=*/false);
#else
    controller_.setBuild(false, false);
#endif
    controller_.setDeveloperShell(developer_);
    controller_.setForeground(shown_);
    controller_.start();
    GiveSidecar();
    return true;
  }

  void GiveSidecar() {
    const urnet::Sidecar none;
    try {
      if (controller_) controller_.attachSidecar(sidecar_ ? *sidecar_ : none);
    } catch (const std::exception&) {
    }
  }

  const std::function<urnet::Api()> api_;
  const std::function<void()> changed_;
  urnet::SidecarShellViewController controller_;
  urnet::Sub changes_;
  std::shared_ptr<const urnet::Sidecar> sidecar_;
  bool developer_ = false;
  bool shown_ = false;
};

// What the daemon and its sidecar say now.
struct Host::Reading {
  Attached attached;
  std::string state = "unavailable";
  std::string reason;
  std::string action;
  std::string busy;
  std::string actionError;
  std::string actionLimit;
  std::string helpReason;
  KeyLock lock;
  bool inApp = false;
};

// One sign-in's hold on the daemon, this app's own or the person's `ur daemon`. The
// main loop keeps it and drops it; all it does runs on the worker, where the
// controllers on its sidecar run too.
class Host::Daemon : public std::enable_shared_from_this<Daemon> {
 public:
  Daemon(std::shared_ptr<OrderedWorker> worker, std::shared_ptr<Shell> shell)
      : worker_(std::move(worker)), shell_(std::move(shell)) {}

  // `onRead` hears each reading, on the worker.
  void Open(SdkHost& sdk, uint64_t signIn, std::function<void(Reading)> onRead) {
    onRead_ = std::move(onRead);
    worker_->Post([self = shared_from_this(), &sdk, signIn] {
      try {
        self->api_ = std::make_shared<const urnet::Api>(sdk.ApiFor(signIn));
        self->daemon_ = sdk.OpenSidecarDaemon(signIn);
        if (self->daemon_) self->daemonEvents_ = self->daemon_.addListener(self->Changed());
      } catch (const std::exception&) {
      }
      self->Read();
    });
  }

  // Posted after the controllers' own closes.
  void Close() {
    worker_->Post([self = shared_from_this()] {
      self->sidecarEvents_ = urnet::Sub();
      self->daemonEvents_ = urnet::Sub();
      self->SetSidecar(nullptr);
      self->api_ = nullptr;
      const urnet::SidecarDaemon daemon = std::move(self->daemon_);
      try {
        if (daemon) daemon.close();
      } catch (const std::exception&) {
      }
    });
  }

  // The same at once, for what runs on the worker already.
  void Use(const UseDaemon& use) const {
    if (daemon_) use(daemon_);
  }

  // `act` on the open daemon, and not where there is none.
  void Act(std::function<void(const urnet::SidecarDaemon&)> act) {
    worker_->Post([self = shared_from_this(), act = std::move(act)] {
      try {
        if (self->daemon_) act(self->daemon_);
      } catch (const std::exception&) {
      }
    });
  }

  // On the worker, after Open.
  urnet::SidecarSignOutViewController OpenSignOut() const {
    return daemon_ ? daemon_.openSignOutViewController() : urnet::SidecarSignOutViewController();
  }

 private:
  // For the sdk's listeners, on any of its threads: one read for the changes that
  // come before it.
  std::function<void()> Changed() {
    return [weak = weak_from_this()] {
      const auto self = weak.lock();
      if (!self || self->reading_.exchange(true)) return;
      self->worker_->Post([self] { self->Read(); });
    };
  }

  void Read() {
    reading_ = false;
    Reading reading;
    try {
      if (daemon_) ReadDaemon(reading);
    } catch (const std::exception&) {
      reading = Reading{};
    }
    onRead_(std::move(reading));
  }

  void ReadDaemon(Reading& reading) {
    const auto snapshot = daemon_.getSnapshot();
    if (!snapshot) return;
    reading.state = snapshot->state;
    reading.reason = snapshot->reason;
    reading.action = snapshot->action;
    reading.busy = snapshot->busy;
    reading.actionError = snapshot->action_error;
    reading.actionLimit = LimitText(snapshot->action_limit);
    reading.helpReason = snapshot->help_reason_id;
    reading.lock = {snapshot->key_store, snapshot->key_store_wait, snapshot->pass_needed,
                    snapshot->retry_after_seconds};
    reading.inApp = snapshot->in_app;
    urnet::Sidecar sidecar = daemon_.getSidecar();
    if (!sidecar) {
      sidecarEvents_ = urnet::Sub();
      SetSidecar(nullptr);
      return;
    }
    if (!sidecar_ || generation_ != snapshot->generation) {
      generation_ = snapshot->generation;
      // before any page asks whether a sign-in can begin
      OpenSignInPagesOf(sidecar);
      SetSidecar(std::make_shared<const urnet::Sidecar>(std::move(sidecar)));
      sidecarEvents_ = sidecar_->addEventListener(
          [changed = Changed()](std::optional<urnet::SidecarEvent>) { changed(); });
    }
    reading.attached = {sidecar_, api_};
    if (IsUrLost(snapshot->state, snapshot->reason, snapshot->busy)) {
      reading.state = "unavailable";
      return;
    }
    if (IsKeysLocked(snapshot->reason, snapshot->action)) {
      // the sidecar itself says offline, and the pages keep what they hold
      reading.state = "unavailable";
      return;
    }
    // attached, how the sidecar itself stands is what there is to say
    Standing standing =
        StandingOf(sidecar_->getState(), sidecar_->getStateReason(), snapshot->network_start,
                   snapshot->waiting, snapshot->waiting_by);
    reading.state = std::move(standing.state);
    reading.reason = std::move(standing.reason);
  }

  // The shell reads its badges and its bar from the same one.
  void SetSidecar(std::shared_ptr<const urnet::Sidecar> sidecar) {
    if (sidecar_ == sidecar) return;
    sidecar_ = std::move(sidecar);
    shell_->Attach(sidecar_);
  }

  const std::shared_ptr<OrderedWorker> worker_;
  const std::shared_ptr<Shell> shell_;
  std::function<void(Reading)> onRead_;
  std::atomic<bool> reading_{false};
  // the worker's
  std::shared_ptr<const urnet::Api> api_;
  urnet::SidecarDaemon daemon_;
  urnet::Sub daemonEvents_;
  std::shared_ptr<const urnet::Sidecar> sidecar_;
  urnet::Sub sidecarEvents_;
  int64_t generation_ = 0;
};

Host::Host(SdkHost& sdk) : sdk_(sdk) {
  loops_.worker = [worker = worker_](std::function<void()> job) { worker->Post(std::move(job)); };
  loops_.main = [](std::function<void()> job) { PostToMain(std::move(job)); };

  shell_ = std::make_shared<Shell>([this] { return sdk_.ApiInUse(); },
                                   [this, alive = std::weak_ptr<bool>(alive_)] {
                                     PostToMain([this, alive] {
                                       if (!alive.expired()) ReadShell(/*ask=*/false);
                                     });
                                   });
}

Host::~Host() {
  // nobody hears of the end
  stateChanged_.clear();
  accountChanged_.clear();
  toConfirmChanged_.clear();
  sidecarChanged_.clear();
  CloseDaemon();
  loops_.worker([shell = shell_] { shell->Close(); });
  worker_->Stop();
}

void Host::SetSignIn(std::optional<uint64_t> epoch) {
  if (signIn_ == epoch) return;
  signIn_ = epoch;
  // closed for the one before, so every screen of theirs is gone; what the shell
  // is for this one, the read says
  SetOpen(state_, false);
  ReadShell(/*ask=*/true);
}

void Host::SetDeveloperRow(bool on) {
  ShellState state = state_;
  state.developer = on;
  Publish(std::move(state));
}

void Host::Retry() {
  if (signIn_) ReadShell(/*ask=*/true);
  if (daemon_) daemon_->Act([](const urnet::SidecarDaemon& daemon) { daemon.retry(); });
}

void Host::Restart() {
  if (daemon_) daemon_->Act([](const urnet::SidecarDaemon& daemon) { daemon.restart(); });
}

void Host::Pair() {
  if (daemon_) daemon_->Act([](const urnet::SidecarDaemon& daemon) { daemon.pair(); });
}

void Host::Unlock(std::string pass) {
  if (!daemon_) return api_keys::Wipe(pass);
  // one copy, whichever way the job is held
  const auto typed = std::make_shared<std::string>(std::move(pass));
  daemon_->Act([typed](const urnet::SidecarDaemon& daemon) {
    try {
      daemon.unlock(*typed);
    } catch (const std::exception&) {
    }
    api_keys::Wipe(*typed);
  });
}

std::function<urnet::Api()> Host::api() const {
  return [&sdk = sdk_] { return sdk.ApiInUse(); };
}

std::function<void(const Host::UseDaemon&)> Host::daemon() const {
  return [held = std::weak_ptr<Daemon>(daemon_)](const UseDaemon& use) {
    if (const auto daemon = held.lock()) daemon->Use(use);
  };
}

std::function<void(const Host::UseDevice&)> Host::device() const {
  return [&sdk = sdk_](const UseDevice& use) {
    std::unique_lock<std::mutex> held;
    if (const urnet::DeviceRemote* device = sdk.LockedDevice(held)) use(*device);
  };
}

std::function<std::optional<Host::Member>()> Host::member() const {
  return [&sdk = sdk_]() -> std::optional<Member> {
    const auto claims = sdk.ParseByJwt();
    if (!claims || !claims->NetworkId) return std::nullopt;
    const auto& member = claims->MemberId ? claims->MemberId : claims->UserId;
    if (!member) return std::nullopt;
    return Member{*claims->NetworkId, *member};
  };
}

std::function<urnet::SidecarSignOutViewController()> Host::SignOutOpener() const {
  return [daemon = daemon_] {
    return daemon ? daemon->OpenSignOut() : urnet::SidecarSignOutViewController();
  };
}

void Host::SetShown(bool shown) {
  loops_.worker([shell = shell_, shown] { shell->SetShown(shown); });
}

void Host::SetAccount(Account account) {
  if (account == account_) return;
  account_ = std::move(account);
  accountChanged_.emit();
}

void Host::DeviceChanged() {
  if (!attached_.sidecar) return;
  loops_.worker([&sdk = sdk_, sidecar = attached_.sidecar] {
    try {
      sdk.GiveDeviceToSidecar(*sidecar);
    } catch (const std::exception&) {
    }
  });
}

void Host::Land(const std::string& link, std::function<void(const Landing&)> then) {
  loops_.worker([shell = shell_, link, then = std::move(then),
                 alive = std::weak_ptr<bool>(alive_)] {
    const Landing landing = shell->Land(link);
    PostToMain([alive, then, landing] {
      if (!alive.expired()) then(landing);
    });
  });
}

#ifdef UR_DEVELOPER_SHELL
void Host::SetDeveloperShell(bool on) {
  loops_.worker([shell = shell_, on] { shell->SetDeveloper(on); });
  ReadShell(/*ask=*/false);
}

void Host::ShowPreview(ShellState state, bool open) {
  state.open = open;
  state.developer = state_.developer;
  Publish(std::move(state));
}
#endif

void Host::ReadShell(bool ask) {
  if (reading_) {
    readAgain_ = true;
    askAgain_ = askAgain_ || ask;
    return;
  }
  reading_ = true;
  loops_.worker([this, shell = shell_, ask, signIn = signIn_,
                 alive = std::weak_ptr<bool>(alive_)] {
    ShellState read;
    const bool open = shell->Read(ask, read);
    PostToMain([this, alive, signIn, open, read] {
      if (alive.expired()) return;
      reading_ = false;
      if (signIn_ && signIn == signIn_) {
        ShellState state = state_;
        state.badges = read.badges;
        state.working = read.working;
        state.needing = read.needing;
        state.settingsRows = read.settingsRows;
        state.bar = read.bar;
        state.updateRequired = read.updateRequired;
        state.opensStorageJoin = read.opensStorageJoin;
        state.deviceLimit = read.deviceLimit;
        SetOpen(std::move(state), open);
      }
      if (std::exchange(readAgain_, false)) ReadShell(std::exchange(askAgain_, false));
    });
  });
}

void Host::EraseDeletedNetwork(const std::string& networkId,
                               std::function<void(const std::string& code)> then) {
  const auto answer = [main = loops_.main, alive = std::weak_ptr<bool>(alive_),
                       then = std::move(then)](std::string code) {
    main([alive, then, code = std::move(code)] {
      if (!alive.expired()) then(code);
    });
  };
  const Erase erase = EraseOf(attached_.sidecar != nullptr, state_.open, state_.reason);
  if (erase != Erase::Ask) {
    answer(erase == Erase::Nothing ? "" : kEraseUnreachable);
    return;
  }
  loops_.worker([attached = attached_, networkId, answer] {
    try {
      attached.sidecar->eraseDeletedNetwork(
          *attached.api, networkId,
          [answer](std::optional<urnet::SidecarResult> result, std::optional<std::string>) {
            if (result && result->ok) {
              answer("");
            } else {
              const std::string code = result ? result->code.value_or("") : "";
              answer(code.empty() ? "failed" : code);
            }
          });
    } catch (const std::exception&) {
      answer("failed");
    }
  });
}

void Host::SetOpen(ShellState state, bool open) {
  if (!open) {
    const bool developer = state.developer;
    state = ShellState{};
    state.developer = developer;
    CloseDaemon();
  } else if (!daemon_) {
    state.state = "starting";
    OpenDaemon();
  }
  state.open = open;
  Publish(std::move(state));
}

void Host::OpenDaemon() {
  daemon_ = std::make_shared<Daemon>(worker_, shell_);
  daemon_->Open(sdk_, *signIn_,
                [this, alive = std::weak_ptr<bool>(alive_),
                 from = std::weak_ptr<Daemon>(daemon_)](Reading reading) {
                  PostToMain([this, alive, from, reading = std::move(reading)]() mutable {
                    // an earlier sign-in's daemon says nothing of this one's
                    if (alive.expired() || !daemon_ || from.lock() != daemon_) return;
                    OnRead(std::move(reading));
                  });
                });
}

void Host::CloseDaemon() {
  if (attached_.sidecar) {
    // the controllers on it close before it does
    attached_ = {};
    sidecarChanged_.emit();
  }
  if (daemon_) daemon_->Close();
  daemon_ = nullptr;
}

void Host::OnRead(Reading reading) {
  const bool another = reading.attached.sidecar != attached_.sidecar;
  attached_ = std::move(reading.attached);
  ShellState state = state_;
  state.state = std::move(reading.state);
  state.reason = std::move(reading.reason);
  state.action = std::move(reading.action);
  state.busy = std::move(reading.busy);
  state.actionError = std::move(reading.actionError);
  state.actionLimit = std::move(reading.actionLimit);
  state.helpReason = std::move(reading.helpReason);
  state.lock = std::move(reading.lock);
  state.inApp = reading.inApp;
  Publish(std::move(state));
  if (!another) return;
  if (attached_.sidecar) {
    // the notices come in the person's language; before any controller asks for one
    loops_.worker([sidecar = attached_.sidecar, locale = ClientEventLocale()] {
      try {
        sidecar->setDisclosureLocale(locale);
      } catch (const std::exception&) {
      }
    });
  }
  sidecarChanged_.emit();
  DeviceChanged();
}

void Host::Publish(ShellState state) {
  if (state == state_) return;
  state_ = std::move(state);
  stateChanged_.emit();
}

}  // namespace urnw::sidecar
