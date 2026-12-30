// The Team's plan (A4): what it adds, what it costs and what the person should know before
// they pay; and the seats of a Team that has it (TM1), changed only with the price in view.
// What is for sale here, at what price, and what a payment stands at are the controller's.
// No price is written in the app.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <array>
#include <clocale>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "NetworkSpaceConfig.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamPlan.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/compute/PlanWords.hpp"
#include "sidecar/bot/compute/Plans.hpp"
#include "sidecar/storage/Storage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamPlanViewController;
using Snapshot = urnet::SidecarTeamPlanSnapshot;
using Term = urnet::SidecarTeamPlanTerm;
using PlanNote = urnet::SidecarTeamPlanNote;
using Purchase = urnet::SidecarTeamPlanPurchase;
using Seats = urnet::SidecarTeamPlanSeats;
using SeatChange = urnet::SidecarTeamSeatChange;
using Subscription = urnet::SidecarTeamPlanSubscription;

constexpr const char* kStripe = "stripe";
constexpr int64_t kNanoOfCent = 10'000'000;

const urnet::SidecarComputeButton& ButtonOf(const Snapshot& now) {
  static const urnet::SidecarComputeButton none;
  return now.button ? *now.button : none;
}

const Purchase& PurchaseOf(const Snapshot& now) {
  static const Purchase none;
  return now.purchase ? *now.purchase : none;
}

const SeatChange& ChangeOf(const Snapshot& now) {
  static const SeatChange none;
  return now.change ? *now.change : none;
}

const Term* ChosenTerm(const Snapshot& now) {
  for (const Term& term : ValuesOf(now.terms)) {
    if (term.chosen) return &term;
  }
  return nullptr;
}

std::string TermName(const std::string& id) {
  if (id == urnet::SidecarTeamTermMonth) return T_("monthly", "Monthly");
  if (id == urnet::SidecarTeamTermYear) return T_("yearly", "Yearly");
  return {};
}

// Who bills a plan and where it is changed or ended, "" for one paid in crypto, which has
// no such place.
std::string BilledBy(const std::string& market) {
  if (market == "apple") return bot::PlanMarketWords("app_store");
  if (market == "google") return bot::PlanMarketWords("google_play");
  return market == kStripe ? bot::PlanMarketWords(market) : std::string();
}

std::string Exact(int64_t nanoUsd) { return MoneyText(nanoUsd, Money::Exact); }

// What a card is charged: an amount in its currency's smallest unit, which for a few isn't
// a hundredth.
std::string ChargeText(int64_t amount, std::string currency) {
  for (char& letter : currency) letter = g_ascii_toupper(letter);
  if (currency == "USD") return MoneyText(amount * kNanoOfCent, Money::Balance);
  static constexpr std::array<const char*, 16> kWhole = {
      "BIF", "CLP", "DJF", "GNF", "JPY", "KMF", "KRW", "MGA",
      "PYG", "RWF", "UGX", "VND", "VUV", "XAF", "XOF", "XPF"};
  static constexpr std::array<const char*, 5> kThousandths = {"BHD", "JOD", "KWD", "OMR", "TND"};
  const auto is = [&currency](const char* each) { return currency == each; };
  const size_t places = std::any_of(kWhole.begin(), kWhole.end(), is)               ? 0
                        : std::any_of(kThousandths.begin(), kThousandths.end(), is) ? 3
                                                                                    : 2;
  std::string digits = std::to_string(amount);
  if (places != 0) {
    if (digits.size() <= places) digits.insert(0, places + 1 - digits.size(), '0');
    const lconv* locale = std::localeconv();
    digits.insert(digits.size() - places,
                  locale && *locale->decimal_point ? locale->decimal_point : ".");
  }
  return InOwnDigits(digits) + " " + currency;
}

// Why nothing is for sale here, "" where the page says it by itself.
std::string NotSoldWords(const std::string& reason) {
  if (reason == urnet::SidecarTeamReasonComingSoon)
    return T_("sidecar_state_unavailable", "Not available right now");
  if (reason == urnet::SidecarTeamReasonElsewhere)
    return T_("compute_plan_change_there",
              "Your plan is billed somewhere else, so change it there.");
  if (reason == urnet::SidecarComputeReasonNotSoldHere ||
      reason == urnet::SidecarComputeReasonBetaBuild ||
      reason == urnet::SidecarComputeReasonOwnStorage)
    return bot::PlanReasonWords(reason);
  return {};
}

// Why no seat can be added or removed, "" where the page's button sells them.
std::string SeatsOffWords(const std::string& reason) {
  if (reason == urnet::SidecarTeamReasonElsewhere || reason == urnet::SidecarTeamReasonComingSoon ||
      reason == urnet::SidecarComputeReasonOwnStorage)
    return NotSoldWords(reason);
  if (reason == urnet::SidecarTeamReasonFixed)
    return T_("team_plan_from_before",
              "This plan is from before seats were sold. Its price follows the people in the "
              "team.");
  if (reason == urnet::SidecarTeamReasonPaymentDue)
    return T_("team_plan_payment_due",
              "The last payment failed. Update the payment method to change the seats.");
  if (reason == urnet::SidecarTeamReasonInStore)
    return T_("team_plan_in_store", "The store bills these seats. They end with its subscription.");
  if (reason == urnet::SidecarTeamReasonLeast)
    return T_("team_plan_least",
              "No more seats can be removed. The rest are in use or part of the plan.");
  if (reason == urnet::SidecarTeamReasonUnread)
    return T_("team_plan_failed", "The Team plan couldn’t be read.");
  return {};
}

