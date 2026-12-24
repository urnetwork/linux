// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/AgentSettingsScreen.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/RunSheets.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarAgentSettingsViewController;

// the deadlines to choose from, in minutes; the one in force is always among them
const std::vector<int64_t> kDefaultMinutes = {15, 30, 60, 120, 240, 480};
const std::vector<int64_t> kLongestMinutes = {60, 120, 240, 480, 1440};
constexpr int64_t kMinuteMillis = 60'000;
constexpr const char* kMoreKey = " more";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// 0 is Sunday, in the words of the machine's own locale.
std::string DayName(int64_t day) {
  GDateTime* date = g_date_time_new_utc(2023, 1, static_cast<int>(1 + day % 7), 12, 0, 0);
  gchar* name = date ? g_date_time_format(date, "%A") : nullptr;
  const std::string words = name ? name : "";
  g_free(name);
  if (date) g_date_time_unref(date);
  return words;
}

std::string TimeOf(int64_t hour, int64_t minute) {
  char time[16];
  std::snprintf(time, sizeof time, "%02d:%02d", static_cast<int>(hour), static_cast<int>(minute));
  return InOwnDigits(time);
}

std::string ApprovalWords(const urnet::SidecarAgentApprovalRow& row) {
  return JoinFacts({"→ " + Shown(row.target),
                    row.practice == "merge" ? T_("agent_prefs_merge", "Merge")
                                            : T_("agent_prefs_pull",
                                                 "Pull "
                                                 "request"),
                    Shown(row.destination)});
}

std::string FolderWords(const urnet::SidecarAgentFolderRow& row) {
  std::string state;
  if (row.state == urnet::SidecarAgentFolderReady) {
    state = Format(T_("agent_prefs_index_totals", "Files {0} · Repositories {1}"),
                   CountText(row.file_count), CountText(row.repository_count));
  } else if (row.state == urnet::SidecarAgentFolderIndexing) {
    state = T_("agent_prefs_indexing", "Indexing folder…");
  } else {
    state = T_("agent_prefs_index_unavailable",
               "Repository and file counts and indexing progress are unavailable on this device.");
  }
  std::string warning;
  if (row.warning == urnet::SidecarAgentFolderPeriodic) {
    warning = T_("agent_prefs_index_periodic", "This folder is rescanned periodically.");
  } else if (row.warning == urnet::SidecarAgentFolderCache) {
    warning = T_("agent_prefs_index_cache", "The folder cache is unavailable.");
  }
  return JoinFacts({state, warning});
}

std::string ErrorWords(const std::string& error) {
  if (error.empty()) return {};
  if (error == urnet::SidecarAgentErrorChanged)
    return T_("agent_prefs_moved",
              "This was changed on another device. "
              "Here is what it is now.");
  if (error == urnet::SidecarAgentErrorFolder)
    return T_("agent_prefs_no_folders",
              "No other folders can be verified for "
              "this account.");
  return T_("models_change_failed", "The change wasn’t saved. Try again.");
}

ReadWords UnreadWords() {
  const std::string unread = T_("agent_prefs_unavailable",
                                "These settings couldn’t be verified. Reload them before making "
                                "changes.");
  return {unread, unread, unread};
}

ReadView ViewOf(const std::optional<urnet::SidecarReadState>& read) {
  return read ? ReadViewOf(*read, UnreadWords(), UnavailableLine({}), LockedLine())
              : UnavailableView(UnreadWords());
}

}  // namespace

AgentSettingsScreen::AgentSettingsScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("bot_agents_title", "Agents"), std::move(link)) {
  column().AddCard(notice_);
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  MakeDefaults();
  MakeLeftOpen();
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openAgentSettingsViewController(api);
  });
}

