// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramPage.hpp"

#include <algorithm>
#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

// from this width, by the text's size, the agents are drawn in place of their rows
constexpr double kDrawnWide = 600;
constexpr size_t kLastRuns = 3;
// a link's row that offers to revoke it or to leave it to the members
constexpr const char* kMade = "ur-bot-revokes";
// a text's row that offers to keep it
constexpr const char* kKeeps = "ur-bot-keeps";

unsigned long Many(int64_t count) { return static_cast<unsigned long>(count); }

std::string AfterFirst(const std::string& key) { return key.substr(key.find(':') + 1); }

}  // namespace

ProgramPage::ProgramPage(Column& into, Screen screen)
    : screen_(std::move(screen)),
      graph_({[this](const std::string& agent) { screen_.context.open(AgentRoute(agent)); },
              [this](const std::string& name) {
                screen_.act([name](const Controller& c) { c.openGraphFold(name); });
              },
              [this](int count) {
                if (!wide_) return;
                screen_.act([count](const Controller& c) { c.setGraphColumns(count); });
              }}),
      opener_(screen_.over, screen_.context, screen_.link) {
  content_.set_margin(0);
  content_.SetUnder(0);
  failed_ = content_.AddNote(T_("connected_apps_unconfirmed", "Couldn’t confirm the change"));
  partial_ = content_.AddNote(
      T_("programs_partial", "Some details of your programs couldn't be read."));

  apart_ = content_.AddNote(T_("programs_import_runs_apart",
                               "It runs in an enclave of its own, apart from your other "
                               "programs."));
  // back from where a refused run sent the person: its form stands as it was
  screen_.over.signal_map().connect([this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) BackToRun();
  });

  goal_ = MakeOutside({});
  nowBox_.append(*goal_);
  work_ = Gtk::make_managed<WorkLine>(
      [this] {
        if (page() && page()->row)
          screen_.context.open(ProgramPlanRoute(program_, page()->row->run_id));
      },
      true);
  nowBox_.append(*work_);
  waits_ = MakeWords({}, "ur-sc-detail");
  nowBox_.append(*waits_);
  needs_ = Gtk::make_managed<NeedsYou>([this] {
    if (page() && page()->row) OpenRun(page()->row->run_id, name());
  });
  nowBox_.append(*needs_);
  off_.set_margin(0);
  off_.SetUnder(0);
  off_.set_visible(false);
  off_.AddTitle(T_("programs_not_checked_title", "This program is off"));
  offBody_ = off_.AddNote({});
  off_.AddCard(texts_);
  offNote_ = off_.AddNote({});
  content_.AddBlock(off_);

  now_.AddBlock(nowBox_);
  state_ = Gtk::make_managed<Row>();
  state_->ShowWhole();
  now_.Add(*state_);
  deadline_ = Gtk::make_managed<Row>(T_("programs_deadline", "Deadline"));
  now_.Add(*deadline_);
  content_.AddCard(now_);

  auto* agentsTitle = MakeSectionTitle(T_("bot_agents_title", "Agents"));
  agentsTitle->set_hexpand(true);
  agentsLine_.append(*agentsTitle);
  showGraph_ = MakeButton(ButtonKind::Text,
                          {T_("programs_graph", "Show graph"), [this] { OpenGraph(); }});
  agentsLine_.append(*showGraph_);
  content_.AddTitle(agentsLine_);
  graphLoading_ = MakeSkeletonRows(2);
  agents_.append(*graphLoading_);
  agents_.append(graph_);
  agents_.append(nodes_);
  agentsWatch_.set_vexpand(false);
  agentsWatch_.onSize = [this] {
    const bool wide = agentsWatch_.get_width() >= kDrawnWide * TextScale();
    if (wide == wide_) return;
    wide_ = wide;
    graph_.Forget();
    if (!wide && !graphSheet_) {
      screen_.act([](const Controller& c) { c.setGraphColumns(0); });
    }
    DrawAgents();
  };
  content_.AddCard(agentsWatch_);

  runsTitle_ = content_.AddTitle(T_("bot_runs", "Runs"));
  content_.AddCard(runRows_);
  howTitle_ = content_.AddTitle(T_("programs_how", "How it runs"));
  content_.AddCard(how_);
  // what the person sets for it, then what always runs, each with what it does
  content_.AddTitle(T_("amp_title", "Amplifiers: get more from your AI"));
  content_.AddCard(amplifiers_);
  content_.AddTitle(T_("amp_always", "Always on"));
  auto* always = content_.AddGroup();
  for (const char* line :
       {T_("amp_goal",
           "Says what it understood before it starts, asks only when a choice is yours, and "
           "checks the result against your goal."),
        T_("amp_checks",
           "Results are checked before they count: tests run, writes read back, files parsed."),
        T_("amp_retries",
           "When a check fails, the agent tries again with what went wrong, up to 3 times."),
        T_("amp_guardrails", "Catches wrong tool calls and loops before they cost you."),
        T_("amp_tuned", "URnetwork tuned the instructions for this model in its tests.")}) {
    AddRow(*always, line);
  }
  aboutTitle_ = content_.AddTitle(T_("programs_about", "About"));
  content_.AddCard(about_);

  read_.OnRetry([this] { screen_.act([](const Controller& c) { c.refresh(); }); });
  read_.set_visible(false);
  into.AddBlock(read_);

  // back from the picker with a model: what refining with it means is shown before it is on
  back_ = screen_.over.signal_map().connect([this] {
    if (refineModel_.empty()) return;
    refineOn_ = true;
    screen_.act([model = std::exchange(refineModel_, {})](const Controller& c) {
      c.reviewRefine(true, model);
    });
  });
  // the rows' times
  minute_ = Glib::signal_timeout().connect_seconds(
      [this] {
        if (content_.get_mapped() && page()) Redraw();
        return true;
      },
      60);
}

