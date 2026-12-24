// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/SkillImportPage.hpp"

#include <set>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/bot/programs/SkillParts.hpp"

namespace urnw::sidecar::bot {
namespace {

// as much of a commit as tells one from the next, where the whole stands elsewhere
constexpr size_t kCommitShown = 12;

template <typename Value>
std::string Digest(const Value& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string ActWords(const std::string& act) {
  if (act == urnet::SidecarSkillActUpdate) return T_("update", "Update");
  if (act == urnet::SidecarSkillActStop) return T_("bot_run_stop", "Stop");
  if (act == urnet::SidecarSkillActRetry) return T_("retry", "Retry");
  if (act == urnet::SidecarSkillActPull) return T_("skills_pull", "Open pull request");
  if (act == urnet::SidecarSkillActRaise) return T_("skills_raise", "Raise this month’s limit");
  if (act == urnet::SidecarSkillActKeep) return T_("skills_keep", "Keep");
  return T_("remove", "Remove");
}

// All there is to say of a stop, a retry or a removal; "" for the others.
std::string LineWords(const std::string& act) {
  if (act == urnet::SidecarSkillActStop)
    return T_("skills_snapshot", "Stopping keeps the setup snapshot.");
  if (act == urnet::SidecarSkillActRetry)
    return T_("skills_retry", "Retry the failed step with a fresh check of permissions and costs.");
  if (act == urnet::SidecarSkillActRemove)
    return T_("skills_remove",
              "Remove its enclave and setup snapshot. Your program history, branches and open "
              "pull requests stay.");
  return {};
}

// Why it was taken out, what to do about it, and when, each on a line of its own.
std::string WarningWords(const urnet::SidecarSkillWarning& warning) {
  return JoinLines({Shown(warning.reason), Shown(warning.advice),
                    JoinFacts({SourceDayText(warning.date), Shown(warning.commit)})});
}

void AddCommits(Column& into, const std::vector<urnet::SidecarSkillCommit>& commits) {
  if (commits.empty()) return;
  into.AddTitle(T_("skills_commits", "Commits"));
  auto* card = into.AddGroup();
  for (const auto& commit : commits) {
    AddRow(*card, Shown(commit.message),
           JoinFacts({Shown(commit.commit.substr(0, kCommitShown)), SourceDayText(commit.date),
                      Shown(commit.author)}));
  }
}

}  // namespace

// ---- an act on it ------------------------------------------------------------------------------

SkillActSheet::SkillActSheet(Gtk::Widget& over, const std::string& act, Acts acts,
                             std::function<void()> left)
    : LiveSheet(over, ActWords(act), std::move(left)),
      act_(act),
      asks_({acts.accept, acts.review}),
      foot_({acts.review, [this, confirm = acts.confirm](int64_t version) {
               if (isRead()) confirm(version);
             }}) {
  line_ = MakeParagraph(LineWords(act));
  line_->set_visible(!LineWords(act).empty());
  column().append(*line_);
  limit_ = Gtk::make_managed<FormField>(T_("skills_limit", "Monthly limit"), acts.limit);
  limit_->onEnter = acts.review;
  column().append(*limit_);
  loading_ = MakeSkeletonRows(3);
  column().append(*loading_);
  terms_.set_margin(0);
  terms_.SetUnder(0);
  column().append(terms_);
  column().append(asks_);
  result_ = MakeParagraph({});
  column().append(*result_);

  cancel_ = MakeButton(ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }});
  feet_.append(*cancel_);
  foot_.set_hexpand(true);
  feet_.append(foot_);
  done_.set_hexpand(true);
  done_.Show({{ButtonKind::Primary, {T_("done", "Done"), acts.done}}});
  feet_.append(done_);
  SetFoot(feet_);
  cancel_->grab_focus();
}