void AgentSettingsScreen::MakeDefaults() {
  defaults_.SetUnder(0);
  Group* first = defaults_.AddGroup();
  instructions_ = Gtk::make_managed<Row>(T_("agent_prefs_instructions", "Instructions"));
  instructions_->SetGo();
  instructions_->OnPress([this] { context().open(InstructionsRoute()); });
  first->Add(*instructions_);
  auto* git = Gtk::make_managed<Row>(T_("git_title", "Git and sign-ins"));
  git->SetNote(T_("git_row", "SSH keys, hosts and repositories"));
  git->SetGo();
  git->OnPress([this] { context().open(GitRoute()); });
  first->Add(*git);

  defaults_.AddTitle(T_("agent_prefs_hedge", "Hedge slow first tokens"));
  hedge_ = Gtk::make_managed<Choice>(
      T_("agent_prefs_hedge", "Hedge slow first tokens"),
      std::vector<Option>{{urnet::SidecarAgentHedgeAuto, T_("auto", "Auto")},
                          {urnet::SidecarAgentHedgeOn, T_("on", "On")},
                          {urnet::SidecarAgentHedgeOff, T_("off", "Off")}},
      [this](const std::string& hedge) {
        Act([hedge](const Controller& c) { c.setHedge(hedge); });
        // On is asked first: until it is confirmed, what is in force stays chosen
        hedge_->Set(shown_.hedge);
      });
  defaults_.AddBlock(*hedge_);
  hedgeUpdate_ = defaults_.AddNote(T_("agent_prefs_update", "Update the app to change this."));
  defaults_.AddNote(T_("agent_prefs_hedge_help",
                       "When a model’s first words are slow, the call is also sent to another "
                       "copy of the model, and the first to answer is kept. You pay for both. "
                       "Auto does this only while you’re watching the run."));

  defaults_.AddTitle(T_("agent_prefs_busy", "When a harness session is busy"));
  busy_ = Gtk::make_managed<Choice>(
      T_("agent_prefs_busy", "When a harness session is busy"),
      std::vector<Option>{
          {urnet::SidecarAgentWhenBusyAuto, T_("auto", "Auto")},
          {urnet::SidecarAgentWhenBusyNewSession, T_("bot_run_new_session", "New session")},
          {urnet::SidecarAgentWhenBusyQueue, T_("bot_run_queue", "Queue")}},
      [this](const std::string& what) {
        Act([what](const Controller& c) { c.setWhenBusy(what); });
      });
  defaults_.AddBlock(*busy_);
  busyUpdate_ = defaults_.AddNote(T_("agent_prefs_update", "Update the app to change this."));
  defaults_.AddNote(T_("agent_prefs_busy_help",
                       "Auto starts a new session only for separate work in another folder, or "
                       "work that only reads, and queues everything else. At most 2 extra "
                       "sessions run on a device."));

  standard_ = Gtk::make_managed<Row>(T_("bot_deadline_default", "Default deadline"));
  standard_->OnPress([this] { ChooseMinutes(false); });
  deadlines_.Add(*standard_);
  longest_ =
      Gtk::make_managed<Row>(T_("bot_deadline_maximum", "Longest deadline an agent may propose"));
  longest_->ShowWhole();
  longest_->OnPress([this] { ChooseMinutes(true); });
  deadlines_.Add(*longest_);
  tell_ = Gtk::make_managed<Row>(T_("bot_deadline_notify", "Tell me when the first pass is ready"));
  tell_->ShowWhole();
  deadlines_.Add(*tell_);
  defaults_.AddCard(deadlines_);
  deadlineHelp_ = defaults_.AddNote(T_("agent_prefs_deadline_help",
                                       "A run with no deadline of its own takes this one. An "
                                       "agent may propose a shorter one from its estimate."));
  column().AddBlock(defaults_);
}

void AgentSettingsScreen::MakeLeftOpen() {
  column().AddBlock(digestRead_);
  digestRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  digestOn_ = Gtk::make_managed<Row>(T_("agent_prefs_digest", "Weekly digest of what’s left open"));
  digestOn_->ShowWhole();
  digestOn_->SetNote(
      T_("agent_prefs_digest_help", "Only changes since the last digest are included."));
  digestOn_->SetNoteLines(-1);
  digest_.Add(*digestOn_);
  day_ = Gtk::make_managed<Row>(T_("agent_prefs_digest_day", "Day"));
  day_->OnPress([this] { ChooseDay(); });
  digest_.Add(*day_);
  time_ = Gtk::make_managed<Row>(T_("agent_prefs_digest_time", "Time"));
  time_->OnPress([this] { ChooseTime(); });
  digest_.Add(*time_);
  column().AddCard(digest_);

  column().AddTitle(T_("agent_prefs_folders", "Folders"));
  column().AddBlock(foldersRead_);
  foldersRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddCard(folders_);
  auto* add = Gtk::make_managed<Row>(T_("agent_prefs_add", "Add folder"));
  add->OnPress([this] { AddFolder(); });
  add_.Add(*add);
  column().AddCard(add_);
  column().AddNote(T_("agent_prefs_folders_help",
                      "Your files in these folders are indexed by name, so you can find them, "
                      "and their repositories are checked for work that isn’t merged. Nothing "
                      "outside them is read."));
  standingTitle_ = column().AddTitle(T_("agent_prefs_standing", "Finish without asking"));
  column().AddCard(approvals_);
}

void AgentSettingsScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? *snapshot : Snapshot{};
  const ReadView view = ReadViewFor(snapshot, UnreadWords());
  read_.Show(view);
  const bool content = view.body == ReadBody::Content;
  const std::string error = snapshot ? ErrorWords(snapshot->error_id) : std::string();
  if (!error.empty()) {
    notice_.Show(error, Action{T_("got_it", "Got it"),
                               [this] { Act([](const Controller& c) { c.clearError(); }); }});
  } else if (snapshot && !snapshot->undo_setting.empty()) {
    notice_.Show(
        T_("agent_prefs_saved", "Change saved"),
        Action{T_("burner_undo", "Undo"), [this] { Act([](const Controller& c) { c.undo(); }); }});
  } else {
    notice_.Show("");
  }
  defaults_.set_visible(content);
  if (content) DrawDefaults(*snapshot);
  // one reading for the page: what can't be read at all is said once, over the rest
  const bool reads = snapshot && view.body != ReadBody::Loading;
  DrawDigest(reads ? snapshot : nullptr);
  DrawFolders(reads ? snapshot : nullptr);
  DrawApprovals(reads ? snapshot : nullptr);
  DrawReview(snapshot && snapshot->review ? &*snapshot->review : nullptr);
  if (!content) choosing_.reset();
}

void AgentSettingsScreen::DrawDefaults(const Snapshot& snapshot) {
  instructions_->SetNote(snapshot.instructions_byte_count == 0 ? std::string(T_("none", "None"))
                         : snapshot.instructions_changed_millis <= 0
                             ? std::string()
                             : JoinFacts({T_("agent_prefs_changed", "Last changed"),
                                          AgoText(snapshot.instructions_changed_millis)}));
  hedge_->set_visible(!snapshot.hedge.empty());
  hedgeUpdate_->set_visible(snapshot.hedge.empty());
  hedge_->Set(snapshot.hedge);
  hedge_->set_sensitive(snapshot.can_change);
  busy_->set_visible(!snapshot.when_busy.empty());
  busyUpdate_->set_visible(snapshot.when_busy.empty());
  busy_->Set(snapshot.when_busy);
  busy_->set_sensitive(snapshot.can_change);
  const bool deadlines = snapshot.default_minutes != 0;
  deadlines_.set_visible(deadlines);
  deadlineHelp_->set_visible(deadlines);
  if (!deadlines) return;
  standard_->SetGo(WaitText(snapshot.default_minutes * kMinuteMillis));
  longest_->SetGo(WaitText(snapshot.proposal_cap_minutes * kMinuteMillis));
  tell_->SetSwitch(snapshot.notify_first_pass, [this](bool on) {
    Act([on](const Controller& c) { c.setNotifyFirstPass(on); });
  });
  for (Row* row : {standard_, longest_, tell_}) row->set_sensitive(snapshot.can_change);
}

void AgentSettingsScreen::DrawDigest(const Snapshot* snapshot) {
  const ReadView view = ViewOf(snapshot ? snapshot->digest_read : std::nullopt);
  const bool content = snapshot && view.body == ReadBody::Content;
  digestRead_.set_visible(snapshot && !content);
  if (snapshot && !content) digestRead_.Show(view);
  digest_.set_visible(content);
  if (!content) return;
  const int64_t day = snapshot->digest_day;
  const int64_t hour = snapshot->digest_hour;
  const int64_t minute = snapshot->digest_minute;
  digestOn_->SetSwitch(snapshot->digest_on, [this, day, hour, minute](bool on) {
    Act([=](const Controller& c) { c.setDigest(on, day, hour, minute); });
  });
  day_->set_visible(snapshot->digest_on);
  time_->set_visible(snapshot->digest_on);
  day_->SetGo(DayName(day));
  time_->SetGo(TimeOf(hour, minute));
}