ProgramPage::~ProgramPage() {
  back_.disconnect();
  minute_.disconnect();
}

void ProgramPage::Enter(const std::string& program, const std::string& name) {
  Leave();
  program_ = program;
  name_ = name;
  read_.set_visible(true);
  read_.Show(ReadView{});
}

void ProgramPage::Leave() {
  program_.clear();
  name_.clear();
  // the pane may show something else
  read_.set_visible(false);
  shown_.reset();
  memory_.reset();
  runs_.Clear();
  allRuns_ = false;
  runLeft_ = false;
  opened_.clear();
  refineModel_.clear();
  graph_.Forget();
  sheetGraph_ = nullptr;
  graphSheet_.reset();
  tiers_.reset();
  runSheet_.reset();
  trustSheet_.reset();
  refineSheet_.reset();
}

const urnet::SidecarProgramPage* ProgramPage::page() const {
  return shown_ && shown_->page ? &*shown_->page : nullptr;
}

std::string ProgramPage::name() const {
  return page() && page()->row ? page()->row->name : name_;
}

std::string ProgramPage::title() const {
  const std::string shown = Shown(name());
  return shown.empty() ? std::string(T_("bot_programs_title", "Programs")) : shown;
}

void ProgramPage::Draw(const Snapshot* snapshot) {
  if (snapshot) runs_.Show(snapshot->runs_list, snapshot->runs);
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  if (shown_) shown_->runs.reset();
  const std::string failed = T_("programs_failed", "Couldn't load your programs.");
  read_.Show(ReadViewFor(snapshot, ReadWords{failed, failed}));
  Redraw();
  DrawSheets();
  screen_.changed();
  // the run that was started here opens, once
  if (!shown_ || shown_->started_run_id.empty() || shown_->started_run_id == opened_) return;
  opened_ = shown_->started_run_id;
  OpenRun(opened_, name());
}

void ProgramPage::Redraw() {
  if (!page()) return;
  // a text that wasn't kept says so under the texts
  failed_->set_visible(!shown_->failed.empty() && shown_->failed != urnet::SidecarProgramActKeep);
  partial_->set_visible(page()->partial || shown_->status_failed);
  apart_->set_visible(!page()->import_name.empty());
  DrawOff();
  DrawNow();
  DrawAgents();
  DrawRuns();
  DrawHow();
  DrawAmplifiers();
  DrawAbout();
}

void ProgramPage::OpenRun(const std::string& run, const std::string& name) {
  if (!run.empty()) opener_.Open(run, name);
}

// ---- what it does now ----------------------------------------------------------------

void ProgramPage::DrawNow() {
  static const urnet::SidecarWorkStatus kNone;
  const auto& row = page()->row;
  const urnet::SidecarWorkStatus& status = row && row->status ? *row->status : kNone;
  const bool runs = status.state == urnet::SidecarWorkRun;
  const bool work = ShowsWork(status);

  SetWords(*goal_, Shown(status.goal));
  goal_->set_visible(!status.goal.empty());
  work_->Show(&status);
  std::string waits;
  const auto say = [&waits](const std::string& words) {
    if (!words.empty()) waits += (waits.empty() ? "" : "\n") + words;
  };
  // a run without a plan that did nothing and does nothing has no line: its words stand alone
  if (runs && !work) say(JoinFacts({WorkProgressWords(status, true), WorkActivityWords(status)}));
  // what it did stands beside a plan too
  if (runs && !HasNoPlan(status)) say(WorkCountsWords(status.counts, true));
  for (const auto& wait : ValuesOf(status.waits)) say(WaitedWords(wait));
  if (status.devices_offline > 0) {
    say(Format(TN_("programs_devices_offline", "{} device offline", "{} devices offline",
                   Many(status.devices_offline)),
               CountText(status.devices_offline)));
  }
  SetWords(*waits_, waits);
  waits_->set_visible(!waits.empty());
  needs_->Show(status.needs_you);
  nowBox_.get_ancestor(GTK_TYPE_LIST_BOX_ROW)->set_visible(runs);
  state_->set_visible(!runs);
  state_->SetTitle(WorkProgressWords(status));

  // for each of its items, or for the run
  const auto within = [](int64_t seconds) { return WaitText(seconds * 1000); };
  const std::string deadline =
      page()->item_deadline_seconds > 0
          ? Format(T_("programs_deadline_item", "{} for each item"),
                   within(page()->item_deadline_seconds))
      : page()->deadline_seconds > 0 ? within(page()->deadline_seconds)
                                     : std::string(T_("bot_deadline_none", "No deadline"));
  if (page()->here_run_id.empty()) {
    deadline_->SetValue(deadline);
    deadline_->OnPress({});
  } else {
    // the run's own, which can be moved while it goes on here
    deadline_->SetGo(deadline);
    deadline_->OnPress([this] {
      if (page()) OpenRun(page()->here_run_id, name());
    });
  }
}

