// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/TemplatesScreen.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/storage/Storage.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarTemplatesSnapshot;
using Controller = urnet::SidecarTemplatesViewController;

constexpr const char* kUpdate = "update/";
constexpr const char* kDrafts = "drafts/";
// the two that the eval suite does
constexpr const char* kMeasure = "measure";
constexpr const char* kTeach = "teach";

template <typename Value>
std::string Digest(const Value& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string FileWords(const std::string& action) {
  if (action == urnet::SidecarTemplateFileNew) return T_("templates_new", "New file");
  if (action == urnet::SidecarTemplateFileMerge) return T_("templates_merged", "Merged");
  if (action == urnet::SidecarTemplateFileBeside)
    return T_("templates_beside", "Proposed separately");
  if (action == urnet::SidecarTemplateFileKept) return T_("templates_kept", "Kept as is");
  if (action == urnet::SidecarTemplateFileBaseline) return T_("templates_baseline", "Baseline");
  return T_("update", "Update");
}

std::string Listed(const char* title, const std::vector<std::string>& names) {
  return names.empty() ? std::string() : std::string(title) + ": " + NamesText(names);
}

// Why it can't be installed.
std::string BlockedWords(const urnet::SidecarTemplatePlan& plan) {
  if (plan.blocked == urnet::SidecarTemplateProposalOnly)
    return T_("templates_proposal_only",
              "The program was changed since, so this update is a proposal to read. It can’t be "
              "installed.");
  if (plan.blocked == urnet::SidecarTemplateNoChecks)
    return T_("templates_no_checks", "None of its checks fits this repository.");
  if (plan.blocked == urnet::SidecarTemplateMissingPins)
    return Listed(T_("templates_missing_pins", "Missing verified tools"),
                  ValuesOf(plan.missing_pins));
  if (plan.blocked == urnet::SidecarTemplateNoRunner)
    return T_("templates_no_runner", "You have no enclave to run it on yet.");
  if (plan.blocked == urnet::SidecarTemplateNoModel)
    return T_("templates_no_model", "No model is allowed for this work.");
  if (plan.blocked == urnet::SidecarTemplateTeachTooFew) {
    return Format(T_("templates_teach_few",
                     "Only {0} tasks would be left to measure on, and it needs {1}. Nothing runs "
                     "and nothing is spent."),
                  CountText(plan.teach ? plan.teach->measured_on_count : 0),
                  CountText(plan.teach ? plan.teach->needed_count : 0));
  }
  if (plan.blocked == urnet::SidecarTemplateTeachNotUsed)
    return T_("templates_teach_not_used", "This repository doesn't use it.");
  if (plan.blocked == urnet::SidecarTemplateTeachHasSkill)
    return T_("templates_teach_has_skill",
              "The repository already has a skill for it. Measure that one.");
  return T_("templates_unavailable", "Unavailable");
}

std::string OrOff(const std::string& model) {
  return model.empty() ? std::string(T_("off", "Off")) : Shown(model);
}

// Whether a model may draft its rules: the template says so. What is set already shows
// either way, so that it can be turned off.
template <typename Each>
bool HasDrafts(const Each& each, const std::string& change) {
  return change == urnet::SidecarTemplateDrafts || !each.draft_model.empty() ||
         (each.template_ && each.template_->can_draft);
}

// Why the repository of the form gets no plan, "" where the review's own line has to say it.
std::string RepositoryWhy(const Snapshot& shown) {
  const bool chooses = shown.form && !shown.plan && !shown.receipt;
  return chooses && shown.form->repository_problem
             ? RepositoryProblemWords(*shown.form->repository_problem)
             : std::string();
}

// The page of the way out: the connections, or who may write to the repository.
Route RepositoryWay(const urnet::SidecarTemplateRepositoryProblem& problem) {
  if (problem.way_id == urnet::SidecarTemplateRepositoryWayAccess)
    return storage::RepositoryRoute(problem.repository_key);
  return Route{"connected_services"};
}

}  // namespace

