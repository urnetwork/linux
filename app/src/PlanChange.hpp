// The change of a monthly card plan to yearly, as its sheet draws it (owner,
// 2026-12-22: the customer pays the difference now). The sdk decides all of it
// (urnet::PlanChangeViewController): the amounts are the server's, what was
// shown is what is charged, a bank's confirmation is followed until the plan is
// yearly, and after a failure it says whether money moved. This is only which
// lines, button and message the sheet has for a state, and when it closes.
//
// Pure: no GTK, no glib and no SDK (tests/PlanChangeTest.cpp); PlanChangeSheet
// reads the sdk's state into it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ServerRefusalText.hpp"

namespace urnw::plan_change {

// The sdk's phases (urnet::PlanChangePhase*).
inline constexpr std::string_view kPhaseNone = "none";
inline constexpr std::string_view kPhaseLoading = "loading";
inline constexpr std::string_view kPhaseLoadFailed = "load_failed";
inline constexpr std::string_view kPhaseReady = "ready";
inline constexpr std::string_view kPhasePaying = "paying";
inline constexpr std::string_view kPhaseConfirm = "confirm";
inline constexpr std::string_view kPhaseChanged = "changed";
inline constexpr std::string_view kPhasePastDue = "past_due";
inline constexpr std::string_view kPhaseUnavailable = "unavailable";

// A store key and its English (the gettext msgid); two placeholders are {0} and
// {1}, the date first.
struct Copy {
  const char* key;
  const char* english;
};

// The sheet's own words.
inline constexpr Copy kTitle{"buy_pro_change_to_yearly", "Change to yearly"};
inline constexpr Copy kToPayToday{"plan_change_to_pay_today", "To pay today: {}"};
inline constexpr Copy kCredit{"plan_change_credit",
                              "We took off {} for the unused days of your month."};
inline constexpr Copy kYearEnds{"plan_change_year_ends",
                                "Your year ends on {0}, then renews at {1} a year."};
inline constexpr Copy kPay{"plan_change_pay", "Pay {}"};
inline constexpr Copy kBankConfirm{
    "plan_change_bank_confirm",
    "Your bank wants to confirm this payment. Finish it in the browser, then come back here."};
inline constexpr Copy kTryAgain{"try_again", "Try again"};

// What happened to the last try (urnet::PaymentFailedMessage*): the three lines
// every payment of this app uses.
inline constexpr Copy kMessageCopies[] = {
    {kUpgradeSheetRefusalLine.key, kUpgradeSheetRefusalLine.english},
    {kPaymentOutcomeUnknownLine.key, kPaymentOutcomeUnknownLine.english},
    {kCheckoutStartUnknownLine.key, kCheckoutStartUnknownLine.english},
};
// ...a read that failed among them: nothing was started
inline constexpr const char* kMessageNotStarted = kCheckoutStartUnknownLine.key;

// An amount of the server's: millionths of the currency's unit (ISO 4217).
struct Amount {
  int64_t amountMicros = 0;
  std::string currency;

  bool operator==(const Amount& other) const {
    return amountMicros == other.amountMicros && currency == other.currency;
  }
};

// urnet::PlanChangeState.
struct PlanChangeView {
  std::string phase = std::string(kPhaseNone);
  // what is paid today; nullopt before the amounts are read
  std::optional<Amount> amountDue;
  // what was taken off for the unused days of the month; nullopt for no line
  std::optional<Amount> credit;
  // when the year ends and renews, unix milliseconds
  int64_t endTimeMillis = 0;
  // what is charged then
  std::optional<Amount> renewPrice;
  // the page of the bank's confirmation
  std::string confirmUrl;
  // what happened to the last try, a store key; "" for nothing to say
  std::string messageKey;

  bool operator==(const PlanChangeView& other) const {
    return phase == other.phase && amountDue == other.amountDue && credit == other.credit &&
           endTimeMillis == other.endTimeMillis && renewPrice == other.renewPrice &&
           confirmUrl == other.confirmUrl && messageKey == other.messageKey;
  }
};

// One line about the money: its words, with the amount, or with the year's end
// and then the amount.
struct Line {
  Copy copy;
  Amount amount;
  // set for the year's end alone
  std::optional<int64_t> endTimeMillis;
};

// The lines in their order: today, what was taken off, and the year's end with
// its price.
inline std::vector<Line> LinesFor(const PlanChangeView& view) {
  std::vector<Line> lines;
  if (view.amountDue) lines.push_back(Line{kToPayToday, *view.amountDue, std::nullopt});
  if (view.credit) lines.push_back(Line{kCredit, *view.credit, std::nullopt});
  if (view.renewPrice && 0 < view.endTimeMillis) {
    lines.push_back(Line{kYearEnds, *view.renewPrice, view.endTimeMillis});
  }
  return lines;
}

// What happened to the last try, or what the bank asks for; nullptr for nothing
// to say. A message this app does not know says that nothing can be told, which
// asks to look at the plan before paying again.
inline const Copy* MessageFor(const PlanChangeView& view) {
  if (view.phase == kPhaseConfirm) return &kBankConfirm;
  if (view.messageKey.empty()) return nullptr;
  for (const Copy& copy : kMessageCopies) {
    if (view.messageKey == copy.key) return &copy;
  }
  return &kMessageCopies[1];
}

// The amounts are being read, or the payment is on its way.
inline bool Busy(const PlanChangeView& view) {
  return view.phase == kPhaseNone || view.phase == kPhaseLoading || view.phase == kPhasePaying;
}

// The sheet's one button.
enum class Command {
  None,
  // pays the amount in its label (urnet::PlanChangeViewController::pay)
  Pay,
  // opens the bank's page again; its label stays the payment's
  Confirm,
  // reads the amounts again (open)
  TryAgain,
};

inline Command CommandFor(const PlanChangeView& view) {
  if (view.phase == kPhaseLoadFailed) return Command::TryAgain;
  if (!view.amountDue) return Command::None;
  return view.phase == kPhaseConfirm ? Command::Confirm : Command::Pay;
}

// While a payment is on its way its button waits, so one click pays once.
inline bool CommandEnabled(const PlanChangeView& view) {
  switch (CommandFor(view)) {
    case Command::Pay:
      return view.phase == kPhaseReady;
    case Command::Confirm:
    case Command::TryAgain:
      return true;
    case Command::None:
      break;
  }
  return false;
}

// Why the sheet closes by itself.
enum class Leave {
  Stay,
  // the plan is yearly
  Changed,
  // the plan's last payment failed: the payment failed notice has the ways to
  // pay
  PastDue,
  // there is no monthly card plan to change any more: the plans open
  OpenPlans,
};

inline Leave LeaveFor(const PlanChangeView& view) {
  if (view.phase == kPhaseChanged) return Leave::Changed;
  if (view.phase == kPhasePastDue) return Leave::PastDue;
  if (view.phase == kPhaseUnavailable) return Leave::OpenPlans;
  return Leave::Stay;
}

// The bank's page opens by itself once, as the phase begins with it; the button
// opens it again.
inline bool OpensConfirmation(const PlanChangeView& before, const PlanChangeView& after) {
  return after.phase == kPhaseConfirm && !after.confirmUrl.empty() &&
         (before.phase != kPhaseConfirm || before.confirmUrl != after.confirmUrl);
}

}  // namespace urnw::plan_change
