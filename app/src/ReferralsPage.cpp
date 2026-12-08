// SPDX-License-Identifier: MPL-2.0
#include "ReferralsPage.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "ReferralCodeField.hpp"
#include "ReferralPanel.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

constexpr int kApiTimeoutMs = 20000;       // CONTRACT rule 3: a plain api call
constexpr int kSheetWidth = 400;           // the referral-network sheet (MinWidth 400)
constexpr int kRowTall = 44;               // two-line rows
constexpr int kCardPad = 12;               // the shared referral pieces sit on the pane's inset
constexpr int kReferralValueChars = 24;    // referral-network value (MaxWidth 240)

// The same tone + FieldState writers AccountPage carries (see there for why a
// pango run rather than a swapped CSS class).
void SetToned(Gtk::Label& line, const Rgba& color, const Glib::ustring& text) {
  line.set_markup("<span foreground='" + HexForMarkup(color) + "'>" +
                  Glib::Markup::escape_text(text) + "</span>");
}

void ApplyFieldState(Gtk::Label& line, AccountFieldState state,
                     const Glib::ustring& loadedText = {}) {
  Glib::ustring text;
  Rgba tone = kUrTextMuted;
  switch (state) {
    case AccountFieldState::Loaded:
      text = loadedText;
      break;
    case AccountFieldState::Loading:
      text = T_("loading", "Loading...");
      tone = kUrTextFaint;
      break;
    case AccountFieldState::Empty:
      text = T_("none", "None");
      tone = kUrTextFaint;
      break;
    case AccountFieldState::NoSession:
      text = T_("please_login_to_urnetwork", "Please login to URnetwork");
      tone = kUrTextFaint;
      break;
    case AccountFieldState::NoDevice:
      text = T_("site_app_device_attaching", "Attaching device controls…");
      tone = kUrTextFaint;
      break;
    case AccountFieldState::Failed:
      text = T_("something_went_wrong", "Something went wrong.");
      tone = kUrDanger;
      break;
  }
  SetToned(line, tone, text);
}

// Two more of AccountPage's file-local helpers the sheet is written against.
Gtk::Label* MakeSizedLabel(const Glib::ustring& text, int sizePx, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  Pango::AttrList attrs;
  auto size = Pango::Attribute::create_attr_size_absolute(sizePx * PANGO_SCALE);
  attrs.insert(size);
  label->set_attributes(attrs);
  return label;
}

// Points in the app's own unit. NOTE the SDK naming trap EarningsPage documents:
// nanoPointsToPoints divides by 1e6, not 1e9 — always the SDK helper.
double ReferralPointsOf(const urnet::AccountPointsList& points) {
  double total = 0;
  for (const auto& point : points) {
    if (point.event == "payout_linked_account") {
      total += urnet::nanoPointsToPoints(point.point_value);
    }
  }
  return total;
}

// The Earnings page's points formatter, verbatim: integer when it rounds
// clean, else two decimals, hand-grouped thousands.
std::string FormatPointsValue(double value) {
  char buffer[64];
  if (std::fabs(value - std::round(value)) < 0.005) {
    std::snprintf(buffer, sizeof(buffer), "%.0f", value);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);
  }
  std::string text = buffer;
  const size_t start = (!text.empty() && text[0] == '-') ? 1u : 0u;
  size_t end = text.find('.');
  if (end == std::string::npos) end = text.size();
  for (size_t insertAt = end; insertAt > start + 3;) {
    insertAt -= 3;
    text.insert(insertAt, ",");
  }
  return text;
}

// The referral network as a field: the referral controller's state
// (urnet::ReferralNetworkState*) with a session. A failed lookup is Failed,
// never Empty: only the server's answer says no network is linked.
AccountFieldState ReferralNetworkFieldState(const urnet::ReferralSnapshot& referral,
                                            bool session) {
  if (!session) return AccountFieldState::NoSession;
  const std::string& state = referral.referral_network_state;
  if (state == urnet::ReferralNetworkStateLinked) return AccountFieldState::Loaded;
  if (state == urnet::ReferralNetworkStateNone) return AccountFieldState::Empty;
  if (state == urnet::ReferralNetworkStateFailed) return AccountFieldState::Failed;
  return AccountFieldState::Loading;
}

