// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppPage.hpp"

#include <algorithm>
#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

// a word that a snapshot may have none of
void SetNote(Gtk::Label& note, const std::string& text) {
  SetWords(note, text);
  note.set_visible(!text.empty());
}

}  // namespace

GoAppPage::GoAppPage(Column& into, Screen screen)
    : screen_(std::move(screen)),
      asks_({screen_.act, [this](const std::string& question) { sheets_.OpenPublish(question); },
             [this] { screen_.context.open(Route{"pending_approvals"}); }}),
      log_([this] {
        screen_.context.open(GoAppLogRoute({key_, logDevice_, logDeviceName_}));
      }),
      sheets_(screen_.over,
              {screen_.act, [this] { screen_.context.open(Route{"ST7"}); }}) {
  content_.set_margin(0);
  content_.SetUnder(0);
  content_.AddBlock(problem_);
  content_.AddBlock(asks_);
  buildBox_.append(build_);
  now_.AddBlock(buildBox_);
  content_.AddCard(now_);
  slow_ = content_.AddNote({});
  content_.AddCard(runOn_);
  agent_ = content_.AddNote({});
  goesOn_ = content_.AddNote({});
  data_ = content_.AddNote({});
  cannotBuild_ = content_.AddNote({});
  content_.AddCard(addresses_);
  strangers_ = content_.AddNote(T_(
      "go_app_strangers", "Strangers can reach it, so whatever it sends or spends waits for you."));
  content_.AddBlock(hole_);
  // a section of its own, with its title in it
  content_.AddTitle(static_cast<Gtk::Widget&>(log_));
  content_.AddTitle(T_("go_app_may", "What it may do"));
  nothing_ = content_.AddNote(
      T_("go_app_nothing_allowed",
         "You haven’t allowed anything yet. It asks when it needs something."));
  content_.AddCard(permissions_);
  content_.AddCard(budget_);
  content_.AddCard(source_);
  didTitle_ = content_.AddTitle(T_("go_app_did", "What it did"));
  content_.AddCard(acts_);

  read_.OnRetry([this] { screen_.act([](const Controller& c) { c.refresh(); }); });
  read_.set_visible(false);
  into.AddBlock(read_);

  // the rows' times
  minute_ = Glib::signal_timeout().connect_seconds(
      [this] {
        if (content_.get_mapped() && isRead()) Redraw();
        return true;
      },
      60);
}

GoAppPage::~GoAppPage() { minute_.disconnect(); }

void GoAppPage::Enter(const std::string& key, const std::string& name) {
  Leave();
  key_ = key;
  name_ = name;
  read_.set_visible(!key.empty());
  read_.Show(ReadView{});
}

void GoAppPage::Leave() {
  key_.clear();
  name_.clear();
  shown_.reset();
  logDevice_.clear();
  logDeviceName_.clear();
  read_.set_visible(false);
  problem_.Show({});
  asks_.Clear();
  log_.Clear();
  sheets_.Clear();
}

bool GoAppPage::isRead() const {
  return shown_ && shown_->read && shown_->read->state == urnet::SidecarReadContent;
}

std::string GoAppPage::title() const {
  const std::string shown = Shown(shown_ && !shown_->name.empty() ? shown_->name : name_);
  return shown.empty() ? std::string(T_("go_apps_title", "Go apps")) : shown;
}

void GoAppPage::Draw(const Snapshot* snapshot) {
  const std::string state = isRead() ? shown_->state_id : std::string();
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  // the errors themselves are T73's
  faultCount_ = snapshot && snapshot->faults ? snapshot->faults->count : 0;
  if (shown_) shown_->faults.reset();
  const std::string none = T_("go_app_not_found",
                              "There is no Go app here. A Go app is a folder with a go.mod file.");
  read_.Show(ReadViewFor(
      snapshot, GoAppReadWords(shown_ ? shown_->read : std::nullopt, none,
                               T_("go_apps_failed", "The Go apps couldn’t be read."), none)));
  if (isRead()) {
    if (logDevice_ != shown_->log_device_id) {
      logDevice_ = shown_->log_device_id;
      log_.Clear();
      screen_.logOf(logDevice_);
    }
    logDeviceName_ = shown_->log_device_name;
    Redraw();
    // its log is said to no one, a change of what it does is
    if (!state.empty() && state != shown_->state_id)
      Announce(content_, JoinFacts({title(), GoAppStateWords(shown_->state_id)}));
    sheets_.Show(*shown_);
  } else {
    sheets_.Clear();
  }
  screen_.changed();
}

