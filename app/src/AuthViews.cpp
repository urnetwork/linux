// SPDX-License-Identifier: MPL-2.0
#include "AuthViews.hpp"


#include "ClientLimitText.hpp"
#include "Formatters.hpp"
#include "KeyedFlow.hpp"
#include "I18n.hpp"
#include "Ui.hpp"

namespace urnw {
namespace {

constexpr int kVerifyCodeLength = 6;       // mac codeCount
// the reset page's own line for a link whose request failed
constexpr ApiLine kResetPageSendFailedLine{"something_went_wrong_please_try_again_later",
                                           "Something went wrong. Please try again later."};

Gtk::Label* MakePageCaption(const std::string& text) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class("ur-input-label");
  label->set_xalign(0);
  label->set_wrap(true);
  return label;
}

// back chevron row shared by the three pages
Gtk::Button* MakeBackButton() {
  auto* back = Gtk::make_managed<Gtk::Button>();
  back->set_icon_name("go-previous-symbolic");
  back->add_css_class("flat");
  back->set_halign(Gtk::Align::START);
  return back;
}

// The step's fields sit on a hairlined card (windows UrCardStyle): a bare
// column floating on the page reads as an accident. The page itself stays the
// stack child; the card is what the fields append into.
Gtk::Box* MakeStepCard(Gtk::Box& page) {
  auto* card = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  card->add_css_class("ur-card-bordered");
  page.append(*card);
  return card;
}

// the step heading: the display face at 20 (windows UrHeadingFontFamily)
Gtk::Label* MakeStepHeading(const Glib::ustring& text) {
  auto* heading = Gtk::make_managed<Gtk::Label>(text);
  heading->add_css_class("ur-step-heading");
  heading->set_xalign(0);
  heading->set_wrap(true);
  return heading;
}

// What the step says when the account's cap of active sessions refused it, or
// the network's concurrent client limit refused this device's client at its
// end (session_limit::SignInRefusalBody): where to sign sessions out, or the
// client limit's upgrade or freed slot. Empty for any other refusal.
Glib::ustring SignInRefusalText(const AuthResult& r) {
  if (r.teamRequired) return r.refusalText;
  const client_limit::Text* body =
      session_limit::SignInRefusalBody(r.sessionLimit, r.clientLimitPrompt);
  return body ? Glib::ustring(client_limit::BodyText(*body)) : Glib::ustring();
}

}  // namespace

// ---- CreateNetworkPage -------------------------------------------------------

CreateNetworkPage::CreateNetworkPage(SdkHost& host)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 12),
      host_(host) {
  EnsureDrawerCss();
  set_margin(24);
  set_valign(Gtk::Align::CENTER);
  BuildUi();
  // The sign-up name check is the sdk's (SdkHost::SetCreateNetworkName): it
  // debounces, checks, times out and re-runs a failed check itself. Each
  // change, heard on an sdk thread, redraws the line and Continue from the
  // state it is in by then.
  host_.SetCreateNetworkNameListener([this, alive = std::weak_ptr<bool>(alive_)] {
    PostToMain([this, alive] {
      if (alive.expired()) return;
      ShowNameCheck();
    });
  });
}

CreateNetworkPage::~CreateNetworkPage() {
  holdTimer_.disconnect();
  slowTimer_.disconnect();
  host_.SetCreateNetworkNameListener(nullptr);
}

void CreateNetworkPage::SetTeamParts(Gtk::Widget& over, Gtk::Widget& under) {
  if (Gtk::Widget* back = get_first_child()) {
    insert_child_after(over, *back);
  } else {
    prepend(over);
  }
  append(under);
}