// Why a payment or a change of the seats did not go through. `used` and `least` are the
// numbers that its sentence may name.
std::string PlanError(const std::string& id, const std::string& message, int64_t used,
                      int64_t least) {
  if (id == urnet::SidecarTeamPlanErrorOtherTeam)
    return T_("team_plan_other_team",
              "You already made another network a team. A person can do this once.");
  if (id == urnet::SidecarTeamPlanErrorInUse)
    return Format(T_("team_seats_in_use", "Seats in use: {}. Remove a person first."),
                  CountText(used));
  if (id == urnet::SidecarTeamPlanErrorTooFew)
    return Format(T_("team_seats_too_few", "Fewest seats you need: {}"), CountText(least));
  if (id == urnet::SidecarTeamPlanErrorTooMany)
    return T_("team_seats_too_many", "That’s more seats than a plan can have.");
  if (id == urnet::SidecarTeamPlanErrorBusy)
    return T_("team_seats_busy",
              "Another change of the seats is still running. Try again in a moment.");
  if (id == urnet::SidecarTeamPlanErrorSeatsMoved || id == urnet::SidecarTeamPlanErrorQuoteOld)
    return T_("team_seats_changed", "The seats or their price changed. Check them, then continue.");
  if (id == urnet::SidecarTeamPlanErrorPayment)
    return T_("team_seats_refused",
              "The card was refused. Nothing was charged, and the seats stay as they are.");
  if (const std::string words = bot::PlanErrorWords(id, {}); !words.empty()) return words;
  if (id == urnet::SidecarTeamErrorRole && message.empty())
    return TeamReason(urnet::SidecarTeamNotRole);
  return RefusalText(id, message);
}

// What is said of a payment, in a compute plan's words.
bot::PlanSays SaysOf(const Snapshot& now) {
  const Purchase& purchase = PurchaseOf(now);
  if (purchase.state_id == urnet::SidecarComputePurchaseDone)
    return {Format(T_("compute_pay_on", "{} is on."), InSentence(T_("account_team", "Team"))), ""};
  urnet::SidecarComputePurchase same;
  same.state = purchase.state_id;
  same.money_moved = purchase.money_moved;
  same.error_id = purchase.error_id;
  bot::PlanSays says = bot::PlanSaysOf(same);
  if (purchase.state_id == urnet::SidecarComputePurchaseFailed &&
      purchase.money_moved == urnet::SidecarComputeMoneyNo) {
    // the read after a refusal says how many seats it takes
    says.why = PlanError(purchase.error_id, purchase.error_message, now.seats ? now.seats->used : 0,
                         now.buy_seats_least);
  }
  return says;
}

std::string NoteWords(const PlanNote& note) {
  const bool priced = note.nano_usd > 0;
  const std::string amount = priced ? InSentence(Exact(note.nano_usd)) : std::string();
  const std::string& id = note.note_id;
  if (id == urnet::SidecarTeamNoteBecomesTeam)
    return T_("team_plan_becomes_team",
              "The network stays a team for good, even when its plan ends.");
  if (id == urnet::SidecarTeamNoteTransferStops)
    return priced ? Format(T_("team_plan_transfer_stops_month",
                              "When the team’s data for the month is used up, transfer stops until "
                              "the next month. With the monthly plan it goes on, at {} a TiB."),
                           amount)
                  : std::string(T_("team_plan_transfer_stops",
                                   "When the team’s data for the month is used up, transfer stops "
                                   "until the next month."));
  if (id == urnet::SidecarTeamNoteTransferBilled)
    return Format(T_("team_plan_transfer_billed",
                     "When the team’s data for the month is used up, transfer goes on at {} a "
                     "TiB."),
                  amount);
  if (id == urnet::SidecarTeamNoteProEnds)
    return priced ? Format(T_("team_plan_pro_ends",
                              "Your UR Pro ends. Its unused time, {}, comes off your next Team "
                              "bill."),
                           amount)
                  : std::string(T_("team_plan_pro_ends_no_amount",
                                   "Your UR Pro ends. Its unused time comes off your next Team "
                                   "bill."));
  if (id == urnet::SidecarTeamNoteProGoesOn)
    return Format(T_("team_plan_pro_goes_on",
                     "The unused time of your UR Pro, {}, comes off your next Team bill. Apple "
                     "keeps billing it until you end it in your Apple subscriptions."),
                  amount);
  if (id == urnet::SidecarTeamNoteProBeside)
    return T_("team_plan_pro_beside",
              "Your UR Pro goes on and isn’t credited. End it once the Team plan is on, or you "
              "pay for both.");
  return {};
}

// The UR Pro that only the person ends, where it is billed.
bool PersonEnds(const PlanNote& note) {
  return (note.note_id == urnet::SidecarTeamNoteProGoesOn ||
          note.note_id == urnet::SidecarTeamNoteProBeside) &&
         !BilledBy(note.market).empty();
}

bool Buys(const urnet::SidecarComputeButton& button) {
  return button.act == urnet::SidecarComputeActPlan || button.act == urnet::SidecarTeamActSeats;
}

// A newer server names something to know before paying that this app has no words for. Nobody
// pays without having seen it.
bool HidesNote(const Snapshot& now) {
  const auto& notes = ValuesOf(now.notes);
  return Buys(ButtonOf(now)) && std::any_of(notes.begin(), notes.end(), [](const PlanNote& note) {
           return NoteWords(note).empty();
         });
}

std::string ButtonWords(const Snapshot& now) {
  const urnet::SidecarComputeButton& button = ButtonOf(now);
  if (button.act == urnet::SidecarComputeActSignIn)
    return T_("add_sign_in_method", "Add sign-in method");
  if (button.act == urnet::SidecarComputeActPage)
    return T_("compute_pay_open_page", "Open the payment page");
  if (button.act == urnet::SidecarComputeActCheck) return T_("compute_pay_check", "Check again");
  if (button.act == urnet::SidecarComputeActRetry) return T_("retry", "Retry");
  if (!Buys(button)) return T_("continue_txt", "Continue");
  std::string price = button.nano_usd == 0 ? std::string() : Exact(button.nano_usd);
  const Term* term = ChosenTerm(now);
  if (!price.empty() && term && term->term_id == urnet::SidecarTeamTermMonth)
    price = Format(T_("compute_per_month", "{} a month"), price);
  return JoinFacts({button.act == urnet::SidecarTeamActSeats
                        ? T_("team_seats_add", "Add seats")
                        : T_("team_plan_buy", "Buy the Team plan"),
                    price});
}

