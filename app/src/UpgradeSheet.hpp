// Upgrade sheet (port of the apple UpgradeSubscriptionSheet + ProductOption
// Card + PurchaseSuccessView, over Stripe checkout instead of StoreKit):
// pick monthly or yearly UR Pro -> Api::createStripeCheckoutSession{item_id,
// ui_mode} -> pay -> the balance store's 5s confirmation poll flips Pro when
// the Stripe webhook lands. The sheet then tracks the store: waiting ->
// premium success, or the poll's 2-minute deadline -> a timed-out state (the
// purchase still lands later; the background poll and the next launch pick it
// up). The finished payment is also reported to the server by its Stripe id
// (ReportCardPayment), so a late webhook no longer keeps a paid plan on Free.
// The report is also how a refused card payment comes back (a yearly trial
// whose card failed the CVC check, incorrect_cvc, or whose bank declined the
// trial's card check, card_declined; CardPaymentReport.hpp): the
// attempt is over, the confirmation ends, and the sheet goes back to the
// options with the refusal's line under the button, which reads Try again and
// starts a new payment sheet or checkout session. It does so from waiting,
// from timed out, and from the options; a hidden sheet shows it at its next
// open.
//
// Three checkout paths, tried in order (mmm/onboarding/PLAN.md: inline
// Stripe, never an external browser while a web view exists):
//
//   * payment sheet (preferred): Api::stripePaymentSheet{plan} -> the ur.io
//     embedded pay page in the sheet's web view, at the url the SDK builds
//     from the result (urnet::buildPaySheetUrl: cs, pk, plan, the first
//     charge and a trial's first charge date, return, and the app's
//     language), so the page says above the form what the card is charged
//     and when. The page mounts Stripe's Payment Element,
//     confirms the SetupIntent (yearly: the trial, the welcome offer's coupon
//     applied server-side) or the PaymentIntent (monthly), and hands control
//     back by navigating to the return url urnetwork://pay/done or posting
//     {type: "ur-pay", status}. A pay-sheet failure before anything rendered
//     falls through to the next path.
//   * embedded (fallback): ui_mode "embedded" -> the sheet content swaps to a
//     WebKitGTK webview loading https://ur.io/checkout, which mounts Stripe's
//     Embedded Checkout and hands control back over the urnetwork:// scheme
//     (intercepted in "decide-policy"; the navigation never leaves the
//     webview). Only compiled when meson found webkitgtk-6.0 (UR_HAVE_WEBKIT).
//     The webview (both pages) has an ephemeral network session of its own
//     that accepts third-party cookies, for the banks' 3D Secure challenges
//     (EnsureWebView); nothing else in the app uses it.
//   * hosted (fallback): ui_mode "hosted" -> open checkout_url in the system
//     browser. Used when the app was built without webkit, when the webview
//     cannot be created at runtime, when the embedded session request fails,
//     or when the checkout page itself fails to load — a payment path must
//     never hard-fail.
//
// A yearly payment whose free trial didn't start (its card or its account
// already had one, or the way to pay is no card) asks in a state of its own
// whether to subscribe now (TrialQuestion.hpp; owner 2026-12-22): only its
// button pays, the amount in its label, and a yes that is paid takes the success
// path of any card payment. Not now leaves the free plan.
//
// Crypto (mmm/ZCASH-CONTRACT.md §6): the method row (PaymentMethodRow) sits
// directly above the buy button, after the plan cards, and lists Card and the
// coins the server enabled. A coin greys monthly out, the button reads "Pay
// with {method}" over the coin's fine print, and the button starts the
// signed-in network's invoice (CryptoInvoiceHost) instead of a checkout; the
// sheet then shows the native invoice as its Invoice state
// (CryptoInvoiceView). The invoice polls only while it is on screen. Paid
// does what a confirmed card purchase does: the confirmation poll flips Pro
// and the sheet shows its success. The success also shows the paid invoice's
// refund code again (RefundCodeView, ur.io's UpgradeSheet), read as it turned
// paid and kept in memory until the success is closed; the success waits for
// the buyer's Close, as it always did, and the window's Pro celebration waits
// for that Close too (CryptoInvoiceHost::HoldCelebration). A payment already going on is what the
// sheet opens onto (Open, OpenInvoice), never replaced by a second invoice.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