void CreateNetworkPage::BuildUi() {
  auto* back = MakeBackButton();
  back->signal_clicked().connect([this] {
    if (on_back) on_back();
  });
  append(*back);

  auto* card = MakeStepCard(*this);

  title_ = MakeStepHeading(T_("join_urnetwork", "Join URnetwork"));
  card->append(*title_);

  emailCaption_ = MakePageCaption(T_("user_auth_input_label", "Email or phone number"));
  card->append(*emailCaption_);
  email_ = Gtk::make_managed<Gtk::Entry>();
  email_->add_css_class("ur-input");
  email_->set_placeholder_text(T_("user_auth_placeholder", "Enter your phone number or email"));
  email_->signal_changed().connect([this] {
    errorLabel_->set_text("");
    UpdateFormValid();
  });
  card->append(*email_);

  card->append(*MakePageCaption(T_("network_name_label", "Network name")));
  networkName_ = Gtk::make_managed<Gtk::Entry>();
  networkName_->add_css_class("ur-input");
  networkName_->set_placeholder_text(
      T_("enter_a_name_for_your_network", "Enter a name for your network"));
  networkName_->signal_changed().connect([this] { OnNetworkNameChanged(); });
  card->append(*networkName_);
  nameSupporting_ = MakePageCaption("");
  card->append(*nameSupporting_);

  passwordCaption_ = MakePageCaption(T_("password_label", "Password"));
  card->append(*passwordCaption_);
  password_ = Gtk::make_managed<Gtk::PasswordEntry>();
  password_->add_css_class("ur-input");
  password_->set_show_peek_icon(true);
  password_->property_placeholder_text() = T_("password_must_be_at_least_12_characters_long",
                                              "Password must be at least 12 characters long");
  password_->property_text().signal_changed().connect([this] {
    errorLabel_->set_text("");
    UpdateFormValid();
  });
  card->append(*password_);

  // terms: check box + linked terms/privacy text (pango links open the browser)
  auto* termsRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  termsSwitch_ = Gtk::make_managed<Gtk::CheckButton>();
  termsSwitch_->set_valign(Gtk::Align::CENTER);
  termsSwitch_->property_active().signal_changed().connect([this] {
    errorLabel_->set_text("");
    UpdateFormValid();
  });
  termsRow->append(*termsSwitch_);
  auto* termsLabel = Gtk::make_managed<Gtk::Label>();
  termsLabel->set_markup(MarkdownLinksToPango(
      T_("i_agree_to_urnetwork_s_terms_and_services_https",
         "I agree to URnetwork's [Terms and Services](https://ur.io/terms) and "
         "[Privacy Policy](https://ur.io/privacy)")));
  termsLabel->add_css_class("dim-label");
  termsLabel->add_css_class("caption");
  termsLabel->set_wrap(true);
  termsLabel->set_xalign(0);
  termsLabel->set_hexpand(true);
  gtk_accessible_update_relation(GTK_ACCESSIBLE(termsSwitch_->gobj()),
                                 GTK_ACCESSIBLE_RELATION_LABELLED_BY, termsLabel->gobj(), nullptr,
                                 -1);
  termsRow->append(*termsLabel);
  card->append(*termsRow);

  // the marketing opt-out, on by default: one short row under the terms
  auto* updatesRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  productUpdates_ = Gtk::make_managed<Gtk::Switch>();
  productUpdates_->set_valign(Gtk::Align::CENTER);
  productUpdates_->set_active(true);
  updatesRow->append(*productUpdates_);
  auto* updatesLabel = Gtk::make_managed<Gtk::Label>(
      T_("periodic_product_updates", "Periodic product updates"));
  updatesLabel->add_css_class("dim-label");
  updatesLabel->add_css_class("caption");
  updatesLabel->set_wrap(true);
  updatesLabel->set_xalign(0);
  updatesLabel->set_hexpand(true);
  updatesRow->append(*updatesLabel);
  card->append(*updatesRow);

  // the optional referral code, always visible above Continue (the Windows
  // sign-up's bonus code box): typing checks it, Continue carries it
  referralCode_ = Gtk::make_managed<ReferralCodeBox>(host_);
  referralCode_->on_edit = [this] { errorLabel_->set_text(""); };
  card->append(*referralCode_);

  continueBtn_ = Gtk::make_managed<Gtk::Button>();
  auto* continueContent = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  continueContent->set_halign(Gtk::Align::CENTER);
  spinner_ = Gtk::make_managed<Gtk::Spinner>();
  spinner_->set_halign(Gtk::Align::CENTER);
  spinner_->set_valign(Gtk::Align::CENTER);
  spinner_->set_visible(false);
  continueContent->append(*spinner_);
  continueLabel_ = Gtk::make_managed<Gtk::Label>(T_("continue_txt", "Continue"));
  continueContent->append(*continueLabel_);
  continueBtn_->set_child(*continueContent);
  continueBtn_->add_css_class("suggested-action");
  continueBtn_->add_css_class("pill");
  continueBtn_->set_sensitive(false);
  continueBtn_->signal_clicked().connect([this] { OnContinue(); });
  card->append(*continueBtn_);

  errorLabel_ = Gtk::make_managed<Gtk::Label>();
  errorLabel_->add_css_class("ur-error-text");
  errorLabel_->set_wrap(true);
  card->append(*errorLabel_);
}

void CreateNetworkPage::Configure(Mode mode, const std::string& userAuth,
                                  const std::string& networkName) {
  ++*epoch_;
  mode_ = mode;
  creating_ = false;
  clientStep_ = false;
  holding_ = false;
  holdTimer_.disconnect();
  continueLabel_->set_text(T_("continue_txt", "Continue"));
  // a sign-up of this page's kind still waits to resume: the form is held to
  // it, and Continue sends it again (SdkHost keeps the request as sent)
  const std::optional<SdkHost::SignUpKind> pendingKind = host_.PendingSignUpKind();
  waiting_ = pendingKind &&
             *pendingKind == (mode == Mode::Wallet ? SdkHost::SignUpKind::Wallet
                              : mode == Mode::Sso  ? SdkHost::SignUpKind::Sso
                                                   : SdkHost::SignUpKind::Password);
  // the form starts over: a name checked on an earlier visit is checked again
  host_.SetCreateNetworkName(std::string());

  email_->set_text(userAuth);
  networkName_->set_text("");
  password_->set_text("");
  termsSwitch_->set_active(false);
  referralCode_->Reset();
  errorLabel_->set_text("");
  ShowNameCheck();
  SetCreating(false);

  // wallet and sso sign-ups authenticate with the signed challenge / the
  // identity token: no email/password
  const bool wantsUserAuth = mode != Mode::Wallet && mode != Mode::Sso;
  email_->set_visible(wantsUserAuth);
  emailCaption_->set_visible(wantsUserAuth);
  password_->set_visible(wantsUserAuth);
  passwordCaption_->set_visible(wantsUserAuth);
  UpdateFormValid();

  // the suggested name, set last so its change runs the availability check
  // against the reset form (OnNetworkNameChanged)
  if (!networkName.empty()) networkName_->set_text(networkName);
  if (waiting_) {
    SetCreating(false);
    errorLabel_->set_text(T_(kCreateNetworkUnconfirmed.key, kCreateNetworkUnconfirmed.english));
  }
}