// A number of seats, set one at a time.
class SeatStepper : public Gtk::Box {
 public:
  explicit SeatStepper(std::function<void(int way)> step)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 8) {
    figure_.add_css_class("ur-sc-figure");
    figure_.set_xalign(0);
    auto* title = Gtk::make_managed<Gtk::Label>(T_("team_seats_title", "Seats"));
    title->add_css_class("ur-sc-detail");
    title->set_xalign(0);
    auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    words->append(figure_);
    words->append(*title);
    words->set_hexpand(true);
    append(*words);
    for (const int way : {-1, 1}) {
      auto* button = MakeButton(ButtonKind::Secondary, {way < 0 ? "−" : "+", [step, way] {
                                                          step(way);
                                                        }});
      button->set_valign(Gtk::Align::CENTER);
      append(*button);
      (way < 0 ? less_ : more_) = button;
    }
    set_visible(false);
  }

  void Show(int64_t seats, bool canLess, bool canMore) {
    const std::string text = CountText(seats);
    const bool changed = get_visible() && figure_.get_text().raw() != text;
    figure_.set_text(text);
    if (changed) Announce(figure_, text);
    less_->set_sensitive(canLess);
    more_->set_sensitive(canMore);
    set_visible(true);
  }

 private:
  Gtk::Label figure_;
  Gtk::Button* less_ = nullptr;
  Gtk::Button* more_ = nullptr;
};

class TeamPlanScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamPlanScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_billing", "Billing")),
        wanted_([this](int way) { StepWanted(way); }),
        buySeats_([this](int way) {
          if (!now_) return;
          Act([seats = now_->buy_seats + way](const Controller& c) { c.setSeats(seats); });
        }),
        change_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    said_ = AddParagraph();
    column().AddCard(ownStorage_);
    adds_ = AddParagraph();
    inPlace_ = AddParagraph();
    storage_ = AddParagraph();
    none_ = AddParagraph();
    column().AddCard(notSold_);

    column().AddCard(seats_);
    column().AddBlock(wanted_);
    column().AddCard(due_);
    addOff_ = column().AddNote({});
    removeOff_ = column().AddNote({});

    column().AddCard(terms_);
    column().AddBlock(buySeats_);
    column().AddCard(further_);
    column().AddCard(included_);

    waitingTitle_ = column().AddTitle(T_("team_seat_waiting", "Waiting for a seat"));
    column().AddCard(waiting_);
    column().AddCard(subscriptions_);
    column().AddCard(link_);
    column().AddCard(notes_);
    manageFailed_ =
        column().AddNote(T_("compute_manage_failed", "That page didn’t open. Try again."));

    // a guest adds a sign-in first
    account_ = context.host.signal_guest().connect([this] {
      Act([guest = PlanGuest(this->context())](const Controller& c) { c.setGuest(guest); });
    });
    seen_ = signal_map().connect([this] {
      FollowWindow();
      // back from the storage's move: what may be bought has changed
      if (std::exchange(moves_, false)) Act([](const Controller& c) { c.refresh(); });
    });
    OpenByApi(OpensPlan(context));
  }
  ~TeamPlanScreen() override {
    account_.disconnect();
    seen_.disconnect();
    active_.disconnect();
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    now_ = snapshot ? std::optional(*snapshot) : std::nullopt;
    if (now_) {
      RunHandoffs();
      TellPaid(PurchaseOf(*now_));
      SetUpPaid(now_->plan_on);
    }
    DrawNow();
    AskChange(now_ ? ChangeOf(*now_) : SeatChange{});
  }

 private:
  // This computer was refused because nobody had paid for the Team. Now that it is paid, the
  // set-up that the person asked for goes on, once.
  void SetUpPaid(bool paid) {
    if (!paid || context().host.state().actionError != "team_unpaid") return;
    if (!std::exchange(setsUp_, true)) context().host.Pair();
  }

  Gtk::Label* AddParagraph() {
    auto* label = MakeParagraph({});
    column().AddBlock(*label);
    return label;
  }

  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  void DrawNow() {
    ReadWords words = TeamReadWords(now_ ? now_->read : std::nullopt);
    words.failed = T_("team_plan_failed", "The Team plan couldn’t be read.");
    const ReadView view = ReadViewFor(now_ ? &*now_ : nullptr, words);
    read_.Show(view);
    const Snapshot none;
    const bool shown = now_ && view.body == ReadBody::Content;
    const Snapshot& now = shown ? *now_ : none;
    SetTitle(shown && !now.team ? T_("team_plan_info", "About the Team plan")
                                : T_("team_billing", "Billing"));
    const bool seats = shown && now.plan_on && now.seats;
    DrawUpgrade(now, shown && !seats);
    DrawSeats(now, seats);
    DrawOffer(now);
    DrawNotes(now, shown);
    DrawFoot(now, seats);
    manageFailed_->set_visible(now.manage_state == urnet::SidecarComputeActionFailed);
  }

  // ---- before there is a plan ----

  void DrawUpgrade(const Snapshot& now, bool shows) {
    const bool personal = shows && !now.team;
    Set(*adds_, personal ? T_("team_create_features",
                              "Add people and devices, give each role its own address range, and "
                              "use your own sign-in and domain. Each seat increases the team’s "
                              "limits by about one Pro plan.")
                         : "");
    Set(*inPlace_, personal ? T_("team_create_continuity",
                                 "Upgrade a personal network in place. Its devices, addresses and "
                                 "mail stay with it, and you become the first Owner.")
                            : "");
    Set(*storage_, personal ? T_("team_create_storage",
                                 "On Community, each device keeps using its own storage until its "
                                 "move to hosted Team storage finishes.")
                            : "");
    Set(*none_, shows && now.team ? T_("team_plan_none",
                                       "This team has no plan. It has the limits of Community.")
                                  : "");
    const urnet::SidecarComputeButton& button = ButtonOf(now);
    const std::string notSold =
        shows && button.act.empty() ? NotSoldWords(button.reason) : std::string();
    // that it can't be had at all comes before what it would add
    const bool own = button.reason == urnet::SidecarComputeReasonOwnStorage;
    ownStorage_.Show(own ? notSold : std::string());
    notSold_.Show(own ? std::string() : notSold);
  }

  // The terms and the seats to choose from, with what each costs. The button has the total.
  void DrawOffer(const Snapshot& now) {
    const auto& terms = ValuesOf(now.terms);
    const Term* chosen = ChosenTerm(now);
    std::vector<std::string> keys;
    if (chosen) {
      for (const Term& term : terms) keys.push_back(term.term_id);
    }
    terms_.Show(keys, [&](Row& row, size_t index) {
      const Term& term = terms[index];
      row.ShowWhole();
      row.SetTitle(TermName(term.term_id));
      // where a store bills the first seats, only further ones are bought here
      row.SetNote(0 < term.first_seats
                      ? JoinFacts({Exact(term.first_seats_nano_usd),
                                   Format(T_("team_plan_first_seats", "The first {} seats together"),
                                          CountText(term.first_seats))})
                      : std::string());
      row.SetNoteLines(-1);
      row.SetChoice(term.chosen);
      row.OnPress([this, id = term.term_id] {
        Act([id](const Controller& c) { c.chooseTerm(id); });
      });
    });
    if (chosen && now.buy_seats_least < now.buy_seats_most) {
      buySeats_.Show(now.buy_seats, now.buy_seats_least < now.buy_seats,
                     now.buy_seats < now.buy_seats_most);
    } else {
      buySeats_.set_visible(false);
    }
    further_.Show(chosen ? std::vector<std::string>{"further"} : std::vector<std::string>{},
                  [&](Row& row, size_t) {
                    row.ShowWhole();
                    row.SetTitle(T_("team_plan_further_seat", "Each further seat"));
                    row.SetValue(Exact(chosen->seat_nano_usd));
                  });
    // what lies with URnetwork without credit: a seat's, all chosen seats', and what is more
    const std::string seat =
        chosen ? bot::SeatStorageWords(now.seat_storage_byte_count) : std::string();
    included_.Show(seat.empty() ? std::vector<std::string>{} : std::vector<std::string>{"storage"},
                   [&](Row& row, size_t) {
                     row.ShowWhole();
                     row.SetNoteLines(-1);
                     row.SetTitle(seat);
                     const std::string all = Included(now.storage_byte_count);
                     row.SetNote(all + (all.empty() ? "" : "\n") + bot::StorageBeyondWords());
                   });
  }

  // What the person should know. The press makes the network a team for good, so it waits
  // until the last of these was in view.
  void DrawNotes(const Snapshot& now, bool shows) {
    std::vector<const PlanNote*> notes;
    std::vector<std::string> keys;
    std::string request;
    for (const PlanNote& note : ValuesOf(now.notes)) {
      if (!shows || NoteWords(note).empty()) continue;
      notes.push_back(&note);
      keys.push_back(note.note_id + " " + note.market);
      request += keys.back() + " " + std::to_string(note.nano_usd) + "\n";
    }
    notes_.Show(keys, [&](Row& row, size_t index) {
      const PlanNote& note = *notes[index];
      row.ShowWhole();
      row.SetTitle(NoteWords(note));
      if (PersonEnds(note)) SetManages(row, note.market);
    });
    SetFootRequest(Buys(ButtonOf(now)) ? request : std::string());
  }

  // ---- the seats of a Team that has it ----

  void DrawSeats(const Snapshot& now, bool shows) {
    static const Seats kNone;
    const Seats& seats = shows ? *now.seats : kNone;
    const auto& subscriptions = ValuesOf(now.subscriptions);
    seats_.Show(shows ? std::vector<std::string>{"seats"} : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.ShowWhole();
                  row.SetNoteLines(-1);
                  row.SetTitle(Format(T_("team_seats_used", "{0} of {1} seats used"),
                                      CountText(seats.used), CountText(seats.paid)));
                  row.SetNote(JoinFacts({WaitingCount(seats), NextSeats(seats, subscriptions),
                                         Included(seats.storage_byte_count)}));
                });
    DrawWanted(now, seats, shows);
    DrawOff(seats, shows);

    const auto& waiting = ValuesOf(seats.waiting);
    std::vector<std::string> people;
    for (const auto& person : waiting) people.push_back(person.member_id);
    waitingTitle_->set_visible(!people.empty());
    waiting_.Show(people, [&](Row& row, size_t index) {
      const auto& person = waiting[index];
      row.ShowWhole();
      row.SetTitle(PersonName(person.email));
      const std::string id = PersonId(person.email, person.member_id);
      row.SetNoteLines(-1);
      row.SetNote(id + (id.empty() ? "" : "\n") +
                  Format(T_("team_seat_waiting_since", "Since {}"),
                         InSentence(DayText(person.wait_millis))));
    });

    std::vector<std::pair<const Subscription*, bool>> rows;  // its term, and who bills it
    std::vector<std::string> keys;
    // a plan that runs out and the one bought after it are both billed on ur.io
    for (size_t index = 0; shows && index < subscriptions.size(); ++index) {
      const Subscription& subscription = subscriptions[index];
      if (!TermName(subscription.term_id).empty()) {
        rows.push_back({&subscription, false});
        keys.push_back("term " + std::to_string(index));
      }
      if (!BilledBy(subscription.market).empty()) {
        rows.push_back({&subscription, true});
        keys.push_back("billed " + std::to_string(index));
      }
    }
    subscriptions_.Show(keys, [&](Row& row, size_t index) {
      const auto& [subscription, billed] = rows[index];
      row.ShowWhole();
      if (billed) {
        row.SetTitle(BilledBy(subscription->market));
        SetManages(row, subscription->market);
        return;
      }
      row.SetTitle(TermName(subscription->term_id));
      if (subscription->end_millis > 0) {
        const std::string end = InSentence(DayText(subscription->end_millis));
        row.SetNote(subscription->renews ? Format(T_("site_sub_renews_on", "Renews on {}"), end)
                                         : Format(T_("site_sub_ends_on", "Ends on {}"), end));
      }
    });
  }

  // Without credit. Empty for none: seats may add none, or the service doesn't say.
  static std::string Included(int64_t byteCount) {
    return byteCount > 0 ? Format(T_("team_storage_included", "Storage included: {}"),
                                  InSentence(StoredSize(byteCount)))
                         : std::string();
  }

  static std::string WaitingCount(const Seats& seats) {
    return seats.waiting_count > 0 ? Format(T_("team_seats_waiting", "Waiting for a seat: {}"),
                                            CountText(seats.waiting_count))
                                   : std::string();
  }

  static std::string From(int64_t atMillis, int64_t seats) {
    return Format(T_("team_seats_from", "Seats from {0}: {1}"), InSentence(DayText(atMillis)),
                  CountText(seats));
  }

  // The next period's, by the subscription that has other seats then.
  static std::string NextSeats(const Seats& seats, const std::vector<Subscription>& subscriptions) {
    if (seats.next == seats.paid) return {};
    for (const Subscription& subscription : subscriptions) {
      if (subscription.renews && subscription.next_seats != subscription.seats)
        return From(subscription.end_millis, seats.next);
    }
    return {};
  }

  // More or fewer. A press on the foot asks what it costs, and changes nothing yet.
  void DrawWanted(const Snapshot& now, const Seats& seats, bool shows) {
    canAdd_ = shows && seats.add_reason_id.empty();
    canRemove_ = shows && seats.remove_reason_id.empty();
    if (!canAdd_ && !canRemove_) {
      wanted_.set_visible(false);
      return;
    }
    // what the person set, for as long as the seats are those they set it from
    if (std::exchange(setFrom_, seats.next) != seats.next) want_ = seats.next;
    const int64_t least = canRemove_ ? seats.least : seats.next;
    const int64_t most = canAdd_ ? seats.most : seats.next;
    want_ = std::max(least, std::min(want_, most));
    const bool checking = ChangeOf(now).state_id == urnet::SidecarTeamStepChecking;
    wanted_.Show(want_, !checking && least < want_, !checking && want_ < most);
  }

  void StepWanted(int way) {
    want_ += way;
    // how the last one went was about other seats
    if (now_ && (ChangeOf(*now_).state_id == urnet::SidecarTeamStepDone ||
                 ChangeOf(*now_).state_id == urnet::SidecarTeamStepFailed))
      Act([](const Controller& c) { c.cancelSeats(); });
    DrawNow();
  }

  void DrawOff(const Seats& seats, bool shows) {
    const std::string add = shows ? seats.add_reason_id : std::string();
    const std::string remove = shows ? seats.remove_reason_id : std::string();
    const bool due = add == urnet::SidecarTeamReasonPaymentDue ||
                     remove == urnet::SidecarTeamReasonPaymentDue;
    due_.Show(due ? std::vector<std::string>{"due"} : std::vector<std::string>{},
              [this](Row& row, size_t) {
                row.ShowWhole();
                row.SetTitle(SeatsOffWords(urnet::SidecarTeamReasonPaymentDue));
                SetManages(row, kStripe);
              });
    const auto off = [](const std::string& reason) {
      return reason == urnet::SidecarTeamReasonPaymentDue ? std::string() : SeatsOffWords(reason);
    };
    Set(*addOff_, off(add));
    Set(*removeOff_, remove == add ? std::string() : off(remove));
  }

  void AskSeats(int64_t seats) {
    Act([seats](const Controller& c) { c.askSeats(seats); });
  }

  // ---- what goes on, and the buttons ----

  // How the last change went, until the next one.
  static std::string Changed(const SeatChange& change, const Seats& seats) {
    if (change.state_id == urnet::SidecarTeamStepDone)
      return change.seats < change.from_seats
                 ? From(change.renew_millis, change.seats)
                 : Format(T_("team_seats_now", "Seats now: {}"), CountText(change.seats));
    if (change.state_id == urnet::SidecarTeamStepFailed)
      return PlanError(change.error_id, change.error_message, seats.used,
                       change.min_seats > 0 ? change.min_seats : seats.least);
    return {};
  }

  void DrawFoot(const Snapshot& now, bool seats) {
    const urnet::SidecarComputeButton& button = ButtonOf(now);
    const Purchase& purchase = PurchaseOf(now);
    const bool buys = !button.act.empty();
    const bool hides = HidesNote(now);
    const bot::PlanSays says = SaysOf(now);
    std::vector<std::string> lines;  // over the buttons, or at the top where there are none
    if (seats) lines.push_back(Changed(ChangeOf(now), *now.seats));
    lines.push_back(says.money);
    if (buys) {
      lines.push_back(says.why);
      // nothing is paid by this press: it leads to the storage's move
      if (button.act == urnet::SidecarTeamActMove)
        lines.push_back(T_("team_storage_first",
                           "A team keeps its settings, mail, sessions and files with URnetwork. "
                           "Yours are on your own devices now. Your settings move first, and you "
                           "pay nothing before they have arrived."));
      if (button.act == urnet::SidecarComputeActCheck &&
          purchase.money_moved == urnet::SidecarComputeMoneyYes)
        lines.push_back(T_("compute_pay_no_second_charge", "You won’t be charged again."));
      if (button.sign_in_first)
        lines.push_back(T_("compute_pay_guest",
                           "Add a sign-in so you can get back to what you buy."));
      if (hides)
        lines.push_back(T_("sidecar_update_required",
                           "This network needs a newer version of URnetwork"));
    }
    std::string said;
    for (const std::string& line : lines) {
      if (!line.empty() && said.find(line) == std::string::npos)
        said += (said.empty() ? "" : "\n") + line;
    }

    std::vector<FootButton> foot;
    if (seats && (canAdd_ || canRemove_)) AddSeatButtons(foot, now);
    if (buys) {
      if (purchase.state_id == urnet::SidecarComputePurchaseBrowser)
        foot.push_back({ButtonKind::Secondary,
                        {T_("cancel", "Cancel"),
                         [this] { Act([](const Controller& c) { c.cancelPurchase(); }); }}});
      Action proceed{ButtonWords(now),
                     [this, offer = button.offer_id] {
                       Act([offer](const Controller& c) { c.proceed(offer); });
                     },
                     false, button.state == urnet::SidecarComputeButtonReady && !hides};
      // further seats come without a note, so there is nothing to read first
      proceed.approves = Buys(button) && !ValuesOf(now.notes).empty();
      foot.push_back({ButtonKind::Primary, proceed,
                      button.state == urnet::SidecarComputeButtonBusy ||
                          button.reason == urnet::SidecarComputeReasonLoading});
    }
    if (!said.empty() && said != told_) Announce(*this, said);
    told_ = said;
    Set(*said_, foot.empty() ? said : std::string());
    ShowFoot(foot, foot.empty() ? std::string() : said);
    // for a browser on another device, or where none opened
    link_.Show(purchase.url.empty() ? std::vector<std::string>{} : std::vector<std::string>{"link"},
               [&purchase](Row& row, size_t) {
                 row.SetTitle(T_("vless_copy_link", "Copy link"));
                 row.OnPress([&row, url = purchase.url] { CopyText(row, url); });
               });
  }

  void AddSeatButtons(std::vector<FootButton>& foot, const Snapshot& now) {
    const Seats& seats = *now.seats;
    const bool checking = ChangeOf(now).state_id == urnet::SidecarTeamStepChecking;
    if (canAdd_ && seats.waiting_count > 0 && seats.next < seats.needed_seats &&
        seats.needed_seats <= seats.most)
      foot.push_back({ButtonKind::Secondary,
                      {T_("team_seats_for_waiting", "Add seats for everyone who waits"),
                       [this, needed = seats.needed_seats] { AskSeats(needed); }, false,
                       !checking}});
    foot.push_back({ButtonKind::Primary,
                    {want_ < seats.next ? T_("team_seats_remove", "Remove seats")
                                        : T_("team_seats_add", "Add seats"),
                     [this] { AskSeats(want_); }, false, want_ != seats.next},
                    checking});
  }

  // What the change that was asked for costs. The press makes exactly that one, or none,
  // and more seats are charged at once: it waits until the price was in view.
  void AskChange(const SeatChange& change) {
    const bool sending = change.state_id == urnet::SidecarTeamStepSending;
    if (!sending && change.state_id != urnet::SidecarTeamStepConfirm) {
      change_.Show(std::nullopt);
      return;
    }
    if (std::exchange(quote_, change.quote_id) != change.quote_id) ++asked_;
    const bool fewer = change.seats < change.from_seats;
    const std::string price =
        change.amount_now > 0 ? InSentence(ChargeText(change.amount_now, change.currency)) : "";
    ActSheet::Face face;
    face.id = asked_;
    face.title = Format(T_("team_seats_after", "Seats after this: {}"), CountText(change.seats));
    Action act{fewer           ? std::string(T_("team_seats_remove", "Remove seats"))
               : price.empty() ? std::string(T_("continue_txt", "Continue"))
                               : Format(T_("team_seats_pay", "Pay {}"), price),
               [this, quote = change.quote_id] {
                 Act([quote](const Controller& c) { c.confirmSeats(quote); });
               }};
    act.approves = true;
    face.act = act;
    face.busy = sending;
    face.left = [this] { Act([](const Controller& c) { c.cancelSeats(); }); };
    if (!change_.Show(face)) return;
    const std::string day = InSentence(DayText(change.renew_millis));
    const auto say = [this](const std::string& words) {
      change_.column().append(*MakeParagraph(words));
    };
    if (fewer) {
      say(Format(T_("team_seats_stay", "Removed seats stay until {}. Nothing is refunded."), day));
      if (change.storage_byte_count > 0)
        say(Format(T_("team_seats_storage_less",
                      "From {0} on, {1} of storage is included. If more is stored, the rest is "
                      "paid from compute credits. Without credits, new mail and files aren’t "
                      "accepted."),
                   day, InSentence(StoredSize(change.storage_byte_count))));
      return;
    }
    say(price.empty()
            ? std::string(T_("team_seats_no_charge", "Nothing is charged now."))
            : Format(T_("team_seats_charge_now", "Charged now: {}"), price));
    say(Format(T_("team_seats_renewal", "From {} on, they’re billed with the plan."), day));
    if (change.storage_byte_count > 0) say(Included(change.storage_byte_count));
  }

  // ---- what only the app can do ----

  // The page where a subscription is changed or ended. It ends nothing by itself.
  void SetManages(Row& row, const std::string& market) {
    row.SetGo();
    row.OnPress([this, market] {
      Act([market](const Controller& c) { c.manageRenewal(market); });
    });
  }

  // Each once: the controller gives a handoff to the first that takes it.
  void RunHandoffs() {
    for (const auto& handoff : ValuesOf(now_->handoffs)) {
      Ask<bool>([id = handoff.handoff_id](const Controller& c) { return c.takeHandoff(id); },
                [this, handoff](const bool& taken) {
                  if (!taken) return;
                  if (handoff.kind == urnet::SidecarTeamHandoffOpenMove) {
                    Act([id = handoff.handoff_id, kind = handoff.kind](const Controller& c) {
                      c.handoffDone(id, kind, urnet::SidecarComputeOutcomeDone);
                    });
                    moves_ = true;
                    context().open(Route{"ST7", storage::kMoveForTeam});
                    return;
                  }
                  bot::RunHandoff(context().host, handoff, Host::AccountSignInFor::Buying,
                                  [this, alive = alive(), id = handoff.handoff_id,
                                   kind = handoff.kind](const char* outcome) {
                                    if (alive.expired()) return;
                                    Act([id, kind, outcome = std::string(outcome)](
                                            const Controller& c) {
                                      c.handoffDone(id, kind, outcome);
                                    });
                                  });
                });
    }
  }

  // The rest of the app learns of a plan that was paid for.
  void TellPaid(const Purchase& purchase) {
    if (purchase.state_id != urnet::SidecarComputePurchaseDone) return;
    if (std::exchange(paid_, purchase.purchase_id) == purchase.purchase_id) return;
    context().host.ReadAccount();
  }

  // Back from the browser where the person pays, or ends a subscription.
  void FollowWindow() {
    active_.disconnect();
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    active_ = window->property_is_active().signal_changed().connect(
        [this] { Act([](const Controller& c) { c.refresh(); }); });
  }

  std::optional<Snapshot> now_;
  bool moves_ = false;  // the storage's move is open over this page
  bool setsUp_ = false;  // this computer's set-up was asked for again
  // the seats the person set, and those they set it from
  int64_t want_ = 0;
  int64_t setFrom_ = -1;
  bool canAdd_ = false;
  bool canRemove_ = false;
  int64_t paid_ = 0;
  std::string told_;
  std::string quote_;
  int64_t asked_ = 0;

  HeadRead read_;
  Gtk::Label* said_ = nullptr;
  Gtk::Label* adds_ = nullptr;
  Gtk::Label* inPlace_ = nullptr;
  Gtk::Label* storage_ = nullptr;
  Gtk::Label* none_ = nullptr;
  MessageCard ownStorage_;
  MessageCard notSold_;
  KeyedGroup seats_;
  SeatStepper wanted_;
  KeyedGroup due_;
  Gtk::Label* addOff_ = nullptr;
  Gtk::Label* removeOff_ = nullptr;
  KeyedGroup terms_;
  SeatStepper buySeats_;
  KeyedGroup further_;
  KeyedGroup included_;
  Gtk::Label* waitingTitle_ = nullptr;
  KeyedGroup waiting_;
  KeyedGroup subscriptions_;
  KeyedGroup link_;
  KeyedGroup notes_;
  Gtk::Label* manageFailed_ = nullptr;
  ActSheet change_;
  sigc::connection account_;
  sigc::connection seen_;
  sigc::connection active_;
};

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kSampleDollar = 1'000'000'000;
constexpr int64_t kSampleRenew = 1'800'000'000'000;
constexpr int64_t kSampleStorage = 10'000'000'000;