void GoAppPage::DrawLog(const urnet::SidecarGoAppLogSnapshot* snapshot) {
  // the lines of another device's are on their way out
  if (snapshot && snapshot->device_id != logDevice_) return;
  log_.Show(snapshot, logDeviceName_);
}

void GoAppPage::Redraw() {
  problem_.Show(GoAppProblemWords(*shown_));
  asks_.Show(*shown_);
  DrawNow();
  DrawAddresses();
  hole_.Show(*shown_, screen_.act);
  DrawPermissions();
  DrawSource();
  DrawActs();
}

// ---- what it does now ----------------------------------------------------------------

// Where it runs and how that goes, this device first, and what its build does meanwhile.
void GoAppPage::DrawNow() {
  const Snapshot& shown = *shown_;
  const auto& runs = ValuesOf(shown.runs);
  const bool several = std::count_if(runs.begin(), runs.end(),
                                     [](const auto& run) { return run.can_stop; }) > 1;
  std::vector<std::string> keys;
  for (const auto& run : runs) keys.push_back("run:" + run.device_id);
  if (keys.empty()) keys.push_back("state");
  now_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (runs.empty()) {
      row.SetTitle(GoAppStateWords(shown.state_id));
      return;
    }
    const auto& run = runs[index];
    const std::string state = GoAppRunStateWords(run);
    const bool stops = several && run.can_stop;
    const std::string seen = GoAppSeenWords(run.seen_at_millis);
    row.SetTitle(GoAppDeviceWords(run.device_name, run.this_device));
    row.SetNote(JoinFacts({stops ? state : std::string(),
                           run.place_id == urnet::SidecarGoAppPlaceEnclave
                               ? T_("programs_place_enclave", "Enclave")
                               : "",
                           seen.empty() ? AgoText(run.since_millis) : seen,
                           Shown(run.error_text)}));
    if (stops) {
      row.SetAction({T_("bot_run_stop", "Stop"),
                     [this, device = run.device_id] {
                       screen_.act([device](const Controller& c) { c.stopGoApp(device); });
                     },
                     true, shown.can_stop});
    } else {
      row.SetStatus(GoAppDot(run.state_id, run.seen_at_millis != 0), state);
    }
  });
  std::string slow;
  for (const auto& run : runs) {
    const std::string line = GoAppSlowWords(run);
    if (!line.empty()) slow += (slow.empty() ? "" : "\n") + line;
  }
  SetNote(*slow_, slow);
  build_.Show(shown);
  buildBox_.get_ancestor(GTK_TYPE_LIST_BOX_ROW)->set_visible(build_.get_visible());
  runOn_.Show(shown.can_run_on ? std::vector<std::string>{"run-on"} : std::vector<std::string>{},
              [this, runsHere = shown.runs_here](Row& row, size_t) {
                row.SetTitle(GoAppRunOnWords(runsHere));
                row.SetGo();
                row.OnPress([this] {
                  screen_.act([](const Controller& c) { c.openPlaces(true); });
                });
              });
  SetNote(*agent_, shown.agent_name.empty()
                       ? std::string()
                       : Format(T_("go_app_built_by", "Built by {}"), Within(shown.agent_name)));
  const std::string others = NamesText(ValuesOf(shown.other_names));
  SetNote(*goesOn_,
          shown.goes_on_without
              ? Format(T_("go_app_goes_on", "It runs on {} too. You can close this app."), others)
              : std::string());
  SetNote(*data_, shown.goes_on_without && shown.data_here
                      ? Format(T_("go_app_data_here",
                                  "Its data is stored on this device. While this app is closed, "
                                  "what it saves waits, and it can read only what was kept on "
                                  "{}."),
                               others)
                      : std::string());
  SetNote(*cannotBuild_, GoAppCannotBuildWords(shown.build));
}

