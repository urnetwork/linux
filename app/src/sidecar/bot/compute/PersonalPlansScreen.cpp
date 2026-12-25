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
using Machine = urnet::SidecarPlanMachineRow;

constexpr const char* kMachinesKey = "machines";
constexpr const char* kInstallPage = "https://antigravity.google/docs/install/";
// the design's small size: a list of this many has no search
constexpr int64_t kSmallCount = 12;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

void ShowAll(Row& row) {
  row.ShowWhole();
  row.SetNoteLines(-1);
}

// Where a plan stands; "" for one with no login and one in use.
std::string StateWords(const urnet::SidecarPersonalPlanRow& plan) {
  if (plan.state == urnet::SidecarPersonalPlanLimited) {
    return plan.reset_millis == 0 ? std::string(T_("plans_limit_reached", "Limit reached"))
                                  : Format(T_("plans_limit_resets", "Limit reached. Resets at {}"),
                                           ClockText(plan.reset_millis));
  }
  if (plan.state == urnet::SidecarPersonalPlanRejected)
    return T_("plans_rejected",
              "This login stopped working. "
              "Replace it to sign in again.");
  if (plan.state == urnet::SidecarPersonalPlanOff)
    return T_("plans_off",
              "Your network’s policy turned this "
              "plan off.");
  if (plan.state == urnet::SidecarPersonalPlanWaiting)
    return T_("plans_waiting_for_copy",
              "Waiting for another of your "
              "devices");
  return {};
}

std::string MachineStateWords(const std::string& state) {
  if (state == urnet::SidecarPlanMachineNotFound)
    return T_("google_plan_missing", "Antigravity not found");
  if (state == urnet::SidecarPlanMachineTooOld) return T_("google_plan_old", "Update Antigravity");
  if (state == urnet::SidecarPlanMachineSignedOut)
    return T_("google_plan_signed_out", "Not signed in");
  if (state == urnet::SidecarPlanMachineRestarted)
    return T_("google_plan_restart",
              "Sign in again because your "
              "enclave restarted.");
  if (state == urnet::SidecarPlanMachineStopped)
    return T_("plans_error_stopped", "This enclave is stopped.");
  if (state == urnet::SidecarPlanMachineSignedIn) return {};
  return T_("templates_unavailable", "Unavailable");
}

// Why an act wasn't done.
std::string ErrorWords(const std::string& error, const std::string& name,
                       const std::string& company) {
  if (error == urnet::SidecarPersonalPlanErrorNotReleased)
    return T_("templates_unavailable", "Unavailable");
  if (error == urnet::SidecarPersonalPlanErrorNoReturn)
    return T_("plans_connect_computer",
              "Connect it on one of your "
              "computers. This app can’t "
              "open its sign-in yet.");
  if (error == urnet::SidecarPersonalPlanErrorOffline)
    return T_("compute_pay_offline",
              "You’re offline. Connect, then "
              "try again.");
  if (error == urnet::SidecarPersonalPlanErrorChanged)
    return T_("agent_prefs_moved",
              "This was changed on another "
              "device. Here is what it is "
              "now.");
  if (error == urnet::SidecarPersonalPlanErrorReplaced) return SignInReplacedText();
  if (error == urnet::SidecarPersonalPlanErrorExpired)
    return T_("plans_error_expired",
              "The sign-in expired. Connect "
              "again.");
  if (error == urnet::SidecarPersonalPlanErrorDenied) {
    return Format(T_("plans_error_denied", "The sign-in was declined at {}."), InSentence(company));
  }
  if (error == urnet::SidecarPersonalPlanErrorClosed) {
    return Format(T_("plans_error_closed", "The {} page was closed before the sign-in finished."),
                  InSentence(company));
  }
  if (error == urnet::SidecarPersonalPlanErrorOff)
    return T_("plans_off",
              "Your network’s policy turned this "
              "plan off.");
  if (error == urnet::SidecarPersonalPlanErrorNotEnded) {
    return Format(T_("plans_error_not_ended", "{} still has this login. Disconnect again."),
                  InSentence(company));
  }
  if (error == urnet::SidecarPersonalPlanErrorNoCopy)
    return T_("plans_error_no_copy",
              "Only a device that holds this "
              "login can end it.");
  if (error == urnet::SidecarPersonalPlanErrorCode)
    return T_("plans_error_code",
              "That isn’t a code Google shows. "
              "Copy it again.");
  if (error == urnet::SidecarPersonalPlanErrorTooOld)
    return T_("google_plan_old", "Update Antigravity");
  if (error == urnet::SidecarPersonalPlanErrorRestarted)
    return T_("google_plan_restart",
              "Sign in again because your "
              "enclave restarted.");
  if (error == urnet::SidecarPersonalPlanErrorStopped)
    return T_("plans_error_stopped", "This enclave is stopped.");
  return Format(T_("plans_refused", "{}: that didn’t work"), InSentence(name));
}