TemplatesScreen::TemplatesScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("programs_new_template", "New from template"), std::move(link)),
      installs_(!After(route().argument, kUpdate) && !After(route().argument, kDrafts)),
      read_(installs_ ? list_ : form_, 6),
      asks_({[this](int64_t version, const std::string& key, bool on) {
               Act([version, key, on](const Controller& c) { c.accept(version, key, on); });
             },
             [this] { Act([](const Controller& c) { c.refresh(); }); }}),
      foot_({[this] { Act([](const Controller& c) { c.review(); }); },
             [this](int64_t version) {
               Act([version](const Controller& c) { c.install(version); });
             }}) {
  for (Column* part : {&list_, &form_, &plan_, &planRest_, &receipt_}) {
    part->set_margin(0);
    part->SetUnder(0);
  }
  list_.AddNote(T_("templates_signed", "From URnetwork, signed with this release"));
  list_.AddCard(templates_);
  MakeForm();
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);
  if (installs_) inner().AddBlock(form_);
  inner().AddBlock(plan_);
  inner().AddBlock(asks_);
  inner().AddBlock(planRest_);
  inner().AddBlock(receipt_);
  feet_.append(foot_);
  feet_.append(open_);
  open_.Show({{ButtonKind::Primary, {T_("programs_open", "Open the program"), [this] {
                                       if (shown_ && shown_->receipt)
                                         this->context().open(
                                             ProgramRoute(shown_->receipt->program_id));
                                     }}}});
  feet_.set_visible(false);
  SetFoot(&feet_);
  signal_map().connect([this] { HandOver(); });

  Open(
      [argument = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        if (const auto program = After(argument, kUpdate))
          return sidecar.openTemplateUpdateViewController(api, *program);
        if (const auto program = After(argument, kDrafts))
          return sidecar.openTemplateDraftsViewController(api, *program);
        return sidecar.openTemplatesViewController(api);
      },
      [](const Controller& c) { c.setZone(LocalZone().name); });
}

int64_t TemplatesScreen::version() const {
  return shown_ && shown_->review ? shown_->review->version : 0;
}

std::string TemplatesScreen::ActWords() const {
  const std::string change = shown_ && shown_->form ? shown_->form->change : std::string();
  if (change == urnet::SidecarTemplateUpdate) return T_("update", "Update");
  if (change == urnet::SidecarTemplateDrafts) return T_("save", "Save");
  return T_("templates_install", "Install");
}

std::string TemplatesScreen::FormTitle() const {
  if (!shown_ || !shown_->form) return {};
  const auto& form = *shown_->form;
  return Shown(form.template_ ? form.template_->name : form.program_name);
}

// ---- the choices -------------------------------------------------------------------------------

