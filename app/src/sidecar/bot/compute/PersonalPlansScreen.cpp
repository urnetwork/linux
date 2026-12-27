// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/PersonalPlansScreen.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/SignInPage.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarPersonalPlansViewController;
using Step = urnet::SidecarPersonalPlanStep;
using PlanRow = urnet::SidecarPersonalPlanRow;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string CompanyRefusedWords(const std::string& company) {
  return Format(T_("plans_company_refused",
                   "{} doesn’t accept sign-ins from URnetwork now. Everything else keeps "
                   "working."),
                company);
}

std::string NotEligibleWords(const std::string& company) {
  return Format(T_("plans_not_eligible",
                   "{} doesn’t let this account use its plan in other apps."),
                company);
}

void ShowAll(Row& row) {
  row.ShowWhole();
  row.SetNoteLines(-1);
}

// Where a plan stands; "" for one with no login and one in use.
std::string StateWords(const PlanRow& plan) {
  const std::string company = InSentence(Shown(plan.company));
  if (plan.state == urnet::SidecarPersonalPlanLimited) {
    if (plan.reset_millis > 0)
      return Format(T_("plans_limit_resets", "Limit reached. Resets at {}"),
                    ClockText(plan.reset_millis));
    std::string words =
        Format(T_("plans_limit_unknown", "Limit reached. {} didn’t say when it resets."), company);
    if (plan.retry_millis > 0)
      words += "\n" + PlanRetryWords(plan.company, plan.retry_millis);
    return words;
  }
  if (plan.state == urnet::SidecarPersonalPlanRejected)
    return T_("plans_rejected", "This login stopped working. Sign in again.");
  if (plan.state == urnet::SidecarPersonalPlanNotEligible) return NotEligibleWords(company);
  if (plan.state == urnet::SidecarPersonalPlanRefused) return CompanyRefusedWords(company);
  if (plan.state == urnet::SidecarPersonalPlanOff)
    return T_("plans_off", "Your network’s policy turned this plan off.");
  return {};
}

// Why an act wasn't done, or can't be.
std::string ErrorWords(const std::string& error, const std::string& name,
                       const std::string& company) {
  if (error == urnet::SidecarPersonalPlanErrorOtherDevice)
    return T_("plans_connect_computer",
              "Connect it in the URnetwork app or with ur. OpenAI lets a plan be used only by "
              "apps on your own device.");
  if (error == urnet::SidecarPersonalPlanErrorNoReturn)
    return T_("plans_error_no_return", "This app can’t open the sign-in page here.");
  if (error == urnet::SidecarPersonalPlanErrorCompanyRefused)
    return CompanyRefusedWords(InSentence(company));
  if (error == urnet::SidecarPersonalPlanErrorNotEligible)
    return NotEligibleWords(InSentence(company));
  if (error == urnet::SidecarPersonalPlanErrorNoPermission)
    return T_("plans_error_no_permission",
              "The sign-in left out permission to use your plan. Connect again and allow it.");
  if (error == urnet::SidecarPersonalPlanErrorLimited)
    return T_("plans_error_limited",
              "Your plan is at its limit. You can use another account once it resets.");
  if (error == urnet::SidecarPersonalPlanErrorOffline)
    return T_("compute_pay_offline", "You’re offline. Connect, then try again.");
  if (error == urnet::SidecarPersonalPlanErrorChanged)
    return T_("agent_prefs_moved",
              "This was changed on another device. Here is what it is now.");
  if (error == urnet::SidecarPersonalPlanErrorReplaced) return SignInReplacedText();
  if (error == urnet::SidecarPersonalPlanErrorExpired)
    return T_("plans_error_expired", "The sign-in expired. Connect again.");
  if (error == urnet::SidecarPersonalPlanErrorDenied) {
    return Format(T_("plans_error_denied", "The sign-in was declined at {}."), InSentence(company));
  }
  if (error == urnet::SidecarPersonalPlanErrorClosed) {
    return Format(T_("plans_error_closed", "The {} page was closed before the sign-in finished."),
                  InSentence(company));
  }
  if (error == urnet::SidecarPersonalPlanErrorOff)
    return T_("plans_off", "Your network’s policy turned this plan off.");
  if (error == urnet::SidecarPersonalPlanErrorNotEnded) {
    return Format(T_("plans_error_not_ended",
                     "The login is gone from this device, but {} couldn’t be told. Also remove "
                     "URnetwork in that account’s settings."),
                  InSentence(company));
  }
  return Format(T_("plans_refused", "{}: that didn’t work"), InSentence(name));
}