// ---- its agents ----------------------------------------------------------------------

void ProgramPage::DrawAgents() {
  if (!page()) return;
  const auto& nodes = ValuesOf(page()->nodes);
  const auto& edges = ValuesOf(page()->edges);
  // one agent alone is no drawing
  const bool draws = nodes.size() > 1;
  const bool drawn = draws && wide_;
  agentsLine_.set_visible(!nodes.empty());
  agentsWatch_.set_visible(!nodes.empty());
  showGraph_->set_visible(draws && !wide_);
  const auto* graph = shown_->graph ? &*shown_->graph : nullptr;
  if (drawn && graph) graph_.Show(*graph, nodes, edges);
  graph_.set_visible(drawn);
  graphLoading_->set_visible(drawn && !graph);
  if (sheetGraph_ && graph) sheetGraph_->Show(*graph, nodes, edges);

  std::vector<std::string> keys;
  if (!drawn) {
    for (const auto& node : nodes) keys.push_back(node.name);
  }
  nodes_.Show(keys, [&](Row& row, size_t index) {
    const auto& node = nodes[index];
    row.SetTitle(Shown(node.name));
    row.SetNote(JoinFacts({NodeWords(node), EdgeWords(edges, node.name)}));
    const auto dot = WorkDot(node.activity);
    if (dot) {
      row.SetStatus(*dot, WorkActivityWord(node.activity));
    } else {
      row.SetGo();
    }
    row.OnPress([this, name = node.name] { screen_.context.open(AgentRoute(name)); });
  });
}

// In a narrow pane the drawing has a sheet of its own.
void ProgramPage::OpenGraph() {
  graphSheet_ = std::make_unique<LiveSheet>(
      screen_.over, T_("bot_agents_title", "Agents"), [this] {
        sheetGraph_ = nullptr;
        if (!wide_) screen_.act([](const Controller& c) { c.setGraphColumns(0); });
      });
  sheetGraph_ = Gtk::make_managed<ProgramGraph>(ProgramGraph::Acts{
      [this](const std::string& agent) {
        sheetGraph_ = nullptr;
        graphSheet_->Finish();
        screen_.context.open(AgentRoute(agent));
      },
      [this](const std::string& name) {
        screen_.act([name](const Controller& c) { c.openGraphFold(name); });
      },
      [this](int count) {
        screen_.act([count](const Controller& c) { c.setGraphColumns(count); });
      }});
  graphSheet_->column().append(*sheetGraph_);
  DrawAgents();
  graphSheet_->present();
}

// ---- its runs ------------------------------------------------------------------------

void ProgramPage::DrawRunRow(Row& row, const urnet::SidecarProgramRun& run) {
  const urnet::SidecarWorkStatus status = run.status.value_or(urnet::SidecarWorkStatus{});
  const auto money = [](int64_t nanoUsd) { return MoneyText(nanoUsd, Money::Balance); };
  row.SetTitle(JoinFacts({Shown(run.entry), AgoText(run.started_at_millis)}));
  row.SetNote(JoinFacts(
      {WorkProgressWords(status, true), run.has_spend ? money(run.spend_nano_usd) : std::string(),
       run.has_refined ? std::string(T_("programs_refine_runs", "Refine runs")) + " " +
                             money(run.refined_nano_usd)
                       : std::string(),
       run.plain_nano_usd == 0
           ? std::string()
           : std::string(T_("programs_refine_previous_plain", "Previous plain run")) + " " +
                 money(run.plain_nano_usd)}));
  const auto dot = run.running ? WorkDot(status.activity) : std::nullopt;
  if (dot) {
    row.SetStatus(*dot, WorkActivityWord(status.activity));
  } else {
    row.SetGo();
  }
  row.OnPress([this, key = run.key, entry = run.entry] { OpenRun(key, entry); });
}

// The last three, and every one on request.
void ProgramPage::DrawRuns() {
  const auto& runs = runs_.rows();
  const size_t shown = allRuns_ ? runs.size() : std::min(runs.size(), kLastRuns);
  std::vector<std::string> keys;
  for (size_t i = 0; i < shown; ++i) keys.push_back("run:" + runs[i].key);
  const bool more = allRuns_ && runs_.older() != ListEnd::None;
  if (!allRuns_ && static_cast<int64_t>(shown) < shown_->run_count) keys.push_back("all");
  if (more) keys.push_back("more");
  runsTitle_->set_visible(!keys.empty());
  runRows_.Show(keys, [&](Row& row, size_t index) {
    if (index < shown) {
      DrawRunRow(row, runs[index]);
    } else if (keys[index] == "all") {
      row.SetTitle(T_("bot_agents_show_all", "Show all"));
      row.SetGo(CountText(shown_->run_count));
      row.OnPress([this] {
        allRuns_ = true;
        DrawRuns();
      });
    } else {
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      row.SetNote(runs_.older() == ListEnd::Failed
                      ? T_("programs_partial", "Some details of your programs couldn't be read.")
                      : "");
      row.OnPress([this] { screen_.act([](const Controller& c) { c.loadOlderRuns(); }); });
      row.SetBusy(runs_.older() == ListEnd::Loading);
    }
  });
}

// ---- how it runs ---------------------------------------------------------------------