#include "CardPaymentReport.hpp"
#include "CryptoPay.hpp"
#include "DataInfoSheet.hpp"
#include "OfferCard.hpp"
#include "SdkHost.hpp"
#include "SubscriptionBalance.hpp"
#include "SkipTrialButton.hpp"
#include "TrialQuestion.hpp"

namespace urnw {

class CryptoInvoiceView;
class RefundCodeView;
class PaymentMethodRow;
class PlanPicker;

class UpgradeSheet : public Gtk::Window {
 public:
  UpgradeSheet(Gtk::Window& parent, SdkHost& host, SubscriptionBalanceStore& balance);
  ~UpgradeSheet() override;

  // `freeRefresh`: a start connect refused for the balance opened the sheet
  // (data_info::UpgradeShowsFreeRefresh), so it says when the free data
  // refreshes and offers Wait for refresh.
  void Open(bool freeRefresh = false);
  // selects the plan and goes straight to the Stripe checkout (the onboarding's
  // Start free trial, or with `skipTrial` its Skip the trial and pay now)
  void OpenCheckout(bool yearly, bool skipTrial = false);
  // The onboarding's coin: selects it and the yearly plan and starts the
  // invoice for `plan` (crypto_pay::CoinPlan), or shows the payment already
  // going on.
  void OpenCryptoCheckout(const std::string& asset, const std::string& plan);
  // Account's "Payment in progress": the saved invoice, or the options when
  // there is none any more.
  void OpenInvoice();
  // The payment failed notice's "Pay with crypto" (Account): the options on
  // the yearly plan with a coin, the one this device chose last while the row
  // offers it, else the coin a tap on the row's first coin tab chooses (the
  // SDK's). A payment already going on is shown instead; Card stays while the
  // server lists no coin, and while a refused card attempt's line shows.
  void OpenCrypto();
  // The follow-up of a crypto payment no sheet showed as it was credited
  // (MainWindow::DeliverPaidCryptoInvoice: the Account row's status found it,
  // or it landed while the sheet was hidden): the sheet opens on its success,
  // with the paid invoice's refund code, and reports the purchase completed
  // unless another surface already did (CryptoInvoiceHost::ClaimPaid). False,
  // with nothing done, while the sheet is on screen with a card purchase going
  // on, which it does not interrupt.
  bool OpenPaidSuccess();
  // The balance store's tier/offer changed: reprint the plan cards and the
  // read-only offer line (shown while the offer state is active).
  void ApplyPrices();
  // Balance store change feed (marshalled onto the GTK loop by the owner):
  // flips waiting -> success / timed-out.
  void OnBalanceChanged();

  // The server refused the checkout because the network is a legacy guest
  // (guest_sign_in_required): the sheet has hidden itself, and the owner opens
  // the conversion (MainWindow::OpenUpgrade; onboarding: its owner).
  std::function<void()> on_guest_sign_in_required;

 private:
  enum class State { Options, Launching, Checkout, Waiting, Success, TimedOut, Invoice, TrialQuestion };