// The words for a link that did not link: the controller's outcome kind
// (urnet::ReferralNetworkUpdateOutcome*) in this app's strings. "failed" is a
// request with no verdict on the code (a transport failure, no answer, a
// refusal the server words otherwise), so it never reads as an invalid code.
Glib::ustring ReferralUpdateErrorText(const std::string& outcome) {
  if (outcome == urnet::ReferralNetworkUpdateOutcomeInvalid) {
    return T_("invalid_referral_code_please_try_again", "Invalid referral code. Please try again.");
  }
  if (outcome == urnet::ReferralNetworkUpdateOutcomeCapped) {
    return T_("referral_code_capped", "This code has been used up");
  }
  return T_("something_went_wrong", "Something went wrong.");
}

// A Try again after a key/value row's value, shown only on a failed read.
Gtk::Button* AppendRowRetry(Gtk::Label& value, std::function<void()> retry) {
  auto* retryButton = Gtk::make_managed<Gtk::Button>(T_("try_again", "Try again"));
  retryButton->set_valign(Gtk::Align::CENTER);
  retryButton->set_margin_start(8);
  retryButton->set_visible(false);
  retryButton->signal_clicked().connect(std::move(retry));
  if (auto* inner = dynamic_cast<Gtk::Box*>(value.get_parent())) inner->append(*retryButton);
  return retryButton;
}

}  // namespace

// =============================================================================
// §3.3.3 ReferralNetworkSheet — set or unlink the referral network
// =============================================================================
// The unlink is a TWO-STEP ON DIFFERENT CONTROLS because a dialog cannot open
// a second dialog: the inline button ARMS (and the error line states the
// consequence), the sheet's own primary COMMITS, and Enter is bound to Close
// throughout.
//
// The rest is the referral controller's, through the balance store (owner
// 2026-12-08: "Fix now, through the SDK"): the referral network's state, the
// code's gate (urnet::referralCodeComplete: six characters once trimmed and
// upper-cased), one link or unlink at a time (referral_network_updating) and
// the outcome as a kind, which the sheet words in this app's strings. A link
// that failed in transport read "Invalid referral code"; it is "Something went
// wrong" now. The sdk's requests end under their own timeouts, and an app
// timer could not end the controller's change in flight, so the sheet keeps no
// watchdog of its own.
class ReferralNetworkSheet : public Gtk::Window {
 public:
  ReferralNetworkSheet(Gtk::Window& parent, SubscriptionBalanceStore& balance,
                       std::function<bool()> canAct)
      : balance_(balance), canAct_(std::move(canAct)) {
    set_transient_for(parent);
    set_modal(true);
    set_title(T_("update_referral_network", "Update referral network"));
    set_default_size(kSheetWidth, -1);
    set_resizable(false);
    set_hide_on_close(true);
    add_css_class("ur-sheet");
    AddEscapeToClose(*this);

    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    box->set_margin(24);
    box->set_size_request(kSheetWidth, -1);

    auto* heading = Gtk::make_managed<Gtk::Label>(
        T_("update_referral_network", "Update referral network"));
    heading->add_css_class("ur-step-heading");
    heading->set_xalign(0);
    box->append(*heading);

    auto* currentLabel = Gtk::make_managed<Gtk::Label>(
        T_("current_referral_network", "Current referral network"));
    currentLabel->add_css_class("ur-caption");
    currentLabel->set_xalign(0);
    box->append(*currentLabel);
    current_ = MakeSizedLabel({}, 14, "ur-value");
    ApplyFieldState(*current_, AccountFieldState::Loading);
    box->append(*current_);

    auto* codeLabel = Gtk::make_managed<Gtk::Label>(
        T_("enter_network_referral_code", "Enter network referral code"));
    codeLabel->add_css_class("ur-input-label");
    codeLabel->set_xalign(0);
    box->append(*codeLabel);
    code_ = Gtk::make_managed<Gtk::Entry>();
    code_->add_css_class("ur-input");
    kit::SetAccessibleLabel(
        *code_, T_("enter_network_referral_code", "Enter network referral code"));
    code_->signal_changed().connect([this] { Gate(); });
    box->append(*code_);

    unlink_ = Gtk::make_managed<Gtk::Button>(
        T_("unlink_referral_network", "Unlink referral network"));
    unlink_->add_css_class("destructive-action");
    unlink_->set_halign(Gtk::Align::START);
    unlink_->set_visible(false);  // never offer to unlink a guess
    unlink_->signal_clicked().connect([this] { Arm(); });
    box->append(*unlink_);

    error_ = MakeSizedLabel({}, 12, "ur-caption");
    error_->set_visible(false);
    box->append(*error_);

    auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    actions->set_halign(Gtk::Align::END);
    close_ = Gtk::make_managed<Gtk::Button>(T_("close", "Close"));
    close_->signal_clicked().connect([this] { set_visible(false); });
    actions->append(*close_);
    primary_ = Gtk::make_managed<Gtk::Button>(T_("update", "Update"));
    primary_->add_css_class("suggested-action");
    primary_->set_sensitive(false);
    primary_->signal_clicked().connect([this] {
      if (armed_) {
        CommitUnlink();
      } else {
        Update();
      }
    });
    actions->append(*primary_);
    box->append(*actions);

    set_child(*box);
    // DefaultButton = Close: Enter must never commit an unlink.
    close_->set_receives_default(true);
    set_default_widget(*close_);
  }

