// Signing in through a Team's own identity provider, beside the person's own ways. The sdk
// has the logic (team_login_view_controller.go); this holds the app's one sign-in of that
// kind, whichever page shows it.
//
// The Team chooses the provider's page, so it opens in the person's browser and never in a
// view of this app. It comes back on urnetwork://oauth/sso, maybe to an app that was
// started anew: what redeems it is kept until then, in the app's private folder alone.
//
// The provider's account belongs to nobody the first time. The person then signs in their
// own way once more, or makes an account, and LinkFirst links the two before the app signs
// in. Only a sign-in that was made on these pages comes there (SdkHost::RegisterOwnSignIn):
// never an auth code's, a link's or a switch of networks.
//
// Main loop only. No GTK and no sdk, for tests/TeamSignInTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace urnw::team_sign_in {

// The sdk's TeamLogin* (TeamSignInHost.cpp has the compiler compare them).
inline constexpr std::string_view kOffered = "offered";
inline constexpr std::string_view kOpening = "opening";
inline constexpr std::string_view kBrowser = "browser";
inline constexpr std::string_view kFinishing = "finishing";
inline constexpr std::string_view kLink = "link";
inline constexpr std::string_view kLinking = "linking";
inline constexpr std::string_view kPending = "pending";
inline constexpr std::string_view kDone = "done";
inline constexpr std::string_view kFailed = "failed";
// ...and its TeamSsoRequiredErrorCode: the Team takes its provider's sign-in alone
inline constexpr std::string_view kRequired = "team_sso_required";

inline bool Required(const std::string& code) { return code == kRequired; }
inline bool Required(const std::optional<std::string>& code) { return code && Required(*code); }

// The server's own time for a sign-in, and for a link.
inline constexpr int64_t kKeptMillis = 10 * 60 * 1000;

// What the pages draw. No credential is in it.
struct Shown {
  std::string stateId;
  std::string url;
  int64_t openId = 0;  // the browser is opened once for each
  std::string networkName;
  std::string errorId;

  bool operator==(const Shown& other) const {
    return std::tie(stateId, url, openId, networkName, errorId) ==
           std::tie(other.stateId, other.url, other.openId, other.networkName, other.errorId);
  }
};

struct Text {
  const char* key;
  const char* english;
};

// Why it didn't work, none where there is nothing to say.
inline std::optional<Text> ErrorText(std::string_view id) {
  if (id.empty() || id == "cancelled") return std::nullopt;
  if (id == "provider_unavailable" || id == "unreachable")
    return Text{"team_sso_unavailable", "Your Team’s sign-in doesn’t answer. Try again later."};
  if (id == "not_verified")
    return Text{"team_sso_error_not_verified",
                "Your Team’s sign-in couldn’t be checked. Try again. If it happens again, tell an "
                "admin of your Team."};
  if (id == "provider_gone")
    return Text{"team_sso_error_provider_gone",
                "Your Team no longer uses this sign-in. Sign in another way."};
  if (id == "expired")
    return Text{"team_sso_error_expired", "This sign-in is no longer valid. Try again."};
  if (id == "own_sign_in")
    return Text{"team_sso_error_own_sign_in", "Sign in to your URnetwork account again."};
  if (id == "other_account")
    return Text{"team_sso_error_other_account",
                "Your work account belongs to another URnetwork account. Sign in to that one, or "
                "ask an admin of your Team."};
  if (id == "other_address")
    return Text{"team_sso_error_other_address",
                "Choose your work account at the provider. This one has another address."};
  if (id == "no_access")
    return Text{"team_sso_error_no_access", "You’re not in this Team. Ask an admin of the Team."};
  if (id == "busy")
    return Text{"team_sso_error_busy", "Too many tries. Wait a few minutes, then try again."};
  if (id == "session_limit_reached")
    return Text{"sessions_limit_reached_sign_in",
                "Too many active sessions. On a device that's signed in to this account, go to "
                "Account > Sessions and sign out sessions you no longer use, then try again."};
  return Text{"there_was_an_error_logging_in", "There was an error logging in"};
}

// The sdk's controller, apart so that a test needs no library.
class Calls {
 public:
  virtual ~Calls() = default;  // closes it
  virtual Shown Read() const = 0;
  // `changed` comes after a change, on any thread.
  virtual void Listen(std::function<void()> changed) = 0;
  virtual void Look(const std::string& email) = 0;
  virtual void Open() = 0;
  virtual void Return(const std::string& url) = 0;
  virtual void Cancel() = 0;
  virtual void Link(const std::string& byJwt) = 0;
  virtual std::string TakeByJwt() = 0;
  virtual std::string Encode() const = 0;
  virtual void Restore(const std::string& encoded) = 0;
};

// What an app that ends would lose. It redeems the sign-in, so it is for one server, and
// kept no longer than the server keeps the attempt.
struct Kept {
  std::string server;
  std::string encoded;
  int64_t savedAtMillis = 0;
};

class Store {
 public:
  virtual ~Store() = default;
  virtual std::optional<Kept> Load() const = 0;
  virtual void Save(const Kept& kept) = 0;
  virtual void Clear() = 0;
};

// The server the app signs in to: `key` is its own while it is in use, `name` tells it after
// a new start.
struct Server {
  uint64_t key = 0;
  std::string name;
  std::function<std::unique_ptr<Calls>()> open;
};

class TeamSignIn {
 public:
  using Post = std::function<void(std::function<void()>)>;

  TeamSignIn(std::function<std::optional<Server>()> server, std::unique_ptr<Store> store, Post post,
             std::function<int64_t()> nowMillis)
      : server_(std::move(server)),
        store_(std::move(store)),
        post_(std::move(post)),
        nowMillis_(std::move(nowMillis)) {}
  ~TeamSignIn() {
    *alive_ = false;
    calls_.reset();
  }