struct Asked {
  std::string title;
  std::string body;
  std::string button;
  bool danger = false;
};

Asked QuestionOf(const Step& step) {
  const std::string name = InSentence(Shown(step.plan_name));
  const std::string company = InSentence(Shown(step.company));
  if (step.act == urnet::SidecarPersonalPlanAllow) {
    return {Shown(step.plan_name),
            step.text.empty() ? Format(T_("plans_gateway_warning",
                                          "{} gives this login to one app, and may block your "
                                          "account for using it in another."),
                                       company)
                              : Shown(step.text),
            T_("plans_background_allow", "Allow")};
  }
  if (step.kind == urnet::SidecarPersonalPlanStepNotice) {
    return {Shown(step.plan_name),
            step.text.empty() ? std::string(T_("plans_grok_notice",
                                               "xAI decides whether other apps may use your plan, "
                                               "and can stop this at any time."))
                              : Shown(step.text),
            Format(T_("plans_continue_to", "Continue to {}"), company)};
  }
  if (step.act == urnet::SidecarPersonalPlanBackground) {
    return {Format(T_("plans_background_title", "Use {} in the background?"), name),
            Format(T_("plans_background_body",
                      "Scheduled and automatic runs on this device can use your {} plan while "
                      "you’re away. They count toward its limit."),
                   name),
            T_("plans_background_allow", "Allow")};
  }
  return {Format(T_("plans_disconnect_title", "Disconnect {}?"), name),
          Format(T_("plans_disconnect_body",
                    "This ends this device’s login at {} and removes it. Your other devices stay "
                    "signed in."),
                 company),
          T_("plans_disconnect", "Disconnect"), true};
}

std::string TitleOf(const Step& step) {
  if (step.kind == urnet::SidecarPersonalPlanStepConfirm ||
      step.kind == urnet::SidecarPersonalPlanStepNotice) {
    return QuestionOf(step).title;
  }
  return Shown(step.plan_name);
}

}  // namespace

// ---- a step
// ----------------------------------------------------------------------------------------

std::string PlanStepSheet::KeyOf(const Step& step) {
  return step.kind + " " + step.act + " " + step.plan + " " + step.address + " " + step.code;
}

bool PlanStepSheet::Asks(const Step& step) {
  return step.kind != urnet::SidecarPersonalPlanStepSending;
}

PlanStepSheet::PlanStepSheet(Gtk::Widget& over, const Step& step, Act act,
                             std::function<void()> left)
    : LiveSheet(over, TitleOf(step), std::move(left)), act_(std::move(act)) {
  if (step.kind == urnet::SidecarPersonalPlanStepBrowser) {
    Say(Format(T_("plans_signing_in_browser", "Finish signing in on the {} page."),
               InSentence(Shown(step.company))));
    if (step.sign_in_page_id != urnet::SidecarSignInPageNone) {
      auto* again = MakeButton(ButtonKind::Text, OpenSignInPageAgain([this] {
                                 act_([](const Controller& c) { c.openPageAgain(); });
                               }));
      again->set_halign(Gtk::Align::START);
      column().append(*again);
    }
    column().append(*MakeSkeletonRows(1));
    ShowFoot({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}}});
  } else if (step.kind == urnet::SidecarPersonalPlanStepCode) {
    MakeCode(step);
  } else if (step.kind == urnet::SidecarPersonalPlanStepAccount) {
    // another account came back: both, before one takes the other's place
    Say(Format(T_("plans_change_from", "Current account · {}"), InSentence(Shown(step.account))));
    Say(Format(T_("plans_change_to", "New account · {}"), InSentence(Shown(step.new_account))));
    ShowFoot({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}},
              {ButtonKind::Primary,
               {T_("plans_use_another", "Use another account"), [this] { Proceed(); }}}});
    SetAccept(*foot_.primary(), said_, true);
  } else if (step.kind == urnet::SidecarPersonalPlanStepConnected) {
    Say(Format(T_("plans_connected", "You’re using your {} plan."),
               InSentence(Shown(step.plan_name))));
    ShowFoot({{ButtonKind::Primary, {T_("plans_connected_done", "Got it"), [this] { Proceed(); }}}});
  } else if (step.kind == urnet::SidecarPersonalPlanStepDisclosure) {
    MakeDisclosure(step);
  } else {
    MakeQuestion(step);
  }
  changed_ = MakeNote(
      T_("agent_prefs_moved", "This was changed on another device. Here is what it is now."));
  column().append(*changed_);
  SetFoot(foot_);
  Show(step);
}