// Amounts that are nobody's price.
Snapshot SampleOffer(const std::string& chosen) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  const bool monthly = chosen == urnet::SidecarTeamTermMonth;
  snapshot.terms.emplace();
  const auto add = [&](const char* id, int64_t dollars, int64_t further) {
    Term term;
    term.term_id = id;
    term.chosen = chosen == id;
    term.first_seats = 3;
    term.first_seats_nano_usd = dollars * kSampleDollar;
    term.seat_nano_usd = further * kSampleDollar;
    term.nano_usd = (dollars + 2 * further) * kSampleDollar;
    snapshot.terms->push_back(term);
  };
  add(urnet::SidecarTeamTermMonth, 33, 11);
  add(urnet::SidecarTeamTermYear, 330, 110);
  snapshot.notes.emplace();
  const auto note = [&](const char* id, int64_t dollars, const char* market) {
    PlanNote each;
    each.note_id = id;
    each.nano_usd = dollars * kSampleDollar;
    each.market = market;
    snapshot.notes->push_back(each);
  };
  note(urnet::SidecarTeamNoteBecomesTeam, 0, "");
  note(monthly ? urnet::SidecarTeamNoteTransferBilled : urnet::SidecarTeamNoteTransferStops, 7,
       "");
  note(monthly ? urnet::SidecarTeamNoteProEnds : urnet::SidecarTeamNoteProGoesOn, 4,
       monthly ? kStripe : "apple");
  snapshot.buy_seats = 5;
  snapshot.buy_seats_least = 3;
  snapshot.buy_seats_most = 100;
  snapshot.seat_storage_byte_count = kSampleStorage;
  snapshot.storage_byte_count = snapshot.buy_seats * kSampleStorage;
  snapshot.button = urnet::SidecarComputeButton{};
  snapshot.button->act = urnet::SidecarComputeActPlan;
  snapshot.button->state = urnet::SidecarComputeButtonReady;
  snapshot.button->nano_usd = (monthly ? 55 : 550) * kSampleDollar;
  return snapshot;
}