void CreateNetworkPage::FocusFirstField() {
  if (networkName_) networkName_->grab_focus();
}

void CreateNetworkPage::SetNameSupporting(const char* text, const char* cssClass) {
  nameSupporting_->set_text(text);
  nameSupporting_->remove_css_class("ur-error-text");
  nameSupporting_->remove_css_class("ur-value-on");
  if (cssClass) nameSupporting_->add_css_class(cssClass);
}

void CreateNetworkPage::OnNetworkNameChanged() {
  errorLabel_->set_text("");
  // the sdk trims the name, debounces its check, and drops a check in flight
  // when the name changed
  host_.SetCreateNetworkName(networkName_->get_text().raw());
  ShowNameCheck();
}

// The sdk's name check, drawn with this app's strings (sdk
// network_name_check.go decides the state). A failed check is not a verdict on
// the name: it says so in the plain caption style, not the error red, and
// Continue stays usable while the sdk re-runs it.
void CreateNetworkPage::ShowNameCheck() {
  const std::string state = host_.CreateNetworkNameCheck().state;
  if (state == urnet::NetworkNameCheckStateChecking) {
    // the line keeps what it said until the check answers
  } else if (state == urnet::NetworkNameCheckStateAvailable) {
    SetNameSupporting(
        T_("nice_this_network_name_is_available", "Nice! This network name is available"),
        "ur-value-on");
  } else if (state == urnet::NetworkNameCheckStateUnavailable) {
    SetNameSupporting(T_("network_name_taken", "This network name is already taken"),
                      "ur-error-text");
  } else if (state == urnet::NetworkNameCheckStateFailed) {
    SetNameSupporting(T_("network_name_check_failed",
                         "Couldn't check availability. You can still continue."),
                      nullptr);
  } else {
    // empty or too short
    SetNameSupporting(
        T_("network_name_length_error", "Network names must be 6 characters or more"), nullptr);
  }
  UpdateFormValid();
}

void CreateNetworkPage::UpdateFormValid() {
  // mac validateForm: name available (or its check failed; the server
  // re-checks on create), terms agreed, and (for the password auth type) a
  // 12+ character password
  // the network exists: Finish signing in needs nothing from the form; a
  // sign-up that waits sends its own request again, after its hold
  if (clientStep_ || waiting_) {
    continueBtn_->set_sensitive(!creating_ && !holding_);
    return;
  }
  bool valid = host_.CreateNetworkNameCheck().allows_create && termsSwitch_->get_active();
  if (mode_ != Mode::Wallet && mode_ != Mode::Sso) {
    valid = valid && !TrimWhitespace(email_->get_text()).empty() &&
            // 12 characters, by the sdk's one rule on every app
            urnet::passwordLongEnough(std::string(password_->get_text()));
  }
  continueBtn_->set_sensitive(valid && !creating_);
}

void CreateNetworkPage::SetCreating(bool creating) {
  creating_ = creating;
  // a sign-up is a keyed call: past about 10 s the page says it is still
  // working, and nothing ends it but the sdk's deadline (owner decisions 4, 8)
  slowTimer_.disconnect();
  if (creating) {
    slowTimer_ = Glib::signal_timeout().connect(
        [this]() -> bool {
          if (creating_) errorLabel_->set_text(T_(kStillWorking.key, kStillWorking.english));
          return false;
        },
        static_cast<unsigned int>(keyed::DefaultSettings().slowNoticeMs));
  }
  spinner_->set_visible(creating);
  if (creating) {
    spinner_->start();
  } else {
    spinner_->stop();
  }
  // the details of a network that exists, or of a sign-up that waits to
  // resume, are no longer the form's: a changed detail would be a new sign-up
  const bool editable = !creating && !clientStep_ && !waiting_;
  networkName_->set_sensitive(editable);
  email_->set_sensitive(editable);
  password_->set_sensitive(editable);
  termsSwitch_->set_sensitive(editable);
  referralCode_->set_sensitive(editable);
  if (productUpdates_) productUpdates_->set_sensitive(editable);
  UpdateFormValid();
}