void PlanStepSheet::Say(const std::string& words) {
  column().append(*MakeWords(words));
  said_ += words + "\n";
}

void PlanStepSheet::ShowFoot(const std::vector<FootButton>& buttons) { foot_.Show(buttons); }

void PlanStepSheet::Show(const Step& step) {
  revision_ = step.revision;
  changed_->set_visible(step.changed);
}

void PlanStepSheet::MakeQuestion(const Step& step) {
  const Asked asked = QuestionOf(step);
  Say(asked.body);
  ShowFoot({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}},
            {ButtonKind::Primary, {asked.button, [this] { Proceed(); }, asked.danger}}});
  SetAccept(*foot_.primary(), said_, true);
}

void PlanStepSheet::Proceed() {
  if (!isRead()) return;
  act_([revision = revision_](const Controller& c) { c.proceed(revision); });
}

// The disclosure whole, in the words the core gives.
void PlanStepSheet::MakeDisclosure(const Step& step) {
  Say(Shown(step.text));
  column().append(*MakeSectionTitle(T_("support_exposed", "Could be exposed")));
  for (const std::string& line : ValuesOf(step.exposed_lines)) Say(Shown(line));
  column().append(*MakeSectionTitle(T_("support_private", "Private")));
  for (const std::string& line : ValuesOf(step.private_lines)) Say(Shown(line));
  ShowFoot({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}},
            {ButtonKind::Primary,
             {Format(T_("plans_continue_to", "Continue to {}"), InSentence(Shown(step.company))),
              [this] { Proceed(); }}}});
  SetAccept(*foot_.primary(), said_, true);
}

// A code to type at the company's address, in any browser.
void PlanStepSheet::MakeCode(const Step& step) {
  Say(Format(T_("plans_device_code", "Open {} in any browser and enter this code:"),
             InSentence(Shown(step.address))));
  auto* code = MakeWords(Shown(step.code), "ur-sc-figure", true);
  code->set_direction(Gtk::TextDirection::LTR);
  column().append(*code);
  if (step.expire_millis > 0) {
    column().append(
        *MakeNote(JoinFacts({T_("expires", "Expires"), ClockText(step.expire_millis)})));
  }
  // it opens here where the person has a browser, and the code is typed on any other
  ShowFoot({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}},
            {ButtonKind::Secondary,
             {T_("copy", "Copy"), [this, code = step.code] { CopyText(*this, code, true); }}},
            {ButtonKind::Primary,
             {Format(T_("plans_continue_to", "Continue to {}"), InSentence(Shown(step.company))),
              [address = step.address] { ext_launch::OpenUri(address); }}}});
}

// ---- the page
// --------------------------------------------------------------------------------------

PersonalPlansScreen::PersonalPlansScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("account_plans", "Plans"), std::move(link)) {
  column().AddNote(T_("plans_this_device",
                      "Your sign-in stays on this device. Sign in on each device where you want to "
                      "use a plan."));
  column().AddNote(T_("plans_free", "Free on every URnetwork plan."));
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  none_ = column().AddNote(T_("plans_none", "No plan can be connected now."));
  none_->set_visible(false);
  plans_.SetUnder(0);
  column().AddBlock(plans_);
  keys_ = Gtk::make_managed<ProviderKeysPart>(
      [this](std::function<void(const urnet::SidecarProviderKeysViewController&)> act) {
        if (keysHolder_) keysHolder_->Act(std::move(act));
      },
      [this](const std::string& key) { this->context().open(ProviderKeyRoute(key)); });
  column().AddBlock(*keys_);

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openPersonalPlansViewController(api);
  });
  keysHolder_ =
      &Hold<urnet::SidecarProviderKeysViewController, urnet::SidecarProviderKeysSnapshot>(
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openProviderKeysViewController(api);
          },
          [this](const urnet::SidecarProviderKeysSnapshot* snapshot) {
            keys_->Show(snapshot);
            // an entry about the keys starts at them, once they are there to go to
            if (asked_ || route().argument != kKeysSection || !snapshot) return;
            if (ValuesOf(snapshot->keys).empty()) return;
            asked_ = keys_->child_focus(Gtk::DirectionType::TAB_FORWARD);
          });
}

