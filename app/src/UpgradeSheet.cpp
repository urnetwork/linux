// SPDX-License-Identifier: MPL-2.0
#include "UpgradeSheet.hpp"
#include "ExternalLaunch.hpp"

#include "CryptoInvoiceHost.hpp"
#include "CryptoInvoiceView.hpp"
#include "PaymentMethodRow.hpp"
#include "PlanPicker.hpp"

#include <cstdio>
#include <string_view>
#include <utility>

#include <adwaita.h>
#include <gio/gio.h>

#ifdef UR_HAVE_WEBKIT
#include <algorithm>
#include <map>

#include <webkit/webkit.h>
#endif

#include <nlohmann/json.hpp>

#include "ApiFailureText.hpp"
#include "CardPaymentReport.hpp"
#include "CheckoutBridgeError.hpp"
#include "CheckoutCrashRoute.hpp"
#include "CheckoutSessionMode.hpp"
#include "ClientEvents.hpp"
#include "DisplayText.hpp"
#include "Formatters.hpp"  // LocalDateTime
#include "GuestConversion.hpp"
#include "I18n.hpp"
#include "KeyedFlow.hpp"
#include "PricePresentation.hpp"
#include "ServerRefusalText.hpp"
#include "SubscriptionState.hpp"
#include "Ui.hpp"

namespace urnw {

// ServerRefusalText.hpp reads the card payment report's refusal codes by the
// sdk's text
static_assert(std::string_view(urnet::PurchaseErrorCodeIncorrectCvc) == kPurchaseErrorIncorrectCvc);
static_assert(std::string_view(urnet::PurchaseErrorCodeCardDeclined) == kPurchaseErrorCardDeclined);
static_assert(std::string_view(urnet::PurchaseErrorCodeTrialUsed) == kPurchaseErrorTrialUsed);
static_assert(std::string_view(urnet::PurchaseErrorCodeTrialNeedsCard) == kPurchaseErrorTrialNeedsCard);
// ...and TrialQuestion.hpp has every phase the sdk's controller names
static_assert(urnet::TrialQuestionPhaseNone == trial_question::kPhaseNone);
static_assert(urnet::TrialQuestionPhaseAsking == trial_question::kPhaseAsking);
static_assert(urnet::TrialQuestionPhaseAnswering == trial_question::kPhaseAnswering);
static_assert(urnet::TrialQuestionPhaseConfirm == trial_question::kPhaseConfirm);
static_assert(urnet::TrialQuestionPhaseSubscribed == trial_question::kPhaseSubscribed);
static_assert(urnet::TrialQuestionPhaseOtherPlan == trial_question::kPhaseOtherPlan);
static_assert(urnet::TrialQuestionPhaseClosed == trial_question::kPhaseClosed);
static_assert(urnet::TrialQuestionPhaseCheckout == trial_question::kPhaseCheckout);

namespace {

constexpr const char* kStoreStripe = "stripe";

// Canonical Stripe checkout items (server/controller/subscription_stripe_
// controller.go StripeItemPro*).
constexpr const char* kItemProMonthly = "pro_monthly";
constexpr const char* kItemProYearly = "pro_yearly";

// The signed-in network's id, "" without a session. The sheet outlives a
// sign-out, and a refused card attempt is shown only to its own network.
std::string SignedInNetworkId(SdkHost& host) {
  if (!host.IsLoggedIn()) return std::string();
  const std::optional<urnet::ByJwt> byJwt = host.ParseByJwt();
  return byJwt && byJwt->NetworkId ? *byJwt->NetworkId : std::string();
}

std::optional<trial_question::Amount> AmountFromSdk(const std::optional<urnet::SubscriptionPrice>& price) {
  if (!price) return std::nullopt;
  return trial_question::Amount{price->amount_micros, price->currency};
}

trial_question::TrialQuestionView TrialQuestionFromSdk(const std::optional<urnet::TrialQuestionState>& state) {
  trial_question::TrialQuestionView view;
  if (!state) return view;
  view.phase = state->phase;
  view.titleKey = state->title_key;
  view.textKey = state->text_key;
  view.termsKey = state->terms_key;
  view.amountDue = AmountFromSdk(state->amount_due);
  view.renewPrice = AmountFromSdk(state->renew_price);
  view.otherWayKey = state->other_way_key;
  view.confirmUrl = state->confirm_url;
  view.skipTrial = state->skip_trial;
  return view;
}

// Words with their amounts, as the plan cards print a price.
std::string AmountsText(const trial_question::Copy& copy, const std::vector<trial_question::Amount>& amounts) {
  auto price = [](const trial_question::Amount& amount) {
    return subscription_state::PriceText(true, amount.amountMicros, amount.currency);
  };
  const char* words = T_(copy.key, copy.english);
  return amounts.size() == 2 ? Format(words, price(amounts[0]), price(amounts[1]))
                             : Format(words, price(amounts[0]));
}

#ifdef UR_HAVE_WEBKIT
// The ur.io bridge page (mmm/ur.io react EmbeddedCheckout.jsx): mounts
// Stripe's Embedded Checkout for the session's client_secret — the card form
// stays in Stripe's iframe, no card data ever touches the app — and hands
// control back by navigating to the redirect_link:
//   done:  urnetwork://checkout?status=complete&session_id=cs_...
//   error: urnetwork://checkout?errorCode=<code>&errorMessage=...
// (the error's code is one of urnet::CheckoutBridgeError*, CheckoutBridgeError.hpp)
// The session is redirect_on_completion "never" (CheckoutSessionMode.hpp), so
// the done hand-back comes from Stripe's onComplete on the bridge page, in
// place. The url and the hand-back are the SDK's envelope
// (urnet::buildInlineCheckoutBridgeUrl, urnet::parseCheckoutRedirect; windows
// UpgradeSheet parity). There is no
// cancel url: Stripe's embedded flow never leaves the page, so the sheet's
// own close (X) is the only way out.
// The ur.io embedded pay page (mmm/ur.io /app/pay-sheet): mounts Stripe's
// Payment Element for the payment sheet's client secret, confirms the intent,
// and hands control back by navigating to the return url (success) or posting
// {type: "ur-pay", status} to the host — the desktop forwards that message
// through a script message handler, so both signals land in the sheet. Its
// url is the SDK's (urnet::buildPaySheetUrl, windows UpgradeSheet parity), so
// the page says the first charge and its date above the form; the return url
// is the SDK's urnet::PaySheetReturnLink.
//
// The message counts only from the pay page's own top document (sdk
// pay_web_view.go). WebKitGTK does not say which frame posted a script
// message, so the handler lives in a script world of its own
// (kPayMessageWorld): the page's scripts and its frames (Stripe's, a bank's 3D
// Secure frame) cannot reach it, only the relay injected into the top frame in
// that world can. The relay takes a message the top window posted to itself
// on the pay pages' origin, and the sheet checks the top document again when
// the message arrives (urnet::isPayWebViewMessageSource).
constexpr const char* kPayReturn = "urnetwork://pay/done";
static_assert(std::string_view(urnet::PaySheetReturnLink) == kPayReturn);
constexpr const char* kPayMessageHandler = "urpay";
constexpr const char* kPayMessageWorld = "urnetwork-pay";
std::string PayMessageRelay() {
  const std::string origin = urnet::PayWebViewOrigin;
  return "window.addEventListener('message', function (e) {"
         "  if (!e || e.source !== window || e.origin !== '" + origin + "') return;"
         "  if (window.top !== window || window.location.origin !== '" + origin + "') return;"
         "  var d = e.data;"
         "  if (typeof d === 'string') { try { d = JSON.parse(d); } catch (err) { return; } }"
         "  if (!d || d.type !== 'ur-pay') return;"
         "  var h = window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.urpay;"
         "  if (h) h.postMessage(JSON.stringify(d));"
         "});";
}

std::string Escape(const std::string& s) {
  char* e = g_uri_escape_string(s.c_str(), nullptr, FALSE);
  std::string out = e ? e : s;
  if (e) g_free(e);
  return out;
}

std::map<std::string, std::string> ParseQuery(const std::string& url) {
  std::map<std::string, std::string> out;
  const size_t q = url.find('?');
  if (q == std::string::npos) return out;
  size_t i = q + 1;
  while (i < url.size()) {
    const auto amp = url.find('&', i);
    const std::string pair =
        url.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
    const auto eq = pair.find('=');
    if (eq != std::string::npos) {
      const std::string key = pair.substr(0, eq);
      std::string value = pair.substr(eq + 1);
      // the page assembles the query with URLSearchParams (form-urlencoded):
      // '+' is a space, which g_uri_unescape_string leaves alone
      std::replace(value.begin(), value.end(), '+', ' ');
      char* dec = g_uri_unescape_string(value.c_str(), nullptr);
      out[key] = dec ? std::string(dec) : value;
      if (dec) g_free(dec);
    }
    if (amp == std::string::npos) break;
    i = amp + 1;
  }
  return out;
}
#endif  // UR_HAVE_WEBKIT

}  // namespace

UpgradeSheet::UpgradeSheet(Gtk::Window& parent, SdkHost& host, SubscriptionBalanceStore& balance)
    : host_(host), balance_(balance) {
  EnsureDrawerCss();
  // the product name is never translated (the store marks it so)
  set_title("UR Pro");
  set_transient_for(parent);
  set_modal(true);
  // the onboarding's width: the payment tabs stand on one line in most languages
  set_default_size(560, -1);
  set_resizable(false);
  set_hide_on_close(true);
  // A click outside or Escape leaves two pages, and their button closes them:
  // the card page (the typed card would be lost, or the bank's check broken
  // off) and a refund code not copied or saved yet, which is shown this once.
  // And they wait for the answer to a yes to the trial question, a minute at most.
  Dismissal dismissal;
  dismissal.allowed = [this] {
    return state_ != State::Checkout &&
           !(state_ == State::Success && successRefund_->Unsaved()) &&
           !(state_ == State::TrialQuestion &&
             trial_question::HoldsSheet(trialView_, std::chrono::steady_clock::now() - answeringSince_));
  };
  CloseOnDismiss(*this, std::move(dismissal));
  BuildUi();
  // the invoice controller's changes, on the GTK loop
  invoiceSubscription_ = host_.CryptoInvoice().Subscribe([this] { OnInvoiceChanged(); });
}

UpgradeSheet::~UpgradeSheet() {
  // before any member goes: the feed and the view's map signals call back
  // into this sheet
  host_.CryptoInvoice().Unsubscribe(invoiceSubscription_);
  invoiceMapped_.disconnect();
  invoiceUnmapped_.disconnect();
  if (suspendedHandler_) g_signal_handler_disconnect(gobj(), suspendedHandler_);
  if (invoiceViewer_) host_.CryptoInvoice().RemoveVisibleViewer();
  ClosePayNowDialog();
  // a sheet that goes with its success up holds nothing after it
  ReleaseCelebration();
  EndTrialQuestion();
}

void UpgradeSheet::ReleaseCelebration() {
  if (!holdsCelebration_) return;
  holdsCelebration_ = false;
  host_.CryptoInvoice().ReleaseCelebration();
}

void UpgradeSheet::ApplyBenefits() {
  const balance_notice::Text benefits =
      balance_notice::ProBenefits(host_.CurrentHostedProxies().partOfPro);
  benefits_->set_text(T_(benefits.key, benefits.english));
}

void UpgradeSheet::BuildUi() {
  auto* root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  root->set_margin(24);
  set_child(*root);

  // ---- product options (mac UpgradeSubscriptionSheet) ------------------------
  optionsBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);

  // "Get Pro", the same heading onboarding, Android and Apple give this sheet
  auto* proTitle = Gtk::make_managed<Gtk::Label>(T_("get_pro", "Get Pro"));
  proTitle->add_css_class("title-1");
  proTitle->set_xalign(0);
  optionsBox_->append(*proTitle);

  // What UR Pro adds, under the title on every opening (owner 2026-12-21: the
  // benefits on every Get Pro sheet, "Longer, with hosted proxies"): the
  // benefits sentence every Get Pro sheet uses (balance_notice::ProBenefits,
  // pro_benefits_tooltip until hosted proxies are part of Pro); the out-of-data
  // alert keeps its own line.
  benefits_ = Gtk::make_managed<Gtk::Label>();
  benefits_->add_css_class("dim-label");
  benefits_->set_xalign(0);
  benefits_->set_wrap(true);
  benefits_->set_margin_top(8);
  optionsBox_->append(*benefits_);
  ApplyBenefits();