// Each address whole, with who may open it and until when.
void GoAppPage::DrawAddresses() {
  const auto& addresses = ValuesOf(shown_->addresses);
  std::vector<std::string> keys;
  bool strangers = false;
  for (const auto& address : addresses) {
    // another address is another row: its menu is of it
    keys.push_back(address.host + "\n" + address.url);
    strangers = strangers || address.strangers;
  }
  addresses_.Show(keys, [&](Row& row, size_t index) {
    const auto& address = addresses[index];
    row.SetExact(Shown(address.host));
    row.SetNote(JoinFacts({GoAppAudienceWords(address.audience_id),
                           GoAppUntilWords(address.expires_at_millis)}));
    if (!FirstDrawn(row)) return;
    row.SetMenu({{T_("crypto_invoice_copy_address", "Copy address"),
                  [this, url = address.url] { CopyText(content_, url); }},
                 {T_("widget_open", "Open"), [url = address.url] {
                    // what it leads to is the person's own site, and nothing but a site
                    if (url.rfind("https://", 0) == 0) ext_launch::OpenUri(url);
                  }}});
  });
  strangers_->set_visible(strangers);
}

// ---- what it may do ------------------------------------------------------------------

void GoAppPage::DrawPermissions() {
  const Snapshot& shown = *shown_;
  const auto& permissions = ValuesOf(shown.permissions);
  nothing_->set_visible(permissions.empty());
  std::vector<std::string> keys;
  for (const auto& permission : permissions) keys.push_back(permission.key);
  permissions_.Show(keys, [&](Row& row, size_t index) {
    const auto& permission = permissions[index];
    const GoAppAllowed words = GoAppAllowedWords(permission);
    const bool withdraws = shown.making_id == urnet::SidecarGoAppDoWithdraw &&
                           shown.making_key == permission.key;
    row.ShowWhole();
    row.SetTitle(words.thing);
    row.SetNoteLines(-1);
    row.SetNote(words.allows);
    row.SetAction({T_("attached_withdraw", "Withdraw"),
                   [this, permission] { AskWithdraw(permission); }, true,
                   shown.making_id.empty()});
    row.SetBusy(withdraws);
  });

  const bool budgets =
      shown.spends || shown.day_budget_nano_usd != 0 || shown.spent_today_nano_usd != 0;
  budget_.Show(budgets ? std::vector<std::string>{"budget", "spent"} : std::vector<std::string>{},
               [&](Row& row, size_t index) {
                 if (index == 0) {
                   row.SetTitle(T_("overrun_daily", "Daily budget"));
                   row.SetGo(shown.day_budget_nano_usd == 0
                                 ? std::string(T_("go_app_budget_none", "None, so it can’t spend"))
                                 : MoneyText(shown.day_budget_nano_usd, Money::Balance));
                   row.OnPress([this] { sheets_.OpenBudget(); });
                 } else {
                   row.SetTitle(T_("go_app_spent_today", "Spent today"));
                   row.SetValue(MoneyText(shown.spent_today_nano_usd, Money::Balance));
                 }
               });
}

void GoAppPage::AskWithdraw(const urnet::SidecarGoAppPermission& permission) {
  if (!isRead()) return;
  const GoAppAllowed words = GoAppAllowedWords(permission);
  const std::string name = Within(shown_->name);
  Confirm(screen_.over,
          {T_("go_app_withdraw_title", "Withdraw this permission?"),
           JoinFacts({words.thing, words.allows}) + "\n\n" +
               (shown_->withdraw_stops
                    ? Format(T_("go_app_withdraw_stops",
                                "{} stops now. It asks again the next time it needs this."),
                             name)
                    : Format(T_("go_app_withdraw_body",
                                "{} asks again the next time it needs this."),
                             name)),
           T_("attached_withdraw", "Withdraw"), true},
          [this, app = key_, key = permission.key, alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired() || app != key_) return;
            screen_.act([key](const Controller& c) { c.withdraw(key); });
          });
}