  ~ReferralNetworkSheet() override { ++*epoch_; }

  // fired after a successful link: the caller shows the royal welcome
  std::function<void()> on_royal;

  void Open() {
    ++*epoch_;  // an outcome asked for by an earlier opening lands nowhere
    Disarm();
    code_->set_text("");
    error_->set_visible(false);
    // the referral network is looked up as the sheet opens (and again, after
    // a failed lookup, as its Try again)
    if (CanAct()) balance_.RefreshReferralNetwork();
    Apply();
    present();
  }

  // Draws the store's referral snapshot: the page relays every change.
  void Apply() {
    const urnet::ReferralSnapshot& referral = balance_.Referral();
    const AccountFieldState state = ReferralNetworkFieldState(referral, CanAct());
    // Another user named the network, so the line and the unlink warning show
    // it filtered (DisplayText.hpp).
    name_ = SanitizeExternalDisplayText(referral.referral_network_name);
    ApplyFieldState(*current_, state, name_);
    // Unlink is offered only for a linked network: never for a failed
    // lookup, which would unlink on a guess (the controller refuses it too)
    unlink_->set_visible(state == AccountFieldState::Loaded);
    if (!armed_) code_->set_sensitive(state != AccountFieldState::NoSession);
    Gate();
  }

 private:
  bool CanAct() const { return canAct_ && canAct_(); }

  void Gate() {
    // a link or an unlink in flight disables both actions
    const bool updating = balance_.Referral().referral_network_updating;
    if (armed_) {
      primary_->set_sensitive(!updating);
      return;
    }
    primary_->set_sensitive(!updating && CanAct() &&
                            urnet::referralCodeComplete(code_->get_text().raw()));
  }

  void ShowError(const Glib::ustring& message) {
    SetToned(*error_, kUrDanger, message);
    error_->set_visible(true);
  }

  void Arm() {
    armed_ = true;
    ShowError(Format(T_("when_unlinking_your_referral_network_you_will_no",
                        "When unlinking your referral network, you will no longer be able "
                        "to earn points from {}."),
                     name_));
    code_->set_sensitive(false);
    unlink_->set_sensitive(false);
    primary_->set_label(T_("unlink_referral_network", "Unlink referral network"));
    Gate();
  }

  void Disarm() {
    armed_ = false;
    code_->set_sensitive(CanAct());
    unlink_->set_sensitive(true);
    primary_->set_label(T_("update", "Update"));
    Gate();
  }