  // A blocked connect adds to it: upgrading must not read as the only way
  // back, so the sheet says when the free data refreshes and offers to wait
  // for it (Open).
  freeRefreshBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  freeRefreshBox_->set_margin_top(8);
  freeRefreshLabel_ = Gtk::make_managed<Gtk::Label>();
  freeRefreshLabel_->add_css_class("dim-label");
  freeRefreshLabel_->set_xalign(0);
  freeRefreshLabel_->set_wrap(true);
  freeRefreshBox_->append(*freeRefreshLabel_);
  // reserved data may come back before the refresh; used up does not
  freeRefreshKindLabel_ = Gtk::make_managed<Gtk::Label>();
  freeRefreshKindLabel_->add_css_class("dim-label");
  freeRefreshKindLabel_->set_xalign(0);
  freeRefreshKindLabel_->set_wrap(true);
  freeRefreshBox_->append(*freeRefreshKindLabel_);
  auto* waitForRefresh = Gtk::make_managed<Gtk::Button>(T_("wait_for_refresh", "Wait for refresh"));
  waitForRefresh->signal_clicked().connect([this] { set_visible(false); });
  freeRefreshBox_->append(*waitForRefresh);
  freeRefreshBox_->set_visible(false);
  optionsBox_->append(*freeRefreshBox_);
  signal_hide().connect([this] { freeRefreshTicker_.Stop(); });
  // a closed sheet is no yes to its question
  signal_hide().connect([this] { ClosePayNowDialog(); });
  signal_hide().connect([this] {
    // closed while a card checkout starts: its answer opens no browser and no
    // card page any more. A coin's invoice goes on and shows at the next open.
    if (state_ == State::Launching && !cryptoStarting_) {
      ++*epoch_;
      if (!purchaseEmitted_) {
        EmitPurchase("cancelled");
        purchaseEmitted_ = true;
      }
      SetState(State::Options);
    }
    // the timed-out notice was read, however it was closed
    if (state_ == State::TimedOut) balance_.ClearPurchaseConfirmationTimeout();
  });
  // the success was closed (Close, Escape, the window's close): the refund
  // code it showed goes from memory, and the Pro celebration it held plays
  signal_hide().connect([this] {
    if (state_ == State::Success) paidRefundCode_.clear();
    ReleaseCelebration();
    if (state_ == State::TrialQuestion) LeaveTrialQuestion();
  });

  // the plan picker the onboarding welcome page shows: yearly in the gold
  // dress with the trial, selected by default, monthly plain below it. One
  // component, so Get Pro and onboarding cannot drift.
  plans_ = Gtk::make_managed<PlanPicker>();
  plans_->set_margin_top(32);  // room for the halo
  plans_->on_select = [this](bool) {
    // a coin reads "Pay with {method}" whatever the plan (monthly is greyed
    // for it anyway)
    if (joinLabel_) joinLabel_->set_text(JoinLabel());
    ApplyPlanNote();
    ApplySkipTrial();
  };
  optionsBox_->append(*plans_);

  // the network's welcome offer while it is active (read-only: the picker's
  // yearly card already prints the first-year price; this is the deadline
  // and the terms). Issued elsewhere — the sheet never issues one.
  offerLine_ = Gtk::make_managed<OfferCard>(/*compact=*/true);
  offerLine_->set_margin_top(16);
  offerLine_->set_visible(false);
  optionsBox_->append(*offerLine_);

  // Card · USDC on Solana · Zcash · Monero · More coins, directly above the
  // button; hidden while the server lists no coin, so the sheet then looks as
  // it always did
  methodRow_ = Gtk::make_managed<PaymentMethodRow>();
  methodRow_->set_margin_top(24);
  methodRow_->on_select = [this](const std::string& method) {
    method_ = method;
    methodPicked_ = true;
    // the last choice, remembered on this device
    host_.CryptoInvoice().SetPaymentMethod(method);
    errorLabel_->set_visible(false);
    refusal_.clear();  // a refused card attempt's line went with it
    ApplyMethod();
  };
  optionsBox_->append(*methodRow_);

  joinBtn_ = Gtk::make_managed<Gtk::Button>();
  auto* joinContent = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  joinContent->set_halign(Gtk::Align::CENTER);
  joinSpinner_ = Gtk::make_managed<Gtk::Spinner>();
  joinSpinner_->set_halign(Gtk::Align::CENTER);
  joinSpinner_->set_valign(Gtk::Align::CENTER);
  joinSpinner_->set_visible(false);
  joinContent->append(*joinSpinner_);
  // only the yearly plan carries the trial: the button says what the click does
  joinLabel_ = Gtk::make_managed<Gtk::Label>(
      PlanPicker::CtaLabel(plans_->Yearly(), balance_.Tier().yearlyTrialDays));
  joinContent->append(*joinLabel_);
  joinBtn_->set_child(*joinContent);
  joinBtn_->add_css_class("suggested-action");
  joinBtn_->add_css_class("pill");
  joinBtn_->set_margin_top(24);
  joinBtn_->signal_clicked().connect([this] {
    if (crypto_pay::IsCoin(method_)) {
      // a coin buys the yearly plan, or the welcome offer while it is active
      StartCrypto(crypto_pay::CoinPlan(balance_.Offer().active));
    } else {
      StartCheckout();
    }
  });
  optionsBox_->append(*joinBtn_);

  // when the plan starts, for someone with time left that they paid for
  planNote_ = Gtk::make_managed<Gtk::Label>();
  planNote_->add_css_class("dim-label");
  planNote_->add_css_class("caption");
  planNote_->set_wrap(true);
  planNote_->set_xalign(0);
  planNote_->set_margin_top(8);
  planNote_->set_visible(false);
  optionsBox_->append(*planNote_);

  // a coin's terms under its button: one payment, no renewal, no trial
  finePrint_ = Gtk::make_managed<Gtk::Label>(
      T_("crypto_fine_print_yearly",
         "A one-time payment for a year of Pro. It doesn't renew, and there's no free trial."));
  finePrint_->add_css_class("dim-label");
  finePrint_->add_css_class("caption");
  finePrint_->set_wrap(true);
  finePrint_->set_xalign(0);
  finePrint_->set_margin_top(8);
  finePrint_->set_visible(false);
  optionsBox_->append(*finePrint_);

  skipTrialButton_ = Gtk::make_managed<SkipTrialButton>();
  skipTrialButton_->set_margin_top(16);
  skipTrialButton_->on_click = [this] { StartCheckout(/*skipTrial=*/true); };
  optionsBox_->append(*skipTrialButton_);

  errorLabel_ = Gtk::make_managed<Gtk::Label>();
  errorLabel_->add_css_class("ur-error-text");
  errorLabel_->add_css_class("caption");
  errorLabel_->set_wrap(true);
  errorLabel_->set_xalign(0);
  errorLabel_->set_visible(false);
  errorLabel_->set_margin_top(8);
  optionsBox_->append(*errorLabel_);

  auto* terms = Gtk::make_managed<Gtk::Label>();
  terms->set_markup(MarkdownLinksToPango(
      T_("by_subscribing_you_agree_to_urnetwork_s_terms",
         "By subscribing, you agree to URnetwork's [Terms and Services](https://ur.io/terms) "
         "and [Privacy Policy](https://ur.io/privacy)")));
  terms->add_css_class("dim-label");
  terms->add_css_class("caption");
  terms->set_wrap(true);
  terms->set_xalign(0);
  terms->set_margin_top(16);
  optionsBox_->append(*terms);

  root->append(*optionsBox_);

  // ---- the crypto invoice (a state of this sheet, CryptoInvoiceView) ---------
  invoiceBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  invoiceBox_->set_visible(false);
  // the invoice is taller than the options: it scrolls past a small screen
  auto* invoiceScroll = Gtk::make_managed<Gtk::ScrolledWindow>();
  invoiceScroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  invoiceScroll->set_propagate_natural_height(true);
  invoiceScroll->set_max_content_height(640);
  invoiceView_ = Gtk::make_managed<CryptoInvoiceView>();
  invoiceView_->on_refresh = [this] { host_.CryptoInvoice().Requote(); };
  invoiceView_->on_pay_another_way = [this] {
    if (!purchaseEmitted_) {
      EmitPurchase("cancelled");
      purchaseEmitted_ = true;
    }
    // with nothing received the saved invoice goes (the controller's rule)
    host_.CryptoInvoice().Dismiss();
    // back to the method row, with Card
    SelectMethod(crypto_pay::kMethodCard);
    host_.CryptoInvoice().SetPaymentMethod(crypto_pay::kMethodCard);
    SetState(State::Options);
  };
  // the invoice stays saved: Account's "Payment in progress" opens it again
  invoiceView_->on_close = [this] { set_visible(false); };
  // On screen exactly while mapped (the sheet shown in the Invoice state) and
  // not minimized: the controller polls only then (no background checks).
  invoiceMapped_ = invoiceView_->signal_map().connect([this] { SetInvoiceViewer(!Suspended()); });
  invoiceUnmapped_ = invoiceView_->signal_unmap().connect([this] { SetInvoiceViewer(false); });
#if GTK_CHECK_VERSION(4, 12, 0)
  suspendedHandler_ = g_signal_connect(
      gobj(), "notify::suspended", G_CALLBACK(+[](GObject*, GParamSpec*, gpointer data) {
        auto* self = static_cast<UpgradeSheet*>(data);
        self->SetInvoiceViewer(self->invoiceView_->get_mapped() && !self->Suspended());
      }),
      this);
#endif
  invoiceScroll->set_child(*invoiceView_);
  invoiceBox_->append(*invoiceScroll);
  root->append(*invoiceBox_);

#ifdef UR_HAVE_WEBKIT
  // ---- embedded checkout (webview swaps in over the options) -----------------
  checkoutBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  checkoutBox_->set_visible(false);
  auto* checkoutHeader = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  // the product name is never translated (the store marks it so)
  auto* checkoutTitle = Gtk::make_managed<Gtk::Label>("UR Pro");
  checkoutTitle->add_css_class("title-3");
  checkoutTitle->set_xalign(0);
  checkoutTitle->set_hexpand(true);
  checkoutHeader->append(*checkoutTitle);
  auto* checkoutClose = Gtk::make_managed<Gtk::Button>();
  checkoutClose->set_icon_name("window-close-symbolic");
  checkoutClose->add_css_class("flat");
  checkoutClose->add_css_class("circular");
  checkoutClose->set_tooltip_text(T_("close", "Close"));
  // back to the products; the abandoned embedded session just expires
  checkoutClose->signal_clicked().connect([this] {
    if (state_ == State::Checkout && !purchaseEmitted_) {
      EmitPurchase("cancelled");
      purchaseEmitted_ = true;
    }
    SetState(State::Options);
  });
  checkoutHeader->append(*checkoutClose);
  checkoutBox_->append(*checkoutHeader);
  webViewSlot_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  webViewSlot_->set_vexpand(true);
  checkoutBox_->append(*webViewSlot_);
  root->append(*checkoutBox_);

  // hidden mid-checkout (Escape / window close): drop the webview so a stale
  // payment page never lingers behind a hidden window
  signal_hide().connect([this] {
    if (state_ == State::Checkout) {
      if (!purchaseEmitted_) {
        EmitPurchase("cancelled");
        purchaseEmitted_ = true;
      }
      SetState(State::Options);
    }
  });
#endif