// The newest text is one of a device that was removed since. Run isn't there (can_run), and the
// person keeps a text of it.
void ProgramPage::DrawOff() {
  const auto& off = page()->not_checked;
  off_.set_visible(off.has_value());
  if (!off) return;
  const auto& texts = ValuesOf(off->texts);
  offBody_->set_text(Format(
      T_("programs_not_checked_body",
         "{} wrote its newest text and was removed since. Choose the text it goes on with."),
      RemovedDevice(off->device_name)));
  std::vector<std::string> keys;
  for (const auto& text : texts) keys.push_back(text.version);
  const bool keeping = shown_->making == urnet::SidecarProgramActKeep;
  texts_.Show(keys, [&](Row& row, size_t i) {
    const auto& text = texts[i];
    row.ShowWhole();
    row.SetTitle(Shown(text.name));
    row.SetNoteLines(-1);
    row.SetNote(JoinLines(
        {Shown(text.description),
         Format(T_("programs_text_saved", "Saved {0} on {1}"), ClockText(text.saved_at_millis),
                RemovedDevice(text.device_name)),
         text.not_checked ? std::string(T_("programs_text_not_checked",
                                           "Not checked: you read and trust it again before it "
                                           "runs"))
                          : std::string()}));
    const bool busy = keeping && shown_->making_key == text.version;
    row.SetBusy(busy);
    if (busy) {
      row.SetValue("");
      row.remove_css_class(kKeeps);
    } else if (!row.has_css_class(kKeeps)) {
      // a key's act is always the same, and a button made anew would lose the focus
      row.add_css_class(kKeeps);
      row.SetAction({T_("programs_keep", "Keep this text"),
                     [this, text] { AskKeep(text); }});
    }
  });
  const bool failed = shown_->failed == urnet::SidecarProgramActKeep;
  offNote_->set_text(texts.empty()
                         ? T_("programs_not_checked_elsewhere",
                              "Choose the text on another of your devices.")
                         : T_("programs_keep_failed", "Not kept. Try again."));
  offNote_->set_visible(texts.empty() || failed);
}

void ProgramPage::AskKeep(const urnet::SidecarProgramText& text) {
  std::vector<std::string> lines = {
      T_("programs_keep_body",
         "It becomes yours, on all your devices. Its schedule stays off until you approve it "
         "again.")};
  for (const auto& plan : ValuesOf(text.plans))
    lines.push_back(Format(T_("programs_keep_plan", "{0} uses {1}, on your own plan"),
                           Within(plan.agent), Within(plan.model)));
  Confirm(screen_.over,
          {T_("programs_keep_title", "Go on with this text?"), JoinLines(lines),
           T_("programs_keep", "Keep this text")},
          [this, program = program_, version = text.version,
           alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired() || program != program_) return;
            screen_.act([version](const Controller& c) { c.keepText(version); });
          });
}

void ProgramPage::DrawHow() {
  const auto& shown = *page();
  std::vector<std::string> keys;
  if (shown.models) keys.push_back("model");
  if (shown.reviewer) keys.push_back("reviewer");
  if (shown.can_refine) keys.push_back("refine");
  if (shown.times || shown.can_schedule) keys.push_back("schedule");
  if (shown_->can_notify) keys.push_back("notify");
  howTitle_->set_visible(!keys.empty());
  how_.Show(keys, [&](Row& row, size_t index) {
    const std::string& key = keys[index];
    row.SetNoteLines(-1);
    if (key == "model") {
      row.SetTitle(T_("bot_run_models_title", "Model"));
      row.SetGo(Shown(shown.models->worker));
      row.OnPress([this] { OpenModels(); });
    } else if (key == "reviewer") {
      row.SetTitle(T_("programs_reviewer", "Reviewer"));
      row.SetNote(ReviewerPriceWords(*shown.reviewer));
      row.SetGo(ReviewerWords(*shown.reviewer));
      row.OnPress([this] { screen_.context.open(ProgramReviewerRoute(program_)); });
    } else if (key == "refine") {
      const bool on = shown.refine && shown.refine->on;
      row.SetTitle(T_("programs_refine_runs", "Refine runs"));
      row.SetNote(shown.refine
                      ? JoinFacts({Shown(shown.refine->model), Shown(shown.refine->label)})
                      : std::string());
      // it turns only once what it costs was read
      row.SetSwitch(on, [this](bool turned) {
        DrawHow();
        if (turned) {
          PickRefineModel();
        } else {
          refineOn_ = false;
          screen_.act([](const Controller& c) { c.reviewRefine(false, ""); });
        }
      });
    } else if (key == "schedule") {
      const int64_t saved = shown.times ? shown.times->month_saving_nano_usd : 0;
      row.SetTitle(T_("programs_schedule", "Schedule"));
      // the sentence below says what paused it, where that is known
      // off since the device that set it up was removed, which is said in place of a next run
      const bool removed = shown.times && !shown.times->off_device_id.empty();
      const bool next = shown.times && shown.times->paused_for.empty() && !removed;
      const std::string facts = JoinFacts(
          {next ? ProgramNextWords(shown.times->paused, shown.times->next_run_at_millis)
                : std::string(),
           saved == 0
               ? std::string()
               : Format(T_("programs_local_month_saving",
                           "Saved {} by waiting on this device this month (UTC)"),
                        MoneyText(saved, Money::Balance))});
      const std::string off =
          removed ? Format(T_("programs_schedule_off_removed",
                              "Off. {} set it up and was removed since. Approve the schedule again "
                              "to turn it on."),
                           RemovedDevice(shown.times->off_device_name))
                  : std::string();
      row.SetNote(JoinLines(
          {off, facts, shown.times ? ScheduleOutcomeWords(*shown.times) : std::string()}));
      const std::string none = shown.times ? "" : T_("none", "None");
      if (shown.can_schedule) {
        row.SetGo(none);
        row.OnPress([this] { screen_.context.open(ProgramScheduleRoute(program_)); });
      } else {
        row.SetValue(none);
        row.OnPress({});
      }
    } else {
      row.SetTitle(T_("programs_notify_finish", "Tell me when it finishes"));
      row.SetSwitch(shown_->notifies, [this](bool on) {
        screen_.act([on](const Controller& c) { c.setNotifies(on); });
      });
    }
  });
}