void TemplatesScreen::MakeForm() {
  summary_ = form_.AddNote({});
  form_.AddCard(needs_);
  teaches_ = Gtk::make_managed<Choice>(
      T_("programs_new_template", "New from template"),
      std::vector<Option>{{kMeasure, T_("templates_measure", "Measure rules and skills")},
                          {kTeach, T_("templates_teach", "Teach your agents this library")}},
      [this](const std::string& id) {
        Act([on = id == kTeach](const Controller& c) { c.setTeach(on); });
      });
  form_.AddBlock(*teaches_);
  teachLine_ = form_.AddNote(
      T_("templates_teach_line",
         "Your agents try without help first. Then a model writes one skill from the library's "
         "source and the runs that failed, and it is measured on the other tasks."));
  repository_ = Gtk::make_managed<FormField>(
      T_("programs_repository", "Repository"), [this](const std::string& path) {
        Act([path](const Controller& c) { c.setRepository(path); });
      });
  form_.AddBlock(*repository_);
  form_.AddCard(own_);
  repositoryWhy_.append(repositoryProblem_);
  repositoryWhy_.append(repositoryWay_);
  repositoryWhy_.set_visible(false);
  if (installs_) form_.AddBlock(repositoryWhy_);
  library_ = Gtk::make_managed<FormField>(
      T_("templates_teach_library", "Library, command or internal tool"),
      [this](const std::string& library) {
        Act([library](const Controller& c) { c.setLibrary(library); });
      });
  form_.AddBlock(*library_);
  form_.AddCard(fixed_);
  // an installed program's repository is one of these
  if (!installs_) form_.AddBlock(repositoryWhy_);
  whenTitle_ = form_.AddTitle(T_("programs_when", "When"));
  every_ = Gtk::make_managed<Choice>(
      T_("programs_when", "When"),
      std::vector<Option>{{urnet::SidecarScheduleDaily, T_("programs_daily", "Daily")},
                          {urnet::SidecarScheduleWeekly, T_("programs_weekly", "Weekly")},
                          {urnet::SidecarScheduleHourly, T_("programs_hourly", "Hourly")}},
      [this](const std::string& id) { Act([id](const Controller& c) { c.setEvery(id); }); });
  form_.AddBlock(*every_);
  // its schedule has no single day and no time it is due by
  WhenRows::Acts acts;
  acts.day = [this](const std::string& day, bool on) {
    Act([day, on](const Controller& c) { c.setDay(day, on); });
  };
  acts.time = [this](int64_t hour, int64_t minute) {
    Act([hour, minute](const Controller& c) { c.setTime(hour, minute); });
  };
  acts.hours = [this](int64_t hours) { Act([hours](const Controller& c) { c.setHours(hours); }); };
  when_ = Gtk::make_managed<WhenRows>(*this, std::move(acts));
  form_.AddBlock(*when_);
  form_.AddCard(zone_);
  drafting_ = form_.AddGroup();
  drafts_ = Gtk::make_managed<Row>(T_("templates_drafts", "Drafts"));
  drafts_->SetNoteLines(-1);
  drafts_->OnPress([this] { PickDraftModel(); });
  drafting_->Add(*drafts_);
  draftsOnly_ = form_.AddNote(
      T_("templates_draft_settings",
         "Only draft settings change. Your schedule stays the same and nothing runs now."));
}

void TemplatesScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  read_.Show(ReadViewFor(
      snapshot, ReadWords{T_("programs_no_templates", "No templates in this release"),
                          T_("load_failed", "Couldn't load. Check your connection and try again.")}));
  const bool formed = snapshot && snapshot->form;
  const bool planned = formed && snapshot->plan;
  const bool made = formed && snapshot->receipt;
  if (snapshot) DrawList();
  if (formed) DrawForm();
  if (planned) DrawPlan();
  if (made) DrawReceipt();

  if (installs_) form_.set_visible(formed && !planned && !made);
  plan_.set_visible(planned && !made);
  planRest_.set_visible(planned && !made);
  receipt_.set_visible(made);
  asks_.Show(planned && !made && snapshot->review ? &*snapshot->review : nullptr);
  if (!formed || (!installs_ && !planned && !made)) {
    CloseInner();
  } else if (made) {
    OpenInner("receipt", FormTitle(), [this] {
      if (const auto back = context().back) back();
    });
  } else if (planned) {
    OpenInner("plan", FormTitle(), [this] { Act([](const Controller& c) { c.back(); }); });
  } else {
    OpenInner("form", FormTitle(), [this] { Act([](const Controller& c) { c.choose(""); }); });
  }
  DrawFile();

  // what is only proposed or can't run has nothing to agree to
  const bool blocked = planned && !snapshot->plan->blocked.empty();
  std::optional<urnet::SidecarReview> review;
  if (formed && !made && !blocked) review = snapshot->review;
  // it stands under the repository then, and once
  if (review && !RepositoryWhy(*snapshot).empty()) review->problem.clear();
  foot_.set_visible(foot_.Show(review ? &*review : nullptr, ActWords()));
  open_.set_visible(made);
  feet_.set_visible(foot_.get_visible() || made);
  HandOver();
}