void CreateNetworkPage::OnContinue() {
  if (creating_) return;
  // a sign-up that waits to resume: its own request again, or past the
  // sdk's window the discovery sign-in first (linux audit LIN-4)
  if (waiting_ && !clientStep_) {
    const signup::Decision decision = host_.PendingSignUpDecision();
    if (decision.action == signup::Action::Wait) {
      Hold(decision.waitMs);
      return;
    }
    if (decision.action == signup::Action::Discover) {
      Discover();
      return;
    }
    if (decision.action == signup::Action::Resend) {
      SetCreating(true);
      errorLabel_->set_text("");
      host_.RetryPendingSignUp(Answer(TrimWhitespace(email_->get_text())));
      return;
    }
    // nothing waits any more: a new sign-up from the form
    waiting_ = false;
  }
  SetCreating(true);
  errorLabel_->set_text("");

  const std::string userAuth = TrimWhitespace(email_->get_text());
  const std::string password(password_->get_text());
  const std::string networkName = TrimWhitespace(networkName_->get_text());
  const std::string referralCode = referralCode_->CreateCode();

  // the marketing opt-out rides on the create call (absent = opted in)
  host_.SetProductUpdatesOptOut(productUpdates_ && !productUpdates_->get_active());

  const auto done = Answer(userAuth);
  if (clientStep_) {
    host_.RetryClientStep(done);
    return;
  }

  switch (mode_) {
    case Mode::Password:
      host_.CreateNetwork(networkName, userAuth, password, referralCode, done);
      break;
    case Mode::Wallet:
      host_.CreateNetworkWithPendingWallet(networkName, referralCode, done);
      break;
    case Mode::Sso:
      host_.CreateNetworkWithPendingSso(networkName, referralCode, done);
      break;
  }
}

std::function<void(AuthResult)> CreateNetworkPage::Answer(const std::string& userAuth) {
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  return [this, epoch, issued, userAuth](AuthResult r) {
    PostToMain([this, epoch, issued, userAuth, r] {
      if (*epoch != issued) return;
      ApplyAnswer(userAuth, r);
    });
  };
}

void CreateNetworkPage::ApplyAnswer(const std::string& userAuth, const AuthResult& r) {
  SetCreating(false);
  if (r.verification_required) {
    waiting_ = false;
    if (on_verify) on_verify(userAuth, r.sendNotice);
    return;
  }
  if (r.ok) {
    waiting_ = false;
    if (on_success) on_success();
    return;
  }
  const Glib::ustring refusal = SignInRefusalText(r);
  if (r.clientStepPending) {
    // the network exists: Continue finishes signing this device in (linux
    // audit LIN-3), and the form stays locked to it
    waiting_ = false;
    clientStep_ = true;
    continueLabel_->set_text(T_(kFinishSigningIn.key, kFinishSigningIn.english));
    SetCreating(false);
    const ApiLine line = ClientStepLine(r.apiErrorKind);
    errorLabel_->set_text(!refusal.empty() ? refusal : Glib::ustring(T_(line.key, line.english)));
    return;
  }
  if (signup::Waits(r.apiErrorKind) && host_.HasPendingSignUp()) {
    // the first copy may have made the account: the sign-up waits, the form
    // is locked to it, and Continue sends the same request again (owner
    // decision 3), after the hold an in_progress or a busy server asks for
    ShowWaiting(r.apiErrorKind);
    return;
  }
  waiting_ = false;
  SetCreating(false);
  // the server's words by the sdk's rule (AuthResult::refusalText), never
  // the call's own error, nor a wallet flow's own English (owner decision 5)
  const std::string& words = r.refusalText;
  // too many tries (the api's attempt limit, a 429) and no answer by the
  // sdk's sign-in kind, else by the call's api kind
  const ApiLine kindLine = SignInFailureKindLine(r.signInFailureKind);
  const ApiLine failed = kindLine.key[0] != '\0'
                             ? kindLine
                             : ApiFailureLine(r.apiErrorKind, kCreateNetworkFailed, kCreateNetworkFailed);
  errorLabel_->set_text(!refusal.empty() ? refusal
                        : !words.empty() ? Glib::ustring(words)
                                         : Glib::ustring(T_(failed.key, failed.english)));
}

// A sign-up waits to resume after `kind`: its words, the form locked, and
// Continue held while the first copy may still run or the server asked.
void CreateNetworkPage::ShowWaiting(const std::string& kind) {
  waiting_ = true;
  SetCreating(false);
  const ApiLine line = ApiFailureLine(kind, kCreateNetworkFailed, kCreateNetworkUnconfirmed);
  errorLabel_->set_text(T_(line.key, line.english));
  const signup::Decision decision = host_.PendingSignUpDecision();
  if (decision.action == signup::Action::Wait) Hold(decision.waitMs);
}

// Continue waits `ms`, then sends the waiting sign-up again when pressed.
void CreateNetworkPage::Hold(int64_t ms) {
  holdTimer_.disconnect();
  holding_ = true;
  UpdateFormValid();
  holdTimer_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        holding_ = false;
        UpdateFormValid();
        return false;
      },
      static_cast<unsigned int>(ms < 0 ? 0 : ms));
}