  // ---- the question after a free trial that didn't start (TrialQuestion.hpp) ---
  trialBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  trialBox_->set_visible(false);
  auto trialLabel = [this](const char* css) {
    auto* label = Gtk::make_managed<Gtk::Label>();
    if (css) label->add_css_class(css);
    label->set_xalign(0);
    label->set_wrap(true);
    trialBox_->append(*label);
    return label;
  };
  trialTitle_ = trialLabel("title-2");
  trialText_ = trialLabel(nullptr);
  trialTerms_ = trialLabel("dim-label");
  trialTerms_->add_css_class("caption");
  trialRing_ = Gtk::make_managed<Gtk::Spinner>();
  trialRing_->set_halign(Gtk::Align::CENTER);
  trialRing_->set_valign(Gtk::Align::CENTER);
  trialRing_->set_halign(Gtk::Align::START);
  trialRing_->set_size_request(24, 24);
  trialBox_->append(*trialRing_);
  trialStillWorking_ = trialLabel("dim-label");
  trialStillWorking_->add_css_class("caption");
  trialStillWorking_->set_text(T_(kStillWorking.key, kStillWorking.english));
  trialStillWorking_->set_visible(false);
  trialPay_ = Gtk::make_managed<Gtk::Button>();
  trialPay_->add_css_class("suggested-action");
  trialPay_->add_css_class("pill");
  trialPay_->set_margin_top(8);
  trialPay_->signal_clicked().connect([this] { RunTrialCommand(); });
  trialBox_->append(*trialPay_);
  // a new purchase by card instead (the sdk's OtherWayKey)
  trialOtherWay_ = Gtk::make_managed<Gtk::Button>();
  trialOtherWay_->add_css_class("pill");
  trialOtherWay_->signal_clicked().connect([this] {
    if (trialQuestion_ && trial_question::OtherWayFor(trialView_)) trialQuestion_->takeOtherWay();
  });
  trialBox_->append(*trialOtherWay_);
  trialNotNow_ = Gtk::make_managed<Gtk::Button>(
      T_(trial_question::kNotNow.key, trial_question::kNotNow.english));
  trialNotNow_->add_css_class("pill");
  trialNotNow_->signal_clicked().connect([this] {
    if (trialQuestion_ && trial_question::ButtonsEnabled(trialView_)) trialQuestion_->notNow();
  });
  trialBox_->append(*trialNotNow_);
  trialClose_ = Gtk::make_managed<Gtk::Button>(T_("close", "Close"));
  trialClose_->set_halign(Gtk::Align::CENTER);
  trialClose_->signal_clicked().connect([this] { set_visible(false); });
  trialBox_->append(*trialClose_);
  root->append(*trialBox_);

  // ---- waiting for the webhook ------------------------------------------------
  waitingBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  waitingBox_->set_visible(false);
  auto* waitSpinner = Gtk::make_managed<Gtk::Spinner>();
  waitSpinner->set_halign(Gtk::Align::CENTER);
  waitSpinner->set_valign(Gtk::Align::CENTER);
  waitSpinner->set_halign(Gtk::Align::CENTER);
  waitSpinner->add_css_class("ur-spinner-alone");
  waitSpinner->start();
  waitingBox_->append(*waitSpinner);
  waitingLabel_ = Gtk::make_managed<Gtk::Label>(
      T_("checkout_opened_in_browser",
         "Complete your purchase in the browser. Your plan updates here automatically once "
         "payment is confirmed."));
  waitingLabel_->add_css_class("title-3");
  waitingLabel_->set_wrap(true);
  waitingLabel_->set_justify(Gtk::Justification::CENTER);
  waitingBox_->append(*waitingLabel_);
  auto* processing = Gtk::make_managed<Gtk::Label>(
      T_("processing_subscription_balance", "Processing subscription balance..."));
  processing->add_css_class("dim-label");
  processing->add_css_class("caption");
  processing->set_justify(Gtk::Justification::CENTER);
  waitingBox_->append(*processing);
  auto* waitClose = Gtk::make_managed<Gtk::Button>(T_("close", "Close"));
  waitClose->set_halign(Gtk::Align::CENTER);
  waitClose->set_margin_top(8);
  // the poll keeps running in the store; Pro flips in the plan card regardless
  waitClose->signal_clicked().connect([this] { set_visible(false); });
  waitingBox_->append(*waitClose);
  root->append(*waitingBox_);

  // ---- success (mac PurchaseSuccessView) --------------------------------------
  successBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  successBox_->set_visible(false);
  auto* premium = Gtk::make_managed<Gtk::Label>(T_("you_re_premium", "You're premium."));
  premium->add_css_class("title-1");
  premium->set_xalign(0);
  successBox_->append(*premium);
  auto* thanks = Gtk::make_managed<Gtk::Label>(
      T_("thanks_for_building_the_new_internet_with_us",
         "Thanks for building the new internet with us"));
  thanks->add_css_class("dim-label");
  thanks->set_wrap(true);
  thanks->set_xalign(0);
  successBox_->append(*thanks);
  // the account the plan is on (SetState fills it in); hidden for a guest and
  // without a name
  successAccount_ = Gtk::make_managed<Gtk::Label>();
  successAccount_->add_css_class("dim-label");
  successAccount_->set_wrap(true);
  successAccount_->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  successAccount_->set_xalign(0);
  successAccount_->set_visible(false);
  successBox_->append(*successAccount_);
  // a coin payment's refund code, shown again while the sheet has it (SetState
  // fills it in; hidden for a card purchase and an invoice without one)
  successRefund_ = Gtk::make_managed<RefundCodeView>();
  successRefund_->set_margin_top(16);
  successBox_->append(*successRefund_);
  auto* successClose = Gtk::make_managed<Gtk::Button>(T_("close", "Close"));
  successClose->add_css_class("suggested-action");
  successClose->add_css_class("pill");
  successClose->set_margin_top(24);
  successClose->signal_clicked().connect([this] { set_visible(false); });
  successBox_->append(*successClose);
  root->append(*successBox_);

  // ---- confirmation deadline passed --------------------------------------------
  timedOutBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  timedOutBox_->set_visible(false);
  auto* clock = Gtk::make_managed<Gtk::Image>();
  clock->set_from_icon_name("alarm-symbolic");
  clock->set_pixel_size(40);
  clock->add_css_class("dim-label");
  timedOutBox_->append(*clock);
  auto* waiting = Gtk::make_managed<Gtk::Label>(T_("waiting_for_approval", "Waiting for approval"));
  waiting->add_css_class("title-3");
  waiting->set_justify(Gtk::Justification::CENTER);
  timedOutBox_->append(*waiting);
  auto* timedOutBody = Gtk::make_managed<Gtk::Label>(
      T_("purchase_confirmation_timeout",
         "We couldn't confirm your purchase yet. If you completed checkout, your plan will "
         "update automatically in a few minutes — there's no need to buy again."));
  timedOutBody->add_css_class("dim-label");
  timedOutBody->set_wrap(true);
  timedOutBody->set_justify(Gtk::Justification::CENTER);
  timedOutBox_->append(*timedOutBody);
  auto* gotIt = Gtk::make_managed<Gtk::Button>(T_("got_it", "Got it"));
  gotIt->add_css_class("suggested-action");
  gotIt->set_halign(Gtk::Align::CENTER);
  gotIt->set_margin_top(8);
  gotIt->signal_clicked().connect([this] { set_visible(false); });
  timedOutBox_->append(*gotIt);
  root->append(*timedOutBox_);
}

void UpgradeSheet::SetState(State state) {
#ifdef UR_HAVE_WEBKIT
  if (state != State::Checkout) TeardownWebView();
  checkoutBox_->set_visible(state == State::Checkout);
#endif
  if (state != state_) ClosePayNowDialog();
  if (state == State::Success && state_ != State::Success && !purchaseEmitted_) {
    purchaseEmitted_ = true;
    EmitPurchase("completed");
  }
  if (state == State::Success) {
    // the account the plan is on, read now: the sheet outlives a sign-in. The
    // sdk's rule gives "" for a guest or without a name.
    const std::optional<urnet::ByJwt> jwt =
        host_.IsLoggedIn() ? host_.ParseByJwt() : std::nullopt;
    const std::string account =
        jwt ? urnet::planAccountName(SanitizeExternalDisplayText(jwt->NetworkName),
                                     jwt->GuestMode || balance_.IsGuest())
            : std::string();
    if (account.empty()) {
      successAccount_->set_text({});
    } else {
      successAccount_->set_text(Format(T_("plan_account_name", "Account: {}"), account));
    }
    successAccount_->set_visible(!account.empty());
    // the paid invoice's refund code above Close; none for a card purchase
    successRefund_->SetCode(paidRefundCode_);
  }
  state_ = state;
  ApplyBenefits();
  optionsBox_->set_visible(state == State::Options || state == State::Launching);
  invoiceBox_->set_visible(state == State::Invoice);
  waitingBox_->set_visible(state == State::Waiting);
  successBox_->set_visible(state == State::Success);
  timedOutBox_->set_visible(state == State::TimedOut);
  trialBox_->set_visible(state == State::TrialQuestion);

  const bool launching = state == State::Launching;
  joinSpinner_->set_visible(launching);
  if (launching) {
    joinSpinner_->start();
  } else {
    joinSpinner_->stop();
  }
  joinBtn_->set_sensitive(!launching);
  skipTrialButton_->SetHeld(launching);
  plans_->set_sensitive(!launching);
  // held, not insensitive: an insensitive row would dim the coins' marks
  methodRow_->SetEnabled(!launching);
}

void UpgradeSheet::ApplyPrices() {
  const PriceTierView& tier = balance_.Tier();
  const OfferView& offer = balance_.Offer();
  if (plans_) plans_->SetPrices(tier, offer);
  if (offerLine_) {
    offerLine_->set_visible(offer.active);
    if (offer.active) offerLine_->Update(offer, tier);
  }
  ApplyPlanNote();  // a payment since moves the start too
  ApplySkipTrial();
}

void UpgradeSheet::ApplySkipTrial() {
  if (!skipTrialButton_ || !plans_) return;
  skipTrialButton_->Update(balance_.SkipTrialButtonFor(plans_->Yearly(), !crypto_pay::IsCoin(method_)),
                           balance_.Tier(), balance_.Offer());
}

void UpgradeSheet::ApplyPlanNote() {
  if (!planNote_ || !plans_) return;
  const subscription_state::Copy* note = subscription_state::BuyProNoteCopyFor(
      balance_.PlanNote(plans_->Yearly(), !crypto_pay::IsCoin(method_)));
  planNote_->set_text(note ? T_(note->key, note->english) : "");
  planNote_->set_visible(note != nullptr);
}

void UpgradeSheet::EmitPurchase(const char* outcome, const std::string& errorClass) {
  // A coin's purchase names its market as the store (§6.1, the SDK's
  // urnet::cryptoAssetMarket: solana, zcash, monero, bittensor, bitcoin,
  // ethereum) and the SDK's product for the coin (pro_yearly_<ticker>: USDC
  // and SOL share the solana store), buys the yearly plan, and has no trial;
  // the card's is Stripe's, with its plan's product.
  const bool coin = crypto_pay::IsCoin(purchaseMethod_);
  // the card attempt's plan, which a refusal landing on reopened options
  // still names whatever the cards show by then
  const bool yearly = coin || attemptYearly_;
  const PriceTierView& tier = balance_.Tier();
  const OfferView& offer = balance_.Offer();
  const bool offerPrice = coin ? purchasePlan_ == crypto_pay::kPlanYearlyOnboarding : offer.active;
  double price = yearly ? (offerPrice ? offer.firstYear : tier.yearly) : tier.monthly;
  // once a coin's invoice is quoted, the server's price is what it charges
  if (coin) {
    const crypto_pay::InvoiceView& invoice = host_.CryptoInvoice().State();
    if (invoice.asset == purchaseMethod_ && 0 < invoice.priceUsd) price = invoice.priceUsd;
  }
  const std::string store = coin ? PaymentMethodEventStore(purchaseMethod_) : kStoreStripe;
  const std::string coinProduct = coin ? PaymentMethodEventProduct(purchaseMethod_) : std::string();
  const std::string product = coinProduct.empty() ? std::string(PlanProduct(yearly)) : coinProduct;
  const bool trial = yearly && !coin && !withoutTrial_;
  const std::string out(outcome);
  // one purchase attempt (the sdk's PurchaseAttempt): its start and exactly one
  // end carry its purchase_id. A card purchase's end names its Stripe
  // subscription (the payment sheet) or checkout session, so it joins the
  // server's records; a coin's names none
  ClientEventQueue& events = host_.events();
  if (out == "started") {
    events.StartPurchase(store, product, PlanName(yearly), trial, price, tier.currency);
    return;
  }
  // the end carries what the purchase charged: an invoice's quote
  events.SetPurchaseTerms(trial, price, tier.currency);
  // a card's: the invoice its report's answer names, else the id the sheet
  // reported it by
  const std::string reportedId = paySheetActive_ ? paySheetSubscriptionId_ : checkoutSessionId_;
  const std::string storeId =
      coin ? std::string() : (cardReportStoreId_.empty() ? reportedId : cardReportStoreId_);
  if (out == "completed") {
    events.CompletePurchase(storeId);
  } else if (out == "cancelled") {
    events.CancelPurchase();
  } else {
    events.FailPurchase(errorClass, storeId);
  }
}