void PersonalPlansScreen::Draw(const Snapshot* snapshot) {
  DrawPlans(snapshot);
  DrawStep(snapshot && snapshot->step ? &*snapshot->step : nullptr);
}

void PersonalPlansScreen::DrawPlans(const Snapshot* snapshot) {
  const std::string failed = T_("plans_failed", "Your plans couldn’t be read.");
  const ReadView view = ReadViewFor(snapshot, ReadWords{failed, failed, failed});
  read_.Show(view);
  static const std::vector<PlanRow> none;
  const auto& plans = snapshot && view.body == ReadBody::Content ? ValuesOf(snapshot->plans) : none;
  none_->set_visible(snapshot && view.body == ReadBody::Content && plans.empty());
  bool same = plans.size() == cards_.size();
  for (size_t i = 0; same && i < plans.size(); ++i) same = plans[i].key == cards_[i]->key;
  if (!same) {
    plans_.Clear();
    cards_.clear();
    for (const PlanRow& plan : plans) {
      auto card = std::make_unique<PlanCard>();
      card->key = plan.key;
      card->column = Gtk::make_managed<Column>();
      card->column->SetUnder(0);
      card->column->AddCard(card->rows);
      card->acts = Gtk::make_managed<ActionLine>();
      card->column->AddBlock(*card->acts);
      card->cant = card->column->AddNote({});
      card->appsTitle = card->column->AddTitle(T_("plans_gateway_title",
                                                  "Other apps that may use it"));
      card->column->AddCard(card->apps);
      card->warning = card->column->AddNote({});
      card->recorded = card->column->AddNote(T_("plans_gateway_recorded",
                                                "URnetwork keeps a full, encrypted copy of "
                                                "these calls in your own vault."));
      card->column->AddCard(card->error);
      plans_.AddBlock(*card->column);
      cards_.push_back(std::move(card));
    }
  }
  for (size_t i = 0; i < plans.size(); ++i) DrawPlan(*cards_[i], plans[i], *snapshot);
}