// Which model refines: the picker takes this page's place, and hands it over.
void ProgramPage::PickRefineModel() {
  screen_.link->takesModel = [this, program = program_,
                              alive = std::weak_ptr<bool>(alive_)](const std::string& model) {
    if (!alive.expired() && program == program_) refineModel_ = model;
  };
  screen_.context.open(ModelChoiceRoute());
}

// ---- what it is made of --------------------------------------------------------------

void ProgramPage::OpenModels() {
  if (!page() || !page()->models) return;
  const auto& models = *page()->models;
  screen_.context.open(ProgramModelRoute(program_, models.version, models.task, models.pick));
}

void ProgramPage::DrawAmplifiers() {
  if (!page()) return;
  const auto& models = page()->models;
  std::vector<std::string> keys;
  if (models) {
    keys.push_back("mentor");
    if (models->has_attempts) keys.push_back("attempts");
    keys.push_back("fallback");
  }
  keys.push_back("memory");
  keys.push_back("remembers");
  const auto orNone = [](const std::string& model) {
    return model.empty() ? std::string(T_("none", "None")) : Shown(model);
  };
  amplifiers_.Show(keys, [&](Row& row, size_t index) {
    const std::string& key = keys[index];
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (key == "mentor") {
      row.SetTitle(T_("amp_mentor", "Mentor"));
      row.SetNote(T_("amp_mentor_line",
                     "Pair a more powerful model with this one. It steps in when the agent gets "
                     "stuck and checks the work before it’s delivered: a great way to get more "
                     "from a smaller model at a small cost."));
      row.SetGo(orNone(models->mentor));
      row.OnPress([this] { OpenModels(); });
    } else if (key == "attempts") {
      row.SetTitle(T_("amp_parallel", "Parallel attempts"));
      row.SetNote(T_("amp_parallel_line",
                     "For coding, this model tries a few ways at once and keeps the one that "
                     "passes."));
      row.SetSwitch(models->parallel_attempts, [this](bool on) {
        DrawAmplifiers();  // it turns once that is answered and saved
        AskAttempts(on);
      });
      row.SetBusy(shown_->making == urnet::SidecarProgramActAttempts);
    } else if (key == "fallback") {
      row.SetTitle(T_("amp_fallback", "Fallback model"));
      row.SetGo(orNone(models->fallback));
      row.OnPress([this] { OpenModels(); });
    } else if (key == "memory") {
      // nothing remembered yet is a read too; without one nobody knows whether it is on
      const bool read = memory_ && memory_->read && WasRead(*memory_->read);
      row.SetTitle(T_("amp_memory", "Memory"));
      row.SetNote(
          JoinLines({T_("amp_memory_line",
                        "Remembers what worked in your checked runs, so the next one starts "
                        "ahead."),
                     read && !memory_->failed_act.empty()
                         ? T_("connected_apps_unconfirmed", "Couldn’t confirm the change")
                         : ""}));
      if (read) {
        row.SetSwitch(memory_->enabled, [this](bool on) { screen_.remember(on); });
        row.set_sensitive(memory_->can_act);
      } else {
        row.SetValue("");
        row.OnPress({});
      }
    } else {
      row.SetTitle(T_("amp_what_it_remembers", "What it remembers"));
      row.SetGo();
      row.OnPress([this] { screen_.context.open(MemoryRoute()); });
    }
  });
}

void ProgramPage::DrawMemory(const urnet::SidecarMemorySnapshot* snapshot) {
  memory_ = snapshot ? std::optional<urnet::SidecarMemorySnapshot>(*snapshot) : std::nullopt;
  if (memory_) memory_->rows.reset();
  DrawAmplifiers();
}

void ProgramPage::AskAttempts(bool on) {
  if (!page() || !page()->models) return;
  Confirm(screen_.over,
          {T_("amp_parallel", "Parallel attempts"),
           T_("amp_future_runs",
              "Saves a new version for future runs. Parallel attempts need a test to choose the "
              "result and enough budget for every attempt."),
           on ? T_("compute_auto_renew_turn_on", "Turn on") : T_("turn_off", "Turn off"), false},
          [this, on, program = program_, version = page()->models->version,
           alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired() || program != program_) return;
            screen_.act([version, on](const Controller& c) { c.setParallelAttempts(version, on); });
          });
}