void UpgradeSheet::Open(bool freeRefresh) {
  // a question that waits for its answer stays: only its buttons and closing the
  // sheet answer it
  if (get_visible() && state_ == State::TrialQuestion) {
    present();
    return;
  }
  ++*epoch_;
  freeRefreshBox_->set_visible(freeRefresh);
  if (freeRefresh) {
    freeRefreshTicker_.Start([this] {
      freeRefreshLabel_->set_text(
          Format(T_("insufficient_balance_refreshes_in", "Free data refreshes in {}."),
                 FreeRefreshCountdownText()));
    });
    balance_notice::AccountBalance read;
    read.known = balance_.HasFetched();
    read.pro = balance_.IsPro();
    read.availableBytes = balance_.AvailableByteCount();
    read.openTransferBytes = balance_.PendingByteCount();
    read.fetchedAtMillis = balance_.FetchedAtMillis();
    const std::string kind =
        OutOfBalanceKindText(balance_notice::OutOfBalanceKindFor(read), balance_.PendingByteCount());
    freeRefreshKindLabel_->set_text(kind);
    freeRefreshKindLabel_->set_visible(!kind.empty());
  } else {
    freeRefreshTicker_.Stop();
  }
  errorLabel_->set_visible(false);
  // a card attempt refused while the sheet was hidden: this open shows it on
  // the options (not over a confirmation or an invoice going on); any other
  // open starts without one
  const bool showRefusal = refusalAtOpen_ && SignedInNetworkId(host_) == attemptNetwork_ &&
                           !balance_.IsPolling() &&
                           !crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State());
  refusalAtOpen_ = false;
  if (!showRefusal) {
    refusal_.clear();
    refusalReport_.reset();
  }
  cryptoStarting_ = false;
  unavailableAsset_.clear();
  methodPicked_ = false;
  ApplyPrices();
  // yearly, or the refused attempt's plan, which Try again repeats
  plans_->Select(showRefusal ? attemptYearly_ : true);
  // the method this device chose last, while the server still offers it
  RefreshMethods();
  SelectMethod(host_.CryptoInvoice().PaymentMethod());
  // resuming a still-running confirmation poll re-opens onto the waiting
  // state, and a crypto payment going on onto its invoice
  if (balance_.IsPolling()) {
    SetState(State::Waiting);
  } else if (crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {
    ShowInvoice();
  } else {
    SetState(State::Options);
    if (showRefusal) {
      ShowCardRefusal();
      AskTrialQuestion();
    }
  }
  present();
}

void UpgradeSheet::OpenCheckout(bool yearly, bool skipTrial) {
  ApplyPrices();
  // the onboarding chose the card
  RefreshMethods();
  SelectMethod(crypto_pay::kMethodCard);
  if (plans_) plans_->Select(yearly);
  if (joinLabel_) joinLabel_->set_text(PlanPicker::CtaLabel(yearly, balance_.Tier().yearlyTrialDays));
  ApplyPlanNote();
  ApplySkipTrial();
  present();
  StartCheckout(skipTrial);
}

void UpgradeSheet::OpenCryptoCheckout(const std::string& asset, const std::string& plan) {
  ++*epoch_;
  freeRefreshBox_->set_visible(false);
  freeRefreshTicker_.Stop();
  errorLabel_->set_visible(false);
  refusal_.clear();
  refusalAtOpen_ = false;
  cryptoStarting_ = false;
  unavailableAsset_.clear();
  methodPicked_ = true;  // the onboarding's row picked it
  ApplyPrices();
  plans_->Select(true);
  RefreshMethods();
  SelectMethod(asset);
  present();
  // a payment already going on is shown, never replaced by a second invoice
  if (crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {
    ShowInvoice();
    return;
  }
  SetState(State::Options);
  // the coin is still offered (else the row fell back to Card and the
  // options show it)
  if (crypto_pay::IsCoin(method_)) StartCrypto(plan);
}

void UpgradeSheet::OpenInvoice() {
  if (!crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {
    Open();
    return;
  }
  ++*epoch_;
  freeRefreshBox_->set_visible(false);
  freeRefreshTicker_.Stop();
  errorLabel_->set_visible(false);
  refusal_.clear();
  refusalAtOpen_ = false;
  cryptoStarting_ = false;
  methodPicked_ = false;
  ApplyPrices();
  plans_->Select(true);
  RefreshMethods();
  SelectMethod(host_.CryptoInvoice().State().asset);
  ShowInvoice();
  present();
}

bool UpgradeSheet::OpenPaidSuccess() {
  // a card purchase on screen (its checkout starting, paying or confirming) is
  // not interrupted: its attempt is the one the events would end
  const bool cardPurchase = state_ == State::Launching || state_ == State::Checkout ||
                            state_ == State::Waiting || state_ == State::TrialQuestion;
  if (get_visible() && cardPurchase && !crypto_pay::IsCoin(purchaseMethod_)) return false;
  const crypto_pay::InvoiceView& invoice = host_.CryptoInvoice().State();
  if (crypto_pay::StageOf(invoice) != crypto_pay::InvoiceStage::Paid) return false;
  ++*epoch_;
  freeRefreshBox_->set_visible(false);
  freeRefreshTicker_.Stop();
  errorLabel_->set_visible(false);
  refusal_.clear();
  refusalAtOpen_ = false;
  cryptoStarting_ = false;
  // the purchase the success reports: the paid invoice's coin and plan
  purchaseMethod_ = invoice.asset;
  purchasePlan_ = invoice.plan;
  purchaseEmitted_ = false;
  // a success left from an earlier purchase is left first, so this one's
  // success reports its completion (SetState reports it on the way in)
  if (state_ == State::Success) SetState(State::Options);
  // its refund code, the claim and the success, as for a payment shown here
  OnCryptoPaid();
  present();
  return true;
}

void UpgradeSheet::OpenCrypto() {
  // a payment already going on is what it opens onto, never a second invoice
  if (crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {
    OpenInvoice();
    return;
  }
  // the options on the yearly plan, or the wait of a confirmation still running
  Open();
  // a coin already, or a refused card attempt's line showing with its Try
  // again: as Open left it
  if (state_ != State::Options || crypto_pay::IsCoin(method_) || !refusal_.empty()) return;
  const std::string coin = methodRow_->FirstTabCoin();
  if (coin.empty()) return;
  SelectMethod(coin);
  // chosen for this open: a balance read keeps it while it is offered
  methodPicked_ = true;
}

// "Skip the trial and pay now" once the server refused to start the free trial (owner
// 2026-12-29): the button stays, and first says what is charged today. Whether to ask is
// the sdk's rule, whose api keeps the refused trial whichever page started it. True while
// the question is up; its yes (AnswerPayNow) starts the checkout, and any other answer
// buys nothing.
bool UpgradeSheet::AskPayNow() {
  const OfferPagePrice price = OfferPagePriceFor(true, balance_.Tier(), balance_.Offer());
  const std::optional<urnet::StripePayNowQuestion> question = PayNowQuestionNow();
  if (!question) return false;
  if (payNowDialog_ != nullptr) return true;
  const std::string today = FormatMoney(question->price_usd, price.currency);
  std::string body;
  if (question->retry_time_unix_millis != 0) {
    body = Format(T_("trial_refused_pay_time", "You can start the free trial again after {}."),
                  LocalDateTime(question->retry_time_unix_millis / 1000)) +
           "\n\n";
  }
  body += question->first_year
              ? Format(T_("trial_refused_pay_charge_offer",
                          "If you pay now, {0} is charged today for the first year, then {1} "
                          "every year."),
                       today, FormatMoney(question->renewal_usd, price.currency))
              : Format(T_("trial_refused_pay_charge",
                          "If you pay now, {} is charged today, then every year."),
                       today);
  const std::string title =
      Format(T_("trial_refused_pay_title", "Pay {} today, without the free trial?"), today);
  const std::string pay = Format(T_("trial_refused_pay_now", "Pay {} now"), today);
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(GTK_WINDOW(gobj()), title.c_str(), body.c_str());
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "wait",
                                   T_("trial_refused_wait", "Wait for the free trial"), "pay",
                                   pay.c_str(), nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "pay",
                                             ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "wait");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "wait");
  G_GNUC_END_IGNORE_DEPRECATIONS
  payNowDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&payNowDialog_));
  struct Ctx {
    UpgradeSheet* self;  // outlives the dialog (ClosePayNowDialog)
    std::optional<urnet::StripePayNowQuestion> asked;
  };
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        auto* ctx = static_cast<Ctx*>(data);
        if (g_strcmp0(response, "pay") == 0) ctx->self->AnswerPayNow(ctx->asked);
      }),
      new Ctx{this, question}, +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); },
      G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
  return true;
}

std::optional<urnet::StripePayNowQuestion> UpgradeSheet::PayNowQuestionNow() {
  const OfferPagePrice price = OfferPagePriceFor(true, balance_.Tier(), balance_.Offer());
  return host_.api().stripePayNowQuestion(price.yearPrice, price.renewal);
}

// The yes counts for this one start, and for the price and the offer it named: with
// others by now it is asked anew, and with nothing to ask any more (another account, or a
// trial that started since) nothing is bought. It is kept nowhere, so a start that doesn't
// happen leaves none for the next press.
void UpgradeSheet::AnswerPayNow(const std::optional<urnet::StripePayNowQuestion>& asked) {
  TakePayNowDialog();  // it closes by itself after its answer
  if (PayNowYesCounts(asked, PayNowQuestionNow())) {
    StartCheckout(/*skipTrial=*/true, /*payNowAgreed=*/true);
  } else {
    AskPayNow();
  }
}

GtkWidget* UpgradeSheet::TakePayNowDialog() {
  if (payNowDialog_ != nullptr) {
    g_object_remove_weak_pointer(G_OBJECT(payNowDialog_), reinterpret_cast<gpointer*>(&payNowDialog_));
  }
  return std::exchange(payNowDialog_, nullptr);
}

void UpgradeSheet::ClosePayNowDialog() {
  if (GtkWidget* dialog = TakePayNowDialog()) gtk_window_destroy(GTK_WINDOW(dialog));
}

void UpgradeSheet::StartCheckout(bool skipTrial, bool payNowAgreed) {
  // no checkout without a session (windows UpgradeSheet::BeginCheckout parity)
  if (state_ == State::Launching || !host_.IsLoggedIn()) return;
  // after a refused trial, today's charge gets a yes of its own
  if (skipTrial && !payNowAgreed && AskPayNow()) return;
  SetState(State::Launching);
  errorLabel_->set_visible(false);
  // a new attempt: an older one's refusal is no longer the sheet's to show,
  // and the button names this attempt's plan again
  ++attempt_;
  attemptYearly_ = plans_->Yearly();
  attemptNetwork_ = SignedInNetworkId(host_);
  refusal_.clear();
  refusalAtOpen_ = false;
  joinLabel_->set_text(JoinLabel());
  purchaseEmitted_ = false;
  paySheetSubscriptionId_.clear();
  checkoutSessionId_.clear();
  cardPaymentReported_ = false;
  skipTrial_ = skipTrial;
  withoutTrial_ = skipTrial;
  // read now: a webhook can make the network Pro before the pay page hands back
  proBeforeAttempt_ = balance_.IsPro();
  cardCredited_ = false;
  cardReportStoreId_.clear();
  // a card purchase's success shows no refund code
  paidRefundCode_.clear();
  purchaseMethod_ = crypto_pay::kMethodCard;
  purchasePlan_.clear();
  EmitPurchase("started");
  // A guest network whose server refuses its payment buys nothing. The owners gate their entries
  // (MainWindow::OpenUpgrade, OnboardingWindow::StartCheckout); this is a
  // guest the balance reported after the sheet opened. As for the server's
  // refusal, the sheet hides and its owner opens the conversion.
  if (balance_.SignsInFirst()) {
    RefuseForGuest();
    return;
  }
#ifdef UR_HAVE_WEBKIT
  // The inline payment sheet first, then embedded checkout — but only once a
  // webview actually exists (webkit can be present at build time and still
  // unusable at runtime). The desktop card form test's hosted_checkout arm
  // opens the hosted session first instead (CardFormHostedFirst; windows
  // UpgradeSheet::BeginCheckout parity); its purchase events carry the arm,
  // which the server stamps.
  if (!CardFormHostedFirst(balance_.ExperimentVariant(kCardFormExperimentSurface)) &&
      EnsureWebView()) {
    RequestPaymentSheet();
    return;
  }
#endif
  RequestSession(/*embedded=*/false);
}