void TemplatesScreen::DrawList() {
  const auto& templates = ValuesOf(shown_->templates);
  const std::string open =
      shown_->form && shown_->form->template_ ? shown_->form->template_->key : std::string();
  std::vector<std::string> keys;
  for (const auto& each : templates) keys.push_back(each.key);
  templates_.Show(keys, [&](Row& row, size_t index) {
    const auto& each = templates[index];
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(each.name));
    row.SetNote(Shown(each.summary));
    row.SetGo(Shown(each.version));
    row.SetSelected(each.key == open);
    row.OnPress([this, key = each.key] { Act([key](const Controller& c) { c.choose(key); }); });
  });
}

// What was typed stays, also while the page of the button is open over this one.
void TemplatesScreen::DrawRepositoryWhy() {
  const std::string why = RepositoryWhy(*shown_);
  repositoryProblem_.Show(why);
  repositoryWhy_.set_visible(!why.empty());
  const auto& problem = shown_->form->repository_problem;
  const std::string way = why.empty() ? std::string() : RepositoryWayWords(problem->way_id);
  const std::string shows = way.empty() ? way : way + "\n" + problem->repository_key;
  if (std::exchange(wayShown_, shows) != shows) {
    while (auto* child = repositoryWay_.get_first_child()) repositoryWay_.remove(*child);
    if (!way.empty())
      repositoryWay_.append(*MakeButton(
          ButtonKind::Secondary,
          {way, [this, to = RepositoryWay(*problem)] { this->context().open(to); }}));
  }
  repositoryWay_.set_visible(!way.empty());
}

void TemplatesScreen::DrawForm() {
  const auto& form = *shown_->form;
  const bool installing = form.change == urnet::SidecarTemplateInstall;
  const bool drafting = form.change == urnet::SidecarTemplateDrafts;
  // another template's fields begin at its own values
  const std::string of = form.change + " " + (form.template_ ? form.template_->key : "");
  if (std::exchange(formOf_, of) != of) {
    repository_->Clear();
    library_->Clear();
  }

  static const urnet::SidecarTemplate kNone;
  const auto& each = form.template_ ? *form.template_ : kNone;
  summary_->set_text(Shown(each.summary));
  summary_->set_visible(!each.summary.empty());
  // what it needs; when it runs is the choice below, which begins at the template's own
  std::vector<std::string> needs;
  if (installing && !ValuesOf(each.languages).empty()) needs.push_back("languages");
  if (installing && !ValuesOf(each.installs).empty()) needs.push_back("installs");
  needs_.Show(needs, [&](Row& row, size_t index) {
    const bool languages = needs[index] == "languages";
    row.SetNoteLines(-1);
    row.SetTitle(languages ? T_("templates_languages", "Languages")
                           : T_("templates_checks", "Checks"));
    row.SetNote(NamesText(ValuesOf(languages ? each.languages : each.installs)));
  });
  const bool offers = installing && each.can_teach;
  const bool teaches = offers && form.teach;
  teaches_->set_visible(offers);
  if (offers) teaches_->Set(form.teach ? kTeach : kMeasure);
  teachLine_->set_visible(teaches);
  repository_->set_visible(installing);
  if (installing) repository_->Set(form.repository);
  // the line above is for one on a git host
  own_.Show(installing ? std::vector<std::string>{"own"} : std::vector<std::string>{},
            [&](Row& row, size_t) {
              const Glib::ustring pick = T_("templates_repository_pick", "Pick one of yours");
              const bool picked = !form.repository_name.empty();
              row.ShowWhole();
              row.SetTitle(picked ? Glib::ustring(Shown(form.repository_name)) : pick);
              row.SetNote(picked ? pick : Glib::ustring());
              row.SetGo();
              row.OnPress([this] { PickRepository(); });
            });
  if (repositories_ && repositories_->get_visible()) {
    if (installing) {
      repositories_->Show(form);
    } else {
      repositories_->Finish();
    }
  }
  library_->set_visible(teaches);
  if (teaches) library_->Set(form.library);
  // an installed program keeps both
  std::vector<std::string> fixed;
  if (!installing) fixed.push_back("repository");
  if (!installing && form.teach && !form.library.empty()) fixed.push_back("library");
  fixed_.Show(fixed, [&](Row& row, size_t index) {
    const bool library = fixed[index] == "library";
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(library ? T_("templates_teach_library", "Library, command or internal tool")
                         : T_("programs_repository", "Repository"));
    row.SetNote(Shown(library                        ? form.library
                      : form.repository_name.empty() ? form.repository
                                                     : form.repository_name));
  });
  DrawRepositoryWhy();

  const bool timed = form.when && !drafting;
  for (Gtk::Widget* part : {whenTitle_, static_cast<Gtk::Widget*>(every_),
                            static_cast<Gtk::Widget*>(when_)}) {
    part->set_visible(timed);
  }
  if (timed) {
    every_->Set(form.when->every);
    when_->Show(*form.when);
  }
  zone_.Show(timed ? std::vector<std::string>{"zone"} : std::vector<std::string>{},
             [&](Row& row, size_t) {
               row.SetTitle(T_("settings_calendar_zone", "Time zone"));
               row.SetValue(form.when->zone.empty() ? T_("programs_place_enclave", "Enclave")
                                                    : Shown(form.when->zone));
             });
  drafting_->set_visible(form.teach || HasDrafts(form, form.change));
  // for a library it writes a skill, and no change of a rule: chosen, there is no more to say
  drafts_->SetNote(form.needs_draft_model
                       ? T_("templates_teach_model", "Choose the model that writes the skill.")
                   : form.teach ? Glib::ustring()
                                : T_("templates_draft_hint",
                                     "Choose a frontier model to draft changes to your rules."));
  // a skill isn't written without one, so "Off" isn't said of it
  drafts_->SetGo(form.teach ? Shown(form.draft_model) : OrOff(form.draft_model));
  draftsOnly_->set_visible(drafting);
}