  void BuildUi();
  // `skipTrial`: the yearly plan is charged now, without its free trial. `payNowAgreed`:
  // AskPayNow's question has its yes, for this one start.
  void StartCheckout(bool skipTrial = false, bool payNowAgreed = false);
  // Before a year paid without its free trial, once the server refused to start that
  // trial: asks with today's price. False when there is nothing to ask.
  bool AskPayNow();
  // That question at the price the sheet has now, and the yes to `asked`.
  std::optional<urnet::StripePayNowQuestion> PayNowQuestionNow();
  void AnswerPayNow(const std::optional<urnet::StripePayNowQuestion>& asked);
  // Its dialog goes without an answer: the sheet closes, or shows something else.
  void ClosePayNowDialog();
  // The dialog, no longer this sheet's; null for none.
  GtkWidget* TakePayNowDialog();
  // Ends the attempt with when it can start again, after one that was started too often;
  // false for another refusal.
  bool FailStartLimit(const std::optional<urnet::StripeRefusedStart>& refused);
  // ---- crypto ----
  // The row's segments from the balance; true when they changed.
  bool RefreshMethods();
  // Selects `method` (Card when the row does not list it) and follows it.
  void SelectMethod(const std::string& method);
  // What the selected method changes: monthly, the trial line, the button,
  // the fine print, the offer's card terms, "Temporarily unavailable".
  void ApplyMethod();
  // The line under the button for the chosen plan and method: it starts when
  // the time already paid for ends.
  void ApplyPlanNote();
  // The second button, for the chosen plan and method.
  void ApplySkipTrial();
  Glib::ustring JoinLabel() const;
  // POST /pay/crypto/intent through the invoice controller.
  void StartCrypto(const std::string& plan);
  void ShowInvoice();
  // The invoice controller's change feed (CryptoInvoiceHost::Subscribe).
  void OnInvoiceChanged();
  void OnCryptoStartFailed(const crypto_pay::InvoiceView& invoice);
  void OnCryptoPaid();
  // The invoice is on screen (its view mapped, the sheet not minimized): the
  // controller runs.
  void SetInvoiceViewer(bool visible);
  // The sheet is minimized (GTK 4.12+ reports it; false before): the app is
  // in the background, and the invoice stops polling until it is back.
  bool Suspended();
  // The pay-sheet path: one stripePaymentSheet round trip, then the ur.io pay
  // page in the web view. Any failure before the page rendered continues
  // with the embedded checkout session.
  void RequestPaymentSheet();
  void EmitPurchase(const char* outcome, const std::string& errorClass = "");
  // One createStripeCheckoutSession round trip. An embedded failure retries
  // once as hosted; sessions are only ever created in sequence, never both.
  void RequestSession(bool embedded);
  // Hands the server the id this attempt's card payment started with
  // (Api::reportStripePurchase), so it reads the payment back from Stripe
  // instead of waiting for the webhook: the payment sheet's subscription, or
  // the checkout session's. Called where the confirmation poll starts, once
  // per attempt; the sdk asks again while the answer is pending. A credited
  // answer reads the balance at once; the state still follows the balance. A
  // refusal (an answer with an error) ends the attempt (OnCardPaymentRefused).
  void ReportCardPayment(bool paySheet);
  // The card payment report of attempt `attempt` came back refused, with the
  // server's code and English words: when it is still the sheet's to show
  // (CardRefusalActionFor), the confirmation this attempt started ends and the
  // sheet goes back to the options with the refusal, now or at its next open.
  // Final for the attempt: nothing falls through to another checkout path. A
  // `report` with a question the sdk can ask asks it (AskTrialQuestion).
  void OnCardPaymentRefused(uint64_t attempt, const std::string& code, const std::string& message,
                            std::optional<urnet::VerifyStorePurchaseResult> report);
  // The options, with refusal_ on the error line under the button, which
  // reads Try again (JoinLabel).
  void ShowCardRefusal();
  // ---- a free trial that didn't start (TrialQuestion.hpp) ----
  // Asks whether to subscribe now, from the refused report, in the TrialQuestion
  // state. False, and nothing changed, without a question the sdk can ask: the
  // refusal's line and Try again stay.
  bool AskTrialQuestion();
  // The controller's state: the page, or what follows when the question ends.
  void ApplyTrialQuestion(trial_question::TrialQuestionView view);
  // An answer went out or came: how long the sheet waits, and the line that it
  // is still working (owner decision 8).
  void SetTrialAnswering(bool answering);
  void RenderTrialQuestion();
  void RunTrialCommand();
  void OpenTrialConfirmation();
  // The controller goes, its listener first. The sheet's closing says no before
  // it (LeaveTrialQuestion): no answer is a no, and one on its way stays sent.
  void EndTrialQuestion();
  void LeaveTrialQuestion();
  // Where the sheet is, as far as a refusal cares.
  CardRefusalStage RefusalStage() const;
  void SetState(State state);
  // The benefits sentence under the title, for what the server reports of
  // hosted proxies (SdkHost::CurrentHostedProxies): read at every state.
  void ApplyBenefits();
  // The refusal for a guest network (PurchaseRefusalFor): no fallback, no
  // error line; the sheet hides and on_guest_sign_in_required runs.
  void RefuseForGuest();
  void FailCheckoutCall(const std::string& kind);

#ifdef UR_HAVE_WEBKIT
  // Creates the webview on first use; false means webkit is unusable at
  // runtime and checkout must go hosted.
  bool EnsureWebView();
  void OpenEmbedded(const std::string& clientSecret);
  // The pay page at the url the SDK built from the payment sheet result
  // (urnet::buildPaySheetUrl): the page says above the form what the card is
  // charged and, for the trial, when.
  void OpenPaySheet(const std::string& url);
  // urnetwork://checkout?... and urnetwork://pay/... interception from the
  // webview's "decide-policy", and the pay page's posted {type:"ur-pay"} message,
  // each taken only from the pay pages' own top document (sdk pay_web_view.go).
  void HandleCheckoutCallback(const std::string& uri);
  void HandlePayMessage(const std::string& json);
  // Checkout page failed before it ever rendered: retry the purchase hosted.
  void OnCheckoutLoadFailed();
  // The web process died (RouteCheckoutCrash): after the page loaded, confirm
  // the payment (waiting + confirmation poll); before, the load-failure rescue.
  void OnWebProcessTerminated();
  void TeardownWebView();
#endif