void UpgradeSheet::RequestPaymentSheet() {
#ifdef UR_HAVE_WEBKIT
  urnet::StripePaymentSheetArgs args;
  args.plan = PlanName(plans_->Yearly());
  if (skipTrial_) args.skip_trial = true;
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.api().stripePaymentSheet(
      args, [this, epoch, issued, plan = args.plan](std::optional<urnet::StripePaymentSheetResult> result,
                                                    std::optional<std::string> err) {
        // the kind of the very error this callback was handed
        const ApiFailure failure = ApiFailureOf(err);
        PostToMain([this, epoch, issued, plan, result = std::move(result), err = std::move(err),
                    failure] {
          if (*epoch != issued) return;  // sheet was reset since
          if (state_ != State::Launching) return;
          if (result && result->error &&
              PurchaseRefusalFor(result->error->code.value_or(std::string())) ==
                  PurchaseRefusal::AddSignIn) {
            RefuseForGuest();
            return;
          }
          // the intent to confirm: the SetupIntent for the yearly plan's trial
          // (it defers the charge), the PaymentIntent for a plan charged now
          std::string clientSecret;
          if (!err && result && !result->error) {
            if (result->setup_intent_client_secret && !result->setup_intent_client_secret->empty()) {
              clientSecret = *result->setup_intent_client_secret;
            } else if (result->payment_intent_client_secret &&
                       !result->payment_intent_client_secret->empty()) {
              clientSecret = *result->payment_intent_client_secret;
            }
          }
          // the pay page for that intent, saying the first charge and (a
          // trial) its date in the app's language; "" when there is nothing
          // to confirm
          const std::string payUrl =
              clientSecret.empty() ? std::string()
                                   : urnet::buildPaySheetUrl(result, plan, ClientEventLocale());
          if (!err && result && result->error &&
              FailStartLimit(urnet::stripePaymentSheetRefusedStart(
                  result->error, plan == urnet::PlanYearly && !skipTrial_))) {
            return;
          }
          if (clientSecret.empty() || !result->publishable_key || result->publishable_key->empty() ||
              payUrl.empty()) {
            // nothing rendered yet: the embedded checkout session saves the
            // purchase, unless the server asked for a pause (LIN-15)
            if (err) std::fprintf(stderr, "[upgrade] payment sheet failed: %s\n", err->c_str());
            if (CheckoutFallthroughFor(failure.kind) == CheckoutFallthrough::Stop) {
              FailCheckoutCall(failure.kind);
              return;
            }
            RequestSession(/*embedded=*/true);
            return;
          }
          // what the finished payment is reported by (ReportCardPayment)
          paySheetSubscriptionId_ = result->subscription_id.value_or(std::string());
          OpenPaySheet(payUrl);
        });
      });
#endif
}

// A checkout leg's call failed before any answer: the line by the sdk's kind
// (busy for retry_shortly, sign in again for not_sent, else that the checkout
// may not have started and nothing was charged), never the call's text.
void UpgradeSheet::FailCheckoutCall(const std::string& kind) {
  if (!purchaseEmitted_) {
    EmitPurchase("failed", "transport");
    purchaseEmitted_ = true;
  }
  SetState(State::Options);
  const ServerRefusalText refusal = ServerRefusalTextFor(
      kind.empty() ? std::string(api_error::kFailed) : kind, std::string(),
      kCheckoutStartUnknownLine);
  errorLabel_->set_text(ServerRefusalDisplay(T_(refusal.line.key, refusal.line.english), refusal));
  errorLabel_->set_visible(true);
}

// A free trial, or any card purchase, that was started too often, by the sdk's reading of
// a leg's refusal: the sheet says when it can start again, and the attempt ends there,
// since every later leg would be refused as well. False for any other refusal.
bool UpgradeSheet::FailStartLimit(const std::optional<urnet::StripeRefusedStart>& refused) {
  if (!refused) return false;
  const bool trial = refused->line == urnet::StripeRefusedStartLineTrial;
  if (!trial && refused->line != urnet::StripeRefusedStartLineGeneral) return false;
  if (!purchaseEmitted_) {
    EmitPurchase("failed", "transport");
    purchaseEmitted_ = true;
  }
  SetState(State::Options);
  const std::string retryTime = LocalDateTime(refused->retry_time_unix_millis / 1000);
  errorLabel_->set_text(
      trial ? Format(T_("trial_refused_try_after",
                        "The free trial was started too many times in the last 24 hours. You can "
                        "start it again after {}. Nothing was charged, and you still have your "
                        "free trial."),
                     retryTime)
            : Format(T_("purchase_refused_try_after",
                        "Too many attempts. You can try again after {}. Nothing was charged."),
                     retryTime));
  errorLabel_->set_visible(true);
  return true;
}

void UpgradeSheet::RefuseForGuest() {
  if (!purchaseEmitted_) {
    EmitPurchase("failed", kPurchaseErrorCodeGuestSignInRequired);
    purchaseEmitted_ = true;
  }
  SetState(State::Options);
  hide();
  if (on_guest_sign_in_required) on_guest_sign_in_required();
}

void UpgradeSheet::RequestSession(bool embedded) {
  // reached from StartCheckout, directly or as a later leg's fallback: the
  // session may have ended, or the balance named a guest, since its gate
  if (!host_.IsLoggedIn()) {
    // windows UpgradeSheet::RequestSession parity
    if (!purchaseEmitted_) {
      EmitPurchase("failed", "transport");
      purchaseEmitted_ = true;
    }
    SetState(State::Options);
    errorLabel_->set_text(T_(kUpgradeSheetRefusalLine.key, kUpgradeSheetRefusalLine.english));
    errorLabel_->set_visible(true);
    return;
  }
  if (balance_.SignsInFirst()) {
    RefuseForGuest();
    return;
  }
  urnet::StripeCreateCheckoutSessionArgs args;
  args.item_id = plans_->Yearly() ? kItemProYearly : kItemProMonthly;
  if (skipTrial_) args.skip_trial = true;
  const CheckoutSessionMode mode = CheckoutSessionModeFor(embedded);
  args.ui_mode = mode.uiMode;
  if (!mode.redirectOnCompletion.empty()) {
    args.redirect_on_completion = mode.redirectOnCompletion;
  }
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  host_.api().createStripeCheckoutSession(
      args, [this, epoch, issued,
             embedded](std::optional<urnet::StripeCreateCheckoutSessionResult> result,
                       std::optional<std::string> err) {
        // the kind of the very error this callback was handed
        const ApiFailure failure = ApiFailureOf(err);
        if (err) std::fprintf(stderr, "[upgrade] checkout session failed: %s\n", err->c_str());
        PostToMain([this, epoch, issued, embedded, result = std::move(result),
                    err = std::move(err), failure] {
          if (*epoch != issued) return;  // sheet was reset since
          if (result && result->error &&
              PurchaseRefusalFor(result->error->code.value_or(std::string())) ==
                  PurchaseRefusal::AddSignIn) {
            // a guest network: no other session can sell it a plan either
            RefuseForGuest();
            return;
          }
          if (!err && result && result->error &&
              FailStartLimit(urnet::stripeCheckoutRefusedStart(
                  result->error, attemptYearly_ && !skipTrial_))) {
            return;
          }
          // the session this attempt goes on with, which the finished payment
          // is reported by (ReportCardPayment); a fallback's replaces it
          checkoutSessionId_ =
              result && result->session_id ? *result->session_id : std::string();
          auto fail = [this](const std::string& message) {
            if (!purchaseEmitted_) {
              EmitPurchase("failed", "transport");
              purchaseEmitted_ = true;
            }
            SetState(State::Options);
            errorLabel_->set_text(
                message.empty()
                    ? T_(kCheckoutStartUnknownLine.key, kCheckoutStartUnknownLine.english)
                    : message);
            errorLabel_->set_visible(true);
          };
          if (embedded) {
#ifdef UR_HAVE_WEBKIT
            // Any embedded failure — transport, server error, or a session
            // without a client_secret — retries once as hosted. Nothing was
            // shown yet, so no payment can be lost by switching.
            if (!err && result && !result->error && result->client_secret &&
                !result->client_secret->empty()) {
              OpenEmbedded(*result->client_secret);
            } else if (err && CheckoutFallthroughFor(failure.kind) == CheckoutFallthrough::Stop) {
              // the server asked for a pause: no hosted session now (LIN-15)
              FailCheckoutCall(failure.kind);
            } else {
              RequestSession(/*embedded=*/false);
            }
#else
            fail("");  // unreachable: embedded is never requested without webkit
#endif
            return;
          }
          // a call that failed is worded by its kind, never its text (linux
          // audit LIN-8; owner decision 5)
          if (err) {
            FailCheckoutCall(failure.kind);
            return;
          }
          if (!result) { fail(""); return; }
          if (result->error) {
            // a refusal reads as its code's line, or as the sheet's own line with
            // the server's words under it (ServerRefusalText.hpp)
            const ServerRefusalText refusal =
                ServerRefusalTextFor(result->error->code.value_or(std::string()),
                                     result->error->message, kUpgradeSheetRefusalLine);
            fail(ServerRefusalDisplay(T_(refusal.line.key, refusal.line.english), refusal));
            return;
          }
          if (!result->checkout_url || result->checkout_url->empty()) { fail(""); return; }

          // hosted checkout: hand off to the system browser, then report the
          // session (the sdk asks again while the browser payment is pending)
          // and poll so Pro flips the moment the server credits it
          // outside the app's own scope (ExternalLaunch.hpp)
          if (!ext_launch::OpenUri(*result->checkout_url)) {
            fail("");
            return;
          }
          waitingLabel_->set_text(
              T_("checkout_opened_in_browser",
                 "Complete your purchase in the browser. Your plan updates here automatically "
                 "once payment is confirmed."));
          ReportCardPayment(/*paySheet=*/false);
          balance_.StartConfirmationPolling(proBeforeAttempt_);
          SetState(State::Waiting);
        });
      });
}

void UpgradeSheet::ReportCardPayment(bool paySheet) {
  // once: the pay page can both post its result and navigate to the return url
  if (cardPaymentReported_ || !host_.IsLoggedIn()) return;
  // exactly one id; a server that answered none leaves the webhook to credit it
  urnet::VerifyStripeCheckoutArgs args;
  if (paySheet) {
    if (paySheetSubscriptionId_.empty()) return;
    args.subscription_id = paySheetSubscriptionId_;
  } else {
    if (checkoutSessionId_.empty()) return;
    args.session_id = checkoutSessionId_;
  }
  cardPaymentReported_ = true;
  // the attempt this report is for: its refusal is the sheet's to show only
  // while the sheet is still on it
  const uint64_t attempt = attempt_;
  const std::string reportedId = paySheet ? paySheetSubscriptionId_ : checkoutSessionId_;
  std::weak_ptr<bool> alive = alive_;
  host_.api().reportStripePurchase(
      args, [this, alive, attempt, reportedId](
                std::optional<urnet::VerifyStorePurchaseResult> result,
                std::optional<std::string> err) {
        // once, after the sdk's retries, which for a pending hosted checkout
        // go on for about 21 minutes. No epoch check: the payment was made
        // whatever the sheet shows now. The sheet may be gone by then.
        PostToMain([this, alive, attempt, reportedId, result = std::move(result),
                    err = std::move(err)] {
          if (!alive.lock()) return;
          if (err) std::fprintf(stderr, "[upgrade] card payment report failed: %s\n", err->c_str());
          if (!result) return;
          // the attempt's purchase events end with the invoice the answer
          // names, which the server's ledgers key the credit on
          if (attempt == attempt_) {
            cardReportStoreId_ = urnet::purchaseReportStoreId(result, reportedId);
          }
          // a refusal says why: the server's code and its English words
          const bool refused = result->error.has_value();
          const std::string code =
              refused ? result->error->code.value_or(std::string()) : std::string();
          std::fprintf(stderr, "[upgrade] card payment report: %s%s%s\n", result->status.c_str(),
                       code.empty() ? "" : " ", code.c_str());
          const bool credited = result->status == urnet::PurchaseReportStatusCredited ||
                                result->status == urnet::PurchaseReportStatusAlreadyCredited;
          switch (CardReportOutcomeFor(credited, refused)) {
            case CardReportOutcome::Credited:
              // the server holds the credit: read the balance now, which also
              // takes a timed-out wait to the success state (OnBalanceChanged)
              if (attempt == attempt_) cardCredited_ = true;
              balance_.FetchNow();
              return;
            case CardReportOutcome::Refused:
              // the server's last word on the purchase; today a yearly trial
              // whose card failed the CVC check (incorrect_cvc), or whose bank
              // declined the trial's card check (card_declined), or whose free
              // trial didn't start (trial_used, trial_needs_card): no Pro, and
              // nothing will land. The account may have had its one trial now.
              OnCardPaymentRefused(attempt, code, result->error->message, result);
              balance_.ReadTrialAgain();
              return;
            case CardReportOutcome::Confirming:
              return;  // the confirmation poll decides
          }
        });
      });
}