// The button of a machine's act.
std::string MachineActWords(const std::string& act) {
  if (act == urnet::SidecarPlanMachineSetup) return T_("google_plan_setup", "Set up");
  if (act == urnet::SidecarPlanMachineSignIn) return T_("sign_in", "Sign in");
  if (act == urnet::SidecarPlanMachineSandboxOn) {
    return Format(T_("google_plan_sandbox", "Sandbox {}"), std::string(T_("on", "On")));
  }
  if (act == urnet::SidecarPlanMachineSandboxOff) {
    return Format(T_("google_plan_sandbox", "Sandbox {}"), std::string(T_("off", "Off")));
  }
  return T_("plans_disconnect", "Disconnect");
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
  if (step.kind == urnet::SidecarPersonalPlanStepNotice) {
    return {Shown(step.plan_name),
            step.text.empty() ? std::string(T_("plans_grok_notice",
                                               "xAI’s page will say Grok Build, not URnetwork. "
                                               "xAI hasn’t approved URnetwork, and may block "
                                               "this or suspend your Grok account."))
                              : Shown(step.text),
            T_("continue_txt", "Continue")};
  }
  if (step.act == urnet::SidecarPersonalPlanReplace) {
    return {Format(T_("plans_replace_title", "Replace your {} login?"), name),
            Format(T_("plans_replace_body",
                      "This ends the login at {} on all your devices. Then you sign in again."),
                   company),
            T_("plans_replace", "Replace")};
  }
  if (step.act == urnet::SidecarPersonalPlanDisconnect) {
    return {Format(T_("plans_disconnect_title", "Disconnect {}?"), name),
            Format(T_("plans_disconnect_body",
                      "This ends the login at {} on all your devices, and removes it."),
                   company),
            T_("plans_disconnect", "Disconnect"), true};
  }
  if (step.act == urnet::SidecarPersonalPlanAllow) {
    return {Shown(step.plan_name),
            step.text.empty() ? Format(T_("plans_gateway_warning",
                                          "{} gives this login to one app, and may block your "
                                          "account for using it in another."),
                                       company)
                              : Shown(step.text),
            T_("continue_txt", "Continue")};
  }
  return {Shown(step.machine_name),
          !step.text.empty() ? Shown(step.text)
          : step.act == urnet::SidecarPlanMachineSetup
              ? std::string(T_("google_plan_setup_warning",
                               "Runs Google’s install command in your enclave."))
              : std::string(T_("google_plan_footer",
                               "Google AI runs in Google’s own Antigravity. URnetwork never sees "
                               "your Google login.")),
          MachineActWords(step.act), step.act == urnet::SidecarPlanMachineDisconnect};
}