// Past the sdk's window a resend would be a new sign-up, refused for an
// account the first copy made: find it first.
void CreateNetworkPage::Discover() {
  SetCreating(true);
  errorLabel_->set_text("");
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.DiscoverPendingSignUp([this, epoch, issued](SdkHost::SignUpDiscovery found) {
    PostToMain([this, epoch, issued, found] {
      if (*epoch != issued) return;
      using Found = SdkHost::SignUpDiscovery::Found;
      switch (found.found) {
        case Found::SignedIn:
          ApplyAnswer(TrimWhitespace(email_->get_text()), found.result);
          return;
        case Found::Password:
          waiting_ = false;
          SetCreating(false);
          if (on_account_may_exist) on_account_may_exist(found.userAuth);
          return;
        case Found::WalletSignIn:
          // the wallet's sign-in finds its network, with a new signature
          waiting_ = false;
          SetCreating(false);
          errorLabel_->set_text(T_(kCreateNetworkWalletSignInAgain.key,
                                   kCreateNetworkWalletSignInAgain.english));
          continueBtn_->set_sensitive(false);
          return;
        case Found::Unknown:
          SetCreating(false);
          errorLabel_->set_text(T_(kCreateNetworkAccountMayExist.key,
                                   kCreateNetworkAccountMayExist.english));
          return;
        case Found::None:
          // no account: the form's sign-up, new
          waiting_ = false;
          SetCreating(false);
          OnContinue();
          return;
      }
    });
  });
}

// ---- send notices ---------------------------------------------------------------

int64_t MonotonicSeconds() {
  return g_get_monotonic_time() / G_USEC_PER_SEC;
}

std::string ResetSendNoticeText(const VerifySendNotice& notice) {
  switch (notice.kind) {
    case VerifySendNoticeKind::Sent:
      return std::string();
    case VerifySendNoticeKind::RateLimited:
      return Format(TN_("reset_link_rate_limited",
                        "Too many attempts. You can request a new reset link in {} minute.",
                        "Too many attempts. You can request a new reset link in {} minutes.",
                        static_cast<unsigned long>(notice.minutes)),
                    notice.minutes);
    case VerifySendNoticeKind::SendFailed: {
      const ApiLine line =
          VerifySendFailedLine(notice, kResetSendFailedLine, kResetSendUnconfirmedLine);
      return T_(line.key, line.english);
    }
    case VerifySendNoticeKind::ServerMessage:
      return notice.message;
  }
  return std::string();
}

// ---- VerifyPage ---------------------------------------------------------------

VerifyPage::VerifyPage(SdkHost& host) : Gtk::Box(Gtk::Orientation::VERTICAL, 12), host_(host) {
  EnsureDrawerCss();
  set_margin(24);
  set_valign(Gtk::Align::CENTER);
  BuildUi();
  // the step is left: back, the window's close, or the sign-in it made
  signal_unmap().connect([this] { host_.DropSignUpPassword(); });
}

VerifyPage::~VerifyPage() {
  slowTimer_.disconnect();
  resendCooldown_.disconnect();
  rateLimitTick_.disconnect();
}

void VerifyPage::BuildUi() {
  auto* back = MakeBackButton();
  back->signal_clicked().connect([this] {
    if (on_back) on_back();
  });
  append(*back);

  auto* card = MakeStepCard(*this);

  title_ = MakeStepHeading(T_("login_verify_header", "You've got mail"));
  card->append(*title_);

  auto* body = Gtk::make_managed<Gtk::Label>(
      T_("verify_explanation",
         "Tell us who you really are. Enter the code we sent you to verify your identity."));
  body->add_css_class("dim-label");
  body->set_wrap(true);
  body->set_justify(Gtk::Justification::CENTER);
  card->append(*body);

  code_ = Gtk::make_managed<Gtk::Entry>();
  code_->set_max_length(kVerifyCodeLength);
  code_->add_css_class("ur-otp");
  code_->set_alignment(0.5f);
  code_->set_placeholder_text(T_("verify_input_label", "Verification code"));
  code_->set_halign(Gtk::Align::CENTER);
  code_->set_width_chars(10);
  code_->signal_changed().connect([this] {
    errorLabel_->set_text("");
    // auto-submit on the sixth digit (mac parity)
    if (static_cast<int>(std::string(code_->get_text()).size()) == kVerifyCodeLength &&
        !submitting_ && !sending_) {
      Submit();
    }
  });
  card->append(*code_);

  spinner_ = Gtk::make_managed<Gtk::Spinner>();
  spinner_->set_halign(Gtk::Align::CENTER);
  spinner_->set_valign(Gtk::Align::CENTER);
  spinner_->set_visible(false);
  spinner_->set_halign(Gtk::Align::CENTER);
  card->append(*spinner_);

  errorLabel_ = Gtk::make_managed<Gtk::Label>();
  errorLabel_->add_css_class("ur-error-text");
  errorLabel_->set_wrap(true);
  card->append(*errorLabel_);

  // the code verified and only this device's client is missing: this signs
  // it in alone (SdkHost::RetryClientStep); the code is spent
  finishBtn_ = Gtk::make_managed<Gtk::Button>(T_(kFinishSigningIn.key, kFinishSigningIn.english));
  finishBtn_->add_css_class("suggested-action");
  finishBtn_->add_css_class("pill");
  finishBtn_->set_visible(false);
  finishBtn_->signal_clicked().connect([this] { FinishSigningIn(); });
  card->append(*finishBtn_);

  auto* resendRow = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  resendRow->set_halign(Gtk::Align::CENTER);
  auto* dontSee = Gtk::make_managed<Gtk::Label>(T_("dont_see_it", "Don't see it?"));
  dontSee->add_css_class("dim-label");
  resendRow->append(*dontSee);
  resendBtn_ = Gtk::make_managed<Gtk::Button>(T_("resend_verify_code", "Resend code"));
  resendBtn_->add_css_class("flat");
  resendBtn_->signal_clicked().connect([this] { Resend(); });
  resendRow->append(*resendBtn_);
  card->append(*resendRow);

  resendStatus_ = Gtk::make_managed<Gtk::Label>();
  resendStatus_->add_css_class("dim-label");
  resendStatus_->add_css_class("caption");
  resendStatus_->set_wrap(true);
  card->append(*resendStatus_);
}

