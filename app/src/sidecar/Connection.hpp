// The app's hold on the person's sidecar: one session per sign-in, open while a
// sign-in may use it and closed with it. On a desktop the sidecar runs in
// `ur daemon`; a session is this app's attachment to it, and a daemon that is
// not there gives none. It is looked for again when the window comes to the
// front (LookAgain), never in a loop.
//
// One thing at a time: nothing opens while an earlier open is unanswered or an
// earlier session is still closing, and one that opens after its sign-in left is
// closed at once, unseen. Each open and close moves the generation, so what was
// asked of an earlier session is known for stale.
//
// Native parts only: why there is no session, whether this computer may be set
// up, and what each state allows come from the sdk.
//
// Confined to the main loop. Open and Close answer on any thread; the answers
// come back through `post`, and none runs after the connection is destroyed.
// No clock and no thread of its own. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace urnw::sidecar {

// One attached sidecar. Its calls return at once.
class Session {
 public:
  virtual ~Session() = default;
  virtual void CheckClock() = 0;
  // ends it, keeping the sidecar's state, then calls `closed` once, on any thread
  virtual void Close(std::function<void()> closed) = 0;
};

class Connection {
 public:
  // The sign-in a session belongs to: SdkHost's auth epoch, which every sign-in
  // and sign-out moves.
  using SignIn = uint64_t;

  struct Callbacks {
    // attaches for the sign-in and answers once, null where there is none
    std::function<void(SignIn, std::function<void(std::shared_ptr<Session>)>)> open;
    // runs the block on the main loop, after what runs there now
    std::function<void(std::function<void()>)> post;
    // the session, or null, as it or `opening` changes
    std::function<void()> onChanged;
  };

  explicit Connection(Callbacks callbacks) : callbacks_(std::move(callbacks)) {}

  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;

  const std::shared_ptr<Session>& session() const { return session_; }
  // the first look for this sign-in's sidecar has not answered yet
  bool opening() const { return signIn_ && !session_ && !looked_; }
  uint64_t generation() const { return generation_; }

  // The sign-in that may use the sidecar, or nullopt for none.
  void SetSignIn(std::optional<SignIn> signIn) {
    if (signIn_ == signIn) return;
    ++generation_;
    signIn_ = signIn;
    looked_ = false;
    std::shared_ptr<Session> closing = std::move(session_);
    session_.reset();
    if (closing) CloseSettling(std::move(closing));
    OpenWhenSettled();
    Changed();
  }

  // Looks for a sidecar that was not there. With a session it does nothing: the
  // session follows its own daemon.
  void LookAgain() {
    if (looked_ && MayOpen()) Open();
  }

  // The machine woke, or its clock was set.
  void CheckClock() {
    if (session_) session_->CheckClock();
  }

 private:
  bool MayOpen() const { return signIn_ && !session_ && unsettledCount_ == 0; }

  // the first look for this sign-in's sidecar
  void OpenWhenSettled() {
    if (!looked_ && MayOpen()) Open();
  }

  void Open() {
    ++unsettledCount_;
    callbacks_.open(*signIn_, [this, generation = generation_, post = callbacks_.post,
                               alive = std::weak_ptr<bool>(alive_)](
                                  std::shared_ptr<Session> session) {
      post([this, generation, alive, session = std::move(session)]() mutable {
        if (!alive.expired()) {
          OnOpened(generation, std::move(session));
        } else if (session) {
          // the app is going; a session never outlives it unclosed
          session->Close([session] {});
        }
      });
    });
  }

  void OnOpened(uint64_t generation, std::shared_ptr<Session> session) {
    --unsettledCount_;
    if (generation != generation_) {
      if (session) CloseSettling(std::move(session));
      OpenWhenSettled();
      return;
    }
    const bool wasOpening = opening();
    looked_ = true;
    session_ = std::move(session);
    if (session_) {
      ++generation_;
      session_->CheckClock();
    }
    if (session_ || wasOpening) Changed();
  }

  void CloseSettling(std::shared_ptr<Session> closing) {
    ++unsettledCount_;
    // held by its own callback until it says it closed
    Session& session = *closing;
    session.Close([this, closing = std::move(closing), post = callbacks_.post,
                   alive = std::weak_ptr<bool>(alive_)] {
      post([this, alive] {
        if (alive.expired()) return;
        --unsettledCount_;
        OpenWhenSettled();
      });
    });
  }

  void Changed() {
    if (callbacks_.onChanged) callbacks_.onChanged();
  }

  const Callbacks callbacks_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::optional<SignIn> signIn_;
  std::shared_ptr<Session> session_;
  uint64_t generation_ = 0;
  // the opens unanswered and the sessions still closing
  int unsettledCount_ = 0;
  bool looked_ = false;  // this sign-in's sidecar has been looked for once
};

}  // namespace urnw::sidecar
