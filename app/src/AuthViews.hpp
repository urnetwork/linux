// The sign-up / verify / password-reset stack pages (ports of the apple
// Authenticate/ views):
//
//   * CreateNetworkPage — CreateNetworkView/ViewModel: network name with
//     the sdk's name check (NetworkNameValidationViewController, which
//     debounces, times out and re-runs it), password (12+ chars), the terms
//     switch, and the optional referral code field above Continue
//     (ReferralCodeBox). Three modes share the form the way the mac
//     view does: password sign-up (email + password), wallet sign-up (the
//     wallet_auth captured from a Solana/Bittensor sign-in that had no
//     network — name + terms only), and the same for an SSO identity.
//   * VerifyPage — CreateNetworkVerifyView: the 6-digit code entry with
//     auto-submit, and resend with the 15s cooldown. Also the landing for the
//     password-login "needs verification" path that used to dead-end.
//   * ResetPasswordPage — ResetPasswordView: send the reset link, then a sent
//     confirmation.
//
// Pages navigate through std::function callbacks the MainWindow wires up; all
// SDK completions arrive on SDK threads and are marshalled with PostToMain.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

#include "ReferralCodeBox.hpp"
#include "SdkHost.hpp"

namespace urnw {

class CreateNetworkPage : public Gtk::Box {
 public:
  enum class Mode {
    Password,      // full sign-up: email + network name + password
    Wallet,        // wallet sign-in with no network yet: name + terms only
    Sso,           // Google/Apple/Microsoft/X with no network yet: name + terms only
  };

  explicit CreateNetworkPage(SdkHost& host);
  // the sdk's name check listener posts to this page
  ~CreateNetworkPage() override;

  // Reset the form for a fresh navigation. userAuth prefills the email field
  // (it stays editable — the login page may not have one yet), and
  // networkName the network name field (the server's suggestion for a new X
  // account, its handle), which stays editable and is checked like a typed
  // name.
  void Configure(Mode mode, const std::string& userAuth,
                 const std::string& networkName = std::string());
  // Focus the first field for the configured mode (windows EnterCreateStep
  // parity): the network name.
  void FocusFirstField();

  std::function<void()> on_success;                        // network ready -> start tunnel
  // verification required; notice says whether the code was sent
  std::function<void(std::string userAuth, VerifySendNotice notice)> on_verify;
  std::function<void()> on_back;
  // the discovery sign-in found an email or phone account for a sign-up
  // past its window: its password sign-in, saying the account may exist
  std::function<void(std::string userAuth)> on_account_may_exist;

  // The Team's part of the page (TeamSignInPart.hpp): over the form, and under it.
  void SetTeamParts(Gtk::Widget& over, Gtk::Widget& under);

 private:
  void BuildUi();
  void OnNetworkNameChanged();
  std::function<void(AuthResult)> Answer(const std::string& userAuth);
  void ApplyAnswer(const std::string& userAuth, const AuthResult& r);
  void ShowWaiting(const std::string& kind);
  void Hold(int64_t ms);
  void Discover();
  void ShowNameCheck();
  void SetNameSupporting(const char* text, const char* cssClass);
  void UpdateFormValid();
  void OnContinue();
  void SetCreating(bool creating);

  SdkHost& host_;
  Mode mode_ = Mode::Password;
  bool creating_ = false;
  // The network exists and only this device's client is missing
  // (AuthResult::clientStepPending): the form stays locked, and Continue
  // reads Finish signing in and registers the client alone
  // (SdkHost::RetryClientStep), never a second create.
  bool clientStep_ = false;
  // A sign-up whose create ended unknown or busy waits to resume
  // (SdkHost::HasPendingSignUp): the form stays locked to it, and Continue
  // sends the same request again (linux audit LIN-4), held while the first
  // copy may run or the server asked for a pause.
  bool waiting_ = false;
  bool holding_ = false;
  sigc::connection holdTimer_;
  // the still-working notice of a create that runs long
  sigc::connection slowTimer_;
  // alive while the page is: the name check listener's posts check it
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  // invalidates in-flight SDK completions across Configure()
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);

