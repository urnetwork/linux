// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/PlanWords.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kAppStore = "app_store";
constexpr const char* kGooglePlay = "google_play";
constexpr const char* kStripe = "stripe";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

namespace {

// The network's settings and files are at home, and can't be moved yet.
std::string OwnStorageWords() {
  return T_("plan_own_storage",
            "This network’s settings and files are on your own devices. This plan needs them with "
            "URnetwork, and moving them isn’t possible yet.");
}

}  // namespace

std::string PlanErrorWords(const std::string& error, const std::string& other) {
  if (error == urnet::SidecarComputeErrorOwnStorage) return OwnStorageWords();
  if (error.empty()) return {};
  if (error == urnet::SidecarComputeErrorOfferChanged)
    return T_("compute_pay_offer_changed",
              "The price or the plan "
              "changed. Check it, then "
              "continue.");
  if (error == urnet::SidecarComputeErrorCreditFirst)
    return T_("compute_launch_credit_first",
              "Your balance doesn’t cover the 30 days to set aside. Add credit, or start without "
              "setting them aside.");
  if (error == urnet::SidecarComputeErrorNotKept)
    return T_("compute_pay_not_kept",
              "This device couldn’t save your purchase, so no payment page opened. Free up some "
              "storage and try again.");
  if (error == urnet::SidecarComputeErrorPlanPayer)
    return T_("compute_change_payer",
              "Another member’s card pays for this plan. Only they can change it.");
  if (error == urnet::SidecarComputeErrorPlanPaid)
    return T_("compute_pay_plan_paid",
              "A plan for this account was just paid for on another page, so a second one "
              "wasn’t sold. It shows here in a moment.");
  if (error == urnet::SidecarComputeErrorOffline)
    return T_("compute_pay_offline",
              "You’re offline. Connect, then try "
              "again.");
  if (error == urnet::SidecarComputeErrorBusy)
    return T_("compute_redeem_rate_limited",
              "Too many tries. Wait a moment and try "
              "again.");
  if (error == urnet::SidecarComputeErrorMayNotBuy)
    return T_("compute_may_not_buy",
              "Only an Owner or a Billing admin "
              "can add credit.");
  if (error == urnet::SidecarComputeErrorSalesClosed)
    return T_("compute_sales_closed", "Credit isn’t on sale right now.");
  if (error == urnet::SidecarComputeErrorPlansClosed)
    return T_("compute_plans_closed", "Not available yet");
  if (error == urnet::SidecarComputeErrorOtherStore)
    return T_("compute_plan_change_there",
              "Your plan is billed somewhere "
              "else, so change it there.");
  if (error == urnet::SidecarComputeErrorCurrentPlan)
    return T_("compute_plan_yours_already", "You already have this plan.");
  if (error == urnet::SidecarComputeErrorBalanceCap)
    return T_("compute_redeem_balance_cap",
              "The balance is at its limit, so "
              "no more credit can be added.");
  if (error == urnet::SidecarComputeErrorDailyLimit)
    return T_("compute_pay_daily_limit",
              "This network can’t add more "
              "credit today. Try again "
              "tomorrow.");
  if (error == urnet::SidecarComputeErrorGuest)
    return T_("compute_pay_guest",
              "Add a sign-in so you can get back to "
              "what you buy.");
  if (error == urnet::SidecarComputeErrorGuestUnknown)
    return T_("compute_pay_guest_unknown",
              "We couldn’t check how you "
              "sign in. Try again.");
  if (error == urnet::SidecarComputeErrorNoBrowser)
    return T_("compute_pay_no_browser",
              "No browser opened. Copy the link "
              "and pay on any device.");
  if (error == urnet::SidecarComputeErrorStore)
    return T_("compute_pay_store_failed", "The store didn’t answer. Try again.");
  if (error == urnet::SidecarComputeErrorStoreMissing)
    return T_("compute_pay_store_missing",
              "The store doesn’t offer this "
              "plan to your account.");
  if (error == urnet::SidecarComputeErrorStorePending)
    return T_("compute_pay_store_busy",
              "The store is still finishing "
              "an earlier purchase. Try "
              "again when it’s done.");
  if (error == urnet::SidecarComputeErrorStoreOtherNetwork) {
    return T_("compute_pay_store_other_network",
              "This store account already pays for another network’s plan. Switch store "
              "accounts, or end that plan first.");
  }
  if (error == urnet::SidecarComputeErrorStoreOtherAccount) {
    return T_("compute_pay_store_other_account",
              "Your plan was bought with another store account. Switch to that account in the "
              "store to change it.");
  }
  if (error == urnet::SidecarComputeErrorStoreTwoPlans)
    return T_("compute_pay_store_two",
              "This store account pays for "
              "two plans of this network. "
              "End one in the store, then "
              "continue.");
  if (error == urnet::SidecarComputeErrorTermsChanged)
    return T_("compute_launch_changed",
              "The seller’s terms changed. "
              "Check them, then continue.");
  if (error == urnet::SidecarComputeErrorHold)
    return T_("compute_hold_refused", "Compute is paused for this network. Contact support.");
  if (error == urnet::SidecarComputeErrorTierOff) return TierOffWords(true);
  return other;
}