void ProgramPage::DrawAbout() {
  static const urnet::SidecarProgramRow kNone;
  const auto& shown = *page();
  const urnet::SidecarProgramRow& program = shown.row ? *shown.row : kNone;
  const auto& problems = ValuesOf(shown.problems);
  const auto& links = ValuesOf(shown.links);
  std::vector<std::string> keys = {"from"};
  if (shown_->checks) {
    keys.push_back("checks");
    keys.push_back("report");
  }
  if (!shown.update_version.empty()) keys.push_back("update");
  if (shown.can_set_drafts) keys.push_back("drafts");
  for (const auto& problem : problems) keys.push_back("problem:" + problem.key);
  for (const auto& link : links) {
    keys.push_back("link:" + link.key);
    // the sdk names nobody where it doesn't know them, and then the page doesn't either
    if (LinkForOf(link.audience) != LinkFor::Unsaid) keys.push_back("audience:" + link.key);
  }
  about_.Show(keys, [&](Row& row, size_t index) {
    const std::string& key = keys[index];
    const std::string kind = key.substr(0, key.find(':'));
    const std::string id = AfterFirst(key);
    row.SetNoteLines(-1);
    if (kind == "from") {
      const std::string from = ProgramFromWords(program.kind, program.source);
      row.ShowWhole();
      row.SetTitle(from.empty() ? std::string(T_("bot_programs_title", "Programs")) : from);
      row.SetNote(Shown(shown.description));
    } else if (kind == "checks") {
      const auto& checks = *shown_->checks;
      const auto pull = [](const std::optional<urnet::SidecarTemplatePull>& each) {
        return each ? JoinFacts({Shown(each->name), PullWords(each->ci)}) : std::string();
      };
      row.SetTitle(T_("templates_checks", "Checks"));
      row.SetNote(JoinFacts({pull(checks.open), pull(checks.changes)}));
      // the sdk puts what needs the most first
      const auto& rows = ValuesOf(checks.rows);
      row.SetGo(rows.empty() ? std::string() : TemplateCheckWords(rows.front().state));
      row.OnPress([this] { screen_.context.open(TemplateChecksRoute(program_)); });
    } else if (kind == "report") {
      row.SetTitle(T_("templates_evaluation", "Evaluation report"));
      row.SetGo();
      row.OnPress([this] { screen_.context.open(TemplateReportRoute(program_)); });
    } else if (kind == "update") {
      row.SetTitle(T_("update", "Update"));
      row.SetNote(shown.update_is_proposal ? T_("templates_proposal", "Review only") : "");
      row.SetGo(Shown(shown.update_version));
      row.OnPress([this] { screen_.context.open(TemplateUpdateRoute(program_)); });
    } else if (kind == "drafts") {
      row.SetTitle(T_("templates_drafts", "Drafts"));
      row.SetGo();
      row.OnPress([this] { screen_.context.open(TemplateDraftsRoute(program_)); });
    } else if (kind == "problem") {
      const auto& problem = problems[static_cast<size_t>(
          std::find_if(problems.begin(), problems.end(),
                       [&](const auto& each) { return each.key == id; }) -
          problems.begin())];
      row.ShowWhole();
      row.SetTitle(Shown(problem.title));
      row.SetNote(JoinFacts({T_("bot_run_untrusted_text", "Untrusted text"), Shown(problem.reason),
                             Counted(T_("bot_runs", "Runs"), problem.run_count)}));
      row.SetGo();
      row.OnPress([this, id] { screen_.context.open(LeftOpenProblemRoute(program_, id)); });
    } else if (kind == "audience") {
      const auto found = std::find_if(links.begin(), links.end(),
                                      [&](const auto& each) { return each.key == id; });
      row.ShowWhole();
      row.SetTitle(T_("programs_audience", "Who can open it"));
      // whom it was made for, and what the network's own setting makes of it now
      row.SetNote(JoinFacts(
          {LinkForWords(LinkForOf(found->audience)),
           found->audience_now == found->audience ? ""
           : found->audience_now.empty() && !found->off_device_id.empty()
               ? Format(T_("programs_share_off_removed",
                           "Closed to everyone since {} changed it, which was removed. Share the "
                           "program again for a new link."),
                        RemovedDevice(found->off_device_name))
           : found->audience_now.empty()
               ? T_("programs_share_closed",
                    "Nobody can open it now: your network has turned sharing off, or this "
                    "device hasn’t read its setting yet")
               : T_("programs_share_held",
                    "Your network’s setting lets only its members open it now")}));
      const bool narrowing =
          shown_->making == urnet::SidecarProgramActNarrow && shown_->making_key == id;
      row.SetBusy(narrowing);
      if (narrowing || found->audience != urnet::SidecarShareAnyone || !shown.can_share) {
        row.SetValue("");
        row.remove_css_class(kMade);
      } else if (!row.has_css_class(kMade)) {
        row.add_css_class(kMade);
        row.SetAction({T_("programs_share_narrow", "Members only"),
                       [this, link = *found] { AskNarrow(link); }});
      }
    } else {
      const auto found = std::find_if(links.begin(), links.end(),
                                      [&](const auto& each) { return each.key == id; });
      row.ShowWhole();
      row.SetTitle(Shown(found->host));
      row.SetNote(JoinFacts({found->history ? T_("epoch_history", "History") : "",
                             AgoText(found->created_at_millis),
                             ShareWarningWords(found->warning)}));
      const bool revoking =
          shown_->making == urnet::SidecarProgramActRevoke && shown_->making_key == id;
      row.SetBusy(revoking);
      if (revoking) {
        row.SetValue("");
        row.remove_css_class(kMade);
      } else if (!row.has_css_class(kMade)) {
        // a key's act is always the same, and a button made anew would lose the focus
        row.add_css_class(kMade);
        row.SetAction({T_("programs_revoke", "Revoke link"),
                       [this, link = *found] { AskRevoke(link); }, true});
      }
    }
  });
}