void AgentSettingsScreen::DrawFolders(const Snapshot* snapshot) {
  const ReadView view = ViewOf(snapshot ? snapshot->folders_read : std::nullopt);
  const bool content = snapshot && view.body == ReadBody::Content;
  foldersRead_.set_visible(snapshot && !content);
  if (snapshot && !content) foldersRead_.Show(view);
  add_.set_visible(content);
  static const std::vector<urnet::SidecarAgentFolderRow> none;
  const auto& folders = content ? ValuesOf(snapshot->folders) : none;
  std::vector<std::string> keys;
  for (const auto& folder : folders) keys.push_back(folder.path);
  if (content && snapshot->more_folders) keys.push_back(kMoreKey);
  folders_.Show(keys, [&](Row& row, size_t index) {
    if (index == folders.size()) {
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      row.OnPress([this] { Act([](const Controller& c) { c.loadMoreFolders(); }); });
      return;
    }
    const auto& folder = folders[index];
    row.SetExact(Shown(folder.path));
    row.SetNote(FolderWords(folder));
    row.SetNoteLines(-1);
    row.SetAction({T_("remove", "Remove"), [this, path = folder.path] {
                     Act([path](const Controller& c) { c.askRemoveFolder(path); });
                   }});
  });
}

// How a repository's work finishes. The standing approval is taken back here, and given in
// a Finish (T36).
void AgentSettingsScreen::DrawApprovals(const Snapshot* snapshot) {
  static const std::vector<urnet::SidecarAgentApprovalRow> none;
  const auto& approvals = snapshot ? ValuesOf(snapshot->approvals) : none;
  std::vector<std::string> keys;
  for (const auto& approval : approvals) keys.push_back(approval.key);
  if (!approvals.empty() && snapshot->more_approvals) keys.push_back(kMoreKey);
  standingTitle_->set_visible(!approvals.empty());
  approvals_.Show(keys, [&](Row& row, size_t index) {
    if (index == approvals.size()) {
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      row.OnPress([this] { Act([](const Controller& c) { c.loadMoreApprovals(); }); });
      return;
    }
    const auto& approval = approvals[index];
    row.ShowWhole();
    row.SetTitle(Shown(approval.repository));
    row.SetNote(ApprovalWords(approval));
    row.SetNoteLines(-1);
    if (approval.standing) {
      row.SetAction({T_("agent_prefs_revoke", "Revoke"), [this, key = approval.key] {
                       Act([key](const Controller& c) { c.askRevoke(key); });
                     }});
    } else {
      row.SetValue(T_("off", "Off"));
    }
  });
}

void AgentSettingsScreen::DrawReview(const urnet::SidecarAgentSettingsReview* review) {
  if (!review) {
    review_.clear();
    question_.reset();
    return;
  }
  if (review->revision == review_) return;
  review_ = review->revision;
  Glib::ustring title;
  Glib::ustring button;
  bool danger = true;
  const auto* approval = review->approval ? &*review->approval : nullptr;
  if (review->kind == urnet::SidecarAgentReviewHedge) {
    title = T_("agent_prefs_hedge", "Hedge slow first tokens");
    button = T_("on", "On");
    danger = false;
  } else if (review->kind == urnet::SidecarAgentReviewRevoke) {
    title = T_("agent_prefs_standing", "Finish without asking");
    button = T_("agent_prefs_revoke", "Revoke");
  } else {
    title = T_("remove", "Remove");
    button = T_("remove", "Remove");
  }
  question_ = std::make_unique<LiveSheet>(
      *this, title, [this] { Act([](const Controller& c) { c.cancelReview(); }); });
  if (review->kind == urnet::SidecarAgentReviewHedge) {
    question_->column().append(*MakeWords(T_("agent_prefs_hedge_help",
                                             "When a model’s first words are slow, the call is "
                                             "also sent to another copy of the model, and the "
                                             "first to answer is kept. You pay for both. Auto "
                                             "does this only while you’re watching the run.")));
  } else if (approval) {
    question_->column().append(*MakeWords(Shown(approval->repository)));
    question_->column().append(*MakeWords(ApprovalWords(*approval)));
  } else {
    question_->column().append(*MakeExact(Shown(review->path)));
  }
  auto* foot = Gtk::make_managed<Foot>();
  foot->Show({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { question_->close(); }}},
              {ButtonKind::Primary,
               {button,
                [this, revision = review_] {
                  Act([revision](const Controller& c) { c.confirm(revision); });
                },
                danger}}});
  question_->SetFoot(*foot);
  question_->present();
}