// ---- all that it will do -----------------------------------------------------------------------

// What stops it first, then what is accepted by itself, then each part whole.
void TemplatesScreen::DrawPlan() {
  const auto& plan = *shown_->plan;
  const std::string digest = Digest(plan) + shown_->form->change;
  if (std::exchange(planShown_, digest) != digest) {
    plan_.Clear();
    planRest_.Clear();
    changes_.clear();
    MakeWhat(plan);
    MakeTeach(plan);
    if (shown_->form->change != urnet::SidecarTemplateDrafts) MakeWork(plan);
    MakeRuns(plan);
  }
  const bool acting = shown_->review && shown_->review->acting;
  for (Row* row : changes_) row->set_sensitive(!acting);
}

void TemplatesScreen::MakeWhat(const urnet::SidecarTemplatePlan& plan) {
  if (!plan.blocked.empty()) {
    auto* why = Gtk::make_managed<MessageCard>();
    why->Show(BlockedWords(plan));
    plan_.AddCard(*why);
    if (plan.blocked == urnet::SidecarTemplateTeachTooFew && plan.teach) {
      plan_.AddNote(Format(T_("templates_teach_add", "Add tasks of your own in {}."),
                           Shown(plan.teach->own_tasks_path)));
    }
  }
  auto* what = plan_.AddGroup();
  AddRow(*what, Shown(plan.repository_name.empty() ? plan.repository : plan.repository_name),
         Shown(plan.base));
  if (!plan.previous.empty()) {
    AddRow(*what, T_("update", "Update"), {},
           Shown(plan.previous) + " \u2192 " +
               (plan.template_ ? Shown(plan.template_->version) : std::string()));
  }
  AddRow(*what, T_("templates_languages", "Languages"),
         JoinFacts({NamesText(ValuesOf(plan.languages)),
                    Listed(T_("templates_unsupported", "Unsupported"), ValuesOf(plan.unsupported)),
                    Listed(T_("templates_missing_pins", "Missing verified tools"),
                           ValuesOf(plan.missing_pins))}));
}