void SkillActSheet::Show(const urnet::SidecarSkillImportSnapshot& snapshot) {
  const bool over = snapshot.result.has_value();
  const auto* review = snapshot.review ? &*snapshot.review : nullptr;
  line_->set_visible(!over && !LineWords(act_).empty());
  limit_->set_visible(!over && act_ == urnet::SidecarSkillActRaise && !snapshot.terms);
  limit_->Set(snapshot.limit_text);
  limit_->SetWhy(snapshot.limit_fits || snapshot.limit_text.empty()
                     ? ""
                     : T_("skills_limit_unfit", "Enter more than the limit now."));
  loading_->set_visible(!over && !snapshot.terms && review && review->reviewing);
  terms_.set_visible(!over && snapshot.terms);
  if (!over && snapshot.terms) DrawTerms(*snapshot.terms);
  asks_.Show(over ? nullptr : review);
  result_->set_visible(over);
  if (over) {
    result_->set_text(
        snapshot.result->is_pending
            ? T_("bot_run_approval_elsewhere",
                 "Decide on another of your devices, with a presence key, or with ur approve. The "
                 "run waits until then.")
            : T_("done", "Done"));
  }
  foot_.set_visible(foot_.Show(over ? nullptr : review, ActWords(act_),
                               act_ == urnet::SidecarSkillActRemove));
  // a pull request is in the skill's own words, and one that is kept was withdrawn for
  // the reason above; the others end something, or change what the person typed
  const bool waits =
      act_ == urnet::SidecarSkillActPull || act_ == urnet::SidecarSkillActKeep;
  if (!over) foot_.HoldIn(*this, review, waits ? shown_ : std::string());
  cancel_->set_visible(!over);
  done_.set_visible(over);
}

void SkillActSheet::DrawTerms(const urnet::SidecarSkillTerms& terms) {
  const std::string digest = Digest(terms);
  if (std::exchange(shown_, digest) == digest) return;
  terms_.Clear();
  if (terms.pull) {
    const auto& pull = *terms.pull;
    AddRow(*terms_.AddGroup(), Shown(pull.repository),
           Shown(pull.branch) + " \u2192 " + Shown(pull.target));
    // what the repository will show, in the words the skill wrote
    terms_.AddNote(T_("bot_run_untrusted_text", "Untrusted text"));
    auto* text = terms_.AddGroup();
    text->AddBlock(*MakeParagraph(Shown(pull.title)));
    text->AddBlock(*MakeExact(pull.body));
    terms_.AddTitle(T_("skills_commits", "Commits"));
    auto* commits = terms_.AddGroup();
    AddRow(*commits, Shown(pull.base) + " \u2192 " + Shown(pull.head));
    for (const auto& commit : ValuesOf(pull.commits)) {
      AddRow(*commits, Shown(commit.text), Shown(commit.name));
    }
    const auto& files = ValuesOf(pull.files);
    if (!files.empty()) {
      terms_.AddTitle(T_("templates_new_files", "Files"));
      auto* card = terms_.AddGroup();
      for (const auto& file : files) AddRow(*card, Shown(file));
    }
  }
  if (terms.act == urnet::SidecarSkillActRaise) {
    auto* card = terms_.AddGroup();
    AddRow(*card, T_("skills_spent", "Spent this month"), {},
           MoneyText(terms.spent_nano_usd, Money::Exact));
    AddRow(*card, T_("skills_limit", "Monthly limit"),
           Format(T_("skills_before", "was {}"), MoneyText(terms.limit_nano_usd, Money::Exact)),
           MoneyText(terms.new_limit_nano_usd, Money::Exact));
  }
  if (terms.warning) {
    terms_.AddGroup()->AddBlock(*MakeParagraph(WarningWords(*terms.warning)));
  }
}

// ---- the import --------------------------------------------------------------------------------