void VerifyPage::ShowSendNotice(const VerifySendNotice& notice) {
  ShowNoticeText(notice);
  // a rate limit holds Resend off until the server will send again
  rateLimitTick_.disconnect();
  rateLimit_.Start(notice, MonotonicSeconds());
  if (!rateLimit_.CanResend(MonotonicSeconds())) {
    resendBtn_->set_sensitive(false);
    rateLimitTick_ = Glib::signal_timeout().connect_seconds(
        [this]() -> bool { return TickRateLimit(); }, 1);
  }
}

bool VerifyPage::TickRateLimit() {
  const int64_t now = MonotonicSeconds();
  if (!rateLimit_.CanResend(now)) {
    ShowNoticeText(rateLimit_.NoticeAt(now));
    return true;
  }
  resendStatus_->set_text("");
  resendStatus_->remove_css_class("ur-error-text");
  if (!sending_) resendBtn_->set_sensitive(true);
  return false;
}

void VerifyPage::ShowNoticeText(const VerifySendNotice& notice) {
  std::string text;
  switch (notice.kind) {
    case VerifySendNoticeKind::Sent:
      resendStatus_->remove_css_class("ur-error-text");
      resendStatus_->set_text(T_("verification_code_sent",
                                 "Check your email/phone for a verification code."));
      return;
    case VerifySendNoticeKind::RateLimited:
      text = Format(TN_("verify_code_rate_limited",
                        "Too many attempts. You can request a new code in {} minute.",
                        "Too many attempts. You can request a new code in {} minutes.",
                        static_cast<unsigned long>(notice.minutes)),
                    notice.minutes);
      break;
    case VerifySendNoticeKind::SendFailed: {
      const ApiLine line =
          VerifySendFailedLine(notice, kVerifySendFailedLine, kVerifySendUnconfirmedLine);
      text = T_(line.key, line.english);
      break;
    }
    case VerifySendNoticeKind::ServerMessage:
      text = notice.message;
      break;
  }
  resendStatus_->add_css_class("ur-error-text");
  resendStatus_->set_text(text);
}

void VerifyPage::Configure(const std::string& userAuth) {
  ++*epoch_;
  userAuth_ = userAuth;
  submitting_ = false;
  sending_ = false;
  clientStep_ = false;
  passwordRetired_ = false;
  finishBtn_->set_visible(false);
  resendCooldown_.disconnect();
  rateLimitTick_.disconnect();
  rateLimit_.Clear();
  code_->set_text("");
  errorLabel_->set_text("");
  resendStatus_->set_text("");
  resendBtn_->set_sensitive(true);
  SetSubmitting(false);
  // "You've got mail" for an email auth, "Check your phone" for a number, by
  // the field's one rule (urnet::classifyUserAuth)
  const auto classification = urnet::classifyUserAuth(userAuth);
  title_->set_text(classification && classification->kind == urnet::UserAuthKindEmail
                       ? T_("login_verify_header", "You've got mail")
                       : T_("login_verify_check_phone", "Check your phone"));
  code_->grab_focus();
}

void VerifyPage::SetSubmitting(bool submitting) {
  submitting_ = submitting;
  // the verify's sign-in and its client step: past about 10 s, still working
  slowTimer_.disconnect();
  if (submitting) {
    slowTimer_ = Glib::signal_timeout().connect(
        [this]() -> bool {
          if (submitting_) errorLabel_->set_text(T_(kStillWorking.key, kStillWorking.english));
          return false;
        },
        static_cast<unsigned int>(keyed::DefaultSettings().slowNoticeMs));
  }
  spinner_->set_visible(submitting);
  if (submitting) {
    spinner_->start();
  } else {
    spinner_->stop();
  }
  code_->set_sensitive(!submitting && !clientStep_);
}