  SdkHost& host_;
  SubscriptionBalanceStore& balance_;
  State state_ = State::Options;
  // invalidates the in-flight checkout-session callback after a reset
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  // the Stripe ids the server answered for this attempt, which
  // ReportCardPayment reports: the payment sheet's subscription and the
  // checkout session (embedded or hosted) of the latest leg
  std::string paySheetSubscriptionId_;
  std::string checkoutSessionId_;
  bool cardPaymentReported_ = false;  // ReportCardPayment ran for this attempt
  // The network was Pro as the latest card attempt started, and its report came
  // back credited: what CardPaymentConfirmed reads.
  bool proBeforeAttempt_ = false;
  bool cardCredited_ = false;
  // the Stripe id this attempt's purchase events end with, from its report's
  // answer (urnet::purchaseReportStoreId): the invoice the answer names, which
  // the server's ledgers key the credit on, else the id it was reported by;
  // "" until the report answers
  std::string cardReportStoreId_;
  // Every purchase the sheet starts (a checkout or an invoice) is a new
  // attempt: a refused card payment is shown only for the latest one.
  uint64_t attempt_ = 0;
  // the latest card attempt's plan: Try again repeats it, and its events name it
  bool attemptYearly_ = true;
  // the network the latest card attempt was for: the sheet outlives a sign-out
  std::string attemptNetwork_;
  // A refused card attempt's words on the options' error line, "" without
  // one; while set, the button reads Try again for that plan with the card.
  Glib::ustring refusal_;
  // refused while the sheet was hidden: its next Open shows refusal_
  bool refusalAtOpen_ = false;
  // The refused report, while its refusal is the sheet's to show: what the sdk
  // asks its question from.
  std::optional<urnet::VerifyStorePurchaseResult> refusalReport_;
  // the sdk's question, while one is asked; the listener goes before its
  // controller
  std::optional<urnet::TrialQuestionViewController> trialQuestion_;
  std::optional<urnet::Sub> trialQuestionSub_;
  // drops what a controller that went posted
  std::shared_ptr<uint64_t> trialEpoch_ = std::make_shared<uint64_t>(0);
  trial_question::TrialQuestionView trialView_;
  GtkWidget* payNowDialog_ = nullptr;  // AskPayNow's, while it is up
  // the answer on its way: since when, and what shows its line
  std::chrono::steady_clock::time_point answeringSince_;
  sigc::connection trialSlow_;
  std::string trialSubscriptionId_;  // the question's, for the purchase event
  bool withoutTrial_ = false;        // the attempt has no free days: it skips them, or is a yes
  bool skipTrial_ = false;           // what this attempt's checkouts ask of the server
  // Orphans the card payment report's callback when the sheet goes: the sdk
  // can answer a pending hosted checkout about 21 minutes after the report.
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  Gtk::Box* optionsBox_ = nullptr;
  Gtk::Label* benefits_ = nullptr;  // what UR Pro adds, under the title (ApplyBenefits)
  Gtk::Box* waitingBox_ = nullptr;
  Gtk::Box* successBox_ = nullptr;
  // the account the plan is on, under the thanks; read when the success shows
  Gtk::Label* successAccount_ = nullptr;
  // the paid crypto invoice's refund code, above Close (paidRefundCode_)
  RefundCodeView* successRefund_ = nullptr;
  Gtk::Box* timedOutBox_ = nullptr;
  // the question after a free trial that didn't start
  Gtk::Box* trialBox_ = nullptr;
  Gtk::Label* trialTitle_ = nullptr;
  Gtk::Label* trialText_ = nullptr;
  Gtk::Label* trialTerms_ = nullptr;
  Gtk::Spinner* trialRing_ = nullptr;
  Gtk::Label* trialStillWorking_ = nullptr;  // "Still working…" while the answer runs long
  Gtk::Button* trialPay_ = nullptr;
  Gtk::Button* trialOtherWay_ = nullptr;
  Gtk::Button* trialNotNow_ = nullptr;
  Gtk::Button* trialClose_ = nullptr;
  PlanPicker* plans_ = nullptr;  // the onboarding plan picker, shared
  Gtk::Button* joinBtn_ = nullptr;
  SkipTrialButton* skipTrialButton_ = nullptr;
  Gtk::Label* joinLabel_ = nullptr;  // follows the selection: trial vs subscribe
  Gtk::Spinner* joinSpinner_ = nullptr;
  Gtk::Label* errorLabel_ = nullptr;
  OfferCard* offerLine_ = nullptr;  // the active welcome offer, read-only
  bool purchaseEmitted_ = false;    // purchase.completed once per checkout
  bool paySheetActive_ = false;     // the web view shows the pay page (not Checkout)
  Gtk::Box* freeRefreshBox_ = nullptr;  // shown when a blocked connect opened the sheet
  Gtk::Label* freeRefreshLabel_ = nullptr;
  Gtk::Label* freeRefreshKindLabel_ = nullptr;  // reserved or used up, under it
  FreeRefreshTicker freeRefreshTicker_;
  // waiting-state headline: "complete in the browser" (hosted) vs
  // "processing payment" (embedded, already paid in the webview)
  Gtk::Label* waitingLabel_ = nullptr;

