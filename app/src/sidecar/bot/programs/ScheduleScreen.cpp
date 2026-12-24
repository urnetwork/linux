// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ScheduleScreen.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarProgramScheduleSnapshot;
using Controller = urnet::SidecarProgramScheduleViewController;

// how many of a list's names its row says before it is opened
constexpr size_t kNamesShown = 3;

// Why a device can't run a schedule; "" where it can.
std::string UnfitWords(const std::string& unfit) {
  if (unfit == urnet::SidecarRunnerThisDevice)
    return T_("programs_runner_this", "Doesn’t run while its app is away");
  if (unfit == urnet::SidecarRunnerNotLive) return T_("bot_agent_status_offline", "Offline");
  if (unfit == urnet::SidecarRunnerReadOnly) return T_("calendar_links_read_only", "Read only");
  if (unfit == urnet::SidecarRunnerTemporary)
    return T_("programs_runner_temporary", "Gone after its work");
  return {};
}

std::string FinishWords(const urnet::SidecarProgramFinish& finish) {
  return JoinFacts({finish.practice == urnet::SidecarFinishMerge
                        ? T_("programs_merge", "Merge and push")
                        : T_("programs_pull_request", "Update the pull request"),
                    Shown(finish.target), Shown(finish.remote), Shown(finish.destination)});
}

// What the form still needs, named as its own row is; "" for what is said under a field.
std::string NeedWords(const std::string& problem) {
  if (problem == urnet::SidecarScheduleNeedsTime) return T_("programs_time", "Time");
  if (problem == urnet::SidecarScheduleNeedsRunner) return T_("device", "Device");
  if (problem == urnet::SidecarScheduleNeedsDays) return T_("programs_day", "Day");
  if (problem == urnet::SidecarScheduleNeedsDate) return T_("programs_date", "Date");
  if (problem == urnet::SidecarScheduleNeedsZone) return T_("settings_calendar_zone", "Time zone");
  if (problem == urnet::SidecarScheduleNeedsDue) return T_("programs_due_by", "Due by");
  if (problem == urnet::SidecarScheduleNeedsRunBudget)
    return T_("programs_run_budget", "USD per run");
  if (problem == urnet::SidecarScheduleNeedsMonthBudget)
    return T_("programs_month_budget", "USD per month");
  if (problem == urnet::SidecarScheduleNeedsFinish) return T_("programs_branch", "Source branch");
  return {};
}

std::string OrNone(const std::string& words) {
  return words.empty() ? std::string(T_("none", "None")) : words;
}

}  // namespace

// ---- the names a run may reach --------------------------------------------------------------

ReachSheet::ReachSheet(Gtk::Widget& over, const Glib::ustring& title, Acts acts,
                       std::function<void()> left)
    : LiveSheet(over, title, std::move(left)),
      acts_(std::move(acts)),
      field_(title, [this](const std::string& text) {
        add_->set_sensitive(text.find_first_not_of(" \t") != std::string::npos);
      }) {
  field_.onEnter = [this] { Add(); };
  column().append(field_);
  add_ = MakeButton(ButtonKind::Secondary, {T_("add", "Add"), [this] { Add(); }, false, false});
  add_->set_halign(Gtk::Align::START);
  column().append(*add_);
  column().append(names_);
}

void ReachSheet::Add() {
  const std::string text = field_.text();
  const size_t from = text.find_first_not_of(" \t");
  if (from == std::string::npos) return;
  asked_ = text.substr(from, text.find_last_not_of(" \t") - from + 1);
  acts_.add(asked_);
}

void ReachSheet::Show(const std::vector<std::string>& names, bool bad) {
  field_.SetWhy(bad ? T_("programs_bad_name", "That isn’t a full name. Patterns aren’t allowed.")
                    : "");
  // a name that was taken shows below, so its line is free for the next
  if (!asked_.empty() && std::find(names.begin(), names.end(), asked_) != names.end()) {
    asked_.clear();
    field_.Clear();
    add_->set_sensitive(false);
  }
  names_.set_visible(!names.empty());
  names_.Show(names, [&](Row& row, size_t index) {
    const std::string& name = names[index];
    if (!FirstDrawn(row)) return;
    row.ShowWhole();
    row.SetTitle(Shown(name));
    row.SetAction({T_("remove", "Remove"), [this, name] { acts_.remove(name); }, true});
  });
}

