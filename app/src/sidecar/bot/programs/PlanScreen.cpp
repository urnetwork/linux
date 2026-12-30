// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/PlanScreen.hpp"

#include <algorithm>
#include <set>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ThemeHost.hpp"
#include "Ui.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarPlanSnapshot;
using Controller = urnet::SidecarPlanViewController;

// a cell wide enough to press, and how high the open one and the others stand in it
constexpr int kCellWide = 32;
constexpr int kCellHigh = 8;
constexpr int kOpenHigh = 20;

constexpr const char* kPlanCss = R"CSS(
button.ur-bot-cell {
  background: none; background-image: none; border: none; box-shadow: none;
  border-radius: 8px; padding: 0 1px; min-width: 0; min-height: 32px;
}
button.ur-bot-cell:hover { background-color: $hoverVeil; }
button.ur-bot-cell:active { background-color: $pressVeil; }
button.ur-bot-cell:focus-visible { outline-offset: -2px; }
)CSS";

void EnsurePlanCss() {
  static bool installed = false;
  if (installed) return;
  installed = true;
  theme::AddStylesheet(kPlanCss, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 4);
}

// "program/<id>/<run>", or "<agent>/<run>": an id has no slash.
std::vector<std::string> Parts(const std::string& argument) {
  std::vector<std::string> parts;
  size_t from = 0;
  while (true) {
    const size_t slash = argument.find('/', from);
    if (slash == std::string::npos) {
      parts.push_back(argument.substr(from));
      return parts;
    }
    parts.push_back(argument.substr(from, slash - from));
    from = slash + 1;
  }
}

std::string ProgramOf(const std::string& argument) {
  const auto parts = Parts(argument);
  return parts.size() == 3 && parts[0] == "program" ? parts[1] : std::string();
}

std::string GroupWords(const std::string& group) {
  if (group == urnet::SidecarPlanAll) return T_("programs_plan_steps", "Steps");
  if (group == urnet::SidecarPlanNow) return T_("programs_plan_now", "Now");
  if (group == urnet::SidecarPlanNext) return T_("programs_plan_next", "Next");
  if (group == urnet::SidecarPlanTodo) return T_("bot_work_step_todo", "To do");
  if (group == urnet::SidecarPlanFailed) return T_("bot_work_step_failed", "Failed");
  if (group == urnet::SidecarPlanDone) return T_("bot_work_step_done", "Done");
  if (group == urnet::SidecarPlanSkipped) return T_("bot_work_step_skipped", "Skipped");
  return T_("plan_other", "Other");
}

bool OpensFirst(const std::string& group) {
  return group == urnet::SidecarPlanAll || group == urnet::SidecarPlanNow ||
         group == urnet::SidecarPlanNext || group == urnet::SidecarPlanFailed;
}

// How many are in each state that has any, what needs a look first.
std::vector<std::pair<std::string, int64_t>> CountsOf(const urnet::SidecarPlanCounts& counts) {
  std::vector<std::pair<std::string, int64_t>> all = {
      {urnet::SidecarWorkStepFailed, counts.failed},
      {urnet::SidecarWorkStepBlocked, counts.blocked},
      {urnet::SidecarWorkStepDoing, counts.doing},
      {urnet::SidecarWorkStepTodo, counts.todo},
      {urnet::SidecarWorkStepDone, counts.done},
      {urnet::SidecarWorkStepSkipped, counts.skipped}};
  all.erase(
      std::remove_if(all.begin(), all.end(), [](const auto& each) { return each.second <= 0; }),
      all.end());
  return all;
}

Tone StepTone(const std::string& state) {
  if (state == urnet::SidecarWorkStepFailed) return Tone::Danger;
  if (state == urnet::SidecarWorkStepBlocked) return Tone::Caution;
  if (state == urnet::SidecarWorkStepDoing) return Tone::Info;
  if (state == urnet::SidecarWorkStepDone) return Tone::Good;
  return Tone::Neutral;
}

// The sdk's constant for it comes with a later library than this app is built with.
constexpr const char* kNotKnown = "not_known";

std::string UnavailableWords(const Snapshot* snapshot) {
  const std::string error = snapshot && snapshot->read ? snapshot->read->error_id : std::string();
  if (error == urnet::SidecarPlanRunNotHere)
    return T_("bot_work_not_here",
              "This run isn’t on this device, or it’s over. Open its session here to follow its "
              "plan.");
  if (error == kNotKnown)
    return T_("bot_work_not_known",
              "This run hasn’t sent a plan yet. It shows here when the agent next changes it.");
  return T_("bot_work_unavailable", "The plan isn’t available right now");
}

}  // namespace