SkillImportPage::SkillImportPage(Gtk::Widget& over, Column& into, const SeenToEnd& read,
                                 Acts acts)
    : over_(over),
      acts_(std::move(acts)),
      asks_({[this](int64_t version, const std::string& key, bool on) {
               acts_.act([version, key, on](const Controller& c) { c.accept(version, key, on); });
             },
             [this] { acts_.act([](const Controller& c) { c.refresh(); }); }}),
      foot_({[this] { acts_.act([](const Controller& c) { c.review(); }); },
             [this](int64_t version) {
               acts_.act([version](const Controller& c) { c.confirm(version); });
             }},
            &read) {
  for (Column* part : {&content_, &item_, &update_, &terms_}) {
    part->set_margin(0);
    part->SetUnder(0);
  }
  talkFailed_ =
      content_.AddNote(T_("connected_apps_unconfirmed", "Couldn’t confirm the change"));
  content_.AddBlock(item_);
  loading_ = MakeSkeletonRows(6);
  update_.AddCard(*loading_);
  update_.AddCard(message_);
  update_.AddBlock(asks_);
  update_.AddBlock(terms_);
  content_.AddBlock(update_);
  read_.OnRetry([this] { acts_.act([](const Controller& c) { c.refresh(); }); });
  into.AddBlock(read_);
  feet_.append(foot_);
  feet_.append(other_);
  feet_.set_visible(false);
}

void SkillImportPage::Enter(const std::string& name) {
  Leave();
  name_ = name;
  read_.Show(ReadView{});
}

void SkillImportPage::Leave() {
  name_.clear();
  shown_.reset();
  updating_ = left_ = false;
  itemShown_.clear();
  termsShown_.clear();
  fileShown_.clear();
  log_.reset();
  sheet_.reset();
  file_.reset();
  hasFoot_ = false;
  feet_.set_visible(false);
}

void SkillImportPage::SetVisible(bool visible) { read_.set_visible(visible); }

const urnet::SidecarSkillImport* SkillImportPage::item() const {
  return shown_ && shown_->import ? &*shown_->import : nullptr;
}

std::string SkillImportPage::title() const {
  if (updating_) return T_("update", "Update");
  return Shown(item() ? item()->name : name_);
}

void SkillImportPage::Back() {
  acts_.act([](const Controller& c) { c.closeAct(); });
}

void SkillImportPage::Ask(const std::string& act, const std::string& key) {
  acts_.act([act, key](const Controller& c) { c.ask(act, key); });
}

std::vector<Action> SkillImportPage::menu() {
  const auto* shown = item();
  if (!shown || updating_) return {};
  std::vector<Action> actions = {
      {T_("update", "Update"), [this] { Ask(urnet::SidecarSkillActUpdate); }},
      {T_("change", "Change"), [this] {
         if (item()) acts_.change(item()->name);
       }}};
  if (shown->can_stop) {
    actions.push_back({T_("bot_run_stop", "Stop"), [this] { Ask(urnet::SidecarSkillActStop); }});
  }
  actions.push_back(
      {T_("remove", "Remove"), [this] { Ask(urnet::SidecarSkillActRemove); }, true});
  return actions;
}

std::string SkillImportPage::menuKey() const {
  const auto* shown = item();
  return !shown || updating_ ? "" : shown->can_stop ? "stops" : "stands";
}

void SkillImportPage::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const std::string failed =
      T_("load_failed", "Couldn't load. Check your connection and try again.");
  read_.Show(ReadViewFor(snapshot, ReadWords{failed, failed}));
  updating_ = item() && snapshot->act == urnet::SidecarSkillActUpdate;
  talkFailed_->set_visible(item() && !updating_ && snapshot->talk_failed);
  item_.set_visible(item() && !updating_);
  update_.set_visible(updating_);
  if (item() && !updating_) DrawItem();
  if (updating_) {
    DrawUpdate();
  } else {
    termsShown_.clear();
  }
  DrawSheets();
  DrawFoot();
  if (!snapshot) return;
  // the call was answered by an agent that stands: its session opens, and it is said once
  if (!snapshot->talk_agent_id.empty()) {
    acts_.act([](const Controller& c) { c.closeTalk(); });
    acts_.talk(snapshot->talk_agent_id);
    return;
  }
  if (snapshot->is_removed && !std::exchange(left_, true)) acts_.removed();
}