FinishSheet::FinishSheet(Gtk::Widget& over,
                         std::function<void(const urnet::SidecarProgramFinish&)> add,
                         std::function<void()> left)
    : LiveSheet(over, T_("programs_add_branch", "Add a branch"), std::move(left)) {
  finish_.remote = "origin";
  finish_.practice = urnet::SidecarFinishPullRequest;
  auto* practice = Gtk::make_managed<Choice>(
      T_("programs_add_branch", "Add a branch"),
      std::vector<Option>{{urnet::SidecarFinishPullRequest,
                           T_("programs_pull_request", "Update the pull request")},
                          {urnet::SidecarFinishMerge, T_("programs_merge", "Merge and push")}},
      [this](const std::string& id) { finish_.practice = id; });
  practice->Set(finish_.practice);
  column().append(*practice);
  const auto field = [this](const Glib::ustring& name, std::string urnet::SidecarProgramFinish::*of) {
    auto* line = Gtk::make_managed<FormField>(
        name, [this, of](const std::string& text) { finish_.*of = text; });
    line->Set(finish_.*of);
    column().append(*line);
  };
  field(T_("programs_repository", "Repository"), &urnet::SidecarProgramFinish::repository);
  field(T_("programs_branch", "Source branch"), &urnet::SidecarProgramFinish::branch);
  field(T_("programs_target", "Target branch"), &urnet::SidecarProgramFinish::target);
  field(T_("programs_remote", "Remote"), &urnet::SidecarProgramFinish::remote);
  field(T_("bridge_destination", "Destination"), &urnet::SidecarProgramFinish::destination);
  column().append(bad_);
  SetFoot({T_("add", "Add"), [this, add = std::move(add)] { add(finish_); }});
}

void FinishSheet::Show(bool bad) {
  bad_.Show(bad ? T_("programs_bad_branch", "Name one repository, and branches without patterns.")
                : "");
}

// ---- the page ------------------------------------------------------------------------------

ScheduleScreen::ScheduleScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("programs_schedule", "Schedule"), std::move(link)),
      asks_({[this](int64_t version, const std::string& key, bool on) {
               Act([version, key, on](const Controller& c) { c.accept(version, key, on); });
             },
             [this] { Act([](const Controller& c) { c.review(); }); }}),
      foot_({[this] { Act([](const Controller& c) { c.review(); }); },
             [this](int64_t version) {
               Act([version](const Controller& c) { c.act(version); });
             }}) {
  MakeForm();
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);

  first_.set_margin(0);
  first_.SetUnder(0);
  terms_.set_margin(0);
  terms_.SetUnder(0);
  inner().AddBlock(first_);
  inner().AddBlock(asks_);
  inner().AddBlock(terms_);
  feet_.append(foot_);
  feet_.append(done_);
  done_.Show({{ButtonKind::Primary, {T_("done", "Done"), [this] {
                                       if (const auto back = this->context().back) back();
                                     }}}});
  done_.set_visible(false);
  SetFoot(&feet_);
  feet_.set_visible(false);

  Open(
      [program = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openProgramScheduleViewController(api, program);
      },
      // a schedule that has none yet starts in this machine's zone
      [](const Controller& c) { c.setDefaultZone(LocalZone().name); });
}