// ---- the bar and the foot ------------------------------------------------------------

std::string ProgramPage::menuKey() const {
  const auto* shown = page();
  if (!shown) return {};
  const auto on = [](bool is, const char* word) { return is ? std::string(word) : std::string(); };
  return program_ + on(shown->is_owner, " owner") +
         on(shown->row && shown->row->favorite, " favorite") + on(shown->can_export, " export") +
         on(shown->can_share, " share") + on(shown->can_schedule, " schedule") +
         on(shown->can_trust, " trust") + on(shown->can_unschedule, " unschedule");
}

std::vector<Action> ProgramPage::menu() {
  const auto* shown = page();
  std::vector<Action> actions;
  if (!shown) return actions;
  if (shown->is_owner) {
    const bool favorite = shown->row && shown->row->favorite;
    actions.push_back(
        {favorite ? T_("remove_from_favorites", "Remove from favorites")
                  : T_("add_to_favorites", "Add to favorites"),
         [this, favorite] {
           screen_.act([favorite](const Controller& c) { c.setFavorite(!favorite); });
         }});
  }
  const auto leads = [this](Route route) {
    return [this, route = std::move(route)] { screen_.context.open(route); };
  };
  if (shown->can_export)
    actions.push_back({T_("programs_export", "Export"), leads(ProgramExportRoute(program_))});
  if (shown->can_share)
    actions.push_back({T_("share", "Share"), leads(ProgramShareRoute(program_))});
  if (shown->can_schedule)
    actions.push_back({T_("programs_schedule", "Schedule"), leads(ProgramScheduleRoute(program_))});
  if (shown->can_trust) {
    actions.push_back({T_("programs_trust", "Trust"),
                       [this] { screen_.act([](const Controller& c) { c.reviewTrust(); }); }});
  }
  if (shown->can_unschedule) {
    actions.push_back(
        {T_("programs_unschedule", "Remove schedule"), [this] { AskUnschedule(); }, true});
  }
  return actions;
}

std::vector<FootButton> ProgramPage::foot() {
  const auto* shown = page();
  if (!shown) return {};
  if (shown->can_stop) {
    return {{ButtonKind::Secondary,
             {T_("bot_run_stop", "Stop"), [this] { AskStop(); }, true},
             shown_->making == urnet::SidecarProgramActStop}};
  }
  // a skill that runs apart is talked to, stopped and started on a page of its own
  if (!shown->import_name.empty()) {
    return {{ButtonKind::Primary,
             {T_("programs_open_import", "Open and talk to it"),
              [this, name = shown->import_name] { screen_.context.open(SkillImportRoute(name)); }}}};
  }
  if (shown->can_run) {
    return {{ButtonKind::Primary,
             {T_("programs_run_again", "Run again"),
              [this] {
                BackToRun();
                screen_.act([](const Controller& c) { c.openRun(); });
              }},
             shown_->making == urnet::SidecarProgramActRun}};
  }
  return {};
}

// ---- what it asks before it does it ---------------------------------------------------

void ProgramPage::AskStop() {
  Confirm(screen_.over,
          {Format(T_("programs_stop_title", "Stop {}?"), Within(name())),
           T_("programs_stop_local", "Stop only the agents running on this device."),
           T_("bot_run_stop", "Stop"), true},
          [this, program = program_, alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired() || program != program_) return;
            screen_.act([](const Controller& c) { c.stopProgram(); });
          });
}

void ProgramPage::AskUnschedule() {
  if (!page() || !page()->times) return;
  Confirm(screen_.over,
          {Format(T_("programs_unschedule_title", "Remove the schedule of {}?"), Within(name())),
           T_("programs_unschedule_body",
              "It won’t start by itself any more. Its runs and its files stay."),
           T_("programs_unschedule", "Remove schedule"), true},
          [this, program = program_, key = page()->times->key,
           alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired() || program != program_) return;
            screen_.act([key](const Controller& c) { c.unschedule(key); });
          });
}

void ProgramPage::AskRevoke(const urnet::SidecarProgramLink& link) {
  Confirm(screen_.over,
          {T_("programs_revoke_title", "Revoke this link?"),
           Format(T_("programs_revoke_body", "{} stops serving it. Copies already imported stay."),
                  Within(link.host)),
           T_("programs_revoke", "Revoke link"), true},
          [this, program = program_, key = link.key, alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired() || program != program_) return;
            screen_.act([key](const Controller& c) { c.revoke(key); });
          });
}

void ProgramPage::AskNarrow(const urnet::SidecarProgramLink& link) {
  Confirm(screen_.over,
          {T_("programs_share_narrow_title", "Leave this link to your network’s members only?"),
           T_("programs_share_narrow_body",
              "Everyone else is refused from now on. What someone already opened or saved can’t "
              "be taken back. To share it with any account again, make a new link."),
           T_("programs_share_narrow", "Members only")},
          [this, program = program_, key = link.key, alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired() || program != program_) return;
            screen_.act([key](const Controller& c) { c.narrow(key); });
          });
}