std::string PlanReasonWords(const std::string& reason) {
  if (reason == urnet::SidecarComputeReasonOwnStorage) return OwnStorageWords();
  if (reason == urnet::SidecarComputeReasonMayNotBuy)
    return T_("compute_may_not_buy",
              "Only an Owner or a Billing "
              "admin can add credit.");
  if (reason == urnet::SidecarComputeReasonSalesClosed ||
      reason == urnet::SidecarComputeReasonNoCredits) {
    return T_("compute_sales_closed", "Credit isn’t on sale right now.");
  }
  // no date, and nothing to press for it
  if (reason == urnet::SidecarComputeReasonPlansClosed)
    return T_("compute_plans_closed", "Not available yet");
  if (reason == urnet::SidecarComputeReasonCurrentPlan)
    return T_("compute_plan_yours_already", "You already have this plan.");
  if (reason == urnet::SidecarComputeReasonSmallerPlan)
    return T_("compute_plan_larger_only",
              "Only a larger plan can start "
              "now.");
  if (reason == urnet::SidecarComputeReasonBetaBuild)
    return T_("compute_plan_test_build",
              "This test build can’t sell "
              "plans.");
  if (reason == urnet::SidecarComputeReasonNotSoldHere ||
      reason == urnet::SidecarComputeReasonNoPlan) {
    return T_("compute_plan_not_here", "This plan isn’t sold on this device.");
  }
  if (reason == urnet::SidecarComputeReasonStoreMissing)
    return T_("compute_pay_store_missing",
              "The store doesn’t offer "
              "this plan to your account.");
  if (reason == urnet::SidecarComputeReasonNameNeeded)
    return T_("compute_launch_name_needed", "Name the enclave first.");
  if (reason == urnet::SidecarComputeReasonChooseSeller)
    return T_("compute_launch_seller", "Choose a seller first.");
  if (reason == urnet::SidecarComputeReasonNoSellers)
    return T_("compute_launch_no_sellers",
              "No seller offers this machine "
              "right now.");
  // loading shows on the button, and a purchase or a sent request says its own
  return {};
}

std::string PlanMarketWords(const std::string& market) {
  if (market == kAppStore)
    return T_("compute_monthly_app_store", "Billed through the App Store: change or end it there.");
  if (market == kGooglePlay)
    return T_("compute_monthly_google_play", "Billed through Google Play: change or end it there.");
  if (market == kStripe)
    return T_("compute_monthly_stripe", "Billed by card on ur.io: change or end it there.");
  return {};
}

std::string PlanForWords(const std::string& action) {
  if (action == "model") return T_("compute_for_models", "For models");
  if (action == "storage") return T_("compute_for_storage", "For storage");
  if (action == "search") return T_("compute_for_web_search", "For web search");
  return T_("compute_for_enclaves", "For enclaves");
}

std::string TakesOverWords(const urnet::SidecarComputeOtherPlan& plan) {
  const std::string name = InSentence(Shown(plan.name));
  const std::string day = DayText(plan.end_millis);
  if (plan.renewal == urnet::SidecarComputeRenewalOn) {
    return Format(T_("compute_takes_over_app_store",
                     "{0}’s days until {1} are added to this plan. After you buy, end its "
                     "renewal in the App Store."),
                  name, day);
  }
  if (plan.renewal != urnet::SidecarComputeRenewalOff) {
    if (plan.market == kGooglePlay) {
      return Format(T_("compute_takes_over_google_play",
                       "{0} in Google Play won’t renew, and its days until {1} are added to "
                       "this plan."),
                    name, day);
    }
    if (plan.market == kStripe)
      return Format(T_("compute_takes_over_stripe",
                       "{0}, billed by card on ur.io, won’t renew, "
                       "and its days until {1} are added to this plan."),
                    name, day);
  }
  return Format(T_("compute_takes_over_ended", "{0}’s days until {1} are added to this plan."),
                name, day);
}

std::string ProRenewalWords(const urnet::SidecarComputeProRenewal& renewal) {
  const std::string day = DayText(renewal.renew_millis);
  if (renewal.market == kAppStore) {
    return Format(
        T_("delete_account_subscription_app_store", "Your App Store subscription renews on {}."),
        day);
  }
  if (renewal.market == kGooglePlay) {
    return Format(T_("delete_account_subscription_google_play",
                     "Your Google Play subscription renews on {}."),
                  day);
  }
  return Format(T_("delete_account_subscription_stripe", "Your UR Pro subscription renews on {}."),
                day);
}

std::string PlanPriceWords(const urnet::SidecarComputePlanRow& plan) {
  if (plan.price_state == urnet::SidecarComputePriceFree) return T_("free", "Free");
  if (plan.price_state == urnet::SidecarComputePriceMissing)
    return T_("compute_plan_no_price",
              "Price not available "
              "right now");
  return Format(T_("compute_per_month", "{} a month"),
                plan.store_price.empty() ? MoneyText(plan.month_nano_usd, Money::Exact)
                                         : Shown(plan.store_price));
}