// The library, the tasks its skill is drafted from and measured on, what that costs, and the
// files it would propose. Where something stops it nothing runs: then nothing is spent and
// nothing proposed.
void TemplatesScreen::MakeTeach(const urnet::SidecarTemplatePlan& plan) {
  if (!plan.teach) return;
  const auto& teach = *plan.teach;
  plan_.AddTitle(T_("templates_teach", "Teach your agents this library"));
  auto* card = plan_.AddGroup();
  AddRow(*card, Shown(teach.library),
         JoinLines({Format(T_("templates_teach_tasks",
                              "{0} tasks from merged pull requests that use it, {1} of your "
                              "own"),
                           CountText(teach.mined_count), CountText(teach.own_count)),
                    Format(T_("templates_teach_split", "Written from {0} tasks, measured on {1}"),
                           CountText(teach.drafted_from_count),
                           CountText(teach.measured_on_count))}));
  if (teach.run_count == 0) return;
  AddRow(*card,
         Format(T_("templates_teach_cost", "About {0} for {1} runs"),
                MoneyText(teach.cost_nano_usd, Money::Exact), CountText(teach.run_count)),
         teach.asks_over_nano_usd > 0
             ? Format(T_("templates_teach_asks",
                         "It asks you once before it spends more than {}."),
                      MoneyText(teach.asks_over_nano_usd, Money::Exact))
             : std::string());
  std::vector<std::string> paths;
  for (const auto& path : ValuesOf(teach.skill_paths)) paths.push_back(Shown(path));
  AddRow(*card,
         T_("templates_teach_proposal",
            "If it helps, a pull request adds the skill and waits for you."),
         JoinLines(paths));
}

// The checks, the files and the instructions it writes.
void TemplatesScreen::MakeWork(const urnet::SidecarTemplatePlan& plan) {
  const auto& checks = ValuesOf(plan.checks);
  if (!checks.empty()) {
    planRest_.AddTitle(T_("templates_checks", "Checks"));
    auto* card = planRest_.AddGroup();
    for (const auto& check : checks) {
      auto* row = AddRow(
          *card, Shown(check.tool),
          JoinFacts({Shown(check.language), Shown(check.licence),
                     check.holds ? T_("templates_holds", "Holds a branch back") : "",
                     check.seconds == 0 ? std::string() : WaitText(check.seconds * 1000)}));
      row->SetGo(Shown(check.version));
      row->OnPress([this, check] {
        sheet_ = std::make_unique<LiveSheet>(*this, Shown(check.tool), [] {});
        // the command as it runs, and the tool's own digest
        sheet_->column().append(*MakeCode(check.command));
        if (!check.sha256.empty()) {
          sheet_->column().append(
              *MakeWords(T_("programs_file_digest", "SHA-256"), "ur-sc-detail"));
          sheet_->column().append(*MakeExact(check.sha256));
        }
        sheet_->present();
      });
    }
  }
  if (!ValuesOf(plan.changes).empty()) {
    planRest_.AddTitle(T_("templates_changed", "What the update changes"));
    AddFiles(ValuesOf(plan.changes));
  }
  if (!ValuesOf(plan.files).empty()) {
    planRest_.AddTitle(T_("templates_new_files", "Files"));
    AddFiles(ValuesOf(plan.files));
  }
  planRest_.AddTitle(T_("agent_prefs_instructions", "Instructions"));
  auto* read = AddRow(
      *planRest_.AddGroup(), T_("templates_all_instructions", "Read all instructions"),
      plan.hidden_count == 0
          ? std::string()
          : Format(TN_("programs_hidden_characters", "{} character you can’t see",
                       "{} characters you can’t see",
                       static_cast<unsigned long>(plan.hidden_count)),
                   CountText(plan.hidden_count)));
  read->SetGo();
  read->OnPress([this, text = plan.instructions] {
    sheet_ = std::make_unique<LiveSheet>(*this, T_("agent_prefs_instructions", "Instructions"),
                                         [] {});
    sheet_->column().append(*MakeExact(text));
    sheet_->present();
  });
}