void VerifyPage::Submit() {
  if (submitting_) return;
  const std::string code(code_->get_text());
  if (static_cast<int>(code.size()) != kVerifyCodeLength) return;
  SetSubmitting(true);
  errorLabel_->set_text("");

  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.VerifyCode(userAuth_, code, [this, epoch, issued](AuthResult r) {
    PostToMain([this, epoch, issued, r] {
      if (*epoch != issued) return;
      SetSubmitting(false);
      passwordRetired_ = r.passwordRetired;
      if (!r.ok && r.clientStepPending) {
        // the code verified, so it is spent, and the account exists: retyping
        // it would read as a wrong code (linux audit LIN-3)
        ShowClientStepFailure(r);
        return;
      }
      if (!r.ok) {
        // clear the code so retyping re-triggers the auto-submit (mac parity;
        // the changed handler clears the error, so set the message after)
        code_->set_text("");
        // A code that verified, whose sign-in the account's cap of active
        // sessions or whose device the client limit then refused, is not a bad
        // code: say what to do about the cap or the limit instead. Otherwise
        // the sdk's kind of the failed verify (urnet::verifyRefusalKindForError)
        // in this app's words: a refused code; a code that was not checked,
        // and why (monitor alert 202, the lines ur.io's verify screen uses):
        // too many tries (a 429), no answer, or a busy server (a 503); or any
        // other failure. Never the server's English.
        const Glib::ustring refusal = SignInRefusalText(r);
        errorLabel_->set_text(
            !refusal.empty() ? refusal
            : r.verifyRefusalKind == urnet::VerifyRefusalKindCode
                ? Glib::ustring(T_("verify_input_invalid",
                                   "There was a problem authenticating your verification code."))
            : r.verifyRefusalKind == urnet::VerifyRefusalKindTooManyTries
                ? Glib::ustring(T_("account_too_many_tries", "Too many tries. Please try again later."))
            : r.verifyRefusalKind == urnet::VerifyRefusalKindUnreachable
                ? Glib::ustring(T_("site_payment_error_network",
                                   "Could not connect. Check your internet connection and try again."))
            : r.verifyRefusalKind == urnet::VerifyRefusalKindBusy
                ? Glib::ustring(T_("api_error_busy", "The service is busy right now. Try again in a moment."))
                : Glib::ustring(T_("there_was_an_error_logging_in", "There was an error logging in")));
        return;
      }
      if (on_success) on_success();
    });
  });
}

// The client step failed after the code verified: the code entry closes,
// and Finish signing in registers this device alone.
void VerifyPage::ShowClientStepFailure(const AuthResult& r) {
  clientStep_ = true;
  code_->set_text("");
  code_->set_sensitive(false);
  finishBtn_->set_visible(true);
  finishBtn_->set_sensitive(true);
  const Glib::ustring refusal = SignInRefusalText(r);
  const ApiLine line = ClientStepLine(r.apiErrorKind);
  errorLabel_->set_text(!refusal.empty() ? refusal : Glib::ustring(T_(line.key, line.english)));
}

void VerifyPage::FinishSigningIn() {
  if (submitting_ || !clientStep_) return;
  SetSubmitting(true);
  code_->set_sensitive(false);
  finishBtn_->set_sensitive(false);
  errorLabel_->set_text("");
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.RetryClientStep([this, epoch, issued](AuthResult r) {
    PostToMain([this, epoch, issued, r] {
      if (*epoch != issued) return;
      SetSubmitting(false);
      if (!r.ok) {
        ShowClientStepFailure(r);
        return;
      }
      if (on_success) on_success();
    });
  });
}

void VerifyPage::Resend() {
  if (sending_ || submitting_ || !resendBtn_->get_sensitive()) return;
  sending_ = true;
  resendBtn_->set_sensitive(false);
  resendStatus_->set_text("");
  resendStatus_->remove_css_class("ur-error-text");

  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.ResendVerifyCode(userAuth_, [this, epoch, issued](VerifySendNotice notice) {
    PostToMain([this, epoch, issued, notice] {
      if (*epoch != issued) return;
      sending_ = false;
      ShowSendNotice(notice);
      if (notice.kind == VerifySendNoticeKind::Sent) {
        StartResendCooldown();
      } else if (rateLimit_.CanResend(MonotonicSeconds())) {
        // a failed resend must leave the button usable (no timer re-enables it);
        // a rate limit keeps it off until the retry time (ShowSendNotice)
        resendBtn_->set_sensitive(true);
      }
    });
  });
}

void VerifyPage::StartResendCooldown() {
  resendCooldown_.disconnect();
  // the sdk's hold, the same on every app (urnet::defaultVerifyResendSettings)
  const auto resend = urnet::defaultVerifyResendSettings();
  resendCooldown_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        resendBtn_->set_sensitive(true);
        return false;
      },
      static_cast<unsigned>(resend ? resend->resend_hold_millis : 0));
}

// ---- ResetPasswordPage ---------------------------------------------------------

ResetPasswordPage::ResetPasswordPage(SdkHost& host)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 12), host_(host) {
  EnsureDrawerCss();
  set_margin(24);
  set_valign(Gtk::Align::CENTER);
  BuildUi();
}

ResetPasswordPage::~ResetPasswordPage() {
  rateLimitTick_.disconnect();
}