void SkillImportPage::DrawItem() {
  const auto& shown = *item();
  const std::string digest = Digest(shown) + (shown_->reach ? Digest(*shown_->reach) : "");
  if (std::exchange(itemShown_, digest) == digest) return;
  item_.Clear();
  if (shown.warning) {
    item_.AddCard(*MakeAttention(
        {T_("skills_withdrawn", "Removed from Featured skills"),
         WarningWords(*shown.warning),
         {},
         {{T_("update", "Update"), [this] { Ask(urnet::SidecarSkillActUpdate); }},
          {T_("skills_keep", "Keep"), [this] { Ask(urnet::SidecarSkillActKeep); }}}}));
  }
  auto* state = item_.AddGroup();
  AddRow(*state, PhaseWords(shown.phase),
         JoinFacts({Shown(shown.setup_step),
                    shown.has_update ? T_("skills_update_available", "Update available") : ""}));
  if (!shown.log.empty()) {
    auto* log = AddRow(*state, T_("skills_log", "Setup log"));
    log->SetGo();
    log->OnPress([this, text = shown.log] {
      log_ = std::make_unique<LiveSheet>(over_, T_("skills_log", "Setup log"), [] {});
      log_->column().append(*MakeCode(text));
      log_->present();
    });
  }

  // what it spent of this month's limit, and what an hour costs
  item_.AddTitle(T_("programs_budget", "Budget"));
  auto* month = item_.AddGroup();
  const std::string spent = MoneyText(shown.spent_nano_usd, Money::Exact);
  AddRow(*month, T_("skills_spent", "Spent this month"), {},
         shown.limit_nano_usd == 0
             ? spent
             : Format(T_("program_status_progress_count", "{0} of {1}"), spent,
                      MoneyText(shown.limit_nano_usd, Money::Exact)));
  if (shown.can_raise) {
    auto* raise = AddRow(*month, T_("skills_raise", "Raise this month’s limit"));
    raise->SetGo();
    raise->OnPress([this] { Ask(urnet::SidecarSkillActRaise); });
  }
  if (shown.price_per_hour_nano_usd != 0) {
    AddRow(*month, PerHourText(shown.price_per_hour_nano_usd),
           T_("skills_hour", "Per hour while running. Nothing while stopped."));
  }
  AddFacts(item_, T_("skills_commands", "Commands"), ValuesOf(shown.commands));

  const auto& branches = ValuesOf(shown.branches);
  if (!branches.empty()) {
    item_.AddTitle(T_("skills_branches", "Branches"));
    auto* card = item_.AddGroup();
    for (const auto& branch : branches) {
      static const urnet::SidecarSkillPull kNone;
      const auto& pull = branch.pull ? *branch.pull : kNone;
      AddRow(*card, Shown(branch.branch), JoinFacts({Shown(pull.repository), Shown(pull.title)}))
          ->SetAction({T_("skills_pull", "Open pull request"), [this, key = branch.key] {
                         Ask(urnet::SidecarSkillActPull, key);
                       }});
    }
  }
  if (shown.values) {
    const auto& values = *shown.values;
    auto* source = item_.AddGroup();
    AddRow(*source, Shown(values.source), JoinFacts({Shown(values.ref), Shown(values.commit)}));
    AddRow(*source, T_("bot_run_models_title", "Model"), Shown(values.harness),
           Shown(values.model));
    AddReachRow(*source, values);
    AddLicences(item_, ValuesOf(values.licences));
  }
  const auto& usage = ValuesOf(shown.usage);
  if (!usage.empty()) {
    item_.AddTitle(T_("skills_sent", "Sent this month"));
    auto* card = item_.AddGroup();
    for (const auto& use : usage) {
      AddRow(*card, Shown(use.host), {},
             use.denied ? std::string(T_("skills_held_back", "Held back"))
                        : StoredSize(use.byte_count));
    }
  }
  if (shown_->reach) AddReach(item_, *shown_->reach);
}

