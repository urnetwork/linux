// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Host.hpp"

#include <atomic>
#include <exception>
#include <utility>

#include "ApiKeysPresentation.hpp"
#include "SdkHost.hpp"
#include "Ui.hpp"
#include "sidecar/LimitWords.hpp"
#include "sidecar/storage/StorageLines.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {

// What the sdk's host says now.
struct Host::Reading {
  bool open = false;
  ShellState state;  // all but what the app adds itself
  SignIn signIn;
  Attached attached;
};

// Reads the sdk's host. The worker's alone, where the controllers on its Sidecar run too.
class Host::Reader {
 public:
  explicit Reader(std::shared_ptr<const urnet::SidecarDesktopHost> host) : host_(std::move(host)) {}

  void Follow(std::function<void()> changed) {
    try {
      changes_ = host_->addListener(std::move(changed));
    } catch (const std::exception&) {
    }
  }

  Reading Read() {
    Reading reading;
    try {
      const auto said = host_->getSnapshot();
      if (!said) return reading;
      reading.signIn = {said->needs_account_sign_in, said->account_notice_id,
                        said->erasing,               said->deleted_network_id,
                        said->sign_out_id,           said->sign_out_notice_id,
                        said->sign_out_notice_name};
      if (!said->open) return reading;
      const urnet::SidecarShellViewController shell = Shell();
      const auto shows = shell ? shell.getSnapshot() : std::nullopt;
      // exact as a sign-in ends: the shell's own may be read a moment later
      if (!shows || !shows->open) return reading;
      reading.open = true;
      TakeShell(reading.state, *shows);
      if (shows->bar) {
        for (const auto& line : ValuesOf(shows->bar->lines)) {
          std::string& text = reading.state.bar.text;
          text += (text.empty() ? "" : "\n") + storage::LineText(line);
        }
      }
      reading.state.deviceLimit = LimitText(shows->device_limit);
      reading.state.state = said->state_id;
      reading.state.reason = said->reason_id;
      reading.state.action = said->action_id;
      reading.state.busy = said->busy_id;
      reading.state.actionError = said->action_error_id;
      if (said->daemon) {
        const auto& daemon = *said->daemon;
        reading.state.actionLimit = LimitText(daemon.action_limit);
        reading.state.helpReason = daemon.help_reason_id;
        reading.state.lock = {daemon.key_store, daemon.key_store_wait, daemon.pass_needed,
                              daemon.retry_after_seconds};
        reading.state.inApp = daemon.in_app;
        reading.state.signedOutStorage = daemon.signed_out_storage;
        for (const auto& found : ValuesOf(daemon.readable_sign_ins)) {
          reading.state.readableSignIns.push_back(
              {found.kind_id, found.browser, found.clean_version, found.off});
        }
      }
      TakeSession(said->session_id);
      if (sidecar_) reading.attached = {sidecar_, api_};
    } catch (const std::exception&) {
    }
    return reading;
  }

  // The shell of the server in use, none before one is.
  urnet::SidecarShellViewController Shell() const {
    urnet::SidecarShellViewController shell = host_->getShell();
#ifdef UR_DEVELOPER_SHELL
    // another server's is another one
    if (shell && developer_) shell.setDeveloperShell(true);
#endif
    return shell;
  }

  void SetApi(std::function<urnet::Api()> api) { apiInUse_ = std::move(api); }
  void SetDeveloper(bool on) {
    developer_ = on;
    try {
      if (const auto shell = host_->getShell()) shell.setDeveloperShell(on);
    } catch (const std::exception&) {
    }
  }

  void Close() {
    changes_ = urnet::Sub();
    TakeSession(0);
  }