void UpgradeSheet::OnCardPaymentRefused(uint64_t attempt, const std::string& code,
                                        const std::string& message,
                                        std::optional<urnet::VerifyStorePurchaseResult> report) {
  const CardRefusalStage stage = RefusalStage();
  // the sheet's latest attempt, for the network signed in now
  const bool latest = attempt == attempt_ && SignedInNetworkId(host_) == attemptNetwork_;
  const CardRefusalAction action = CardRefusalActionFor(latest, stage, get_visible());
  // an older attempt's, or the sheet went on to a new checkout, an invoice
  // or a success
  if (action == CardRefusalAction::Ignore) return;
  // Final for the attempt: whatever of it might still answer is dropped, and
  // nothing goes on to another checkout path. Try again starts a new payment
  // sheet or checkout session.
  ++*epoch_;
  // Nothing will land: the confirmation this attempt started ends, without
  // the timed-out state's "no need to buy again".
  if (CardRefusalEndsConfirmation(stage)) balance_.StopConfirmationPolling();
  if (!purchaseEmitted_) {
    EmitPurchase("failed", code.empty() ? std::string("refused") : code);
    purchaseEmitted_ = true;
  }
  // the code's own line (incorrect_cvc, card_declined, a trial that didn't
  // start), else the sheet's own line with the server's words under it
  // (ServerRefusalText.hpp)
  // the person has paid: a refusal without a line of its own doesn't say
  // whether the money comes back
  const ServerRefusalText refusal =
      CardReportRefusalTextFor(code, message, urnet::stripeTrialRefusalKey(report));
  refusal_ = *refusal.line.key == '\0'
                 ? refusal.detail
                 : ServerRefusalDisplay(T_(refusal.line.key, refusal.line.english), refusal);
  refusalReport_ = std::move(report);
  if (action == CardRefusalAction::ShowAtOpen) {
    // hidden: the sheet leaves the wait now, and its next open shows the refusal
    refusalAtOpen_ = true;
    SetState(State::Options);
    return;
  }
  ShowCardRefusal();
  AskTrialQuestion();
}

void UpgradeSheet::ShowCardRefusal() {
  SetState(State::Options);
  errorLabel_->set_text(refusal_);
  errorLabel_->set_visible(true);
  // Try again, for the refused attempt's plan with the card
  joinLabel_->set_text(JoinLabel());
}

bool UpgradeSheet::AskTrialQuestion() {
  const std::optional<urnet::VerifyStorePurchaseResult> report = std::move(refusalReport_);
  refusalReport_.reset();
  if (!report || !host_.IsLoggedIn()) return false;
  EndTrialQuestion();
  try {
    trialQuestion_.emplace(urnet::newTrialQuestionViewController(host_.api()));
    if (!*trialQuestion_) trialQuestion_.reset();
  } catch (const std::exception& e) {
    g_warning("trial question: the controller could not be made: %s", e.what());
    trialQuestion_.reset();
  }
  if (!trialQuestion_) return false;
  auto epoch = trialEpoch_;
  const uint64_t issued = *epoch;
  // any thread, the one of the call that changed it included: only marshal
  trialQuestionSub_.emplace(trialQuestion_->addTrialQuestionListener([this, epoch, issued] {
    PostToMain([this, epoch, issued] {
      if (*epoch != issued || !trialQuestion_) return;
      try {
        ApplyTrialQuestion(TrialQuestionFromSdk(trialQuestion_->getState()));
      } catch (const std::exception& e) {
        g_warning("trial question: the state could not be read: %s", e.what());
      }
    });
  }));
  // the sdk's rule: false for a report without a question it can ask
  if (!trialQuestion_->open(report)) {
    EndTrialQuestion();
    return false;
  }
  trialSubscriptionId_ = report->trial_question ? report->trial_question->subscription_id : std::string();
  ApplyTrialQuestion(TrialQuestionFromSdk(trialQuestion_->getState()));
  return true;
}

void UpgradeSheet::ApplyTrialQuestion(trial_question::TrialQuestionView view) {
  if (!trialQuestion_) return;
  const bool confirm = trial_question::OpensConfirmation(trialView_, view);
  if (view.phase != trialView_.phase) g_message("trial question: %s", view.phase.c_str());
  if (trial_question::Answering(view) != trial_question::Answering(trialView_)) {
    SetTrialAnswering(trial_question::Answering(view));
  }
  trialView_ = std::move(view);
  switch (trial_question::EndFor(trialView_)) {
    case trial_question::End::Subscribed:
      // paid: a purchase of its own, without free days, confirmed as a finished
      // checkout's (its credit is the server's answer already)
      EndTrialQuestion();
      ++attempt_;
      refusal_.clear();
      proBeforeAttempt_ = balance_.IsPro();
      cardCredited_ = true;
      cardReportStoreId_ = trialSubscriptionId_;
      withoutTrial_ = true;
      purchaseEmitted_ = false;
      EmitPurchase("started");
      errorLabel_->set_visible(false);
      waitingLabel_->set_text(T_("processing_payment", "Processing payment"));
      balance_.StartConfirmationPolling(proBeforeAttempt_);
      SetState(State::Waiting);
      balance_.FetchNow();
      return;
    case trial_question::End::OtherPlan: {
      // another plan pays for the account by now, and nothing was charged
      EndTrialQuestion();
      refusal_.clear();
      SetState(State::Options);
      const ServerRefusalText words =
          ServerRefusalTextFor("already_subscribed", std::string(), kUpgradeSheetRefusalLine);
      errorLabel_->set_text(T_(words.line.key, words.line.english));
      errorLabel_->set_visible(true);
      joinLabel_->set_text(JoinLabel());
      balance_.FetchNow();
      return;
    }
    case trial_question::End::Checkout: {
      // the way to pay is chosen anew: the yearly plan by card, with its trial
      // or, after a payment that couldn't be charged, at once
      const bool skipTrial = trialView_.skipTrial;
      EndTrialQuestion();
      SetState(State::Options);
      SelectMethod(crypto_pay::kMethodCard);
      plans_->Select(true);
      StartCheckout(skipTrial);
      return;
    }
    case trial_question::End::Stay:
      break;
  }
  SetState(State::TrialQuestion);
  RenderTrialQuestion();
  // the bank's page, once; the button opens it again
  if (confirm) OpenTrialConfirmation();
}

void UpgradeSheet::SetTrialAnswering(bool answering) {
  trialSlow_.disconnect();
  trialStillWorking_->set_visible(false);
  if (!answering) return;
  answeringSince_ = std::chrono::steady_clock::now();
  trialSlow_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        trialStillWorking_->set_visible(true);
        return false;  // one shot
      },
      static_cast<unsigned int>(keyed::DefaultSettings().slowNoticeMs));
}

void UpgradeSheet::RenderTrialQuestion() {
  auto set = [](Gtk::Label* label, const std::string& text) {
    label->set_text(text);
    label->set_visible(!text.empty());
  };
  const trial_question::Copy* title = trial_question::TitleFor(trialView_);
  set(trialTitle_, title ? T_(title->key, title->english) : "");
  const trial_question::Copy& text = trial_question::TextFor(trialView_);
  set(trialText_, T_(text.key, text.english));
  const std::optional<trial_question::Terms> terms = trial_question::TermsFor(trialView_);
  set(trialTerms_, terms ? AmountsText(terms->copy, terms->amounts) : std::string());

  const bool answering = trial_question::Answering(trialView_);
  trialRing_->set_visible(answering);
  if (answering) {
    trialRing_->start();
  } else {
    trialRing_->stop();
  }

  // the amount in the button is what it charges
  const bool pays = trial_question::CommandFor(trialView_) != trial_question::Command::None;
  if (pays) trialPay_->set_label(AmountsText(plan_change::kPay, {*trialView_.amountDue}));
  trialPay_->set_visible(pays);
  const bool enabled = trial_question::ButtonsEnabled(trialView_);
  trialPay_->set_sensitive(enabled);
  trialNotNow_->set_sensitive(enabled);
  // Not now is the way out of the question, and Close once it is over
  const trial_question::Copy* otherWay = trial_question::OtherWayFor(trialView_);
  if (otherWay) trialOtherWay_->set_label(T_(otherWay->key, otherWay->english));
  trialOtherWay_->set_visible(otherWay != nullptr);
  const bool open = trial_question::Open(trialView_);
  trialNotNow_->set_visible(open);
  trialClose_->set_visible(!open);
}

void UpgradeSheet::RunTrialCommand() {
  if (!trialQuestion_ || !trial_question::ButtonsEnabled(trialView_)) return;
  switch (trial_question::CommandFor(trialView_)) {
    case trial_question::Command::Subscribe:
      trialQuestion_->subscribe();
      return;
    case trial_question::Command::Confirm:
      OpenTrialConfirmation();
      return;
    case trial_question::Command::None:
      return;
  }
}

void UpgradeSheet::OpenTrialConfirmation() {
  if (trialView_.confirmUrl.empty()) return;
  // the button opens it again; the link is the payment's own and never logged
  if (!ext_launch::OpenUri(trialView_.confirmUrl)) {
    g_warning("trial question: the bank's page did not open");
  }
}

void UpgradeSheet::EndTrialQuestion() {
  ++*trialEpoch_;
  trialSlow_.disconnect();
  // the listener first: nothing is posted for the controller that closes
  trialQuestionSub_.reset();
  if (!trialQuestion_) return;
  try {
    trialQuestion_->close();
  } catch (const std::exception& e) {
    g_warning("trial question: the controller could not be closed: %s", e.what());
  }
  trialQuestion_.reset();
}

void UpgradeSheet::LeaveTrialQuestion() {
  if (trialQuestion_ && trial_question::ClosingSaysNo(trialView_)) trialQuestion_->notNow();
  EndTrialQuestion();
  // asked once: the next open starts on its plans, with whatever plan the answer
  // on its way brings
  refusal_.clear();
  errorLabel_->set_visible(false);
  SetState(State::Options);
  balance_.FetchNow();
}

CardRefusalStage UpgradeSheet::RefusalStage() const {
  switch (state_) {
    case State::TrialQuestion:  // an older attempt's: the question is the latest's
    case State::Options:
      return CardRefusalStage::Options;
    case State::Launching:
      return CardRefusalStage::Starting;
    case State::Checkout:
    case State::Invoice:
      return CardRefusalStage::Paying;
    case State::Waiting:
      return CardRefusalStage::Waiting;
    case State::TimedOut:
      return CardRefusalStage::TimedOut;
    case State::Success:
      return CardRefusalStage::Success;
  }
  return CardRefusalStage::Success;
}

#ifdef UR_HAVE_WEBKIT