  std::function<void()> onChange;

  // None while no Team's sign-in was looked for.
  const std::optional<Shown>& shown() const { return shown_; }

  // The person went on with the address they sign in with.
  void Look(const std::string& email) {
    // no address, and none looked for before: nothing to open
    if (!calls_ && email.find('@') == std::string::npos) return;
    if (Calls* calls = Held()) calls->Look(email);
  }
  // The sign-in pages are there again: one that waited for its return as the app ended goes on.
  void Resume() {
    if (!calls_ && store_->Load()) Held();
  }
  // The button, or another try.
  void Open() {
    if (Calls* calls = Held()) calls->Open();
  }
  // The app was opened with a return. The sdk takes it for the attempt that waits for it alone,
  // so where none does there is nothing to open.
  void Returned(const std::string& url) {
    Resume();
    if (calls_) calls_->Return(url);
  }
  void Cancel() {
    if (calls_) calls_->Cancel();
  }

  // The page to open in the browser now, once for each time it is asked for; "" for none.
  std::string TakeUrl() {
    if (!shown_ || shown_->stateId != kBrowser || shown_->url.empty() || shown_->openId <= openedId_)
      return {};
    openedId_ = shown_->openId;
    return shown_->url;
  }
  // The Team's credential, once; "" where there is none to sign in with.
  std::string TakeByJwt() {
    if (!shown_ || shown_->stateId != kDone || linking_ || !calls_) return {};
    return calls_->TakeByJwt();
  }

  // The person signed in on these pages with `byJwt`, to the server `key`. Where a Team's
  // provider waits for their account it is linked to it first, and `then` gets the Team's
  // credential where the Team lets them in at once. In every other case it gets "", and the
  // sign-in goes on as the person's own.
  void LinkFirst(uint64_t key, const std::string& byJwt,
                 std::function<void(const std::string& teamByJwt)> then) {
    if (!calls_ || key_ != key || byJwt.empty() || linking_ || !shown_ ||
        shown_->stateId != kLink) {
      then({});
      return;
    }
    linking_ = std::move(then);
    calls_->Link(byJwt);
  }

  // Told over the sign-in page until CloseNotice: the Team lets them in later, or their account
  // wasn't linked.
  bool HasNotice() const {
    return shown_ && (shown_->stateId == kPending || (shown_->stateId == kFailed && linking_));
  }
  void CloseNotice() {
    // before the person's own sign-in goes on, which ends all of this
    if (calls_) calls_->Cancel();
    GoOn({});
  }

  // Somebody is signed in, or the Team's sign-in could not be used: nothing of it is left.
  void Close() {
    End();
    store_->Clear();
  }

 private:
  Calls* Held() {
    const std::optional<Server> server = server_();
    if (!server) return nullptr;
    if (calls_ && key_ == server->key) return calls_.get();
    // another server's, whose sign-in this one can't take
    if (calls_) Close();
    calls_ = server->open();
    if (!calls_) return nullptr;
    key_ = server->key;
    openedId_ = 0;
    const uint64_t opening = ++opening_;
    calls_->Listen([this, alive = alive_, opening, name = server->name, post = post_] {
      post([this, alive, opening, name] {
        if (*alive && calls_ && opening_ == opening) Changed(name);
      });
    });
    if (const std::optional<Kept> kept = store_->Load()) {
      const int64_t age = nowMillis_() - kept->savedAtMillis;
      if (kept->server == server->name && 0 <= age && age <= kKeptMillis) {
        keptSinceMillis_ = kept->savedAtMillis;
        calls_->Restore(kept->encoded);
      } else {
        store_->Clear();
      }
    }
    return calls_.get();
  }

  void Changed(const std::string& serverName) {
    const Shown now = calls_->Read();
    if (shown_ && *shown_ == now) return;
    const std::string encoded = calls_->Encode();
    if (encoded.empty()) {
      store_->Clear();
    } else {
      // one that was restored is as old as it was
      if (shown_ || keptSinceMillis_ == 0) keptSinceMillis_ = nowMillis_();
      store_->Save({serverName, encoded, keptSinceMillis_});
    }
    shown_ = now;
    if (linking_) {
      if (now.stateId == kDone) {
        GoOn(calls_->TakeByJwt());
      } else if (now.stateId != kLink && now.stateId != kLinking && now.stateId != kPending &&
                 now.stateId != kFailed) {
        // on its way; the last two are told first (CloseNotice)
        GoOn({});
      }
    }
    if (onChange) onChange();
  }

  void GoOn(const std::string& teamByJwt) {
    if (auto own = std::exchange(linking_, nullptr)) own(teamByJwt);
  }

  void End() {
    calls_.reset();
    key_ = 0;
    keptSinceMillis_ = 0;
    ++opening_;
    const bool changed = shown_.has_value();
    shown_.reset();
    GoOn({});
    if (changed && onChange) onChange();
  }

  const std::function<std::optional<Server>()> server_;
  const std::unique_ptr<Store> store_;
  const Post post_;
  const std::function<int64_t()> nowMillis_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  std::unique_ptr<Calls> calls_;
  uint64_t key_ = 0;
  uint64_t opening_ = 0;
  std::optional<Shown> shown_;
  int64_t openedId_ = 0;
  int64_t keptSinceMillis_ = 0;
  // the person's own sign-in, which goes on once its account is linked or isn't
  std::function<void(const std::string& teamByJwt)> linking_;
};

}  // namespace urnw::team_sign_in
