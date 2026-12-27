// What pay as you go shows (T7's row, its page, and the form or the question over it):
// which words, which buttons, and which limit isn't taken. The sdk decides all of it, and
// each part here follows a field of its own, so none is there without that field. A page
// that opened is not said to have turned it on, and an answer that was lost is neither a
// failure nor off.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::sidecar::bot {

// None is nothing to say, and no row.
enum class PaygoState { None, On, Suspended, Off };

inline PaygoState PaygoStateOf(const std::string& state) {
  return state == "on"          ? PaygoState::On
         : state == "suspended" ? PaygoState::Suspended
         : state == "off"       ? PaygoState::Off
                                : PaygoState::None;
}

// The row of the balance: `showsOff` is SidecarComputePaygo.shows_off.
inline PaygoState PaygoRowOf(const std::string& state, bool showsOff) {
  const PaygoState row = PaygoStateOf(state);
  return row == PaygoState::Off && !showsOff ? PaygoState::None : row;
}

// Why the setup finished last on the card company's page isn't used. A reason of a later
// sdk is the general one, which asks to set it up again.
enum class PaygoRefused { None, Changed, Card };

// Of an error of the question, None for what is another failure.
inline PaygoRefused PaygoRefusedOf(const std::string& errorId) {
  return errorId == "paygo_setup_card"      ? PaygoRefused::Card
         : errorId == "paygo_setup_changed" ? PaygoRefused::Changed
                                            : PaygoRefused::None;
}

struct PaygoPageView {
  enum class Why { None, Role, Closed };
  enum class NotOpened { None, NoCustomer, Failed };

  PaygoState state = PaygoState::None;
  bool pay = false;    // an unpaid invoice, where the card company's page can be opened
  bool setUp = false;  // to turn it on, or to change its limits
  bool stop = false;
  bool web = false;  // it is set on ur.io's page
  Why why = Why::None;
  // said once: by the question that waited for that setup, as long as it is there
  PaygoRefused refused = PaygoRefused::None;
  // each of those asks for the account's sign-in first
  bool signInFirst = false;
  bool billing = false;  // the card company's page
  bool opening = false;
  NotOpened notOpened = NotOpened::None;
};

// `Paygo` is the sdk's SidecarComputePaygo.
template <typename Paygo>
PaygoPageView PaygoPageViewOf(const Paygo& paygo) {
  PaygoPageView view;
  view.state = PaygoStateOf(paygo.state);
  view.billing = paygo.can_open_billing;
  view.pay = view.billing && view.state == PaygoState::Suspended;
  view.setUp = paygo.can_turn_on;
  view.stop = paygo.can_turn_off;
  view.web = paygo.web_id == "compute";
  view.signInFirst = paygo.account_sign_in_first && (view.setUp || view.stop || view.billing);
  view.why = paygo.reason_id == "may_not_buy"    ? PaygoPageView::Why::Role
             : paygo.reason_id == "sales_closed" ? PaygoPageView::Why::Closed
                                                 : PaygoPageView::Why::None;
  if (!paygo.setup_refused_id.empty() &&
      !(paygo.ask && PaygoRefusedOf(paygo.ask->error_id) != PaygoRefused::None)) {
    view.refused = PaygoRefusedOf(paygo.setup_refused_id) == PaygoRefused::Card
                       ? PaygoRefused::Card
                       : PaygoRefused::Changed;
  }
  view.opening = view.billing && paygo.page_state == "sending";
  if ((view.billing || view.web) && paygo.page_state == "failed") {
    view.notOpened = paygo.page_error_id == "no_customer" ? PaygoPageView::NotOpened::NoCustomer
                                                          : PaygoPageView::NotOpened::Failed;
  }
  return view;
}

struct PaygoAskView {
  enum class Said {
    Nothing,
    // neither of these two is a success or a failure
    PageOpened,
    Unknown,
    // the rest are why it failed
    Changed,
    Role,
    Closed,
    Unpaid,
    Guest,
    SignInAgain,
    Offline,
    Busy,
    NoBrowser,
    SetupChanged,
    SetupCard,
    PageFailed,
    OffFailed,
  };
  enum class Limit { None, Amount, Max, Step, Added, First, Other };

  Said said = Said::Nothing;
  bool sends = false;  // there is something to send
  bool again = false;  // the same, after an answer that was lost
  bool sending = false;
  bool isOver = false;  // the page says the rest
  // of the one field that isn't taken (limit_id)
  Limit limit = Limit::None;
};

// `Ask` is the sdk's SidecarComputePaygoAsk.
template <typename Ask>
PaygoAskView PaygoAskViewOf(const Ask& ask) {
  using Said = PaygoAskView::Said;
  using Limit = PaygoAskView::Limit;
  const bool on = ask.kind == "on";
  PaygoAskView view;
  view.isOver = ask.state == "done";
  view.sending = ask.state == "sending";
  view.sends = !view.isOver && !view.sending && !ask.revision.empty();
  if (on && ask.state == "opened") view.said = Said::PageOpened;
  if (!on && ask.state == "unknown") {
    view.said = Said::Unknown;
    view.again = view.sends;
  }
  if (ask.state == "failed") {
    const std::string& id = ask.error_id;
    view.said = id == "offer_changed"            ? Said::Changed
                : id == "may_not_buy"            ? Said::Role
                : id == "sales_closed"           ? Said::Closed
                : id == "invoice_unpaid"         ? Said::Unpaid
                : id == "guest_sign_in_required" ? Said::Guest
                : id == "sign_in_again"          ? Said::SignInAgain
                : id == "offline"                ? Said::Offline
                : id == "rate_limited"           ? Said::Busy
                : id == "no_browser"             ? Said::NoBrowser
                : id == "paygo_setup_changed"    ? Said::SetupChanged
                : id == "paygo_setup_card"       ? Said::SetupCard
                : on                             ? Said::PageFailed
                                                 : Said::OffFailed;
  }
  if (on && !ask.limit_id.empty()) {
    const std::string& id = ask.limit_reason_id;
    view.limit = id == "amount"          ? Limit::Amount
                 : id == "max"           ? Limit::Max
                 : id == "step"          ? Limit::Step
                 : id == "added"         ? Limit::Added
                 : id == "first_invoice" ? Limit::First
                                         : Limit::Other;
  }
  return view;
}

}  // namespace urnw::sidecar::bot