// ---- its update --------------------------------------------------------------------------------

// What it asks by itself first, then what can run by itself, then the rest.
void SkillImportPage::DrawUpdate() {
  const auto* update = shown_->terms && shown_->terms->update ? &*shown_->terms->update : nullptr;
  const bool over = shown_->result.has_value();
  const std::string problem =
      shown_->review && !update
          ? ReviewProblemWords(shown_->review->problem, shown_->review->problem_device_name)
          : std::string();
  loading_->set_visible(!over && !update && problem.empty());
  if (over) {
    message_.Show(shown_->result->is_pending
                      ? T_("bot_run_approval_elsewhere",
                           "Decide on another of your devices, with a presence key, or with ur "
                           "approve. The run waits until then.")
                      : T_("skills_updated", "It runs the new version."));
  } else if (!problem.empty()) {
    message_.Show(problem, Action{T_("retry", "Retry"), [this] {
                    acts_.act([](const Controller& c) { c.review(); });
                  }});
  } else {
    message_.Show("");
  }
  asks_.Show(!over && update && shown_->review ? &*shown_->review : nullptr);
  terms_.set_visible(!over && update);
  if (over || !update) return;

  const std::string digest = Digest(*update);
  if (std::exchange(termsShown_, digest) == digest) return;
  terms_.Clear();
  AddLicences(terms_, ValuesOf(update->licences));
  const auto& on = ValuesOf(update->items_on);
  const auto& off = ValuesOf(update->items_off);
  const auto& changes = ValuesOf(update->changes);
  if (!changes.empty() || !on.empty() || !off.empty()) {
    terms_.AddTitle(T_("templates_changed", "What the update changes"));
    auto* card = terms_.AddGroup();
    for (const auto& change : changes) {
      AddRow(*card, FieldWords(change.key),
             change.before.empty() ? std::string()
                                   : Format(T_("skills_before", "was {}"),
                                            InSentence(ChangeText(change.key, change.before))),
             ChangeText(change.key, change.after));
    }
    if (!on.empty()) AddRow(*card, T_("skills_items_on", "Turned on"), NamesText(on));
    if (!off.empty()) AddRow(*card, T_("skills_items_off", "Turned off"), NamesText(off));
  }
  if (update->after) {
    terms_.AddTitle(T_("programs_how", "How it runs"));
    AddValueRows(*terms_.AddGroup(), *update->after);
    terms_.AddTitle(T_("programs_budget", "Budget"));
    AddOfferRows(*terms_.AddGroup(), *update->after);
    AddFacts(terms_, T_("skills_setup", "Setup download sites"),
             ValuesOf(update->after->setup_sites));
    std::set<std::string> said;
    for (const auto& notice : ValuesOf(update->after->notices)) {
      if (said.insert(notice).second) terms_.AddNote(Shown(notice));
    }
  }
  DrawFiles(*update);
  AddCommits(terms_, ValuesOf(update->commits));
}

void SkillImportPage::DrawFiles(const urnet::SidecarSkillUpdate& update) {
  for (const auto& group : ValuesOf(update.files)) {
    terms_.AddTitle(ItemKindWords(group.area));
    auto* card = terms_.AddGroup();
    for (const auto& file : ValuesOf(group.files)) {
      const size_t slash = file.key.rfind('/');
      const bool nested = slash != std::string::npos;
      auto* row = AddRow(*card, Shown(nested ? file.key.substr(slash + 1) : file.key),
                         nested ? Shown(file.key) : std::string());
      row->SetGo(file.is_new       ? T_("programs_diff_added", "Added")
                 : file.is_removed ? T_("programs_diff_removed", "Removed")
                                   : "");
      row->OnPress([this, key = file.key] {
        const int64_t version = shown_ && shown_->review ? shown_->review->version : 0;
        acts_.act([version, key](const Controller& c) { c.openFile(version, key); });
      });
    }
  }
}