void ScheduleScreen::MakeForm() {
  form_.set_margin(0);
  form_.SetUnder(0);
  unread_ = form_.AddNote(
      T_("programs_reach_unread",
         "What this schedule may use and spend now couldn’t be read. What you don’t enter "
         "again is no longer allowed."));
  form_.AddTitle(T_("programs_when", "When"));
  every_ = Gtk::make_managed<Choice>(
      T_("programs_when", "When"),
      std::vector<Option>{{urnet::SidecarScheduleDaily, T_("programs_daily", "Daily")},
                          {urnet::SidecarScheduleWeekly, T_("programs_weekly", "Weekly")},
                          {urnet::SidecarScheduleHourly, T_("programs_hourly", "Hourly")},
                          {urnet::SidecarScheduleOnce, T_("programs_once", "Once")}},
      [this](const std::string& id) { Act([id](const Controller& c) { c.setEvery(id); }); });
  form_.AddBlock(*every_);
  WhenRows::Acts when;
  when.day = [this](const std::string& day, bool on) {
    Act([day, on](const Controller& c) { c.setDay(day, on); });
  };
  when.time = [this](int64_t hour, int64_t minute) {
    Act([hour, minute](const Controller& c) { c.setTime(hour, minute); });
  };
  when.hours = [this](int64_t hours) { Act([hours](const Controller& c) { c.setHours(hours); }); };
  when.date = [this](const std::string& day) {
    Act([day](const Controller& c) { c.setDate(day); });
  };
  when.hasDue = [this](bool on) { Act([on](const Controller& c) { c.setHasDue(on); }); };
  when.dueTime = [this](int64_t hour, int64_t minute) {
    Act([hour, minute](const Controller& c) { c.setDueTime(hour, minute); });
  };
  when.dueMinutes = [this](int64_t minutes) {
    Act([minutes](const Controller& c) { c.setDueMinutes(minutes); });
  };
  when_ = Gtk::make_managed<WhenRows>(*this, std::move(when));
  form_.AddBlock(*when_);
  form_.AddCard(more_);
  form_.AddTitle(T_("bot_agent_runs_on", "Runs on"));
  form_.AddCard(runners_);
  form_.AddTitle(T_("programs_allowed", "What a run may do"));
  form_.AddCard(reach_);
  form_.AddTitle(T_("programs_budget", "Budget"));
  runBudget_ = Gtk::make_managed<FormField>(
      T_("programs_run_budget", "USD per run"),
      [this](const std::string& usd) { Act([usd](const Controller& c) { c.setRunBudget(usd); }); });
  form_.AddBlock(*runBudget_);
  monthBudget_ = Gtk::make_managed<FormField>(
      T_("programs_month_budget", "USD per month"), [this](const std::string& usd) {
        Act([usd](const Controller& c) { c.setMonthBudget(usd); });
      });
  form_.AddBlock(*monthBudget_);
  form_.AddNote(T_("programs_schedule_notice",
                   "Actions beyond this approval or after untrusted input pause the run and "
                   "notify you."));
  needs_ = form_.AddNote({});
}

void ScheduleScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const std::string failed = T_("programs_failed", "Couldn't load your programs.");
  read_.Show(ReadViewFor(snapshot, ReadWords{failed, failed}));
  const bool formed = snapshot && snapshot->form;
  if (formed) DrawForm();
  DrawTerms();

  const bool done = snapshot && snapshot->review &&
                    snapshot->review->stage == urnet::SidecarReviewStageDone;
  const bool shows = foot_.Show(formed && snapshot->review ? &*snapshot->review : nullptr,
                                T_("programs_schedule", "Schedule"));
  foot_.set_visible(shows);
  done_.set_visible(done);
  feet_.set_visible(shows || done);
}

void ScheduleScreen::DrawForm() {
  const auto& form = *shown_->form;
  unread_->set_visible(form.reach_unread);
  every_->Set(form.every);
  when_->Show(form);
  const std::vector<std::string> rows = {"zone", "catch", "pause"};
  more_.Show(rows, [&](Row& row, size_t index) {
    if (rows[index] == "zone") {
      row.SetTitle(T_("settings_calendar_zone", "Time zone"));
      row.SetValue(Shown(form.zone));
      return;
    }
    const bool pause = rows[index] == "pause";
    row.SetTitle(pause ? T_("programs_pause", "Wait for approval")
                       : T_("programs_catch", "Catch up after offline time"));
    row.SetGo(MinutesText(pause ? form.pause_minutes : form.catch_up_minutes));
    row.OnPress([this, pause] { OpenLengths(pause); });
  });

  const auto& runners = ValuesOf(form.runners);
  std::vector<std::string> keys;
  for (const auto& runner : runners) keys.push_back("runner:" + runner.key);
  if (runners.empty()) keys.push_back("none");
  runners_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    if (index >= runners.size()) {
      row.SetTitle(T_("programs_no_runner", "None of your devices can run it"));
      return;
    }
    const auto& runner = runners[index];
    row.SetTitle(Shown(runner.name));
    row.SetNote(UnfitWords(runner.unfit));
    row.SetChoice(runner.key == form.runner);
    row.set_sensitive(runner.unfit == urnet::SidecarRunnerFits);
    row.OnPress(
        [this, key = runner.key] { Act([key](const Controller& c) { c.setRunner(key); }); });
  });
  DrawReach();

  const auto& problems = ValuesOf(form.problems);
  runBudget_->Set(form.run_budget);
  monthBudget_->Set(form.month_budget);
  const bool under = std::find(problems.begin(), problems.end(),
                               urnet::SidecarScheduleMonthUnderRun) != problems.end();
  monthBudget_->SetWhy(
      under ? T_("programs_month_under_run", "A month must allow at least one run") : "");
  // what is still open, beside the button that waits for it
  std::vector<std::string> needs;
  for (const auto& problem : problems) {
    const std::string words = NeedWords(problem);
    if (!words.empty()) needs.push_back(words);
  }
  needs_->set_text(needs.empty()
                       ? std::string()
                       : Format(T_("programs_still_needs", "Still needed: {}"), NamesText(needs)));
  needs_->set_visible(!needs.empty());
}