std::string TitleOf(const Step& step) {
  if (step.kind == urnet::SidecarPersonalPlanStepConfirm ||
      step.kind == urnet::SidecarPersonalPlanStepNotice) {
    return QuestionOf(step).title;
  }
  if (step.kind == urnet::SidecarPersonalPlanStepAccount) {
    return Format(T_("plans_replace_title", "Replace your {} login?"),
                  InSentence(Shown(step.plan_name)));
  }
  if (step.kind == urnet::SidecarPersonalPlanStepDisclosure || step.machine_name.empty()) {
    return Shown(step.plan_name);
  }
  return Shown(step.machine_name);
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
  } else if (step.kind == urnet::SidecarPersonalPlanStepRelay) {
    MakeRelay(step);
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
  Asked asked = QuestionOf(step);
  if (step.kind == urnet::SidecarPersonalPlanStepAccount) {
    // another account came back: both, before one takes the other's place
    asked.body = Format(T_("plans_disconnect_body",
                           "This ends the login at {} on all your devices, and removes it."),
                        InSentence(Shown(step.company)));
    asked.button = T_("plans_replace", "Replace");
    asked.danger = true;
  }
  Say(asked.body);
  if (step.kind == urnet::SidecarPersonalPlanStepAccount) {
    Say(Format(T_("plans_change_from", "Current account · {}"), InSentence(Shown(step.account))));
    Say(Format(T_("plans_change_to", "New account · {}"), InSentence(Shown(step.new_account))));
  }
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
  ShowFoot({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}},
            {ButtonKind::Primary,
             {T_("copy", "Copy"), [this, code = step.code] { CopyText(*this, code, true); }}}});
}

// The sign-in of another machine: its address opened here, and the code that Google shows
// sent back.
void PlanStepSheet::MakeRelay(const Step& step) {
  Say(T_("google_plan_open_signin", "Open this address and sign in"));
  column().append(*MakeExact(Shown(step.address)));
  auto* acts = Gtk::make_managed<ActionLine>();
  acts->Set(
      {{T_("google_plan_open", "Open"), [address = step.address] { ext_launch::OpenUri(address); }},
       {T_("copy", "Copy"), [this, address = step.address] { CopyText(*this, address, true); }}});
  column().append(*acts);
  column().append(
      *MakeWords(T_("google_plan_paste", "Paste the code Google shows"), "ur-sc-detail"));
  auto* code = Gtk::make_managed<Gtk::PasswordEntry>();
  code->set_show_peek_icon(false);
  code->add_css_class("ur-input");
  code->add_css_class("ur-sc-input");
  kit::SetAccessibleLabel(*code, T_("google_plan_paste", "Paste the code Google shows"));
  const auto send = [this, code] {
    const std::string typed = code->get_text();
    if (typed.empty()) return;
    code->set_text("");
    act_([typed](const Controller& c) { c.sendCode(typed); });
  };
  const auto foot = [this, code, send] {
    ShowFoot({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}},
              {ButtonKind::Primary, {T_("done", "Done"), send, false, !code->get_text().empty()}}});
  };
  code->property_text().signal_changed().connect(foot);
  // gtkmm has no signal for it before 4.18
  auto* sends = new std::function<void()>(send);
  g_signal_connect_data(
      code->gobj(), "activate", G_CALLBACK(+[](GtkPasswordEntry*, gpointer run) {
        (*static_cast<std::function<void()>*>(run))();
      }),
      sends, +[](gpointer run, GClosure*) { delete static_cast<std::function<void()>*>(run); },
      GConnectFlags(0));
  column().append(*code);
  foot();
}

// ---- the page
// --------------------------------------------------------------------------------------

