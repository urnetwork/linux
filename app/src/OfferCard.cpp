// SPDX-License-Identifier: MPL-2.0
#include "OfferCard.hpp"

#include <glibmm/datetime.h>
#include <urnetwork_sdk.hpp>

#include "I18n.hpp"
#include "ReferralPanel.hpp"  // EnsureOnboardingCss
#include "TrialQuestion.hpp"  // the line about the trial
#include "Ui.hpp"

namespace urnw {
namespace {

// the reminder lands the day before the first charge (PLAN.md: day-before
// reminders outperform day-of, and a third of day-of sends are read late)
constexpr int64_t kReminderDaysBeforeCharge = 2;

Gtk::Label* MakeLine(const Glib::ustring& text, const char* cssClass) {
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->add_css_class("ur-onb-body");
  label->add_css_class(cssClass);
  label->set_xalign(0);
  label->set_wrap(true);
  label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  return label;
}

// `whenOut`, when given, receives the day label, for a host that numbers it later
Gtk::Box* MakeTimelineRow(const Glib::ustring& when, Gtk::Label*& what,
                          Gtk::Label** whenOut = nullptr) {
  auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  auto* dot = Gtk::make_managed<Gtk::Label>();
  dot->set_markup("<span foreground='" + HexForMarkup(kProGold) + "'>●</span>");
  dot->set_valign(Gtk::Align::START);
  dot->set_margin_top(4);
  row->append(*dot);
  auto* whenLabel = MakeLine(when, "ur-onb-gold-light");
  whenLabel->set_wrap(false);
  whenLabel->set_size_request(64, -1);
  whenLabel->set_valign(Gtk::Align::START);
  row->append(*whenLabel);
  if (whenOut) *whenOut = whenLabel;
  what = MakeLine("", "ur-onb-muted");
  what->set_hexpand(true);
  row->append(*what);
  return row;
}

}  // namespace

PlanCardTexts ComposePlanCardTexts(const PriceTierView& tier, const OfferView& offer) {
  PlanCardTexts texts;
  PriceEquivalentView eq;
  if (auto computed = urnet::computePriceEquivalent(tier.yearly, tier.monthly, 2)) {
    eq.monthlyEquivalent = computed->monthly_equivalent;
    eq.showEquivalent = computed->show_equivalent;
  }
  const std::string yearly = FormatMoney(tier.yearly, tier.currency);
  const std::string monthly = FormatMoney(tier.monthly, tier.currency);
  if (offer.active) {
    texts.yearlyPrice = Format(T_("offer_first_year_price", "{} for your first year"),
                               FormatMoney(offer.firstYear, offer.currency));
    texts.yearlySecondary = Format(T_("offer_then_regular_price", "then {}/year"),
                                   FormatMoney(offer.regularYear, offer.currency));
    texts.yearlySecondaryRenews = true;
  } else {
    // the billed price, and no saving badge under it (owner 2026-12-19)
    texts.yearlyPrice = Format(T_("plan_price_per_year", "{}/year"), yearly);
  }
  texts.yearlyEquivalent =
      ShowMonthlyEquivalent(tier, eq)
          ? Format(T_("plan_monthly_equivalent_line", "≈ {}/month · billed once a year"),
                   FormatMoney(eq.monthlyEquivalent, tier.currency))
          : "";
  // the server's trial; no trial line while it states none
  texts.yearlyTrial =
      0 < tier.yearlyTrialDays
          ? Format(T_("includes_free_trial_days", "Includes {} day free trial"), tier.yearlyTrialDays)
          : "";
  const trial_question::Copy* note = trial_question::NoteFor(tier.trialNoteKey);
  texts.trialNote = note ? T_(note->key, note->english) : "";
  texts.monthlyPrice = Format(T_("plan_price_per_month", "{}/month"), monthly);
  texts.monthlyLine = T_("plan_billed_monthly_cancel_anytime", "Billed monthly · cancel anytime");
  return texts;
}

std::string PaidTodayTerms(const OfferPagePrice& price) {
  const std::string first = FormatMoney(price.yearPrice, price.currency);
  if (!price.offer) {
    return Format(T_("plan_terms_yearly_billed_today",
                     "{} billed today, then every year. Cancel anytime."),
                  first);
  }
  return Format(T_("plan_terms_first_year_billed_today",
                   "{0} billed today for your first year, then {1}/year. Cancel anytime."),
                first, FormatMoney(price.renewal, price.currency));
}

std::string OfferDeadlineText(const OfferView& offer) {
  if (offer.expiresAt.empty()) return "";
  auto when = Glib::DateTime::create_from_iso8601(offer.expiresAt);
  if (!when) return "";
  auto local = when.to_local();
  // the locale's date, then the time: "09/14/2026, 15:04"
  const Glib::ustring stamp = local.format("%x, %R");
  return Format(T_("offer_available_until", "Available until {}"), stamp.raw());
}

int64_t OfferExpiresInSeconds(const OfferView& offer) {
  if (offer.expiresAt.empty()) return 0;
  auto when = Glib::DateTime::create_from_iso8601(offer.expiresAt);
  if (!when) return 0;
  const gint64 delta = when.to_unix() - Glib::DateTime::create_now_utc().to_unix();
  return delta < 0 ? 0 : delta;
}

OfferCard::OfferCard(bool compact) : Gtk::Box(Gtk::Orientation::VERTICAL, 8), compact_(compact) {
  EnsureOnboardingCss();
  deadline_ = MakeLine("", "ur-onb-gold-light");
  append(*deadline_);
  if (!compact_) {
    auto* timeline = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    timeline_ = timeline;
    timeline->set_margin_top(4);
    Gtk::Label* today = nullptr;
    timeline->append(*MakeTimelineRow(T_("offer_timeline_today", "Today"), today));
    today->set_text(T_("offer_timeline_trial_starts", "Free trial starts"));
    // the two days are numbered from the server's trial (Update)
    Gtk::Label* reminder = nullptr;
    reminderRow_ = MakeTimelineRow("", reminder, &reminderDay_);
    timeline->append(*reminderRow_);
    reminder->set_text(T_("offer_timeline_reminder", "Reminder before the charge"));
    timeline->append(*MakeTimelineRow("", chargeLine_, &chargeDay_));
    append(*timeline);
  }
  terms_ = MakeLine("", "ur-onb-muted");
  terms_->set_margin_top(4);
  append(*terms_);
}

void OfferCard::SetCardTermsShown(bool shown) {
  cardTermsShown_ = shown;
  // a coin's card describes no trial and no renewal: no timeline, no terms. A
  // card whose tier states no trial keeps its terms (the first year, then the
  // renewal; Update) without the trial's timeline.
  const bool visible = cardTermsShown_;
  const bool timelineVisible = cardTermsShown_ && 0 < trialDays_;
  if (timeline_) timeline_->set_visible(timelineVisible);
  terms_->set_visible(visible);
}

void OfferCard::Update(const OfferView& offer, const PriceTierView& tier) {
  const int64_t trialDays = tier.yearlyTrialDays;
  trialDays_ = trialDays;
  // the welcome offer's numbers only while the server has an active offer;
  // else the regular yearly plan's (OfferPagePriceFor): never an offer's
  // price, deadline or terms with no offer
  const OfferPagePrice price = OfferPagePriceFor(true, tier, offer);
  const std::string first = FormatMoney(price.yearPrice, price.currency);
  const std::string regular = FormatMoney(price.renewal, price.currency);
  const std::string deadline = price.offer ? OfferDeadlineText(offer) : std::string();
  deadline_->set_text(deadline);
  deadline_->set_visible(!deadline.empty());
  if (chargeLine_) {
    chargeLine_->set_text(
        Format(T_("offer_timeline_first_charge", "{} for the year, cancel anytime before"), first));
  }
  if (reminderDay_) {
    reminderDay_->set_text(
        Format(T_("offer_timeline_day", "Day {}"), trialDays - kReminderDaysBeforeCharge));
  }
  if (reminderRow_) reminderRow_->set_visible(kReminderDaysBeforeCharge < trialDays);
  if (chargeDay_) chargeDay_->set_text(Format(T_("offer_timeline_day", "Day {}"), trialDays));
  // the trial length selects the plural form ("1 day", "14 days"); with no
  // trial, the first year is billed today. The English must be the
  // catalog's msgid exactly, positional markers included.
  if (!price.offer) {
    // no offer: the regular yearly plan's terms, as android's plan terms line
    // says them
    terms_->set_text(
        0 < trialDays
            ? Format(TN_("plan_terms_yearly", "{0} day free, then {1}/year. Cancel anytime.",
                         "{0} days free, then {1}/year. Cancel anytime.",
                         static_cast<unsigned long>(trialDays)),
                     trialDays, regular)
            : PaidTodayTerms(price));
    SetCardTermsShown(cardTermsShown_);
    return;
  }
  terms_->set_text(
      0 < trialDays
          ? Format(TN_("offer_terms_first_year",
                       "{0} day free, then {1} for your first year, then {2}/year. Cancel anytime.",
                       "{0} days free, then {1} for your first year, then {2}/year. Cancel anytime.",
                       static_cast<unsigned long>(trialDays)),
                   trialDays, first, regular)
          : PaidTodayTerms(price));
  // the timeline only while there is a trial to describe
  SetCardTermsShown(cardTermsShown_);
}

}  // namespace urnw