const std::vector<std::string>& ScheduleScreen::Names(const std::string& kind) const {
  static const urnet::SidecarProgramScheduleForm kNone;
  const auto& form = shown_ && shown_->form ? *shown_->form : kNone;
  return ValuesOf(kind == urnet::SidecarScheduleReachTool        ? form.tools
                  : kind == urnet::SidecarScheduleReachRecipient ? form.recipients
                  : kind == urnet::SidecarScheduleReachDomain    ? form.domains
                                                                 : form.sites);
}

// What a run may use and reach, and the branches it may finish.
void ScheduleScreen::DrawReach() {
  const auto& form = *shown_->form;
  const std::vector<std::pair<const char*, const char*>> kinds = {
      {urnet::SidecarScheduleReachTool, T_("programs_tools", "Tools")},
      {urnet::SidecarScheduleReachRecipient, T_("programs_recipients", "Recipients")},
      {urnet::SidecarScheduleReachDomain, T_("programs_domains", "Mail domains")},
      {urnet::SidecarScheduleReachSite, T_("programs_sites", "Sites")}};
  const auto& finishes = ValuesOf(form.finishes);
  std::vector<std::string> keys;
  for (const auto& [kind, title] : kinds) keys.push_back(kind);
  keys.push_back("finish");
  for (const auto& finish : finishes) keys.push_back("branch:" + finish.key);
  if (form.allows_finish) keys.push_back("add");
  reach_.Show(keys, [&](Row& row, size_t index) {
    if (index < kinds.size()) {
      const auto& [kind, title] = kinds[index];
      const auto& names = Names(kind);
      row.SetTitle(title);
      row.SetNote(NamesText(
          {names.begin(), names.begin() + static_cast<std::ptrdiff_t>(
                                              std::min(names.size(), kNamesShown))}));
      row.SetGo(names.empty() ? std::string(T_("none", "None")) : CountText(names.size()));
      row.OnPress([this, kind = kind, title = title] { OpenReach(kind, title); });
      return;
    }
    if (keys[index] == "finish") {
      row.ShowWhole();
      row.SetTitle(
          T_("programs_allow_finish", "Allow this program to finish only the branches listed here"));
      row.SetSwitch(form.allows_finish, [this](bool on) {
        Act([on](const Controller& c) { c.setAllowsFinish(on); });
      });
      return;
    }
    if (keys[index] == "add") {
      row.SetTitle(T_("programs_add_branch", "Add a branch"));
      row.SetGo();
      row.OnPress([this] {
        finishes_ = ValuesOf(shown_->form->finishes).size();
        finishSheet_ = std::make_unique<FinishSheet>(
            *this,
            [this](const urnet::SidecarProgramFinish& finish) {
              Act([finish](const Controller& c) {
                c.addFinish(finish.repository, finish.branch, finish.target, finish.remote,
                            finish.destination, finish.practice);
              });
            },
            [] {});
        finishSheet_->present();
      });
      return;
    }
    const auto& finish = finishes[index - kinds.size() - 1];
    if (!FirstDrawn(row)) return;
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(finish.branch));
    row.SetNote(JoinFacts({Shown(finish.repository), FinishWords(finish)}));
    row.SetAction({T_("remove", "Remove"),
                   [this, key = finish.key] {
                     Act([key](const Controller& c) { c.removeFinish(key); });
                   },
                   true});
  });

  if (reachSheet_) reachSheet_->Show(Names(reachKind_), shown_->bad_entry == reachKind_);
  if (finishSheet_ && finishSheet_->get_visible()) {
    finishSheet_->Show(shown_->bad_entry == urnet::SidecarScheduleNeedsFinish);
    // one was added since it opened: it is in the form behind it
    if (finishes.size() > finishes_) finishSheet_->Finish();
  }
}