  // ---- crypto ----
  PaymentMethodRow* methodRow_ = nullptr;
  Gtk::Label* planNote_ = nullptr;   // when the plan starts, under the button
  Gtk::Label* finePrint_ = nullptr;  // a coin's fine print under the button
  Gtk::Box* invoiceBox_ = nullptr;   // the Invoice state
  CryptoInvoiceView* invoiceView_ = nullptr;
  std::string method_ = crypto_pay::kMethodCard;  // what the button follows
  bool methodPicked_ = false;  // the user picked a method in this open
  // the purchase the events describe: its method and, for a coin, its plan
  std::string purchaseMethod_ = crypto_pay::kMethodCard;
  std::string purchasePlan_;
  bool cryptoStarting_ = false;    // this sheet's StartInvoice waits for its quote
  // The refund code of the invoice paid here (crypto_pay::PaidRefundCode),
  // read as it turned paid, for the success; "" for a card purchase or an
  // invoice without one. Memory only, never logged; cleared when the success
  // is closed and when another purchase starts.
  std::string paidRefundCode_;
  // This sheet's success shows a refund code, and holds the Pro celebration
  // until it is closed (CryptoInvoiceHost::HoldCelebration)
  bool holdsCelebration_ = false;
  void ReleaseCelebration();
  std::string unavailableAsset_;   // the coin whose start was asset_unavailable
  int invoiceSubscription_ = 0;    // CryptoInvoiceHost::Subscribe
  bool invoiceViewer_ = false;     // counted as a visible viewer of the invoice
  sigc::connection invoiceMapped_;
  sigc::connection invoiceUnmapped_;
  gulong suspendedHandler_ = 0;  // notify::suspended on this window

#ifdef UR_HAVE_WEBKIT
  Gtk::Box* checkoutBox_ = nullptr;   // brand header + webview slot
  Gtk::Box* webViewSlot_ = nullptr;   // owns the webview while checkout shows
  GtkWidget* webView_ = nullptr;      // WebKitWebView, created per checkout
  bool pageLoaded_ = false;           // first WEBKIT_LOAD_FINISHED arrived
  bool webFallbackTried_ = false;     // load-failed -> hosted, at most once
#endif
};

}  // namespace urnw
