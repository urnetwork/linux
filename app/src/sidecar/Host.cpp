// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Host.hpp"

#include <exception>
#include <utility>

#include "SdkHost.hpp"
#include "Ui.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {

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

  void Attach(std::shared_ptr<const urnet::Sidecar> sidecar) {
    sidecar_ = std::move(sidecar);
    GiveSidecar();
  }
  // Before `sidecar` closes; another one may have taken its place.
  void Detach(const std::shared_ptr<urnet::Sidecar>& sidecar) {
    if (sidecar_ != sidecar) return;
    sidecar_.reset();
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
};

// One Sidecar handle and the listener on its state. Opened, read and closed on the
// worker.
class Host::Hold : public Session {
 public:
  Hold(urnet::Sidecar sidecar, urnet::Api api, std::shared_ptr<Shell> shell,
       std::shared_ptr<OrderedWorker> worker)
      : sidecar_(std::make_shared<urnet::Sidecar>(std::move(sidecar))),
        api_(std::make_shared<urnet::Api>(std::move(api))),
        shell_(std::move(shell)),
        worker_(std::move(worker)) {}

  const std::shared_ptr<urnet::Sidecar>& sidecar() const { return sidecar_; }
  const std::shared_ptr<urnet::Api>& api() const { return api_; }

  // Calls `changed` on an sdk thread at each event. On the worker.
  void Watch(std::function<void()> changed) {
    if (ended_) return;
    events_ = sidecar_->addEventListener(
        [changed = std::move(changed)](std::optional<urnet::SidecarEvent>) { changed(); });
    shell_->Attach(sidecar_);
  }

  void Close(std::function<void()> closed) override {
    // after the pages' controllers, whose own closes were posted before this
    const bool posted = worker_->Post([this, closed] {
      ended_ = true;
      events_ = urnet::Sub();
      shell_->Detach(sidecar_);
      try {
        sidecar_->closeWithCallback(
            [closed](std::optional<urnet::SidecarResult>, std::optional<std::string>) { closed(); });
      } catch (const std::exception&) {
        closed();
      }
    });
    if (!posted) closed();
  }

 private:
  const std::shared_ptr<urnet::Sidecar> sidecar_;
  const std::shared_ptr<urnet::Api> api_;
  const std::shared_ptr<Shell> shell_;
  const std::shared_ptr<OrderedWorker> worker_;
  // the worker's
  urnet::Sub events_;
  bool ended_ = false;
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

  Connection::Callbacks callbacks;
  callbacks.open = [this, worker = worker_](
                       uint64_t signIn, std::function<void(std::shared_ptr<Session>)> answer) {
    const bool posted = worker->Post([this, worker, signIn, answer] {
      std::shared_ptr<Session> session;
      try {
        // nothing where no `ur daemon` here is set up for this sign-in
        if (auto sidecar = sdk_.OpenDesktopSidecar(signIn)) {
          session = std::make_shared<Hold>(std::move(sidecar), sdk_.ApiFor(signIn), shell_, worker);
        }
      } catch (const std::exception&) {
      }
      answer(std::move(session));
    });
    if (!posted) answer(nullptr);
  };
  callbacks.post = loops_.main;
  callbacks.onChanged = [this] {
    WatchState();
    sidecarChanged_.emit();
  };
  connection_ = std::make_unique<Connection>(std::move(callbacks));
}

Host::~Host() {
  // nobody hears of the end
  stateChanged_.clear();
  sidecarChanged_.clear();
  // the session's close is posted, then runs as the worker drains
  connection_->SetSignIn(std::nullopt);
  connection_.reset();
  loops_.worker([shell = shell_] { shell->Close(); });
  worker_->Stop();
}

std::shared_ptr<Host::Hold> Host::hold() const {
  return std::static_pointer_cast<Hold>(connection_->session());
}

Attached Host::attached() const {
  const auto session = hold();
  return session ? Attached{session->sidecar(), session->api()} : Attached{};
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

void Host::LookAgain() {
  if (signIn_) ReadShell(/*ask=*/true);
  connection_->LookAgain();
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

void Host::ShowPreview(ShellState state) {
  state.open = true;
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
        state.settingsRows = read.settingsRows;
        state.bar = read.bar;
        SetOpen(std::move(state), open);
      }
      if (std::exchange(readAgain_, false)) ReadShell(std::exchange(askAgain_, false));
    });
  });
}

void Host::SetOpen(ShellState state, bool open) {
  connection_->SetSignIn(open ? signIn_ : std::nullopt);
  if (!open) {
    const bool developer = state.developer;
    state = ShellState{};
    state.developer = developer;
  }
  state.open = open;
  Publish(std::move(state));
  WatchState();
}

void Host::WatchState() {
  const auto session = hold();
  if (!session) {
    ShellState state = state_;
    if (state.open) {
      // why there is none is not the opener's to say yet: "Not set up on this
      // device" holds for every reason it has
      state.state = connection_->opening() ? "starting" : "unenrolled";
      state.reason.clear();
      Publish(std::move(state));
    }
    return;
  }
  if (watched_ == connection_->generation()) return;
  watched_ = connection_->generation();
  loops_.worker([this, session, alive = std::weak_ptr<bool>(alive_)] {
    try {
      session->Watch([this, alive] {
        PostToMain([this, alive] {
          if (!alive.expired()) ReadState();
        });
      });
    } catch (const std::exception&) {
    }
  });
  ReadState();
}

void Host::ReadState() {
  const auto session = hold();
  if (!session) return;
  loops_.worker([this, session, generation = connection_->generation(),
                 alive = std::weak_ptr<bool>(alive_)] {
    std::string state = "unavailable";
    std::string reason;
    try {
      state = session->sidecar()->getState();
      reason = session->sidecar()->getStateReason();
    } catch (const std::exception&) {
    }
    PostToMain([this, alive, generation, state, reason] {
      if (alive.expired() || connection_->generation() != generation) return;
      ShellState next = state_;
      next.state = state;
      next.reason = reason;
      Publish(std::move(next));
    });
  });
}

void Host::Publish(ShellState state) {
  if (state == state_) return;
  state_ = std::move(state);
  stateChanged_.emit();
}

}  // namespace urnw::sidecar