// Where a refusal leads. The form is open in the controller, with what was typed in it, and
// shows again as the person comes back.
void ProgramPage::LeaveRun(const urnet::SidecarProgramRunRefusal& refusal) {
  // over the form, which stands with what was typed. Once it is accepted the refusal is
  // gone, and the person starts the run themselves
  if (refusal.way_id == urnet::SidecarProgramRunWayDisclosure && refusal.needs_tiers) {
    tiers_.reset();  // one that was left before
    tiersWanted_ = true;
    DrawTiers();
    return;
  }
  Route route;
  if (refusal.way_id == urnet::SidecarProgramRunWayModels) route = ModelSettingsRoute();
  if (refusal.way_id == urnet::SidecarProgramRunWayDisclosure)
    route = Route{"disclosures", refusal.disclosure_id};
  if (refusal.way_id == urnet::SidecarProgramRunWayEnclave)
    route = CloudSetupRoute(urnet::SidecarCloudForAgents);
  if (refusal.way_id == urnet::SidecarProgramRunWayImport && page())
    route = SkillImportRoute(page()->import_name);
  if (refusal.way_id == urnet::SidecarProgramRunWayModel && page() && page()->models) {
    const auto& models = *page()->models;
    route = ProgramModelRoute(program_, models.version, models.task, models.pick);
  }
  if (route.screen.empty()) return;
  // not within the press, whose sheet goes
  Glib::signal_idle().connect_once([this, route, alive = std::weak_ptr<bool>(alive_)] {
    if (alive.expired()) return;
    if (runSheet_) runSheet_->Finish();
    tiers_.reset();
    runSheet_.reset();
    runLeft_ = true;
    screen_.context.open(route);
  });
}

void ProgramPage::DrawTiers() {
  const bool needs = runSheet_ && shown_ && shown_->refusal && shown_->refusal->needs_tiers;
  if (!needs) tiersWanted_ = false;
  if (!tiers_ && !tiersWanted_) return;
  KeepTiers(tiers_, tiersWanted_, runSheet_ ? static_cast<Gtk::Widget&>(*runSheet_) : screen_.over,
            screen_.context.host, [this] { tiersWanted_ = false; });
}

void ProgramPage::BackToRun() {
  if (!runLeft_) return;
  runLeft_ = false;
  DrawSheets();
}

// ---- its sheets ----------------------------------------------------------------------

void ProgramPage::DrawSheets() {
  const std::string sheet = shown_ ? shown_->sheet : std::string();
  if (sheet != urnet::SidecarProgramSheetRun) {
    runLeft_ = false;
    tiers_.reset();  // before the sheet it stands over
  }
  const auto left = [this] { screen_.act([](const Controller& c) { c.closeSheet(); }); };
  const auto confirm = [this](int64_t version) {
    screen_.act([version](const Controller& c) { c.confirm(version); });
  };
  Keep(
      runSheet_, sheet == urnet::SidecarProgramSheetRun && shown_->form && !runLeft_,
      [&] {
        ProgramRunSheet::Acts acts;
        acts.input = [this](const std::string& name, const std::string& value) {
          screen_.act([name, value](const Controller& c) { c.setInput(name, value); });
        };
        acts.due = [this](int64_t at) {
          screen_.act([at](const Controller& c) { c.setDueAtMillis(at); });
        };
        acts.place = [this](const std::string& key) {
          screen_.act([key](const Controller& c) { c.pickPlace(key); });
        };
        acts.way = [this](const urnet::SidecarProgramRunRefusal& refusal) { LeaveRun(refusal); };
        acts.start = [this] { screen_.act([](const Controller& c) { c.startRun(); }); };
        return std::make_unique<ProgramRunSheet>(screen_.over, std::move(acts), left);
      },
      [&](ProgramRunSheet& each) { each.Show(*shown_); });
  DrawTiers();
  Keep(
      trustSheet_, sheet == urnet::SidecarProgramSheetTrust,
      [&] {
        ReviewFoot::Acts acts;
        acts.review = [this] { screen_.act([](const Controller& c) { c.reviewTrust(); }); };
        acts.act = confirm;
        return std::make_unique<ProgramTrustSheet>(screen_.over, std::move(acts), left);
      },
      [&](ProgramTrustSheet& each) { each.Show(*shown_); });
  const bool refines = sheet == urnet::SidecarProgramSheetRefine;
  // until the change is read it is the one that was asked for
  const bool on = shown_ && shown_->refine ? shown_->refine->on : refineOn_;
  if (refineSheet_ && refineSheet_->on() != on) refineSheet_.reset();
  Keep(
      refineSheet_, refines,
      [&] {
        ProgramRefineSheet::Acts acts;
        acts.review = [this](bool turned, const std::string& model) {
          screen_.act([turned, model](const Controller& c) { c.reviewRefine(turned, model); });
        };
        acts.act = confirm;
        return std::make_unique<ProgramRefineSheet>(screen_.over, on, std::move(acts), left);
      },
      [&](ProgramRefineSheet& each) { each.Show(*shown_); });
}

}  // namespace urnw::sidecar::bot