// A plan: whose it is and how it stands, what can be done about it, and its switches.
void PersonalPlansScreen::DrawPlan(PlanCard& card, const PlanRow& plan, const Snapshot& snapshot) {
  const bool free = !snapshot.step;  // one act at a time on the page
  const std::string name = Shown(plan.name);
  const std::string company = Shown(plan.company);
  const bool sending = snapshot.step && snapshot.step->plan == plan.key &&
                       snapshot.step->kind == urnet::SidecarPersonalPlanStepSending;
  std::vector<std::string> keys = {"plan"};
  if (plan.can_set_background) keys.push_back("background");
  if (plan.can_set_limit_wait) keys.push_back("wait");
  card.rows.Show(keys, [&](Row& row, size_t index) {
    ShowAll(row);
    if (index == 0) {
      row.SetTitle(name);
      SetTier(row, plan.tier_id);
      std::string state = StateWords(plan);
      // what xAI may do with it, before it is connected
      if (plan.key == urnet::SidecarPersonalPlanGrok &&
          plan.state == urnet::SidecarPersonalPlanNotConnected)
        state = T_("plans_grok_notice",
                   "xAI decides whether other apps may use your plan, and can stop this at any "
                   "time.");
      row.SetNote(LinesOf({Shown(plan.account), state}));
      row.SetBusy(sending);
      if (!sending) row.SetValue("");
    } else if (keys[index] == "background") {
      row.SetTitle(T_("plans_background", "Use it for scheduled and automatic runs"));
      row.SetSwitch(plan.background, [this, key = plan.key](bool on) {
        Act([key, on](const Controller& c) { c.setBackground(key, on); });
      });
      row.set_sensitive(free);
    } else {
      row.SetTitle(T_("plans_wait_limit", "Wait for the limit to reset"));
      row.SetSwitch(plan.wait_at_limit, [this, key = plan.key](bool on) {
        Act([key, on](const Controller& c) { c.setLimitWait(key, on); });
      });
      row.set_sensitive(free);
    }
  });
  DrawActs(card, plan, free);

  const auto& apps = ValuesOf(plan.apps);
  std::vector<std::string> appKeys;
  for (const auto& app : apps) appKeys.push_back(app.key);
  card.appsTitle->set_visible(!apps.empty());
  card.apps.Show(appKeys, [&](Row& row, size_t index) {
    const auto& app = apps[index];
    ShowAll(row);
    row.SetTitle(Shown(app.name));
    row.SetSwitch(app.allowed, [this, key = plan.key, harness = app.harness](bool on) {
      Act([key, harness, on](const Controller& c) { c.setAllowed(key, harness, on); });
    });
    row.set_sensitive(free);
  });

  const bool cant = !plan.connect_error.empty() && !plan.can_connect && !plan.can_sign_in_again;
  SetWords(*card.cant, cant ? ErrorWords(plan.connect_error, name, company) : std::string());
  card.cant->set_visible(cant);
  SetWords(*card.warning, Format(T_("plans_gateway_warning",
                                    "{} gives this login to one app, and may block your account "
                                    "for using it in another."),
                                 InSentence(company)));
  card.warning->set_visible(plan.apps_warn);
  card.recorded->set_visible(plan.apps_warn);
  const bool failed = !snapshot.error_id.empty() && snapshot.error_plan == plan.key;
  card.error.Show(
      failed ? ErrorWords(snapshot.error_id, name, company) : std::string(),
      Action{T_("got_it", "Got it"), [this] { Act([](const Controller& c) { c.clearError(); }); }});
}

// The buttons that the sdk gives this plan, the one that helps most first.
void PersonalPlansScreen::DrawActs(PlanCard& card, const PlanRow& plan, bool free) {
  using Does = void (*)(const Controller&, const std::string&);
  std::vector<Action> acts;
  const auto add = [&](const std::string& words, Does does, bool danger = false) {
    acts.push_back({words,
                    [this, does, key = plan.key] {
                      Act([does, key](const Controller& c) { does(c, key); });
                    },
                    danger, free});
  };
  const Does connect = [](const Controller& c, const std::string& key) { c.connect(key); };
  if (!plan.usage_url.empty()) {
    acts.push_back({T_("plans_manage_usage", "Manage usage"),
                    [url = plan.usage_url] { ext_launch::OpenUri(url); }});
  }
  if (plan.can_connect) {
    add(plan.known_account.empty()
            ? std::string(T_("plans_connect", "Connect"))
            : Format(T_("plans_continue_as", "Continue as {}"),
                     InSentence(Shown(plan.known_account))),
        connect);
  }
  if (plan.can_sign_in_again) add(T_("plans_sign_in_again", "Sign in again"), connect);
  if (plan.can_try_again)
    add(T_("plans_try_again", "Try again"),
        [](const Controller& c, const std::string& key) { c.tryAgain(key); });
  if (plan.can_use_another)
    add(T_("plans_use_another", "Use another account"),
        [](const Controller& c, const std::string& key) { c.connectAnother(key); });
  if (plan.can_disconnect)
    add(T_("plans_disconnect", "Disconnect"),
        [](const Controller& c, const std::string& key) { c.disconnect(key); }, true);
  card.acts->Set(acts);
  card.acts->set_visible(!acts.empty());
}

void PersonalPlansScreen::DrawStep(const Step* step) {
  if (!step || !PlanStepSheet::Asks(*step)) {
    stepKey_.clear();
    step_.reset();
    return;
  }
  const std::string key = PlanStepSheet::KeyOf(*step);
  if (step_ && key == stepKey_) {
    step_->Show(*step);
    return;
  }
  stepKey_ = key;
  step_ = std::make_unique<PlanStepSheet>(
      *this, *step, [this](std::function<void(const Controller&)> act) { Act(std::move(act)); },
      [this] { Act([](const Controller& c) { c.cancel(); }); });
  step_->present();
}

}  // namespace urnw::sidecar::bot