// ---- the cells -----------------------------------------------------------------------

PlanCells::PlanCells(std::function<void(int)> count, std::function<void(int64_t)> chosen)
    : SizeWatch(*Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0)),
      count_(std::move(count)),
      chosen_(std::move(chosen)),
      line_(dynamic_cast<Gtk::Box&>(*get_first_child())) {
  EnsurePlanCss();
  set_vexpand(false);
  line_.set_homogeneous(true);
  // it keeps its height until the cells are read
  line_.set_size_request(-1, kCellWide);
  onSize = [this] { Look(); };
}

void PlanCells::Look() {
  const int fits = std::max(1, get_width() / kCellWide);
  if (get_width() == 0 || fits == fits_) return;
  fits_ = fits;
  count_(fits);
}

void PlanCells::Show(const std::vector<urnet::SidecarPlanCell>& cells, int64_t open) {
  while (cells_.size() > cells.size()) {
    line_.remove(*cells_.back());
    cells_.pop_back();
    shown_.pop_back();
  }
  open_ = open;
  setting_ = true;
  int64_t before = 0;
  for (size_t i = 0; i < cells.size(); ++i) {
    if (i == cells_.size()) {
      auto* made = Gtk::make_managed<Gtk::ToggleButton>();
      made->add_css_class("ur-bot-cell");
      made->signal_toggled().connect([this, i] {
        if (!setting_) chosen_(static_cast<int64_t>(i) == open_ ? -1 : static_cast<int64_t>(i));
      });
      line_.append(*made);
      cells_.push_back(made);
      shown_.emplace_back();
    }
    const auto& cell = cells[i];
    const bool isOpen = static_cast<int64_t>(i) == open;
    const std::string first = CountText(before + 1);
    before += cell.count;
    const std::string range = cell.count <= 1 ? first : first + "–" + CountText(before);
    cells_[i]->set_active(isOpen);
    const std::string shown = range + " " + cell.state + (isOpen ? " open" : "");
    if (shown == shown_[i]) continue;
    shown_[i] = shown;
    auto* strip = MakeCountStrip({{1, StepTone(cell.state)}});
    // the open one stands out by its height, and not by its colour alone
    if (auto* drawn = dynamic_cast<Gtk::DrawingArea*>(strip)) {
      drawn->set_content_height(isOpen ? kOpenHigh : kCellHigh);
    }
    cells_[i]->set_child(*strip);
    kit::SetAccessibleLabel(*cells_[i], JoinFacts({range, StepWord(cell.state)}));
  }
  setting_ = false;
}

// ---- the plan ------------------------------------------------------------------------

PlanScreen::PlanScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("programs_plan", "Plan"), std::move(link)),
      program_(ProgramOf(context.route.argument)),
      steps_([] { return Gtk::make_managed<KeyedGroup>(); }),
      items_(ListWindow::Newest::Top, T_("programs_plan", "Plan")),
      cells_([this](int count) {
               Act([count](const Controller& c) { c.setItemsCellCount(count); });
             },
             [this](int64_t cell) { Act([cell](const Controller& c) { c.setItemsCell(cell); }); }),
      opener_(*this, context, link_) {
  const auto parts = Parts(context.route.argument);
  run_ = parts.back();
  if (program_.empty() && parts.size() > 1) agent_ = parts.front();

  content_.set_margin(0);
  content_.SetUnder(0);
  goal_ = MakeOutside({});
  nowBox_.append(*goal_);
  reported_ = MakeWords(T_("bot_work_reported", "Reported by the program"), "ur-sc-detail");
  nowBox_.append(*reported_);
  progress_.set_margin_top(4);
  nowBox_.append(progress_);
  words_ = MakeWords({}, "ur-sc-detail");
  nowBox_.append(*words_);
  nowBox_.append(activity_);
  waits_ = MakeWords({}, "ur-sc-detail");
  nowBox_.append(*waits_);
  needs_ = Gtk::make_managed<NeedsYou>([this] { OpenRun(); });
  nowBox_.append(*needs_);
  now_.AddBlock(nowBox_);
  content_.AddCard(now_);
  noGoal_ = content_.AddNote(T_("bot_work_no_goal_reported", "This run reported no plan"));
  content_.AddBlock(steps_);
  omitted_ = content_.AddNote(
      T_("programs_plan_omitted", "The report was cut to size. Some steps aren’t here."));
  earlierTitle_ = content_.AddTitle(T_("plan_earlier_goals", "Earlier goals"));
  content_.AddCard(earlier_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);
  MakeItems();

  if (program_.empty()) {
    // a run's plan is read through the harness that runs it
    HoldHarness();
    Open([agent = agent_, run = run_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openRunPlanViewController(api, agent, run);
    });
  } else {
    Open([program = program_, run = run_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openProgramPlanViewController(api, program, run);
    });
  }
}