// ---- over it -----------------------------------------------------------------------------------

void SkillImportPage::DrawSheets() {
  const std::string act = item() && !updating_ ? shown_->act : std::string();
  if (act.empty()) {
    if (sheet_ && sheet_->get_visible()) sheet_->Finish();
  } else {
    if (!sheet_ || !sheet_->get_visible() || sheet_->act() != act) {
      SkillActSheet::Acts acts;
      acts.limit = [this](const std::string& usd) {
        acts_.act([usd](const Controller& c) { c.setLimit(usd); });
      };
      acts.review = [this] { acts_.act([](const Controller& c) { c.review(); }); };
      acts.accept = [this](int64_t version, const std::string& key, bool on) {
        acts_.act([version, key, on](const Controller& c) { c.accept(version, key, on); });
      };
      acts.confirm = [this](int64_t version) {
        acts_.act([version](const Controller& c) { c.confirm(version); });
      };
      acts.done = [this] { Back(); };
      sheet_ = std::make_unique<SkillActSheet>(over_, act, std::move(acts), [this] { Back(); });
      sheet_->Show(*shown_);
      sheet_->present();
    } else {
      sheet_->Show(*shown_);
    }
  }

  if (!shown_ || !shown_->file || !shown_->file->file) {
    fileShown_.clear();
    if (file_ && file_->get_visible()) file_->Finish();
    return;
  }
  const auto& file = *shown_->file;
  const std::string digest = Digest(file);
  if (std::exchange(fileShown_, digest) == digest) return;
  if (!file_ || !file_->get_visible()) {
    file_ = std::make_unique<DiffSheet>(over_, file.file->key, [this] {
      acts_.act([](const Controller& c) { c.closeFile(); });
    });
    file_->present();
  }
  if (file.loading) {
    file_->ShowLoading();
  } else if (file.failed) {
    file_->ShowNote(T_("load_failed", "Couldn't load. Check your connection and try again."));
  } else if (file.binary) {
    file_->ShowNote(T_("skills_binary", "Binary file"));
  } else {
    file_->ShowLines(file.added_count, file.removed_count, ValuesOf(file.lines));
  }
}

std::string SkillImportPage::request() const {
  const bool offered =
      updating_ && !shown_->result && shown_->terms && shown_->terms->update;
  return offered ? termsShown_ : std::string();
}

void SkillImportPage::DrawFoot() {
  const auto* shown = item();
  std::vector<FootButton> buttons;
  bool reviews = false;
  if (updating_) {
    if (shown_->result) {
      buttons.push_back({ButtonKind::Primary, {T_("done", "Done"), [this] { Back(); }}});
    } else {
      reviews = shown_->terms && shown_->terms->update;
    }
  } else if (shown && shown->can_talk) {
    buttons.push_back({ButtonKind::Primary,
                       {T_("skills_talk", "Talk"),
                        [this] { acts_.act([](const Controller& c) { c.talk(); }); }},
                       shown_->talking});
  } else if (shown && shown->can_retry) {
    buttons.push_back({ButtonKind::Primary, {T_("retry", "Retry"), [this] {
                                               Ask(urnet::SidecarSkillActRetry);
                                             }}});
  }
  other_.Show(buttons);
  other_.set_visible(!buttons.empty());
  foot_.set_visible(foot_.Show(reviews && shown_->review ? &*shown_->review : nullptr,
                               T_("update", "Update")));
  hasFoot_ = foot_.get_visible() || !buttons.empty();
  feet_.set_visible(hasFoot_);
}

}  // namespace urnw::sidecar::bot