void TemplatesScreen::AddFiles(const std::vector<urnet::SidecarTemplateFile>& files) {
  auto* card = planRest_.AddGroup();
  for (const auto& file : files) {
    const size_t slash = file.path.rfind('/');
    const bool nested = slash != std::string::npos;
    auto* row = AddRow(*card, Shown(nested ? file.path.substr(slash + 1) : file.path),
                       nested ? Shown(file.path) : std::string());
    row->SetGo(FileWords(file.action));
    row->OnPress([this, key = file.key] {
      Act([version = version(), key](const Controller& c) { c.openFile(version, key); });
    });
  }
}

// Where and when it runs, with what, and every amount the approval allows.
void TemplatesScreen::MakeRuns(const urnet::SidecarTemplatePlan& plan) {
  planRest_.AddTitle(T_("programs_how", "How it runs"));
  auto* runs = planRest_.AddGroup();
  AddRow(*runs, T_("bot_agent_runs_on", "Runs on"), {},
         plan.runner_name.empty() ? std::string(T_("none", "None")) : Shown(plan.runner_name));
  if (plan.when) AddRow(*runs, ScheduleWords(*plan.when), Shown(plan.when->zone));
  AddRow(*runs, T_("bot_run_models_title", "Model"), {}, Shown(plan.model));
  if (plan.teach || HasDrafts(plan, shown_->form->change)) {
    auto* drafts = AddRow(*runs, T_("templates_drafts", "Drafts"),
                          plan.draft_model.empty() ? "" : EvidenceWords(plan.draft_label));
    drafts->SetGo(plan.teach ? Shown(plan.draft_model) : OrOff(plan.draft_model));
    drafts->OnPress([this] { PickDraftModel(); });
    changes_.push_back(drafts);
  }
  AddRow(*runs, T_("templates_branch", "Branch"),
         T_("programs_template", "Each pull request needs a tap. No direct push to main."),
         Shown(plan.prefix));

  planRest_.AddTitle(T_("programs_budget", "Budget"));
  auto* costs = planRest_.AddGroup();
  AddRow(*costs, T_("programs_run_budget", "USD per run"), {},
         MoneyText(plan.run_budget_nano_usd, Money::Exact));
  AddRow(*costs, T_("programs_month_budget", "USD per month"), {},
         MoneyText(plan.month_budget_nano_usd, Money::Exact));
  if (plan.draft_nano_usd != 0) {
    AddRow(*costs, T_("templates_draft_cost", "Extra cost per run"),
           T_("templates_drafts", "Drafts"), MoneyText(plan.draft_nano_usd, Money::Exact));
  }
  if (plan.create_nano_usd != 0) {
    AddRow(*costs, T_("templates_create_enclave", "Creating the enclave"), {},
           MoneyText(plan.create_nano_usd, Money::Exact));
  }
  for (const auto& agent : ValuesOf(plan.agents)) {
    auto* row = AddRow(*costs, T_("programs_reviewer", "Reviewer"),
                       JoinFacts({Shown(agent.name), Shown(agent.model), EvidenceWords(agent.label),
                                  ReviewerPriceWords(agent)}));
    row->SetGo(ReviewerWords(agent));
    row->OnPress([this, model = agent.reviewer] { PickReviewer(model); });
    changes_.push_back(row);
  }
}

// One file's lines, put in and taken out; the controller reads them once it is open.
void TemplatesScreen::DrawFile() {
  if (!shown_ || !shown_->file || !shown_->file->file) {
    fileShown_.clear();
    if (file_ && file_->get_visible()) file_->Finish();
    return;
  }
  const auto& file = *shown_->file;
  const std::string digest = Digest(file);
  if (std::exchange(fileShown_, digest) == digest) return;
  if (!file_ || !file_->get_visible()) {
    file_ = std::make_unique<DiffSheet>(*this, file.file->path, [this] {
      Act([](const Controller& c) { c.closeFile(); });
    });
    file_->present();
  }
  if (file.loading) {
    file_->ShowLoading();
  } else {
    file_->ShowLines(file.added_count, file.removed_count, ValuesOf(file.lines));
  }
}