 private:
  // One object for each session, since a screen's controllers belong to it. The sdk's host closes
  // the Sidecar, never this.
  void TakeSession(int64_t id) {
    if (session_ == id) return;
    session_ = id;
    sidecar_ = nullptr;
    api_ = nullptr;
    if (id == 0) return;
    urnet::Sidecar sidecar = host_->getSidecar(id);
    if (!sidecar) {
      // another one meanwhile, whose change is told
      session_ = 0;
      return;
    }
    sidecar_ = std::make_shared<const urnet::Sidecar>(std::move(sidecar));
    api_ = std::make_shared<const urnet::Api>(apiInUse_());
  }

  const std::shared_ptr<const urnet::SidecarDesktopHost> host_;
  std::function<urnet::Api()> apiInUse_;
  urnet::Sub changes_;
  int64_t session_ = 0;
  std::shared_ptr<const urnet::Sidecar> sidecar_;
  std::shared_ptr<const urnet::Api> api_;
  bool developer_ = false;
};

Host::Host(SdkHost& sdk) : sdk_(sdk) {
  loops_.worker = [worker = worker_](std::function<void()> job) { worker->Post(std::move(job)); };
  loops_.main = [](std::function<void()> job) { PostToMain(std::move(job)); };
  if (!desktop()) return;
  reader_ = std::make_shared<Reader>(desktop());
  loops_.worker([this, reader = reader_, sdk = &sdk_, alive = std::weak_ptr<bool>(alive_)] {
    reader->SetApi([sdk] { return sdk->ApiInUse(); });
    // on any of the sdk's threads: one read for the changes that come before it
    const auto told = std::make_shared<std::atomic<bool>>(false);
    reader->Follow([this, alive, told] {
      if (told->exchange(true)) return;
      PostToMain([this, alive, told] {
        told->store(false);
        if (!alive.expired()) Read();
      });
    });
  });
  // what was there before it was followed
  Read();
}

Host::~Host() {
  // nobody hears of the end
  stateChanged_.clear();
  signInChanged_.clear();
  toConfirmChanged_.clear();
  guestChanged_.clear();
  sidecarChanged_.clear();
  if (reader_) loops_.worker([reader = reader_] { reader->Close(); });
  worker_->Stop();
}

const std::shared_ptr<const urnet::SidecarDesktopHost>& Host::desktop() const {
  return sdk_.desktop();
}

void Host::SetSignIn(std::optional<uint64_t> epoch) {
  if (signIn_ == epoch) return;
  signIn_ = epoch;
  // closed for the one before, so every screen of theirs is gone; what the shell
  // is for this one, the read says
  Close();
  Read();
}

void Host::SetDeveloperRow(bool on) {
  ShellState state = state_;
  state.developer = on;
  Publish(std::move(state));
}

void Host::Retry() {
  if (desktop()) desktop()->retry();
}

void Host::SetForeground(bool on) {
  if (desktop()) desktop()->setForeground(on);
}

void Host::SetGuest(std::optional<bool> guest) {
  if (guest == guest_) return;
  guest_ = guest;
  guestChanged_.emit();
}

void Host::DismissAccountNotice() {
  if (desktop()) desktop()->dismissAccountNotice();
}

void Host::SignOutNoticeSeen() {
  if (desktop()) desktop()->noticeSeen();
}

void Host::Act(std::function<void(const urnet::SidecarDaemon&)> act) {
  loops_.worker([with = daemon(), act = std::move(act)] {
    try {
      with(act);
    } catch (const std::exception&) {
    }
  });
}

void Host::CheckReadableSignIns() {
  Act([](const urnet::SidecarDaemon& daemon) { daemon.retry(); });
}

void Host::Restart() {
  Act([](const urnet::SidecarDaemon& daemon) { daemon.restart(); });
}

void Host::Pair() {
  Act([](const urnet::SidecarDaemon& daemon) { daemon.pair(); });
}

void Host::Unlock(std::string pass) {
  // one copy, whichever way the job is held, and wiped also where nobody takes it
  const std::shared_ptr<std::string> typed(new std::string(std::move(pass)), [](std::string* of) {
    api_keys::Wipe(*of);
    delete of;
  });
  Act([typed](const urnet::SidecarDaemon& daemon) { daemon.unlock(*typed); });
}