  void Update() {
    if (!CanAct()) return;
    error_->set_visible(false);
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    // The controller normalizes the code, and refuses an incomplete one or a
    // second change while one is in flight (false, and no outcome): the gate
    // already shows why.
    const bool sent = balance_.UpdateReferralNetwork(
        code_->get_text().raw(), [this, epoch, seen](const std::string& outcome) {
          if (*epoch != seen) return;  // the sheet was opened again, or is gone
          if (outcome == urnet::ReferralNetworkUpdateOutcomeLinked) {
            code_->set_text("");
            // linking a referral network is the royal-welcome moment; the
            // controller looks the network up and reads the counts again
            close();
            if (on_royal) on_royal();
            return;
          }
          ShowError(ReferralUpdateErrorText(outcome));
          Gate();
        });
    if (!sent) Gate();
  }

  void CommitUnlink() {
    if (!CanAct()) return;
    auto epoch = epoch_;
    const uint64_t seen = *epoch_;
    const bool sent = balance_.UnlinkReferralNetwork([this, epoch, seen](const std::string& outcome) {
      if (*epoch != seen) return;
      Disarm();  // either way, back to the normal shape
      if (outcome == urnet::ReferralNetworkUpdateOutcomeUnlinked) {
        error_->set_visible(false);
        return;
      }
      ShowError(T_("something_went_wrong", "Something went wrong."));
    });
    // refused: the network is not linked, or a change is in flight
    if (!sent) Disarm();
  }

  SubscriptionBalanceStore& balance_;
  std::function<bool()> canAct_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);
  Gtk::Label* current_ = nullptr;
  Gtk::Entry* code_ = nullptr;
  Gtk::Button* unlink_ = nullptr;
  Gtk::Label* error_ = nullptr;
  Gtk::Button* primary_ = nullptr;
  Gtk::Button* close_ = nullptr;
  std::string name_;  // as shown
  bool armed_ = false;
};

// =============================================================================
// ReferralsPage
// =============================================================================

ReferralsPage::ReferralsPage(SdkHost& host, SubscriptionBalanceStore& balance)
    : Gtk::Box(Gtk::Orientation::HORIZONTAL, 0), host_(host), balance_(balance) {
  EnsureBrandCss();   // the pane-shell vocabulary
  EnsureDrawerCss();  // .ur-caption / .ur-key and the sheet styles
  set_hexpand(true);
  set_vexpand(true);
  BuildPane();
  append(*pane_.root);
  SettleNoSession();
}

ReferralsPage::~ReferralsPage() {
  ++*epoch_;        // orphan every in-flight completion
  *alive_ = false;  // ... and every marshaled cleanup
  referralSheet_.reset();
}

void ReferralsPage::BuildPane() {
  pane_ = kit::MakePane(T_("refer_and_earn", "Refer and earn"));
  pane_.root->set_hexpand(true);
  kit::SetAccessibleLabel(*pane_.root, T_("refer_and_earn", "Refer and earn"));

  // "‹ Account" in the pane header: the page is reached from Account and has
  // no rail item of its own.
  auto* back = Gtk::make_managed<Gtk::Button>();
  back->add_css_class("flat");
  back->set_label(Glib::ustring("‹ ") + T_("account", "Account"));
  kit::SetAccessibleLabel(*back, T_("account", "Account"));
  back->signal_clicked().connect([this] {
    if (on_back) on_back();
  });
  pane_.header->append(*back);

  auto* content = pane_.content;

  // 1. the shared gold panel (the onboarding "Refer friends" step's panel,
  //    with the referral progress bar inside it, as android's Referrals
  //    screen shows it: the onboarding-only progress card is not repeated here)
  panel_ = Gtk::make_managed<ReferralPanel>();
  panel_->set_margin(kCardPad);
  panel_->on_retry = [this] { balance_.RetryReferral(); };
  content->append(*panel_);

  // 2. the figures
  content->append(*kit::MakePaneGroupHeader(T_("referrals", "Referrals")).root);
  {
    auto row = kit::MakePaneKeyValueRow(T_("total_referrals", "Total referrals"));
    totalValue_ = row.value;
    // reads again through the store, as the panel's Try again does
    totalRetry_ = AppendRowRetry(*totalValue_, [this] { balance_.RetryReferral(); });
    content->append(*row.root);
  }
  {
    auto row = kit::MakePaneKeyValueRow(T_("referral_points", "Referral points"));
    pointsValue_ = row.value;
    pointsRetry_ = AppendRowRetry(*pointsValue_, [this] { LoadPoints(); });
    content->append(*row.root);
  }

  // 3. the referral network (opens the sheet). With none linked, the row is
  //    the code entry itself: a friend who missed the field at sign-up adds
  //    the code here (support inbox 1698)
  referralNetworkRow_ =
      kit::MakePaneTwoLineRowButton(T_("referral_network", "Referral network"), {}, kRowTall);
  referralNetworkRow_.value->set_max_width_chars(kReferralValueChars);
  referralNetworkRow_.root->signal_clicked().connect([this] { ShowReferralNetworkSheet(); });
  content->append(*referralNetworkRow_.root);

  addReferralCode_ = Gtk::make_managed<Gtk::Button>(T_("add_referral_code", "Add referral code"));
  addReferralCode_->add_css_class("suggested-action");
  addReferralCode_->add_css_class("pill");
  addReferralCode_->set_halign(Gtk::Align::START);
  addReferralCode_->set_margin(kCardPad);
  addReferralCode_->set_visible(false);
  addReferralCode_->signal_clicked().connect([this] { ShowReferralNetworkSheet(); });
  content->append(*addReferralCode_);
}