void TemplatesScreen::DrawReceipt() {
  const auto& receipt = *shown_->receipt;
  const std::string digest = Digest(receipt);
  if (std::exchange(receiptShown_, digest) == digest) return;
  receipt_.Clear();
  auto* card = receipt_.AddGroup();
  AddRow(*card,
         receipt.waits ? T_("bot_run_approval_title", "Approval needed")
                       : T_("templates_installed", "Installed"),
         receipt.waits
             ? T_("bot_run_approval_elsewhere",
                  "Decide on another of your devices, with a presence key, or with ur approve. The "
                  "run waits until then.")
         : receipt.parked
             ? T_("templates_parked",
                  "Its branch waits to be read: the program or a file changed meanwhile.")
             : "");
  if (!receipt.branch.empty()) {
    AddRow(*card, T_("templates_branch", "Branch"),
           receipt.draft ? T_("templates_draft_pull", "A draft pull request is open for it") : "",
           Shown(receipt.branch));
  }
  AddRow(*card, T_("templates_findings", "Findings"), T_("templates_baseline", "Baseline"),
         CountText(receipt.finding_count));
}

// ---- what is chosen on another page --------------------------------------------------------------

OwnRepositorySheet::OwnRepositorySheet(Gtk::Widget& over,
                                       std::function<void(const std::string&)> picked,
                                       std::function<void()> retry)
    : LiveSheet(over, T_("templates_repository_pick", "Pick one of yours"), [] {}),
      picked_(std::move(picked)) {
  read_.OnRetry(std::move(retry));
  column().append(read_);
}

// The sdk's order, and only those that this person can write to.
void OwnRepositorySheet::Show(const urnet::SidecarTemplateForm& form) {
  const ReadWords words{T_("templates_repository_pick_none",
                           "You have no repository that you can write to. You can make one in "
                           "Storage."),
                        T_("storage_repositories_failed", "Your repositories couldn’t be read.")};
  read_.Show(form.repositories_read ? ReadViewOf(*form.repositories_read, words)
                                    : UnavailableView(words));
  const auto& own = ValuesOf(form.repositories);
  std::vector<std::string> keys;
  for (const auto& one : own) keys.push_back(one.key);
  rows_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetTitle(Shown(own[index].name));
    row.OnPress([this, key = own[index].key] {
      Finish();
      picked_(key);
    });
  });
}

void TemplatesScreen::PickRepository() {
  if (!shown_ || !shown_->form) return;
  repositories_ = std::make_unique<OwnRepositorySheet>(
      *this,
      [this](const std::string& key) {
        // what was typed there is for another one
        repository_->Clear();
        Act([key](const Controller& c) { c.setRepository(key); });
      },
      [this] { Act([](const Controller& c) { c.refresh(); }); });
  repositories_->Show(*shown_->form);
  repositories_->present();
}

void TemplatesScreen::PickDraftModel() {
  link_->takesModel = [this, version = version(), alive = alive()](const std::string& model) {
    if (!alive.expired()) chosen_ = Chosen{version, false, model, {}};
  };
  context().open(ModelChoiceRoute());
}

void TemplatesScreen::PickReviewer(const std::string& model) {
  link_->takesReviewer = [this, version = version(), alive = alive()](const std::string& reviewer,
                                                                      const std::string& quote) {
    if (!alive.expired()) chosen_ = Chosen{version, true, reviewer, quote};
  };
  context().open(TemplateReviewerRoute(model));
}

// The controller answers only while its page is in sight, and for the plan that was shown.
void TemplatesScreen::HandOver() {
  if (!chosen_ || !get_mapped() || !shown_) return;
  Act([chosen = *std::exchange(chosen_, std::nullopt)](const Controller& c) {
    if (chosen.reviewer) {
      c.setReviewer(chosen.version, chosen.model, chosen.quote);
    } else {
      c.setDraftModel(chosen.version, chosen.model);
    }
  });
}

}  // namespace urnw::sidecar::bot