std::string PlanCreditsWords(int64_t credits) {
  return Format(T_("compute_tier_monthly", "{} compute credits each month"), CountText(credits));
}

std::string PlanStorageWords(const urnet::SidecarComputePlanRow& plan) {
  if (plan.storage_byte_count <= 0) return {};
  if (plan.plan == "team") return SeatStorageWords(plan.storage_byte_count);
  const std::string size = InSentence(StoredSize(plan.storage_byte_count));
  if (plan.plan == "network_pro")
    return Format(T_("plan_storage_pro",
                     "{} of storage with URnetwork, once you move yours there. On your own "
                     "devices it’s free and has no limit."),
                  size);
  return Format(T_("plan_storage_included", "{} of storage with URnetwork"), size);
}

std::string SeatStorageWords(int64_t byteCount) {
  if (byteCount <= 0) return {};
  return Format(T_("plan_storage_seat",
                   "{} of storage with URnetwork for each seat, shared by the team"),
                InSentence(StoredSize(byteCount)));
}

std::string StorageBeyondWords() {
  return T_("plan_storage_beyond", "What’s above that is paid from compute credits.");
}

PlanSays PlanSaysOf(const urnet::SidecarComputePurchase& purchase) {
  const std::string& state = purchase.state;
  if (state == urnet::SidecarComputePurchaseSignIn)
    return {"", T_("compute_pay_guest",
                   "Add a sign-in so you can "
                   "get back to what you buy.")};
  // nothing was sent, so nothing is said of the money. Why it is asked stands at the button
  if (state == urnet::SidecarComputePurchaseAccountSignIn)
    return {"", purchase.error_id == urnet::SidecarComputeErrorSignInAgain
                    ? std::string(T_("api_error_sign_in_again",
                                     "Sign in again, then try once more."))
                    : std::string()};
  if (state == urnet::SidecarComputePurchaseBrowser) {
    const std::string waits = T_("compute_pay_in_browser",
                                 "Finish paying in your browser. This updates when you come "
                                 "back.");
    return {"", purchase.error_id.empty() ? waits : PlanErrorWords(purchase.error_id, waits)};
  }
  if (state == urnet::SidecarComputePurchaseStorePending) {
    return {"", T_("compute_pay_waiting_store",
                   "The store is still finishing this purchase. It shows here once it’s done, "
                   "so don’t buy it again.")};
  }
  if (state == urnet::SidecarComputePurchaseCrediting) {
    if (purchase.error_id == urnet::SidecarComputeErrorPaidOtherNetwork) {
      return {T_("compute_pay_paid_other_network",
                 "Paid. This purchase belongs to another network, which gets it."),
              ""};
    }
    if (purchase.error_id == urnet::SidecarComputeErrorPaidNotAccepted) {
      return {T_("compute_pay_paid_not_accepted",
                 "Paid, but the store’s receipt wasn’t accepted. Contact support to sort it out."),
              ""};
    }
    return {T_("compute_pay_adding", "Paid. Adding it can take a few minutes."), ""};
  }
  if (state == urnet::SidecarComputePurchaseNotPaid)
    return {T_("compute_pay_not_charged", "Nothing was charged."), ""};
  if (state == urnet::SidecarComputePurchaseFailed) {
    if (purchase.money_moved == urnet::SidecarComputeMoneyYes) {
      return {purchase.error_id == urnet::SidecarComputeErrorPaidOtherNetwork
                  ? T_("compute_pay_paid_other_network",
                       "Paid. This purchase belongs to another network, which gets it.")
                  : T_("compute_pay_paid_not_accepted",
                       "Paid, but the store’s receipt wasn’t accepted. Contact support to sort "
                       "it out."),
              ""};
    }
    if (purchase.money_moved == urnet::SidecarComputeMoneyUnknown) {
      // it is long enough ago to pay again, and still no one can tell
      return {purchase.can_pay_again ? T_("compute_pay_unknown_still",
                                          "We still can’t tell whether you were charged. Check "
                                          "with your store or bank before you pay again.")
                                     : T_("compute_pay_unknown",
                                          "We can’t tell yet whether you were charged. If you "
                                          "were, it shows here by itself, so wait before you "
                                          "pay again."),
              ""};
    }
    const std::string failed =
        T_("compute_pay_failed", "The payment service didn’t answer. Try again.");
    return {T_("compute_pay_not_charged", "Nothing was charged."),
            purchase.error_id.empty() ? failed : PlanErrorWords(purchase.error_id, failed)};
  }
  // what was paid for is the sheet's to name
  return {};
}

std::string DollarsText(int64_t credits) {
  return MoneyText(credits * 1'000'000'000, Money::Exact);
}

const urnet::SidecarComputePlanRow* PlanOf(const urnet::SidecarComputePlansSnapshot& snapshot,
                                           const std::string& plan) {
  for (const auto& row : ValuesOf(snapshot.plans)) {
    if (row.plan == plan) return &row;
  }
  return nullptr;
}

}  // namespace urnw::sidecar::bot