void ScheduleScreen::OpenReach(const char* kind, const char* title) {
  reachKind_ = kind;
  reachSheet_ = std::make_unique<ReachSheet>(
      *this, title,
      ReachSheet::Acts{[this](const std::string& name) {
                         Act([kind = reachKind_, name](const Controller& c) {
                           c.addReach(kind, name);
                         });
                       },
                       [this](const std::string& name) {
                         Act([kind = reachKind_, name](const Controller& c) {
                           c.removeReach(kind, name);
                         });
                       }},
      [] {});
  // what was wrong before it opened is not this name's
  reachSheet_->Show(Names(reachKind_), false);
  reachSheet_->present();
}

void ScheduleScreen::OpenLengths(bool pause) {
  const auto& form = *shown_->form;
  std::vector<Option> options;
  for (const int64_t minutes : ValuesOf(pause ? form.pause_choices : form.catch_up_choices)) {
    options.push_back({std::to_string(minutes), MinutesText(minutes)});
  }
  lengths_ = std::make_unique<PickSheet>(
      *this,
      pause ? T_("programs_pause", "Wait for approval")
            : T_("programs_catch", "Catch up after offline time"),
      options, std::to_string(pause ? form.pause_minutes : form.catch_up_minutes),
      [this, pause](const std::string& id) {
        const int64_t minutes = std::strtoll(id.c_str(), nullptr, 10);
        Act([pause, minutes](const Controller& c) {
          if (pause) {
            c.setPauseMinutes(minutes);
          } else {
            c.setCatchUpMinutes(minutes);
          }
        });
      });
  lengths_->present();
}

// ---- what the approval will allow -------------------------------------------------------------