void ResetPasswordPage::BuildUi() {
  auto* back = MakeBackButton();
  back->signal_clicked().connect([this] {
    if (on_back) on_back();
  });
  append(*back);

  auto* card = MakeStepCard(*this);

  // ---- form -------------------------------------------------------------------
  formBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);

  auto* title = MakeStepHeading(T_("forgot_password", "Forgot your password?"));
  formBox_->append(*title);

  email_ = Gtk::make_managed<Gtk::Entry>();
  email_->add_css_class("ur-input");
  email_->set_placeholder_text(T_("user_auth_placeholder", "Enter your phone number or email"));
  email_->signal_changed().connect([this] { errorLabel_->set_text(""); });
  email_->signal_activate().connect([this] { Send(); });
  formBox_->append(*email_);

  auto* spamHint = Gtk::make_managed<Gtk::Label>(
      T_("you_may_need_to_your_check_spam_folder_or",
         "You may need to your check spam folder or unblock no-reply@ur.io"));
  spamHint->add_css_class("dim-label");
  spamHint->add_css_class("caption");
  spamHint->set_wrap(true);
  spamHint->set_xalign(0);
  formBox_->append(*spamHint);

  sendBtn_ = Gtk::make_managed<Gtk::Button>();
  auto* sendContent = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  sendContent->set_halign(Gtk::Align::CENTER);
  spinner_ = Gtk::make_managed<Gtk::Spinner>();
  spinner_->set_halign(Gtk::Align::CENTER);
  spinner_->set_valign(Gtk::Align::CENTER);
  spinner_->set_visible(false);
  sendContent->append(*spinner_);
  sendContent->append(*Gtk::make_managed<Gtk::Label>(T_("send_reset_link_2", "Send reset link")));
  sendBtn_->set_child(*sendContent);
  sendBtn_->add_css_class("suggested-action");
  sendBtn_->add_css_class("pill");
  sendBtn_->signal_clicked().connect([this] { Send(); });
  formBox_->append(*sendBtn_);

  errorLabel_ = Gtk::make_managed<Gtk::Label>();
  errorLabel_->add_css_class("ur-error-text");
  errorLabel_->set_wrap(true);
  formBox_->append(*errorLabel_);

  card->append(*formBox_);

  // ---- sent confirmation ---------------------------------------------------------
  sentBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  sentBox_->set_visible(false);
  auto* sentTitle = MakeStepHeading(T_("reset_link_sent", "Reset link sent"));
  sentBox_->append(*sentTitle);
  auto* sentToLabel = Gtk::make_managed<Gtk::Label>(T_("reset_link_sent_to", "Reset link sent to"));
  sentToLabel->add_css_class("dim-label");
  sentBox_->append(*sentToLabel);
  sentTo_ = Gtk::make_managed<Gtk::Label>();
  sentTo_->add_css_class("ur-mono-13");
  sentTo_->set_wrap(true);
  sentBox_->append(*sentTo_);
  card->append(*sentBox_);
}

void ResetPasswordPage::Configure(const std::string& userAuth) {
  ++*epoch_;
  sending_ = false;
  rateLimitTick_.disconnect();
  rateLimit_.Clear();
  // prefill from the login page but keep it editable (arriving with an empty
  // field must not be a dead end; the mac view has the value already)
  email_->set_text(userAuth);
  errorLabel_->set_text("");
  spinner_->set_visible(false);
  spinner_->stop();
  sendBtn_->set_sensitive(true);
  email_->set_sensitive(true);
  formBox_->set_visible(true);
  sentBox_->set_visible(false);
  email_->grab_focus();
}

void ResetPasswordPage::Send() {
  if (sending_ || !rateLimit_.CanResend(MonotonicSeconds())) return;
  const std::string userAuth = TrimWhitespace(email_->get_text());
  if (userAuth.empty()) return;
  sending_ = true;
  errorLabel_->set_text("");
  spinner_->set_visible(true);
  spinner_->start();
  sendBtn_->set_sensitive(false);
  email_->set_sensitive(false);

  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.SendPasswordResetLink(userAuth, [this, epoch, issued, userAuth](VerifySendNotice notice) {
    PostToMain([this, epoch, issued, userAuth, notice] {
      if (*epoch != issued) return;
      sending_ = false;
      spinner_->set_visible(false);
      spinner_->stop();
      sendBtn_->set_sensitive(true);
      email_->set_sensitive(true);
      if (notice.transportError) {
        const ApiLine line =
            VerifySendFailedLine(notice, kResetPageSendFailedLine, kResetSendUnconfirmedLine);
        errorLabel_->set_text(T_(line.key, line.english));
        return;
      }
      if (notice.kind != VerifySendNoticeKind::Sent) {
        // the server did not send the link: say why, never "sent"
        errorLabel_->set_text(ResetSendNoticeText(notice));
        rateLimit_.Start(notice, MonotonicSeconds());
        if (!rateLimit_.CanResend(MonotonicSeconds())) {
          sendBtn_->set_sensitive(false);
          rateLimitTick_ = Glib::signal_timeout().connect_seconds(
              [this]() -> bool { return TickRateLimit(); }, 1);
        }
        return;
      }
      sentTo_->set_text(userAuth);
      formBox_->set_visible(false);
      sentBox_->set_visible(true);
    });
  });
}

bool ResetPasswordPage::TickRateLimit() {
  const int64_t now = MonotonicSeconds();
  if (!rateLimit_.CanResend(now)) {
    errorLabel_->set_text(ResetSendNoticeText(rateLimit_.NoticeAt(now)));
    return true;
  }
  errorLabel_->set_text("");
  if (!sending_) sendBtn_->set_sensitive(true);
  return false;
}

}  // namespace urnw