Snapshot SampleUnsold(const char* reason) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.button = urnet::SidecarComputeButton{};
  snapshot.button->reason = reason;
  return snapshot;
}

Snapshot SamplePaying(const std::string& state, const char* error) {
  Snapshot snapshot = SampleOffer(urnet::SidecarTeamTermMonth);
  snapshot.purchase = Purchase{};
  snapshot.purchase->purchase_id = 1;
  snapshot.purchase->state_id = state;
  snapshot.purchase->money_moved = urnet::SidecarComputeMoneyNo;
  snapshot.purchase->error_id = error;
  if (state == urnet::SidecarComputePurchaseBrowser) {
    snapshot.purchase->url = "https://ur.io/";
    snapshot.button->act = urnet::SidecarComputeActPage;
    snapshot.button->nano_usd = 0;
  }
  return snapshot;
}

Snapshot SampleSeats(int64_t waiting = 0) {
  Snapshot snapshot = SampleUnsold(urnet::SidecarTeamReasonOn);
  snapshot.team = snapshot.plan_on = true;
  Subscription subscription;
  subscription.market = kStripe;
  subscription.term_id = urnet::SidecarTeamTermMonth;
  subscription.seats = 6;
  subscription.next_seats = 5;
  subscription.renews = true;
  subscription.end_millis = kSampleRenew;
  snapshot.subscriptions = urnet::SidecarTeamPlanSubscriptionList{subscription};
  Seats seats;
  seats.paid = 6;
  seats.storage_byte_count = seats.paid * kSampleStorage;
  seats.next = 5;
  seats.used = waiting > 0 ? 6 : 4;
  seats.least = waiting > 0 ? 5 : 4;
  seats.most = 500;
  seats.waiting_count = waiting;
  seats.needed_seats = seats.used + waiting;
  if (waiting > 0) {
    seats.remove_reason_id = urnet::SidecarTeamReasonLeast;
    seats.waiting.emplace();
    for (int64_t i = 0; i < waiting; ++i) {
      urnet::SidecarTeamSeatWaiting person;
      person.member_id = "0199a5c" + std::to_string(i) + "-7f22";
      // the last has no address that the service knows
      if (i + 1 < waiting) person.email = "kim" + std::to_string(i + 1) + "@northwind.example";
      person.wait_millis = 1'766'000'000'000 + i * 86'400'000;
      seats.waiting->push_back(person);
    }
  }
  snapshot.seats = seats;
  return snapshot;
}