  Gtk::Label* title_ = nullptr;
  Gtk::Entry* email_ = nullptr;
  Gtk::Label* emailCaption_ = nullptr;
  Gtk::Entry* networkName_ = nullptr;
  Gtk::Label* nameSupporting_ = nullptr;
  Gtk::PasswordEntry* password_ = nullptr;
  Gtk::Label* passwordCaption_ = nullptr;
  Gtk::CheckButton* termsSwitch_ = nullptr;
  // "Periodic product updates": the marketing opt-out at collection, on by
  // default (mmm/onboarding/PLAN.md). Off -> the create carries
  // product_updates=false and signup.optout_changed fires.
  Gtk::Switch* productUpdates_ = nullptr;
  ReferralCodeBox* referralCode_ = nullptr;
  Gtk::Button* continueBtn_ = nullptr;
  Gtk::Label* continueLabel_ = nullptr;
  Gtk::Spinner* spinner_ = nullptr;
  Gtk::Label* errorLabel_ = nullptr;
};

// Seconds on the monotonic clock, for ResendCooldown.
int64_t MonotonicSeconds();

// What a password reset UI says for a reset link that was not sent: the
// reset send error, the reset rate limit (plural on minutes), or the server's
// message. Empty for Sent.
std::string ResetSendNoticeText(const VerifySendNotice& notice);

class VerifyPage : public Gtk::Box {
 public:
  explicit VerifyPage(SdkHost& host);
  ~VerifyPage() override;

  void Configure(const std::string& userAuth);
  // The line under the resend row after a code was requested: "a code was
  // sent" in the informational voice, a code that was not sent in the error
  // voice.
  void ShowSendNotice(const VerifySendNotice& notice);

  // whether the code ended the password from the sign-up, for on_success
  // (AuthResult::passwordRetired)
  bool PasswordRetired() const { return passwordRetired_; }

  std::function<void()> on_success;
  std::function<void()> on_back;

 private:
  void BuildUi();
  void Submit();
  void Resend();
  void ShowClientStepFailure(const AuthResult& r);
  void FinishSigningIn();
  void SetSubmitting(bool submitting);
  void StartResendCooldown();
  void ShowNoticeText(const VerifySendNotice& notice);
  // while rate limited: Resend stays off and the notice counts down
  bool TickRateLimit();

  SdkHost& host_;
  std::string userAuth_;
  bool submitting_ = false;
  bool sending_ = false;
  // the code verified and only this device's client is missing
  // (AuthResult::clientStepPending)
  bool clientStep_ = false;
  // kept across the client step's own tries, whose answers don't know it
  bool passwordRetired_ = false;
  // the still-working notice of a verify or client step that runs long
  sigc::connection slowTimer_;
  sigc::connection resendCooldown_;
  ResendCooldown rateLimit_;
  sigc::connection rateLimitTick_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);

  Gtk::Label* title_ = nullptr;
  Gtk::Entry* code_ = nullptr;
  Gtk::Spinner* spinner_ = nullptr;
  Gtk::Label* errorLabel_ = nullptr;
  Gtk::Button* resendBtn_ = nullptr;
  Gtk::Button* finishBtn_ = nullptr;
  Gtk::Label* resendStatus_ = nullptr;
};

class ResetPasswordPage : public Gtk::Box {
 public:
  explicit ResetPasswordPage(SdkHost& host);
  ~ResetPasswordPage() override;

  void Configure(const std::string& userAuth);

  std::function<void()> on_back;

 private:
  void BuildUi();
  void Send();
  // while rate limited: Send stays off and the notice counts down
  bool TickRateLimit();

  SdkHost& host_;
  bool sending_ = false;
  ResendCooldown rateLimit_;
  sigc::connection rateLimitTick_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);

  Gtk::Box* formBox_ = nullptr;
  Gtk::Box* sentBox_ = nullptr;
  Gtk::Entry* email_ = nullptr;
  Gtk::Button* sendBtn_ = nullptr;
  Gtk::Spinner* spinner_ = nullptr;
  Gtk::Label* errorLabel_ = nullptr;
  Gtk::Label* sentTo_ = nullptr;
};

}  // namespace urnw