bool UpgradeSheet::EnsureWebView() {
  if (webView_) return true;
  // The payment pages get a network session of their own, made with this view
  // and gone with it. It accepts third-party cookies, which WebKitGTK's
  // default policy refuses: a bank's 3D Secure challenge runs in a frame
  // inside Stripe's frame on ur.io, and a challenge page that keeps its
  // session in a cookie fails without it, and the card with it. Ephemeral,
  // so nothing the pages store outlives the view, which each checkout attempt
  // makes anew. No other view shares it, and the default session keeps the
  // default policy.
  WebKitNetworkSession* session = webkit_network_session_new_ephemeral();
  webkit_cookie_manager_set_accept_policy(webkit_network_session_get_cookie_manager(session),
                                          WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS);
  GtkWidget* view =
      GTK_WIDGET(g_object_new(WEBKIT_TYPE_WEB_VIEW, "network-session", session, nullptr));
  g_object_unref(session);  // the view holds its own reference
  if (!view) return false;  // webkit unusable at runtime -> hosted checkout
  webView_ = view;
  // the pay page's posted {type:"ur-pay"} message: the relay in the pay
  // world's top frame forwards it to the handler in the same world, so the
  // sheet hears it even when the page does not navigate to the return url,
  // and hears no frame's and no other page's
  if (WebKitUserContentManager* ucm = webkit_web_view_get_user_content_manager(WEBKIT_WEB_VIEW(view))) {
    g_signal_connect(ucm, "script-message-received::urpay",
                     G_CALLBACK(+[](WebKitUserContentManager*, JSCValue* value, gpointer data) {
                       auto* self = static_cast<UpgradeSheet*>(data);
                       if (!value || !jsc_value_is_string(value) || !self->webView_) return;
                       // the top document showing as the message arrives
                       const char* shown = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(self->webView_));
                       if (!urnet::isPayWebViewMessageSource(shown ? shown : "")) return;
                       char* text = jsc_value_to_string(value);
                       const std::string json = text ? text : "";
                       if (text) g_free(text);
                       self->HandlePayMessage(json);
                     }),
                     this);
    webkit_user_content_manager_register_script_message_handler(ucm, kPayMessageHandler,
                                                                kPayMessageWorld);
    const std::string relay = PayMessageRelay();
    WebKitUserScript* bridge = webkit_user_script_new_for_world(
        relay.c_str(), WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
        WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, kPayMessageWorld, nullptr, nullptr);
    webkit_user_content_manager_add_script(ucm, bridge);
    webkit_user_script_unref(bridge);
  }
  // the page color while the page loads, so the sheet shows no flash of
  // another color before the checkout page draws
  const Rgba ground = kUrBackground;
  GdkRGBA bg;
  bg.red = static_cast<float>(ground.r);
  bg.green = static_cast<float>(ground.g);
  bg.blue = static_cast<float>(ground.b);
  bg.alpha = 1.0f;
  webkit_web_view_set_background_color(WEBKIT_WEB_VIEW(view), &bg);
  gtk_widget_set_vexpand(view, TRUE);
  gtk_widget_set_size_request(view, -1, 560);

  // Signal handlers never touch the view synchronously: the members they call
  // defer through PostToMain, because tearing the webview down from inside its
  // own signal emission would free the emitter under itself.
  g_signal_connect(
      view, "decide-policy",
      G_CALLBACK(+[](WebKitWebView* webView, WebKitPolicyDecision* decision,
                     WebKitPolicyDecisionType type, gpointer data) -> gboolean {
        auto* self = static_cast<UpgradeSheet*>(data);
        if (type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
            type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
          return FALSE;  // responses etc: default handling
        }
        auto* nav = WEBKIT_NAVIGATION_POLICY_DECISION(decision);
        WebKitNavigationAction* action =
            webkit_navigation_policy_decision_get_navigation_action(nav);
        WebKitURIRequest* request = action ? webkit_navigation_action_get_request(action) : nullptr;
        const char* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
        if (!uri) {
          webkit_policy_decision_ignore(decision);  // nothing to load
          return TRUE;
        }
        // the top document, until a navigation the page starts commits
        const char* shown = webkit_web_view_get_uri(webView);
        const std::string document = shown ? shown : "";
        if (type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
          // a window (target=_blank: Stripe's terms/privacy) is never a web
          // view of its own: an app link from the pay pages hands back, a web
          // or mail link goes to the system browser, anything else nowhere
          webkit_policy_decision_ignore(decision);
          const std::string route =
              urnet::payWebViewNavigationFor(uri, document, /*userLink=*/true);
          if (route == urnet::PayWebViewNavigationHandBack) {
            self->HandleCheckoutCallback(uri);
          } else if (route != urnet::PayWebViewNavigationRefuse &&
                     urnet::isPayWebViewSystemBrowserUri(uri)) {
            // never in the web view's own (exempt) scope: ExternalLaunch.hpp
            ext_launch::OpenUri(uri);
          }
          return TRUE;
        }
        // The sdk's rules (urnet::payWebViewNavigationFor, sdk
        // pay_web_view.go). WebKitGTK asks here for the top document's
        // navigations and its frames' alike and does not say which, so none
        // counts as a link the user followed (a bank's 3D Secure frame keeps
        // its own links): https loads, an app link hands back only while the
        // top document is the pay pages', and no other scheme loads.
        const std::string route = urnet::payWebViewNavigationFor(uri, document, /*userLink=*/false);
        if (route == urnet::PayWebViewNavigationLoad) return FALSE;
        webkit_policy_decision_ignore(decision);
        // the checkout page handing control back — never a real navigation
        if (route == urnet::PayWebViewNavigationHandBack) self->HandleCheckoutCallback(uri);
        return TRUE;
      }),
      this);
  g_signal_connect(view, "load-changed",
                   G_CALLBACK(+[](WebKitWebView*, WebKitLoadEvent event, gpointer data) {
                     if (event == WEBKIT_LOAD_FINISHED) {
                       static_cast<UpgradeSheet*>(data)->pageLoaded_ = true;
                     }
                   }),
                   this);
  g_signal_connect(
      view, "load-failed",
      G_CALLBACK(+[](WebKitWebView*, WebKitLoadEvent, char* failingUri, GError* error,
                     gpointer data) -> gboolean {
        // our own decide-policy ignore() lands here too; those are not failures
        if (failingUri && g_str_has_prefix(failingUri, "urnetwork://")) return TRUE;
        if (g_error_matches(error, WEBKIT_POLICY_ERROR,
                            WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE) ||
            g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED)) {
          return TRUE;
        }
        static_cast<UpgradeSheet*>(data)->OnCheckoutLoadFailed();
        return TRUE;  // the sheet handles it; no webkit error page
      }),
      this);
  g_signal_connect(view, "web-process-terminated",
                   G_CALLBACK(+[](WebKitWebView*, WebKitWebProcessTerminationReason,
                                  gpointer data) {
                     static_cast<UpgradeSheet*>(data)->OnWebProcessTerminated();
                   }),
                   this);

  gtk_box_append(webViewSlot_->gobj(), view);
  return true;
}

void UpgradeSheet::OpenPaySheet(const std::string& url) {
  if (!EnsureWebView()) {  // torn down since the request went out
    RequestSession(/*embedded=*/true);
    return;
  }
  pageLoaded_ = false;
  webFallbackTried_ = false;
  paySheetActive_ = true;
  SetState(State::Checkout);
  webkit_web_view_load_uri(WEBKIT_WEB_VIEW(webView_), url.c_str());
}

void UpgradeSheet::HandlePayMessage(const std::string& json) {
  // deferred: this arrives from the web view's own signal emission
  PostToMain([this, json] {
    if (state_ != State::Checkout || !paySheetActive_) return;
    nlohmann::json message = nlohmann::json::parse(json, nullptr, false);
    if (!message.is_object()) return;
    const std::string status = message.value("status", std::string());
    if (status == "succeeded" || status == "complete" || status == "processing" || status == "ok") {
      HandleCheckoutCallback(std::string(kPayReturn));
      return;
    }
    if (status == "cancelled" || status == "canceled") {
      EmitPurchase("cancelled");
      purchaseEmitted_ = true;
      SetState(State::Options);
      return;
    }
    const std::string detail = message.value("message", std::string());
    HandleCheckoutCallback("urnetwork://pay/error?errorMessage=" + Escape(detail));
  });
}

void UpgradeSheet::OpenEmbedded(const std::string& clientSecret) {
  if (!EnsureWebView()) {  // torn down since the request went out
    RequestSession(/*embedded=*/false);
    return;
  }
  pageLoaded_ = false;
  webFallbackTried_ = false;
  paySheetActive_ = false;
  // the session is "never" (CheckoutSessionModeFor(true)): the bridge hands
  // back from Stripe's onComplete
  const std::string url = urnet::buildInlineCheckoutBridgeUrl(clientSecret);
  SetState(State::Checkout);
  webkit_web_view_load_uri(WEBKIT_WEB_VIEW(webView_), url.c_str());
}

void UpgradeSheet::HandleCheckoutCallback(const std::string& uri) {
  // deferred: this arrives mid "decide-policy" emission
  PostToMain([this, uri] {
    // the checkout bridge's hand-back is the SDK's envelope; the pay page's
    // (urnetwork://pay/done, urnetwork://pay/error?errorMessage=) is this sheet's
    const bool checkoutRedirect = urnet::isCheckoutRedirect(uri);
    bool complete = false;
    std::string sessionId;
    std::string errorCode;
    std::string errorMessage;
    if (checkoutRedirect) {
      try {
        if (auto redirect = urnet::parseCheckoutRedirect(uri)) {
          complete = redirect->Complete;
          sessionId = redirect->SessionId;
          errorCode = redirect->ErrorCode;
          errorMessage = redirect->ErrorMessage;
        }
      } catch (...) {
        // a malformed hand-back: an error with no message of its own
      }
    } else {
      complete = uri.rfind(kPayReturn, 0) == 0;
      const auto params = ParseQuery(uri);
      if (const auto message = params.find("errorMessage"); message != params.end()) {
        errorMessage = message->second;
      }
    }
    if (complete) {
      // paid in the webview — a client saying "I paid" is not evidence, so the
      // report hands the server the payment's id to read back from Stripe (the
      // session the bridge names, else the one it was opened with), and the
      // confirmation poll shows the result exactly like hosted
      if (!sessionId.empty()) checkoutSessionId_ = sessionId;
      ReportCardPayment(/*paySheet=*/!checkoutRedirect);
      waitingLabel_->set_text(T_("processing_payment", "Processing payment"));
      balance_.StartConfirmationPolling(proBeforeAttempt_);
      SetState(State::Waiting);
      return;
    }
    if (state_ != State::Checkout) return;  // stale error after close
    EmitPurchase("failed", paySheetActive_ ? "payment_sheet" : "checkout");
    purchaseEmitted_ = true;
    SetState(State::Options);
    // the page's code in this app's words when it knows it, else whether money
    // moved, with the page's text under it
    const CheckoutFailureText failure =
        CheckoutFailureTextFor(errorCode, errorMessage, /*payPage=*/!checkoutRedirect);
    errorLabel_->set_text(ServerRefusalDisplay(T_(failure.key, failure.english),
                                               {{failure.key, failure.english}, failure.pageText}));
    errorLabel_->set_visible(true);
  });
}

void UpgradeSheet::OnCheckoutLoadFailed() {
  // The checkout page could not load at all (offline webview, missing web
  // process, TLS failure). Nothing rendered, so nothing was paid — the hosted
  // flow can still save the purchase. Once per checkout attempt.
  if (pageLoaded_ || webFallbackTried_ || state_ != State::Checkout) return;
  webFallbackTried_ = true;
  const bool fromPaySheet = paySheetActive_;
  PostToMain([this, fromPaySheet] {
    if (state_ != State::Checkout) return;  // closed in the meantime
    SetState(State::Launching);             // tears the webview down
    // the pay page failing falls back to the embedded checkout page; that
    // failing falls back to the browser
    RequestSession(/*embedded=*/fromPaySheet);
  });
}