// ---- gates -------------------------------------------------------------------

bool ReferralsPage::CanCallApi() {
  // preview first (a preview build must never reach production authenticated),
  // then the SESSION test — never apiReady(), which is true from SDK init
  return !previewMode_ && host_.IsLoggedIn();
}

void ReferralsPage::SetPreviewMode(bool on) { previewMode_ = on; }

void ReferralsPage::ShowPreviewState() { SettleNoSession(); }

// ---- lifecycle ---------------------------------------------------------------

void ReferralsPage::Load() {
  ++*epoch_;  // drop every completion armed for the previous session
  pointsFlow_.Abandon();
  if (!CanCallApi()) {
    SettleNoSession();
    return;
  }
  // the referral controller reads the code and its counts now and looks the
  // referral network up; the page draws its snapshot as it moves
  balance_.RefreshReferral();
  balance_.RefreshReferralNetwork();
  ApplyReferral();
  LoadPoints();
}

void ReferralsPage::OnBalanceChanged() {
  ApplyReferral();
  if (referralSheet_) referralSheet_->Apply();
}

void ReferralsPage::ResetForSignOut() {
  ++*epoch_;
  pointsFlow_.Abandon();
  if (referralSheet_) referralSheet_->set_visible(false);
  SettleNoSession();
}

void ReferralsPage::SettleNoSession() {
  ApplyReferral();
  ApplyPoints(AccountFieldState::NoSession, 0);
}

// ---- painters ----------------------------------------------------------------

// The card, the total and the referral network row, from the store's
// referral snapshot on every change. With no session the card renders the
// uncrowned, code-less state rather than a departed account's code.
void ReferralsPage::ApplyReferral() {
  const bool session = CanCallApi();
  const urnet::ReferralSnapshot& referral =
      session ? balance_.Referral() : urnet::ReferralSnapshot{};
  if (panel_) panel_->Update(referral);

  // the controller's count once its read lands; a failed read is not "0"
  const AccountFieldState total = ReferralFieldState(referral, session);
  if (total == AccountFieldState::Loaded) {
    ApplyFieldState(*totalValue_, total, std::to_string(referral.total_referrals));
  } else {
    ApplyFieldState(*totalValue_, total);
  }
  if (totalRetry_) totalRetry_->set_visible(total == AccountFieldState::Failed);
  kit::SetAccessibleLabel(*totalValue_, Glib::ustring(T_("total_referrals", "Total referrals")) +
                                            ", " + totalValue_->get_text());

  // the referral network: a failed lookup shows the failure (the sheet the row
  // opens looks it up again), never "Add referral code"
  ApplyReferralNetworkValue(ReferralNetworkFieldState(referral, session),
                            referral.referral_network_name);
}

