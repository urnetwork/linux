// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Host.hpp"

#include <exception>
#include <utility>

#include "SdkHost.hpp"
#include "Ui.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {

// One Sidecar handle and the listener on its state. Opened, read and closed on the
// worker.
class Host::Hold : public Session {
 public:
  Hold(urnet::Sidecar sidecar, urnet::Api api, std::shared_ptr<OrderedWorker> worker)
      : sidecar_(std::make_shared<urnet::Sidecar>(std::move(sidecar))),
        api_(std::make_shared<urnet::Api>(std::move(api))),
        worker_(std::move(worker)) {}

  const std::shared_ptr<urnet::Sidecar>& sidecar() const { return sidecar_; }
  const std::shared_ptr<urnet::Api>& api() const { return api_; }

  // Calls `changed` on an sdk thread at each event. On the worker.
  void Watch(std::function<void()> changed) {
    if (ended_) return;
    events_ = sidecar_->addEventListener(
        [changed = std::move(changed)](std::optional<urnet::SidecarEvent>) { changed(); });
  }

  void Close(std::function<void()> closed) override {
    // after the pages' controllers, whose own closes were posted before this
    const bool posted = worker_->Post([this, closed] {
      ended_ = true;
      events_ = urnet::Sub();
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
  const std::shared_ptr<OrderedWorker> worker_;
  // the worker's
  urnet::Sub events_;
  bool ended_ = false;
};

Host::Host(SdkHost& sdk) : sdk_(sdk) {
  loops_.worker = [worker = worker_](std::function<void()> job) { worker->Post(std::move(job)); };
  loops_.main = [](std::function<void()> job) { PostToMain(std::move(job)); };

  Connection::Callbacks callbacks;
  callbacks.open = [this, worker = worker_](
                       uint64_t signIn, std::function<void(std::shared_ptr<Session>)> answer) {
    const bool posted = worker->Post([this, worker, signIn, answer] {
      std::shared_ptr<Session> session;
      try {
        // nothing where no `ur daemon` here is set up for this sign-in
        if (auto sidecar = sdk_.OpenDesktopSidecar(signIn)) {
          session = std::make_shared<Hold>(std::move(sidecar), sdk_.ApiFor(signIn), worker);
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
  signIn_ = std::nullopt;
  available_ = std::nullopt;
  asking_ = false;
  // closed for the one before, so every screen of theirs is gone
  ApplyGate();
  signIn_ = epoch;
  ApplyGate();
  AskAvailability();
}

void Host::SetDeveloperRow(bool on) {
  ShellState state = state_;
  state.developer = on;
  Publish(std::move(state));
}

void Host::LookAgain() {
  AskAvailability();
  connection_->LookAgain();
}

#ifdef UR_DEVELOPER_SHELL
void Host::SetDeveloperShell(bool on) {
  if (developerShell_ == on) return;
  developerShell_ = on;
  ApplyGate();
}

void Host::ShowPreview(ShellState state) {
  state.open = true;
  state.developer = state_.developer;
  Publish(std::move(state));
}
#endif

void Host::AskAvailability() {
  if (!signIn_ || asking_ || available_) return;
  asking_ = true;
  sdk_.GetSidecarAvailability(*signIn_, [this, asked = *signIn_,
                                         alive = std::weak_ptr<bool>(alive_)](
                                            std::optional<bool> available) {
    PostToMain([this, asked, alive, available] {
      if (alive.expired() || signIn_ != asked) return;
      asking_ = false;
      available_ = available;
      ApplyGate();
    });
  });
}

void Host::ApplyGate() {
  const bool open = signIn_ && (available_.value_or(false) || developerShell_);
  connection_->SetSignIn(open ? signIn_ : std::nullopt);
  ShellState state = state_;
  if (!open) {
    state = ShellState{};
    state.developer = state_.developer;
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
      state.state = connection_->opening() ? "starting" : signIn_ ? "unenrolled" : "not_signed_in";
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