void UpgradeSheet::OnWebProcessTerminated() {
  // deferred: this arrives from the view's own signal emission, and every
  // route below tears the dead view down
  PostToMain([this] {
    if (state_ != State::Checkout) return;
    switch (RouteCheckoutCrash(pageLoaded_, webFallbackTried_)) {
      case CheckoutCrashRoute::ConfirmPayment:
        // died after the form rendered: the card may have been charged with
        // only the hand-back lost. Confirm with the server rather than
        // inviting a second purchase.
        waitingLabel_->set_text(
            T_("checkout_interrupted_confirming",
               "The checkout view closed unexpectedly. If your payment went through, your plan "
               "updates here automatically — there's no need to buy again."));
        ReportCardPayment(/*paySheet=*/paySheetActive_);
        balance_.StartConfirmationPolling(proBeforeAttempt_);
        SetState(State::Waiting);
        return;
      case CheckoutCrashRoute::RetryCheckout:
        // died before the page rendered: nothing was paid, the next checkout
        // path can still save the purchase
        OnCheckoutLoadFailed();
        return;
      case CheckoutCrashRoute::ShowError:
        if (!purchaseEmitted_) {
          EmitPurchase("failed", paySheetActive_ ? "payment_sheet" : "checkout");
          purchaseEmitted_ = true;
        }
        SetState(State::Options);
        // no page rendered in this attempt: nothing was paid
        errorLabel_->set_text(T_(kUpgradeSheetRefusalLine.key, kUpgradeSheetRefusalLine.english));
        errorLabel_->set_visible(true);
        return;
    }
  });
}

void UpgradeSheet::TeardownWebView() {
  if (!webView_) return;
  GtkWidget* view = webView_;
  webView_ = nullptr;
  pageLoaded_ = false;
  webFallbackTried_ = false;
  // deferred: teardown is reached from inside the view's own signal handlers,
  // and unparenting destroys the view. The slot outlives the sheet's states.
  // held until then: the sheet can be gone first, and its slot with it
  GtkBox* slot = webViewSlot_->gobj();
  g_object_ref(slot);
  g_object_ref(view);
  PostToMain([slot, view] {
    if (gtk_widget_get_parent(view) == GTK_WIDGET(slot)) gtk_box_remove(slot, view);
    g_object_unref(view);
    g_object_unref(slot);
  });
}

#endif  // UR_HAVE_WEBKIT

void UpgradeSheet::OnBalanceChanged() {
  // The prices and the trial can change with any fetch (the trial lands once
  // the server's Stripe prices answer): reprinted while the options show.
  if (state_ == State::Options) {
    ApplyPrices();
    joinLabel_->set_text(JoinLabel());
  }
  // The coins the server lists can change with any fetch: the row follows
  // while the options are what is on screen, keeping a method picked in this
  // open when it is still offered.
  if (state_ == State::Options && RefreshMethods()) {
    SelectMethod(methodPicked_ ? method_ : host_.CryptoInvoice().PaymentMethod());
  }
  // TimedOut is NOT terminal: a Pro-confirming snapshot can land after the
  // confirmation deadline gave up (the store falls back to the background
  // poll, and every window re-show fetches) — the purchase did go through,
  // so recover straight to the success state.
  // An account that already was Pro waits for its payment's credit: Pro alone
  // says nothing about it.
  const bool confirmed =
      CardPaymentConfirmed(proBeforeAttempt_, cardCredited_, balance_.IsPro());
  if (confirmed && (state_ == State::Waiting || state_ == State::TimedOut)) {
    SetState(State::Success);
    // the poll of an account that already was Pro doesn't end on Pro
    if (proBeforeAttempt_) balance_.StopConfirmationPolling();
    return;
  }
  if (state_ == State::Waiting && balance_.PurchaseConfirmationTimedOut()) {
    SetState(State::TimedOut);
  }
}

// ---- crypto (mmm/ZCASH-CONTRACT.md §6.1, §6.2) -------------------------------------------

bool UpgradeSheet::RefreshMethods() {
  return methodRow_->SetTabs(balance_.PaymentTabs(crypto_pay::CoinPlan(balance_.Offer().active)));
}

void UpgradeSheet::SelectMethod(const std::string& method) {
  methodRow_->Select(method);
  method_ = methodRow_->Selected();
  ApplyMethod();
}

void UpgradeSheet::ApplyMethod() {
  const bool coin = crypto_pay::IsCoin(method_);
  // Monthly is card only: a coin greys it out and buys the yearly plan, once,
  // with no trial and no renewal (no such wording while it is selected)
  plans_->SetMonthlyAllowed(!coin);
  plans_->SetCardTermsShown(!coin);
  if (coin && !plans_->Yearly()) plans_->Select(true);
  joinLabel_->set_text(JoinLabel());
  finePrint_->set_visible(coin);
  ApplyPlanNote();
  ApplySkipTrial();
  if (offerLine_) offerLine_->SetCardTermsShown(!coin);
  // a coin that could not be quoted stays selectable for a retry
  methodRow_->SetUnavailable(coin && method_ == unavailableAsset_);
}

Glib::ustring UpgradeSheet::JoinLabel() const {
  if (crypto_pay::IsCoin(method_)) {
    return Format(T_("crypto_pay_button", "Pay with {}"), PaymentMethodName(method_).raw());
  }
  // a refused card attempt's line is showing: the button tries its plan again,
  // with a new payment sheet or checkout session
  if (!refusal_.empty() && plans_->Yearly() == attemptYearly_) return T_("try_again", "Try again");
  // only the yearly plan carries the trial: the button says what the click does
  return PlanPicker::CtaLabel(plans_->Yearly(), balance_.Tier().yearlyTrialDays);
}

void UpgradeSheet::StartCrypto(const std::string& plan) {
  if (state_ == State::Launching) return;
  // One invoice at a time (CONTRACT §6.2.1): a payment going on is shown,
  // never replaced by a second invoice the app would lose track of.
  if (crypto_pay::InvoiceInProgress(host_.CryptoInvoice().State())) {
    ShowInvoice();
    return;
  }
  SetState(State::Launching);
  errorLabel_->set_visible(false);
  // a new attempt: an earlier card attempt's refusal is no longer the sheet's
  ++attempt_;
  refusal_.clear();
  refusalAtOpen_ = false;
  purchaseEmitted_ = false;
  purchaseMethod_ = method_;
  purchasePlan_ = plan;
  // the code of an earlier invoice is not this one's
  paidRefundCode_.clear();
  EmitPurchase("started");
  // set before the call: the controller reports "starting" at once
  cryptoStarting_ = true;
  if (!host_.CryptoInvoice().StartInvoice(method_, plan)) {
    // no controller (no session to start one with)
    cryptoStarting_ = false;
    crypto_pay::InvoiceView failed;
    failed.phase = crypto_pay::kPhaseFailed;
    failed.asset = method_;
    OnCryptoStartFailed(failed);
  }
}

void UpgradeSheet::ShowInvoice() {
  const crypto_pay::InvoiceView& invoice = host_.CryptoInvoice().State();
  // the purchase the events describe, also for an invoice resumed from an
  // earlier run: its completion is reported once, when it is paid here
  purchaseMethod_ = invoice.asset;
  purchasePlan_ = invoice.plan;
  purchaseEmitted_ = false;
  invoiceView_->Render(invoice);
  SetState(State::Invoice);
}

void UpgradeSheet::OnInvoiceChanged() {
  // A hidden sheet waits for its next open, which reads the invoice afresh.
  // Only the sheet on screen acts on a change, so a payment is completed once.
  if (!get_visible()) return;
  const crypto_pay::InvoiceView& invoice = host_.CryptoInvoice().State();
  const crypto_pay::InvoiceStage stage = crypto_pay::StageOf(invoice);
  if (state_ == State::Launching && cryptoStarting_) {
    switch (stage) {
      case crypto_pay::InvoiceStage::Starting:
        return;  // the quote is on its way
      case crypto_pay::InvoiceStage::Open:
        cryptoStarting_ = false;
        unavailableAsset_.clear();
        ShowInvoice();
        return;
      case crypto_pay::InvoiceStage::Paid:
        // the network's open invoice for the same coin and plan, paid already
        cryptoStarting_ = false;
        OnCryptoPaid();
        return;
      case crypto_pay::InvoiceStage::Failed:
        cryptoStarting_ = false;
        OnCryptoStartFailed(invoice);
        return;
      case crypto_pay::InvoiceStage::None:
        cryptoStarting_ = false;
        SetState(State::Options);
        return;
    }
  }
  if (state_ != State::Invoice) return;
  switch (stage) {
    case crypto_pay::InvoiceStage::Paid:
      OnCryptoPaid();
      return;
    case crypto_pay::InvoiceStage::None:
      // dismissed (Pay another way) or signed out: back to the options, with Card
      SelectMethod(crypto_pay::kMethodCard);
      SetState(State::Options);
      return;
    case crypto_pay::InvoiceStage::Starting:
    case crypto_pay::InvoiceStage::Open:
    case crypto_pay::InvoiceStage::Failed:
      invoiceView_->Render(invoice);
      return;
  }
}

void UpgradeSheet::OnCryptoStartFailed(const crypto_pay::InvoiceView& invoice) {
  switch (crypto_pay::StartRefusalFor(invoice.errorCode, true)) {
    case crypto_pay::StartRefusal::GuestSignIn:
      // a legacy guest: the conversion first, like a refused card checkout
      RefuseForGuest();
      return;
    case crypto_pay::StartRefusal::Unavailable:
      if (!purchaseEmitted_) {
        EmitPurchase("failed", invoice.errorCode);
        purchaseEmitted_ = true;
      }
      // "Temporarily unavailable" under the row; the coin stays selected
      unavailableAsset_ = invoice.asset.empty() ? method_ : invoice.asset;
      SetState(State::Options);
      ApplyMethod();
      return;
    case crypto_pay::StartRefusal::Other:
    case crypto_pay::StartRefusal::None: {
      if (!purchaseEmitted_) {
        EmitPurchase("failed", invoice.errorCode.empty() ? std::string("transport")
                                                         : invoice.errorCode);
        purchaseEmitted_ = true;
      }
      SetState(State::Options);
      // rate limited, offer unavailable or start failed: that nothing was
      // charged, with the server's words under it when it has no line of its
      // own (ServerRefusalText.hpp)
      // a start whose call failed carries the sdk's kind as its code (sdk
      // CryptoInvoiceViewController), worded alone: errorMessage is for the
      // log (linux audit LIN-8)
      const ServerRefusalText refusal =
          CryptoStartFailureTextFor(invoice.errorCode, invoice.errorMessage);
      errorLabel_->set_text(
          ServerRefusalDisplay(T_(refusal.line.key, refusal.line.english), refusal));
      errorLabel_->set_visible(true);
      return;
    }
  }
}

void UpgradeSheet::OnCryptoPaid() {
  const crypto_pay::InvoiceView& invoice = host_.CryptoInvoice().State();
  // The paid invoice's refund code, read now, while the state still carries
  // it (nothing dismisses a paid invoice here): the success shows it again
  // above Close (ur.io's UpgradeSheet), since the payment is unlinked from the
  // account once it is final and the code is then the only way to a refund.
  // "" for an invoice without one: the success looks as it did.
  paidRefundCode_ = crypto_pay::PaidRefundCode(invoice);
  // Delivered once: this sheet claims the invoice, and a surface that already
  // delivered it reported its completion (the main window's sheet, for a
  // payment no sheet showed as it was credited)
  if (!host_.CryptoInvoice().ClaimPaid(invoice.intentId)) purchaseEmitted_ = true;
  // The Pro celebration waits until the buyer closes the success that shows
  // the code (ur.io, apple, android), held before the balance is read again,
  // which goes on at once. Without a code it plays as it always did.
  if (!paidRefundCode_.empty() && !holdsCelebration_) {
    holdsCelebration_ = true;
    host_.CryptoInvoice().HoldCelebration();
  }
  // the paid invoice is this payment's confirmation: a wait the sheet opens
  // onto again follows Pro
  proBeforeAttempt_ = false;
  // What a confirmed card purchase does: the confirmation poll reads the
  // credited Pro (the window's Pro celebration follows the flip), and the
  // sheet shows its success, which reports the purchase completed once.
  balance_.StartConfirmationPolling();
  SetState(State::Success);
}

bool UpgradeSheet::Suspended() {
#if GTK_CHECK_VERSION(4, 12, 0)
  return gtk_window_is_suspended(gobj());
#else
  return false;
#endif
}

void UpgradeSheet::SetInvoiceViewer(bool visible) {
  if (visible == invoiceViewer_) return;
  invoiceViewer_ = visible;
  if (visible) {
    host_.CryptoInvoice().AddVisibleViewer();
  } else {
    host_.CryptoInvoice().RemoveVisibleViewer();
  }
}

}  // namespace urnw