Snapshot SampleChange(const char* step, int64_t seats, int64_t amount, const char* error = "") {
  Snapshot snapshot = SampleSeats();
  SeatChange change;
  change.state_id = step;
  change.seats = seats;
  change.from_seats = 5;
  change.amount_now = amount;
  change.currency = "usd";
  change.renew_millis = kSampleRenew;
  change.quote_id = "sample";
  change.storage_byte_count = seats * kSampleStorage;
  change.error_id = error;
  snapshot.change = change;
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const char* name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamPlanScreen>(sample)});
  };
  add("team-plan", SampleOffer(urnet::SidecarTeamTermMonth));
  add("team-plan-year", SampleOffer(urnet::SidecarTeamTermYear));
  add("team-plan-soon", SampleUnsold(urnet::SidecarTeamReasonComingSoon));
  Snapshot newer = SampleOffer(urnet::SidecarTeamTermMonth);
  newer.notes->back().note_id = "later";
  add("team-plan-unknown-note", newer);
  add("team-plan-own-storage", SampleUnsold(urnet::SidecarComputeReasonOwnStorage));
  Snapshot moves = SampleOffer(urnet::SidecarTeamTermMonth);
  moves.button->act = urnet::SidecarTeamActMove;
  moves.button->reason = urnet::SidecarComputeReasonOwnStorage;
  moves.button->nano_usd = 0;
  add("team-plan-move-storage", moves);
  Snapshot none = SampleOffer(urnet::SidecarTeamTermMonth);
  none.team = true;
  none.notes->erase(none.notes->begin());
  add("team-plan-none", none);
  Snapshot guest = SampleOffer(urnet::SidecarTeamTermMonth);
  guest.button->act = urnet::SidecarComputeActSignIn;
  guest.button->sign_in_first = true;
  add("team-plan-guest", guest);
  add("team-plan-browser", SamplePaying(urnet::SidecarComputePurchaseBrowser, ""));
  add("team-plan-refused",
      SamplePaying(urnet::SidecarComputePurchaseFailed, urnet::SidecarTeamPlanErrorOtherTeam));
  add("team-plan-refused-own-storage",
      SamplePaying(urnet::SidecarComputePurchaseFailed, urnet::SidecarComputeErrorOwnStorage));
  add("team-seats", SampleSeats());
  add("team-seats-waiting", SampleSeats(3));
  Snapshot due = SampleSeats();
  due.payment_due = true;
  due.seats->add_reason_id = urnet::SidecarTeamReasonPaymentDue;
  add("team-seats-due", due);
  // the first seats are a store's, and further ones are bought here
  Snapshot store = SampleOffer(urnet::SidecarTeamTermMonth);
  const Snapshot stored = SampleSeats();
  store.notes.reset();
  for (Term& term : *store.terms) term.first_seats = term.first_seats_nano_usd = 0;
  store.team = store.plan_on = true;
  store.seats = stored.seats;
  store.subscriptions = stored.subscriptions;
  store.subscriptions->front().market = "apple";
  store.seats->add_reason_id = urnet::SidecarTeamReasonCheckout;
  store.seats->remove_reason_id = urnet::SidecarTeamReasonInStore;
  store.button->act = urnet::SidecarTeamActSeats;
  store.buy_seats = store.buy_seats_least = 7;
  add("team-seats-store", store);
  // ur.io ended the plan, and sells it again while its paid time runs out
  Snapshot ended = SampleOffer(urnet::SidecarTeamTermMonth);
  ended.notes.reset();
  ended.team = ended.plan_on = true;
  ended.seats = stored.seats;
  ended.subscriptions = stored.subscriptions;
  ended.subscriptions->front().renews = false;
  ended.subscriptions->front().next_seats = ended.seats->next = 0;
  ended.seats->add_reason_id = ended.seats->remove_reason_id = urnet::SidecarTeamReasonCheckout;
  add("team-seats-ended", ended);
  add("team-seats-more", SampleChange(urnet::SidecarTeamStepConfirm, 8, 2'145));
  add("team-seats-fewer", SampleChange(urnet::SidecarTeamStepConfirm, 4, 0));
  add("team-seats-changed", SampleChange(urnet::SidecarTeamStepDone, 4, 0));
  add("team-seats-refused", SampleChange(urnet::SidecarTeamStepFailed, 8, 0,
                                         urnet::SidecarTeamPlanErrorPayment));
}
#endif

}  // namespace

std::string PlanGuest(const ScreenContext& context) {
  const auto guest = context.host.guest();
  return !guest   ? urnet::SidecarComputeGuestUnknown
         : *guest ? urnet::SidecarComputeGuestYes
                  : urnet::SidecarComputeGuestNo;
}

std::function<Controller(const urnet::Api&)> OpensPlan(const ScreenContext& context) {
  return [guest = PlanGuest(context)](const urnet::Api& api) {
    Controller plan = api.openSidecarTeamPlanViewController();
    if (!plan) return plan;
    plan.setBuild(UrDistribution(), false);
    plan.setGuest(guest);
    return plan;
  };
}

void AddTeamPlan(Areas& areas) {
  areas.AddScreen(kTeamPlan, MakesScreen<TeamPlanScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