void AgentSettingsScreen::ChooseMinutes(bool longest) {
  const int64_t chosen = longest ? shown_.proposal_cap_minutes : shown_.default_minutes;
  std::vector<int64_t> choices = longest ? kLongestMinutes : kDefaultMinutes;
  if (std::find(choices.begin(), choices.end(), chosen) == choices.end()) choices.push_back(chosen);
  std::sort(choices.begin(), choices.end());
  choosing_ = std::make_unique<Sheet>(
      *this, longest ? T_("bot_deadline_maximum", "Longest deadline an agent may propose")
                     : T_("bot_deadline_default",
                          "Default "
                          "deadline"));
  auto* rows = Gtk::make_managed<Group>();
  for (const int64_t minutes : choices) {
    auto* row = Gtk::make_managed<Row>(WaitText(minutes * kMinuteMillis));
    row->SetChoice(minutes == chosen);
    row->OnPress([this, longest, minutes, chosen] {
      if (minutes != chosen) {
        Act([longest, minutes](const Controller& c) {
          if (longest) {
            c.setProposalCapMinutes(minutes);
          } else {
            c.setDefaultMinutes(minutes);
          }
        });
      }
      choosing_->close();
    });
    rows->Add(*row);
  }
  choosing_->column().append(*rows);
  choosing_->present();
}

void AgentSettingsScreen::ChooseDay() {
  choosing_ = std::make_unique<Sheet>(*this, T_("agent_prefs_day", "Choose a day"));
  auto* rows = Gtk::make_managed<Group>();
  for (int64_t day = 0; day < 7; ++day) {
    auto* row = Gtk::make_managed<Row>(DayName(day));
    row->SetChoice(day == shown_.digest_day);
    row->OnPress([this, day] {
      if (day != shown_.digest_day) {
        Act([day, on = shown_.digest_on, hour = shown_.digest_hour, minute = shown_.digest_minute](
                const Controller& c) { c.setDigest(on, day, hour, minute); });
      }
      choosing_->close();
    });
    rows->Add(*row);
  }
  choosing_->column().append(*rows);
  choosing_->present();
}

void AgentSettingsScreen::ChooseTime() {
  choosing_ = std::make_unique<Sheet>(*this, T_("agent_prefs_digest_time", "Time"));
  auto* time = Gtk::make_managed<TimeOfDay>(T_("agent_prefs_digest_time", "Time"));
  time->Set(static_cast<int>(shown_.digest_hour), static_cast<int>(shown_.digest_minute));
  choosing_->column().append(*time);
  choosing_->SetFoot(Action{
      T_("save", "Save"), [this, time] {
        Act([on = shown_.digest_on, day = shown_.digest_day, hour = time->hour(),
             minute = time->minute()](const Controller& c) { c.setDigest(on, day, hour, minute); });
        choosing_->close();
      }});
  choosing_->present();
}

// The folder that the person picks; whether it may be read is the controller's.
void AgentSettingsScreen::AddFolder() {
  auto* window = dynamic_cast<Gtk::Window*>(get_root());
  if (!window) return;
  auto dialog = Gtk::FileDialog::create();
  dialog->set_title(T_("agent_prefs_add", "Add folder"));
  dialog->select_folder(
      *window, [this, dialog, alive = alive()](const Glib::RefPtr<Gio::AsyncResult>& result) {
        std::string path;
        try {
          if (const auto folder = dialog->select_folder_finish(result)) path = folder->get_path();
        } catch (const Glib::Error&) {
          return;  // closed without one
        }
        if (alive.expired() || path.empty()) return;
        Act([path](const Controller& c) { c.addFolder(path); });
      });
}

}  // namespace urnw::sidecar::bot