// ---- its source, and what it did -----------------------------------------------------

// Always open to see and to edit.
void GoAppPage::DrawSource() {
  const Snapshot& shown = *shown_;
  const urnet::SidecarGoAppBuild build = shown.build.value_or(urnet::SidecarGoAppBuild{});
  std::string note;
  if (GoAppIsBuilding(build)) {
    // it says what it does now, above
  } else if (faultCount_ != 0) {
    note = Counted(T_("go_app_errors", "Errors"), faultCount_);
  } else if (!ValuesOf(build.missing_modules).empty() || !build.error_text.empty()) {
    note = T_("go_app_build_failed", "The build didn’t finish.");
  } else if (shown.file && shown.file->source_moved) {
    note = T_("go_app_source_moved", "The source has changed since this was built.");
  }
  source_.Show({"source"}, [&](Row& row, size_t) {
    row.SetTitle(T_("go_app_source", "Source"));
    row.SetNoteLines(-1);
    row.SetNote(note);
    row.SetGo(shown.file ? StoredSize(shown.file->byte_count) : std::string());
    row.OnPress([this] { screen_.context.open(GoAppBuildRoute(key_)); });
  });
}

void GoAppPage::DrawActs() {
  const auto& acts = ValuesOf(shown_->acts);
  std::vector<std::string> keys;
  for (const auto& act : acts) keys.push_back(act.key);
  didTitle_->set_visible(!acts.empty());
  acts_.Show(keys, [&](Row& row, size_t index) {
    const auto& act = acts[index];
    row.ShowWhole();
    row.SetTitle(Shown(act.thing.empty() ? act.call : act.thing));
    row.SetNote(JoinFacts({act.thing.empty() ? std::string() : Shown(act.call),
                           AgoText(act.at_millis)}));
    if (act.outcome_id == urnet::SidecarGoAppActRefused) {
      row.SetStatus(Dot::Failed, T_("go_app_refused", "Refused"));
    } else if (act.outcome_id == urnet::SidecarGoAppActWaiting) {
      row.SetStatus(Dot::Waiting, T_("program_status_waiting", "Waiting"));
    } else if (act.outcome_id == urnet::SidecarGoAppActFailed) {
      row.SetStatus(Dot::Failed, T_("program_status_failed", "Failed"));
    } else if (act.outcome_id == urnet::SidecarGoAppActUncertain) {
      row.SetStatus(Dot::Waiting, T_("go_app_uncertain", "May have been done"));
    } else {
      row.SetValue("");
    }
  });
}

// ---- the bar and the foot ------------------------------------------------------------

// The first build is the page's button, and what it does and finds shows at Source.
std::string GoAppPage::menuKey() const {
  const bool again = isRead() && shown_->can_build && shown_->file &&
                     shown_->primary_id != urnet::SidecarGoAppDoBuild;
  return key_ + (again ? " again" : "");
}

std::vector<Action> GoAppPage::menu() {
  if (menuKey() == key_) return {};
  return {GoAppBuildAgain(screen_.act)};
}

// The page's one button. Stop asks nothing first: it works at once, on every device.
std::vector<FootButton> GoAppPage::foot() const {
  if (!isRead()) return {};
  const std::string& primary = shown_->primary_id;
  if (primary == urnet::SidecarGoAppDoStop) {
    return {{ButtonKind::Secondary,
             {T_("bot_run_stop", "Stop"),
              [this] { screen_.act([](const Controller& c) { c.stopGoApp(""); }); }, true,
              shown_->can_stop},
             shown_->stopping}};
  }
  if (primary == urnet::SidecarGoAppDoRun) return {GoAppRunButton(*shown_, screen_.act)};
  if (primary == urnet::SidecarGoAppDoBuild) return {GoAppBuildButton(*shown_, screen_.act)};
  return {};
}

}  // namespace urnw::sidecar::bot