void ReferralsPage::ApplyPoints(AccountFieldState state, double points) {
  if (state == AccountFieldState::Loaded) {
    ApplyFieldState(*pointsValue_, state, FormatPointsValue(points));
  } else {
    ApplyFieldState(*pointsValue_, state);
  }
  if (pointsRetry_) pointsRetry_->set_visible(state == AccountFieldState::Failed);
  kit::SetAccessibleLabel(*pointsValue_, Glib::ustring(T_("referral_points", "Referral points")) +
                                             ", " + pointsValue_->get_text());
}

void ReferralsPage::ApplyReferralNetworkValue(AccountFieldState state,
                                              const std::string& name) {
  // Another user named the network: the row shows it filtered
  // (DisplayText.hpp), and the raw name decides the row.
  ApplyFieldState(*referralNetworkRow_.value, state, SanitizeExternalDisplayText(name));
  const bool addCode = ReferralNetworkOffersAddCode(state == AccountFieldState::Empty, name);
  referralNetworkRow_.root->set_visible(!addCode);
  if (addReferralCode_) addReferralCode_->set_visible(addCode);
}

// ---- loads -------------------------------------------------------------------

void ReferralsPage::LoadPoints() {
  pointsFlow_.Abandon();
  if (!CanCallApi()) {
    ApplyPoints(AccountFieldState::NoSession, 0);
    return;
  }
  ApplyPoints(AccountFieldState::Loading, 0);
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  const uint32_t flow =
      pointsFlow_.Begin(kApiTimeoutMs, [this] { ApplyPoints(AccountFieldState::Failed, 0); });
  host_.api().getAccountPoints(
      [this, epoch, seen, flow](std::optional<urnet::AccountPointsResult> result,
                                std::optional<std::string> err) {
        PostToMain([this, epoch, seen, flow, result = std::move(result),
                    err = std::move(err)] {
          if (*epoch != seen) return;
          if (!pointsFlow_.Settle(flow, "referral points load")) return;
          if (err || !result) {
            g_warning("referrals: getAccountPoints failed: %s",
                      err ? err->c_str() : "(no result)");
            ApplyPoints(AccountFieldState::Failed, 0);
            return;
          }
          ApplyPoints(AccountFieldState::Loaded,
                      ReferralPointsOf(result->network_points.value_or(urnet::AccountPointsList{})));
        });
      });
}

// ---- sheets ------------------------------------------------------------------

Gtk::Window* ReferralsPage::RootWindow() { return dynamic_cast<Gtk::Window*>(get_root()); }

bool ReferralsPage::BeginSheet(const char* what) {
  if (sheetShowing_ || (sheet_open && sheet_open())) {
    // a click that opens nothing stays a mystery: logged, never silent
    g_message("referrals: %s suppressed — a modal is already open", what);
    return false;
  }
  sheetShowing_ = true;
  if (on_sheet_open_changed) on_sheet_open_changed(true);
  return true;
}

void ReferralsPage::EndSheet() {
  if (!sheetShowing_) return;
  sheetShowing_ = false;
  if (on_sheet_open_changed) on_sheet_open_changed(false);
}

void ReferralsPage::WireSheet(Gtk::Window& sheet) {
  auto alive = alive_;
  sheet.signal_hide().connect([this, alive] {
    // never tear anything down inside the widget's own signal
    PostToMain([this, alive] {
      if (!*alive) return;  // the page is gone; nothing to clear
      EndSheet();
    });
  });
}

void ReferralsPage::ShowReferralNetworkSheet() {
  Gtk::Window* root = RootWindow();
  if (root == nullptr) {
    g_warning("referrals: no window root; the referral-network sheet was not opened");
    return;
  }
  if (!BeginSheet("referral network")) return;
  if (!referralSheet_) {
    // The sheet asks the PAGE whether a server touch is allowed, every time —
    // preview mode is a page-level switch that can flip after construction.
    referralSheet_ = std::make_unique<ReferralNetworkSheet>(
        *root, balance_, [this] { return CanCallApi(); });
    referralSheet_->on_royal = [root] { ShowRoyalWelcomeSheet(*root); };
    WireSheet(*referralSheet_);
  }
  referralSheet_->Open();
}

}  // namespace urnw