// All of it: what is new first, then what is accepted by itself, then the terms whole.
void ScheduleScreen::DrawTerms() {
  if (!shown_ || !shown_->terms) {
    termsShown_.clear();
    CloseInner();
    return;
  }
  const auto& terms = *shown_->terms;
  asks_.Show(shown_->review ? &*shown_->review : nullptr);
  auto same = terms;
  same.cheapest = false;
  const std::string digest =
      nlohmann::json(same).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (std::exchange(termsShown_, digest) != digest) {
    first_.Clear();
    terms_.Clear();
    cheapest_ = nullptr;
    if (terms.narrows)
      first_.AddNote(T_("programs_narrows", "This reduces the existing approval."));
    const auto& widens = ValuesOf(terms.widens);
    if (!widens.empty()) {
      first_.AddTitle(T_("programs_widens", "New permissions"));
      auto* card = first_.AddGroup();
      std::set<std::string> said;
      for (const auto& line : widens) {
        if (said.insert(line).second) AddRow(*card, Shown(line));
      }
    }
    terms_.AddTitle(T_("programs_when", "When"));
    auto* when = terms_.AddGroup();
    if (terms.when) AddRow(*when, ScheduleWords(*terms.when), Shown(terms.zone));
    AddRow(*when, T_("bot_agent_runs_on", "Runs on"), {}, Shown(terms.runner_name));
    AddRow(*when, T_("programs_catch", "Catch up after offline time"), {},
           MinutesText(terms.catch_up_minutes));
    AddRow(*when, T_("programs_pause", "Wait for approval"), {}, MinutesText(terms.pause_minutes));
    if (terms.has_cheapest) {
      cheapest_ = Gtk::make_managed<Choice>(
          T_("programs_time", "Time"),
          std::vector<Option>{
              {"on_time", T_("programs_on_time", "On time")},
              {"cheapest",
               Format(T_("programs_cheapest_by",
                         "Cheapest by the deadline · {0} from start · about {1} less per run"),
                      WaitText(terms.cheapest_seconds * 1000),
                      MoneyText(terms.cheapest_saves_nano_usd, Money::Balance))}},
          [this](const std::string& id) {
            const int64_t version = shown_ && shown_->review ? shown_->review->version : 0;
            Act([version, on = id == "cheapest"](const Controller& c) {
              c.setCheapest(version, on);
            });
          });
      terms_.AddBlock(*cheapest_);
    }

    terms_.AddTitle(T_("programs_budget", "Budget"));
    auto* budget = terms_.AddGroup();
    AddRow(*budget, T_("programs_run_budget", "USD per run"), {},
           MoneyText(terms.run_budget_nano_usd, Money::Exact));
    AddRow(*budget, T_("programs_month_budget", "USD per month"), {},
           MoneyText(terms.month_budget_nano_usd, Money::Exact));
    for (const auto& agent : ValuesOf(terms.agents)) {
      AddRow(*budget, Shown(agent.name),
             JoinFacts({Shown(agent.model), EvidenceWords(agent.label),
                        Format(T_("templates_runner_reviewer", "Reviewer {}"),
                               InSentence(ReviewerWords(agent))),
                        ReviewerPriceWords(agent)}));
    }

    // each by its name: a name that isn't shown isn't allowed
    terms_.AddTitle(T_("programs_allowed", "What a run may do"));
    auto* allowed = terms_.AddGroup();
    AddRow(*allowed, T_("programs_tools", "Tools"), OrNone(NamesText(ValuesOf(terms.tools))));
    AddRow(*allowed, T_("programs_recipients", "Recipients"),
           OrNone(NamesText(ValuesOf(terms.recipients))));
    AddRow(*allowed, T_("programs_domains", "Mail domains"),
           OrNone(NamesText(ValuesOf(terms.domains))));
    AddRow(*allowed, T_("programs_sites", "Sites"), OrNone(NamesText(ValuesOf(terms.sites))));
    for (const auto* links : {&ValuesOf(terms.calendars), &ValuesOf(terms.connections)}) {
      for (const auto& link : *links) {
        AddRow(*allowed, Shown(link.label),
               JoinFacts(
                   {Shown(link.link), Shown(link.target), NamesText(ValuesOf(link.methods))}));
      }
    }
    for (const auto& finish : ValuesOf(terms.finishes)) {
      AddRow(*allowed, JoinFacts({Shown(finish.repository), Shown(finish.branch)}),
             FinishWords(finish));
    }
    if (terms.template_) {
      const auto& made = *terms.template_;
      auto* card = terms_.AddGroup();
      std::vector<std::string> facts = {Shown(made.repository), Shown(made.prefix)};
      for (const auto& file : ValuesOf(made.files)) facts.push_back(Shown(file));
      AddRow(*card, Shown(made.id) + " " + Shown(made.release), JoinFacts(facts));
      if (!made.draft_model.empty()) {
        AddRow(*card, T_("templates_drafts", "Drafts"),
               JoinFacts({Shown(made.draft_model), EvidenceWords(made.draft_label),
                          T_("templates_draft_cost", "Extra cost per run")}),
               MoneyText(made.draft_nano_usd, Money::Exact));
      }
      terms_.AddNote(
          T_("programs_template", "Each pull request needs a tap. No direct push to main."));
    }
    terms_.AddNote(T_("programs_schedule_notice",
                      "Actions beyond this approval or after untrusted input pause the run and "
                      "notify you."));
  }
  if (cheapest_) {
    cheapest_->Set(terms.cheapest ? "cheapest" : "on_time");
    cheapest_->set_sensitive(shown_->review &&
                             shown_->review->stage == urnet::SidecarReviewStageReview &&
                             !shown_->review->acting && !shown_->review->reviewing);
  }
  const std::string program = Shown(shown_->program_name);
  OpenInner("terms", program.empty() ? std::string(T_("programs_schedule", "Schedule")) : program,
            [this] { Act([](const Controller& c) { c.back(); }); });
}

}  // namespace urnw::sidecar::bot