std::function<urnet::Api()> Host::api() const {
  return [&sdk = sdk_] { return sdk.ApiInUse(); };
}

std::function<void(const Host::UseDaemon&)> Host::daemon() const {
#ifdef UR_DEVELOPER_SHELL
  if (testDaemon_) return testDaemon_;
#endif
  return [host = desktop()](const UseDaemon& use) {
    if (!host) return;
    if (const urnet::SidecarDaemon daemon = host->getDaemon()) use(daemon);
  };
}

std::function<void(const Host::UseDevice&)> Host::device() const {
  return [&sdk = sdk_](const UseDevice& use) {
    std::unique_lock<std::mutex> held;
    if (const urnet::DeviceRemote* device = sdk.LockedDevice(held)) use(*device);
  };
}

std::function<urnet::SidecarSignOutViewController()> Host::SignOutOpener() const {
#ifdef UR_DEVELOPER_SHELL
  if (testSignOut_) return testSignOut_;
#endif
  return [host = desktop()] {
    return host ? host->openSignOutViewController() : urnet::SidecarSignOutViewController();
  };
}

void Host::Land(const std::string& link, std::function<void(const Landing&)> then) {
  loops_.worker([reader = reader_, link, then = std::move(then),
                 alive = std::weak_ptr<bool>(alive_)] {
    Landing landing;
    try {
      const auto shell = reader ? reader->Shell() : urnet::SidecarShellViewController();
      if (const auto lands = shell ? shell.land(link) : std::nullopt) {
        landing.tab = lands->tab_id;
        if (lands->screen_ids) landing.screens = *lands->screen_ids;
      }
    } catch (const std::exception&) {
    }
    PostToMain([alive, then, landing] {
      if (!alive.expired()) then(landing);
    });
  });
}

#ifdef UR_DEVELOPER_SHELL
void Host::SetDeveloperShell(bool on) {
  if (reader_) loops_.worker([reader = reader_, on] { reader->SetDeveloper(on); });
}

void Host::ShowPreview(ShellState state, bool open) {
  state.open = open;
  state.developer = state_.developer;
  Publish(std::move(state));
}
#endif

void Host::Read() {
  if (!reader_) return;
  if (reading_) {
    readAgain_ = true;
    return;
  }
  reading_ = true;
  loops_.worker([this, reader = reader_, signIn = signIn_, alive = std::weak_ptr<bool>(alive_)] {
    const auto read = std::make_shared<Reading>(reader->Read());
    PostToMain([this, alive, signIn, read] {
      if (alive.expired()) return;
      reading_ = false;
      // one that began before this sign-in says nothing of it
      if (signIn == signIn_) OnRead(std::move(*read));
      if (!alive.expired() && std::exchange(readAgain_, false)) Read();
    });
  });
}

void Host::OnRead(Reading reading) {
  if (!(reading.signIn == signInSaid_)) {
    signInSaid_ = std::move(reading.signIn);
    // the pages that ask for the account's sign-in show it in their own place
    stateChanged_.emit();
    signInChanged_.emit();
  }
  if (!signIn_) return;  // closed already
  if (!reading.open) return Close();
  const bool another = reading.attached.sidecar != attached_.sidecar;
  attached_ = std::move(reading.attached);
  reading.state.open = true;
  reading.state.developer = state_.developer;
  Publish(std::move(reading.state));
  if (another) sidecarChanged_.emit();
}

// Nothing is open. The controllers on the Sidecar close before it does.
void Host::Close() {
  if (attached_.sidecar) {
    attached_ = {};
    sidecarChanged_.emit();
  }
  ShellState state;
  state.developer = state_.developer;
  Publish(std::move(state));
}

void Host::Publish(ShellState state) {
  if (state == state_) return;
  state_ = std::move(state);
  stateChanged_.emit();
}

}  // namespace urnw::sidecar