void PlanScreen::MakeItems() {
  itemsHead_.SetUnder(12);
  itemsHead_.AddBlock(cells_);
  itemsHead_.AddBlock(strip_);
  states_ = Gtk::make_managed<Filters>(
      T_("programs_plan", "Plan"), [this](const std::string& state) {
        if (!shown_ || !shown_->items) return;
        const std::string next = state == shown_->items->state ? std::string() : state;
        Act([next](const Controller& c) { c.setItemsState(next); });
      });
  itemsHead_.AddBlock(*states_);
  elsewhere_ = itemsHead_.AddNote(T_(
      "programs_plan_elsewhere", "Another device runs this and holds the names of the items."));
  search_ = MakeSearch(T_("programs_plan_search", "Search items"),
                       [this](const std::string& query) {
                         if (shown_ && shown_->items && shown_->items->search == query) return;
                         Act([query](const Controller& c) { c.setItemsSearch(query); });
                       });
  itemsHead_.AddBlock(*search_);
  itemsHead_.AddBlock(itemsRead_);
  itemsRead_.OnRetry([this] { Act([](const Controller& c) { c.refreshItems(); }); });

  items_.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
  items_.MakeCards([](Row& row, const ItemT& item) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(item.name));
    row.SetNote(Shown(item.note));
    ShowStepState(row, item.state);
  });
  items_.SetHead(itemsHead_);
  items_.onOlder = [this] { Act([](const Controller& c) { c.loadNextItems(); }); };
  items_.onNewer = [this] { Act([](const Controller& c) { c.loadPreviousItems(); }); };
  items_.onAtNewest = [this](bool at) {
    Act([at](const Controller& c) { c.setItemsAtStart(at); });
  };
}

void PlanScreen::OpenRun() {
  if (!program_.empty()) {
    opener_.Open(run_, {});
    return;
  }
  // the run is the page this one was opened from
  const auto back = context().back;
  if (back) back();
}

void PlanScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const std::string unavailable = UnavailableWords(snapshot);
  read_.Show(ReadViewFor(snapshot, ReadWords{unavailable, unavailable, unavailable}));
  if (snapshot && snapshot->items) {
    if (snapshot->items->step_key != step_) {
      step_ = snapshot->items->step_key;
      search_->set_text(snapshot->items->search);
      cells_.Forget();
    }
    if (snapshot->items->list) items_.ShowRows(*snapshot->items->list, snapshot->items->rows);
    shown_->items->rows.reset();
  }
  if (!snapshot || !snapshot->items) step_.clear();
  DrawNow();
  DrawSteps();
  DrawEarlier();
  DrawItems();
}