PersonalPlansScreen::PersonalPlansScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("account_plans", "Plans"), std::move(link)) {
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  plans_.SetUnder(0);
  column().AddBlock(plans_);
  keys_ = Gtk::make_managed<ProviderKeysPart>(
      [this](std::function<void(const urnet::SidecarProviderKeysViewController&)> act) {
        if (keysHolder_) keysHolder_->Act(std::move(act));
      },
      [this](const std::string& key) { this->context().open(ProviderKeyRoute(key)); });
  column().AddBlock(*keys_);

  inner().AddCard(machinesError_);
  inner().AddBlock(machinesRead_);
  machinesRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  where_ = inner().AddTitle(T_("google_plan_where", "Where Antigravity runs"));
  search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
    query_ = query;
    Act([query](const Controller& c) { c.setMachineQuery(query); });
  });
  inner().AddBlock(*search_);
  inner().AddCard(machines_);
  inner().AddCard(install_);
  inner().AddNote(T_("google_plan_footer",
                     "Google AI runs in Google’s own Antigravity. URnetwork never sees your "
                     "Google login."));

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
  DrawMachines(snapshot);
  DrawStep(snapshot && snapshot->step ? &*snapshot->step : nullptr);
  // an entry about one plan starts with that plan's connect, once
  const std::string& plan = route().argument;
  if (!asked_ && !plan.empty() && plan != kKeysSection && snapshot &&
      !ValuesOf(snapshot->plans).empty()) {
    asked_ = true;
    Act([plan](const Controller& c) { c.connect(plan); });
  }
}