void PlanScreen::DrawNow() {
  static const urnet::SidecarWorkStatus kNone;
  const auto& status = shown_ && shown_->status ? *shown_->status : kNone;
  SetWords(*goal_, Shown(status.goal));
  goal_->set_visible(!status.goal.empty());
  reported_->set_visible(!status.goal.empty());
  const std::string words = WorkProgressWords(status, true);
  const auto bar = WorkBar(status);
  progress_.set_visible(bar.has_value());
  words_->set_visible(!bar);
  if (bar) {
    progress_.Show(*bar, words);
  } else {
    SetWords(*words_, words);
  }
  // how it ended, or an activity that isn't known: no dot says either
  const auto dot = WorkDot(status.activity);
  const std::string activity = dot && status.outcome == urnet::SidecarWorkOutcomeNone
                                   ? std::string(WorkActivityWords(status))
                                   : std::string();
  activity_.set_visible(!activity.empty());
  const std::string shows = status.activity + activity;
  if (std::exchange(activityShown_, shows) != shows) {
    while (auto* child = activity_.get_first_child()) activity_.remove(*child);
    if (!activity.empty()) activity_.append(*MakeStatus(*dot, activity));
  }

  std::string waits;
  const auto say = [&waits](const std::string& line) {
    if (!line.empty()) waits += (waits.empty() ? "" : "\n") + line;
  };
  // what it did stands beside a plan too
  if (!HasNoPlan(status)) say(WorkCountsWords(status.counts, true));
  if (shown_ && shown_->end_unknown)
    say(T_("bot_work_final_unknown", "How this run ended isn’t known"));
  for (const auto& wait : ValuesOf(status.waits)) say(WaitedWords(wait));
  if (shown_) {
    for (const auto& hold : ValuesOf(shown_->holds)) {
      say(JoinFacts({hold.parked ? T_("bot_wait_parked", "Parked") : T_("bot_wait_job", "Job"),
                     Shown(hold.tool), Shown(hold.on)}));
    }
  }
  SetWords(*waits_, waits);
  waits_->set_visible(!waits.empty());
  needs_->Show(status.needs_you);
  // a run that has said nothing is not a plan of no steps
  noGoal_->set_visible(shown_ && !shown_->has_plan);
  omitted_->set_visible(shown_ && shown_->omitted_count > 0);
}

// The groups the sdk made; with a deadline, what belongs to the first pass and what is
// for later.
void PlanScreen::DrawSteps() {
  static const Snapshot kNone;
  std::vector<urnet::SidecarPlanStep> steps = ValuesOf((shown_ ? *shown_ : kNone).steps);
  std::vector<RowSections::Section> sections;
  const bool later =
      std::any_of(steps.begin(), steps.end(), [](const auto& each) { return each.later; });
  if (later) {
    std::stable_sort(steps.begin(), steps.end(), [](const auto& one, const auto& two) {
      return one.number < two.number;
    });
    sections = {{"first", T_("bot_deadline_first", "First pass"), true, {}},
                {"later", T_("bot_deadline_later", "Later"), false, {}}};
    for (const auto& step : steps) sections[step.later ? 1 : 0].keys.push_back(step.key);
  } else {
    for (const auto& step : steps) {
      auto found = std::find_if(sections.begin(), sections.end(),
                                [&](const auto& each) { return each.id == step.group; });
      if (found == sections.end()) {
        sections.push_back({step.group, GroupWords(step.group), OpensFirst(step.group), {}});
        found = std::prev(sections.end());
      }
      found->keys.push_back(step.key);
    }
  }
  const std::string open = openKey().empty() ? std::string() : step_;
  steps_.Show(std::move(sections), open,
              [this, steps = std::move(steps)](Row& row, const std::string& key) {
                for (const auto& step : steps) {
                  if (step.key == key) DrawStep(row, step);
                }
              });
}

// "3. Port the parser", then its count, what it waits for and what it said last.
void PlanScreen::DrawStep(Row& row, const urnet::SidecarPlanStep& step) {
  std::string count;
  if (step.has_count) {
    count = Format(T_("program_status_progress_count", "{0} of {1}"), CountText(step.finished),
                   CountText(step.total));
    if (!step.unit.empty())
      count = Format(T_("program_status_count_with_unit", "{0} {1}"), count, Within(step.unit));
  }
  std::string after;
  for (const auto number : ValuesOf(step.after)) {
    after += (after.empty() ? "" : ", ") + CountText(number);
  }
  row.ShowWhole();
  row.SetNoteLines(-1);
  const std::string title = Shown(step.title);
  row.SetTitle(Format(T_("programs_plan_step", "{0}. {1}"), CountText(step.number),
                      title.empty() ? std::string("…") : InSentence(title)));
  row.SetNote(JoinFacts(
      {count,
       step.blocked_by.empty() ? std::string()
                               : std::string(T_("bot_work_step_blocked", "Blocked")) + ": " +
                                     Within(step.blocked_by),
       after.empty() ? std::string() : std::string(T_("plan_after", "After")) + " " + after,
       step.critical ? T_("plan_critical_path", "Critical path") : "",
       step.skeleton ? T_("programs_plan_skeleton", "Part of the skeleton") : "",
       step.estimate_minutes == 0 ? std::string() : WaitText(step.estimate_minutes * 60'000),
       Shown(step.note)}));
  if (step.has_items) {
    row.SetGo(StepWord(step.state));
    row.OnPress([this, key = step.key] { Act([key](const Controller& c) { c.openStep(key); }); });
  } else {
    ShowStepState(row, step.state);
    row.OnPress({});
  }
}

// Read at the person's ask.
void PlanScreen::DrawEarlier() {
  static const Snapshot kNone;
  const Snapshot& shown = shown_ ? *shown_ : kNone;
  const auto& goals = ValuesOf(shown.earlier_goals);
  std::vector<std::string> keys;
  for (const auto& goal : goals) keys.push_back("goal:" + goal.key);
  const ListEnd end = ListEndOf(shown.has_earlier, shown.earlier_read);
  if (end != ListEnd::None) keys.push_back("more");
  earlierTitle_->set_visible(!keys.empty());
  earlier_.Show(keys, [&](Row& row, size_t index) {
    if (index < goals.size()) {
      const auto& goal = goals[index];
      std::vector<std::string> facts;
      for (const auto& [state, count] :
           CountsOf(goal.counts.value_or(urnet::SidecarPlanCounts{}))) {
        facts.push_back(Counted(StepWord(state), count));
      }
      facts.push_back(AgoText(goal.closed_at_millis));
      row.ShowWhole();
      row.SetTitle(Shown(goal.goal));
      row.SetNote(JoinFacts(facts));
      return;
    }
    row.SetTitle(T_("bot_run_show_more", "Show more"));
    row.SetNote(end == ListEnd::Failed
                    ? T_("programs_partial", "Some details of your programs couldn't be read.")
                    : "");
    row.OnPress([this] { Act([](const Controller& c) { c.loadEarlier(); }); });
    row.SetBusy(end == ListEnd::Loading);
  });
}

// ---- a step's items --------------------------------------------------------------------

void PlanScreen::DrawItems() {
  if (!shown_ || !shown_->items) {
    CloseInner();
    return;
  }
  const auto& items = *shown_->items;
  const urnet::SidecarPlanStep* step = nullptr;
  for (const auto& each : ValuesOf(shown_->steps)) {
    if (each.key == items.step_key) step = &each;
  }
  const auto counts = CountsOf(step && step->items ? *step->items : urnet::SidecarPlanCounts{});
  const auto& cells = ValuesOf(items.cells);
  const bool loading = items.read && items.read->state == urnet::SidecarReadLoading;
  const bool celled = !items.elsewhere && (!cells.empty() || loading);
  cells_.set_visible(celled);
  cells_.Show(cells, items.cell);
  cells_.Look();

  std::string strip;
  std::vector<std::pair<int64_t, Tone>> tones;
  std::vector<Option> options;
  for (const auto& [state, count] : counts) {
    tones.emplace_back(count, StepTone(state));
    options.push_back({state, StepWord(state) + " " + CountText(count)});
    strip += state + CountText(count);
  }
  const bool several = counts.size() > 1;
  strip_.set_visible(!celled && several);
  if (std::exchange(stripShown_, strip) != strip) {
    while (auto* child = strip_.get_first_child()) strip_.remove(*child);
    strip_.append(*MakeCountStrip(tones));
  }
  states_->set_visible(several);
  states_->Show(options, items.state.empty() ? std::set<std::string>{}
                                             : std::set<std::string>{items.state});
  // the device that runs it holds the names, and a state can't be shown alone from here
  states_->set_sensitive(!items.elsewhere);
  elsewhere_->set_visible(items.elsewhere);
  search_->set_visible(!items.elsewhere);
  if (items.elsewhere) {
    itemsRead_.set_visible(false);
  } else {
    const std::string none =
        items.search.find_first_not_of(' ') == std::string::npos
            ? std::string(T_("programs_plan_no_items", "No items"))
            : Format(T_("search_none_found", "Nothing matches “{}”."), Within(items.search));
    itemsRead_.Show(ReadViewFor(
        &items,
        ReadWords{none, T_("load_failed", "Couldn't load. Check your connection and try again.")}));
  }
  const std::string title = step ? Shown(step->title) : std::string();
  OpenInner(items.step_key, title.empty() ? std::string(T_("programs_plan", "Plan")) : title,
            [this] { Act([](const Controller& c) { c.closeStep(); }); }, &items_);
}

}  // namespace urnw::sidecar::bot