void PersonalPlansScreen::DrawPlans(const Snapshot* snapshot) {
  const std::string failed = T_("plans_failed", "Your plans couldn’t be read.");
  const ReadView view = ReadViewFor(snapshot, ReadWords{failed, failed, failed});
  read_.Show(view);
  static const std::vector<PlanRow> none;
  const auto& plans = snapshot && view.body == ReadBody::Content ? ValuesOf(snapshot->plans) : none;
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
      card->cant = card->column->AddNote({});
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

// A plan: whose it is and how it stands, then the one thing to do about it.
void PersonalPlansScreen::DrawPlan(PlanCard& card, const PlanRow& plan, const Snapshot& snapshot) {
  const bool free = !snapshot.step;  // one act at a time on the page
  const std::string name = Shown(plan.name);
  const std::string company = Shown(plan.company);
  const auto& machines = ValuesOf(plan.machines);
  const auto& apps = ValuesOf(plan.apps);
  struct Line {
    char kind;  // the plan, a machine, its limit, the switch at a limit, an app
    size_t at = 0;
    size_t limit = 0;
  };
  std::vector<std::string> keys = {"plan"};
  std::vector<Line> lines = {{'p'}};
  for (size_t i = 0; i < machines.size(); ++i) {
    keys.push_back("machine:" + machines[i].key);
    lines.push_back({'m', i});
    for (size_t j = 0; j < ValuesOf(machines[i].limits).size(); ++j) {
      keys.push_back("limit:" + machines[i].key + ":" + std::to_string(j));
      lines.push_back({'l', i, j});
    }
  }
  if (plan.state == urnet::SidecarPersonalPlanLimited || plan.wait_at_limit) {
    keys.push_back("wait");
    lines.push_back({'w'});
  }
  for (size_t i = 0; i < apps.size(); ++i) {
    keys.push_back("app:" + apps[i].key);
    lines.push_back({'a', i});
  }
  card.rows.Show(keys, [&](Row& row, size_t index) {
    const Line& line = lines[index];
    ShowAll(row);
    if (line.kind == 'p') {
      row.SetTitle(name);
      SetTier(row, plan.tier_id);
      row.SetNote(JoinFacts({Shown(plan.account), StateWords(plan)}));
      const bool sending = snapshot.step && snapshot.step->plan == plan.key &&
                           snapshot.step->kind == urnet::SidecarPersonalPlanStepSending;
      row.SetBusy(sending);
      if (sending) return;
      const bool can = free && plan.connect_error.empty();
      if (plan.can_connect) {
        row.SetAction(
            {plan.state == urnet::SidecarPersonalPlanWaiting
                 ? T_("plans_sign_in_here", "Sign in here")
                 : T_("plans_connect", "Connect"),
             [this, key = plan.key] { Act([key](const Controller& c) { c.connect(key); }); }, false,
             can});
      } else if (plan.can_replace || plan.can_disconnect) {
        std::vector<Action> acts;
        if (plan.can_replace) {
          acts.push_back(
              {T_("plans_replace", "Replace"),
               [this, key = plan.key] { Act([key](const Controller& c) { c.replace(key); }); },
               false, can});
        }
        if (plan.can_disconnect) {
          acts.push_back(
              {T_("plans_disconnect", "Disconnect"),
               [this, key = plan.key] { Act([key](const Controller& c) { c.disconnect(key); }); },
               true, free});
        }
        row.SetMenu(acts);
      } else {
        row.SetValue("");
      }
    } else if (line.kind == 'm') {
      DrawMachine(row, machines[line.at], free, true);
    } else if (line.kind == 'l') {
      const auto& limit = ValuesOf(machines[line.at].limits)[line.limit];
      row.SetTitle(JoinFacts({Shown(limit.group), Shown(limit.window)}));
      row.SetNote(Format(T_("google_plan_remaining", "{0} left · Resets {1}"),
                         PercentText(limit.left_basis_points / 100),
                         ClockText(limit.reset_millis)));
    } else if (line.kind == 'w') {
      row.SetTitle(T_("plans_wait_limit", "Wait for the limit to reset"));
      row.SetSwitch(plan.wait_at_limit, [this, key = plan.key](bool on) {
        Act([key, on](const Controller& c) { c.setLimitWait(key, on); });
      });
      row.set_sensitive(free);
    } else {
      const auto& app = apps[line.at];
      row.SetTitle(
          Format(T_("plans_gateway_row", "{0} on {1}"), InSentence(Shown(app.name)),
                 InSentence(app.device_name.empty()
                                ? std::string(T_("bot_sessions_another_device", "Another device"))
                                : Shown(app.device_name))));
      row.SetNote(T_("plans_gateway_title", "Other apps that may use it"));
      if (app.here) {
        row.SetSwitch(app.allowed, [this, key = plan.key, harness = app.harness](bool on) {
          Act([key, harness, on](const Controller& c) { c.setAllowed(key, harness, on); });
        });
      } else {
        // another computer's switch is turned there
        row.SetValue(app.allowed ? T_("on", "On") : T_("off", "Off"));
      }
      row.set_sensitive(free);
    }
  });
  const bool cant = (plan.can_connect || plan.can_replace) && !plan.connect_error.empty();
  SetWords(*card.cant, cant ? ErrorWords(plan.connect_error, name, company) : std::string());
  card.cant->set_visible(cant);
  SetWords(*card.warning, Format(T_("plans_gateway_warning",
                                    "{} gives this login to one app, and may block your account "
                                    "for using it in another."),
                                 InSentence(company)));
  card.warning->set_visible(plan.apps_warn);
  card.recorded->set_visible(plan.apps_warn);
  const bool failed = !snapshot.error_id.empty() && snapshot.error_plan == plan.key &&
                      snapshot.error_machine.empty();
  card.error.Show(
      failed ? ErrorWords(snapshot.error_id, name, company) : std::string(),
      Action{T_("got_it", "Got it"), [this] { Act([](const Controller& c) { c.clearError(); }); }});
}

// What runs on a machine, who is signed in there, and the one thing it needs.
void PersonalPlansScreen::DrawMachine(Row& row, const MachineRow& machine, bool free, bool ofPlan) {
  ShowAll(row);
  std::vector<std::string> facts;
  if (!machine.version.empty()) {
    facts.push_back(Format(T_("google_plan_version", "Antigravity {}"), Shown(machine.version)));
  }
  if (!machine.account.empty()) {
    facts.push_back(
        Format(T_("google_plan_identity", "Signed in as {}"), InSentence(Shown(machine.account))));
  }
  facts.push_back(Shown(machine.plan));
  facts.push_back(MachineStateWords(machine.state));
  if (machine.workspace)
    facts.push_back(
        T_("google_plan_workspace", "Your Workspace administrator sets the data terms."));
  if (machine.credits) facts.push_back(T_("google_plan_credits", "AI credits on"));
  std::string note = JoinFacts(facts);
  if (!ofPlan) {
    std::string models;
    for (const std::string& model : ShownNames(machine.models)) {
      models += (models.empty() ? "" : ", ") + model;
    }
    note = LinesOf({note, models});
  }
  row.SetTitle(Shown(machine.name));
  row.SetNote(note);
  std::vector<Action> acts;
  const auto add = [&](const std::string& act, bool danger = false) {
    acts.push_back({MachineActWords(act),
                    [this, key = machine.key, act] {
                      Act([key, act](const Controller& c) { c.askMachine(key, act); });
                    },
                    danger, free});
  };
  if (machine.can_sign_in) add(urnet::SidecarPlanMachineSignIn);
  if (machine.can_set_up) add(urnet::SidecarPlanMachineSetup);
  if (machine.can_set_sandbox && !ofPlan) {
    add(machine.sandbox ? urnet::SidecarPlanMachineSandboxOff : urnet::SidecarPlanMachineSandboxOn);
  }
  if (machine.can_disconnect) add(urnet::SidecarPlanMachineDisconnect, true);
  if (acts.empty()) {
    row.SetValue("");
  } else if (acts.size() == 1) {
    row.SetAction(acts.front());
  } else {
    row.SetMenu(acts);
  }
}

// T61: where Antigravity runs, each with the one thing that it needs.
void PersonalPlansScreen::DrawMachines(const Snapshot* snapshot) {
  const bool opens = snapshot && snapshot->machines_open;
  if (opens != machinesOpen_) {
    machinesOpen_ = opens;
    if (opens) {
      OpenInner(kMachinesKey, T_("google_plan_title", "Google AI"),
                [this] { Act([](const Controller& c) { c.closeMachines(); }); });
    } else {
      CloseInner();
    }
  }
  if (!opens) return;
  const PlanRow* google = nullptr;
  for (const PlanRow& plan : ValuesOf(snapshot->plans)) {
    if (plan.key == urnet::SidecarPersonalPlanGoogle) google = &plan;
  }
  machinesError_.Show(
      snapshot->error_id.empty()
          ? std::string()
          : ErrorWords(
                snapshot->error_id,
                google ? Shown(google->name) : std::string(T_("google_plan_title", "Google AI")),
                google ? Shown(google->company) : "Google"),
      Action{T_("got_it", "Got it"), [this] { Act([](const Controller& c) { c.clearError(); }); }});
  const ReadWords words{
      T_("google_plan_no_machine", "No eligible computer or enclave is available."),
      T_("plans_failed",
         "Your plans "
         "couldn’t be "
         "read.")};
  const ReadView view = snapshot->machines_read ? ReadViewOf(*snapshot->machines_read, words)
                                                : UnavailableView(words);
  machinesRead_.Show(view);
  static const std::vector<MachineRow> none;
  const auto& machines = view.body == ReadBody::Content ? ValuesOf(snapshot->machines) : none;
  where_->set_visible(!machines.empty());
  search_->set_visible(snapshot->machine_count > kSmallCount || !query_.empty());
  std::vector<std::string> keys;
  bool needs = false;
  for (const MachineRow& machine : machines) {
    keys.push_back(machine.key);
    needs = needs || (!machine.enclave && (machine.state == urnet::SidecarPlanMachineNotFound ||
                                           machine.state == urnet::SidecarPlanMachineTooOld));
  }
  if (!machines.empty() && snapshot->more_machines) keys.push_back(" more");
  machines_.Show(keys, [&](Row& row, size_t index) {
    if (index == machines.size()) {
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      row.OnPress([this] { Act([](const Controller& c) { c.loadMoreMachines(); }); });
      return;
    }
    DrawMachine(row, machines[index], !snapshot->step, false);
  });
  install_.Show(needs ? std::vector<std::string>{"install"} : std::vector<std::string>{},
                [](Row& row, size_t) {
                  row.SetTitle(T_("learn_more", "Learn more"));
                  row.SetGo();
                  row.OnPress([] { ext_launch::OpenUri(kInstallPage); });
                });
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
