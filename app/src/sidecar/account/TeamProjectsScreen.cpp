// The repositories that the Team shows: whose they are, what this person may do
// there, and the sheet that asks for access. Whoever a repository belongs to answers. Names,
// descriptions and people's own words come from others. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/RepoAccessWords.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/storage/RepositoryFolders.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamProjectsViewController;
using Snapshot = urnet::SidecarTeamProjectsSnapshot;
using Project = urnet::SidecarTeamProject;
using Asking = urnet::SidecarTeamProjectAsk;

// Somebody's own words on one line of a row.
std::string OneLine(const std::string& text) {
  constexpr size_t kMostLetters = 120;
  Glib::ustring line = Outside(text);
  for (const char* space : {"\r", "\n", "\t"}) {
    for (size_t at; (at = line.find(space)) != Glib::ustring::npos;) line.replace(at, 1, " ");
  }
  if (line.size() > kMostLetters) line = line.substr(0, kMostLetters - 1) + "…";
  return line;
}

std::string StateText(const Project& project) {
  const std::string& id = project.state_id;
  if (id == urnet::SidecarTeamProjectOwn) return T_("bot_file_yours", "Yours");
  if (id == urnet::SidecarTeamProjectWaiting) {
    const std::string asked =
        Format(T_("repo_access_waiting", "You asked. It can be answered until {}."),
               InSentence(DayAndTime(project.answer_until_millis)));
    const std::string answered = RepoAnsweredOn(project.answered_on_name);
    return answered.empty() ? asked : asked + "\n" + answered;
  }
  if (id == urnet::SidecarTeamProjectApproved)
    return T_("repo_access_approved", "Approved. It opens here in a moment.");
  if (id == urnet::SidecarTeamProjectAllowed)
    return JoinFacts({RepoAccessText(project.access_id),
                      project.until_millis == 0 ? "" : RepoAccessEnd(project.until_millis)});
  if (id == urnet::SidecarTeamProjectDenied)
    return T_("repo_access_denied", "Your request was denied.");
  if (id == urnet::SidecarTeamProjectExpired)
    return T_("repo_access_expired", "Nobody answered your request in time.");
  if (id == urnet::SidecarTeamProjectEnded) return T_("repo_access_ended", "Your access ended.");
  return project.closed ? std::string(T_("repo_access_closed", "Takes no requests")) : "";
}

class TeamProjectsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamProjectsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("git_repositories", "Repositories")), ask_(*this) {
    column().AddCard(notice_);
    column().AddNote(T_("repo_access_line",
                        "What your team shows. Ask for access, and whoever the repository "
                        "belongs to answers."));
    search_ = MakeSearch(T_("repo_access_search", "Search repositories"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setQuery(query); });
                         });
    column().AddBlock(*search_);
    column().AddBlock(read_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    noMatch_ = column().AddNote(T_("repo_access_no_match", "No repositories match."));
    column().AddCard(projects_);
    column().AddCard(more_);
    about_ = inner().AddNote("");
    facts_ = inner().AddNote("");
    inner().AddCard(inside_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamProjectsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    // not for this person, or not on this network any more
    if (now.read && (now.read->state == urnet::SidecarReadUnavailable ||
                     now.read->state == urnet::SidecarReadNotAllowed) &&
        !std::exchange(leaves_, true))
      Glib::signal_idle().connect_once(
          sigc::track_object([this] { context().back(); }, *this));
    notice_.Show(now.notice ? RepoAccessNotice(*now.notice) : "",
                 Action{T_("got_it", "Got it"), [this] {
                          Act([](const Controller& c) { c.dismissNotice(); });
                        }});
    const std::string empty =
        std::string(T_("repo_access_empty", "Nobody in your team shows a repository yet")) + "\n" +
        T_("repo_access_empty_line",
           "To show one of yours, open it in Storage and choose Show it to your team.");
    read_.Show(ReadViewFor(
        snapshot,
        ReadWords{empty,
                  T_("storage_repositories_failed", "Your repositories couldn’t be read.")}));
    const auto& projects = ValuesOf(now.projects);
    search_->set_visible(!now.query.empty() || (now.project_count > 0 &&
                                                now.size_id != urnet::SidecarSizeSmall));
    noMatch_->set_visible(!now.query.empty() && now.match_count == 0 && now.project_count > 0);
    ShowProjects(projects);
    more_.Show(now.more_projects ? std::vector<std::string>{"more"} : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("bot_run_show_more", "Show more"));
                 row.OnPress([this] { Act([](const Controller& c) { c.loadMore(); }); });
               });
    ShowOpen(projects);
    ShowAsk(now.ask ? &*now.ask : nullptr);
  }

  // The row whose page is open says so.
  void OnInner() override {
    if (const Snapshot* last = lastSnapshot()) ShowProjects(ValuesOf(last->projects));
  }

 private:
  void ShowProjects(const std::vector<Project>& projects) {
    std::vector<std::string> keys;
    for (const Project& project : projects) keys.push_back(project.key);
    projects_.Show(keys, [&](Row& row, size_t at) { DrawProject(row, projects[at]); });
  }

  // One repository's own page, which leads to its rules for folders.
  void ShowOpen(const std::vector<Project>& projects) {
    const Project* open = nullptr;
    for (const Project& project : projects) {
      if (!open_.empty() && project.key == open_ && project.can_open_folders) open = &project;
    }
    if (!open) {
      open_.clear();
      CloseInner();
      return;
    }
    const std::string about = OneLine(open->description);
    about_->set_text(about);
    about_->set_visible(!about.empty());
    facts_->set_text(JoinFacts(
        {open->person_name.empty() ? "" : PersonName(open->person_name), StateText(*open)}));
    inside_.Show({"folders"}, [this, open](Row& row, size_t) {
      row.SetTitle(T_("repo_folders_title", "Rules for folders"));
      row.SetGo();
      row.OnPress([this, key = open->key, name = open->name] {
        context().open(storage::FoldersRoute(key, name));
      });
    });
    OpenInner("repository " + open->key, OneLine(open->name), [this] {
      open_.clear();
      if (const Snapshot* last = lastSnapshot()) Draw(last);
    });
  }

  void DrawProject(Row& row, const Project& project) {
    row.ShowWhole();
    row.SetTitle(OneLine(project.name));
    row.SetNoteLines(-1);
    std::string note;
    for (const std::string& line :
         {OneLine(project.description),
          JoinFacts({project.person_name.empty() ? "" : PersonName(project.person_name),
                     project.state_id == urnet::SidecarTeamProjectWaiting ? ""
                                                                          : StateText(project)}),
          project.state_id == urnet::SidecarTeamProjectWaiting ? StateText(project) : ""}) {
      if (!line.empty()) note += (note.empty() ? "" : "\n") + line;
    }
    row.SetNote(note);
    row.SetSelected(openKey() == "repository " + project.key);
    if (project.can_open_folders) {
      row.OnPress([this, key = project.key] {
        open_ = key;
        if (const Snapshot* last = lastSnapshot()) Draw(last);
      });
    } else {
      row.OnPress({});
    }
    if (project.can_take_back || project.is_taking_back) {
      row.SetAction({T_("approvals_lasting_take_back", "Take back"),
                     [this, key = project.key] {
                       Act([key](const Controller& c) { c.takeBack(key); });
                     },
                     false, !project.is_taking_back});
    } else if (project.can_ask) {
      row.SetAction({T_("repo_access_ask", "Ask for access"), [this, key = project.key] {
                       ask_.Close();
                       Act([key](const Controller& c) { c.startAsk(key); });
                     }});
    } else if (project.can_open_folders) {
      row.SetGo();
    } else {
      row.SetValue({});
    }
    row.SetBusy(project.is_taking_back);
  }

  // ---- asking for one ----

  void ShowAsk(const Asking* ask) {
    if (!ask || !ask->project) {
      ask_.Close();
      askId_ = 0;
      return;
    }
    if (ask->id != askId_) ask_.Close();
    askId_ = ask->id;
    const int64_t id = ask->id;
    if (ask_.Open(Format(T_("repo_access_ask_title", "Ask for access to {}"),
                         InSentence(OneLine(ask->project->name))),
                  [this] { Act([](const Controller& c) { c.closeAsk(); }); }))
      MakeAsk(*ask);
    const bool sends = ask->state_id == urnet::SidecarTeamStepSending;
    form_->set_sensitive(!sends);
    const auto& accesses = ValuesOf(ask->access_ids);
    access_->Show(accesses, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetTitle(RepoAccessText(accesses[at]));
      // one that stands alone is no choice
      if (accesses.size() < 2) {
        row.SetValue({});
        return;
      }
      row.SetChoice(accesses[at] == ask->access_id);
      row.OnPress([this, id, access = accesses[at]] {
        Act([id, access](const Controller& c) { c.setAskAccess(id, access); });
      });
    });
    const auto& hours = ValuesOf(ask->hour_choices);
    std::vector<std::string> keys;
    for (const int64_t each : hours) keys.push_back(std::to_string(each));
    hours_->Show(keys, [&](Row& row, size_t at) {
      row.SetTitle(RepoAccessHours(hours[at]));
      row.SetChoice(hours[at] == ask->hours);
      row.OnPress([this, id, each = hours[at]] {
        Act([id, each](const Controller& c) { c.setAskHours(id, each); });
      });
    });
    reason_->Set(ask->reason);
    tooLong_->Show(ask->reason_too_long ? T_("repo_access_reason_long", "This is too long.") : "");
    const std::string replaces =
        !ask->replaces ? std::string()
        : ask->replaces_until_millis == 0
            ? std::string(T_("repo_access_replaces_yours_open",
                             "You have access with no end. If they approve, the new access "
                             "replaces it and does have an end."))
            : Format(T_("repo_access_replaces_yours",
                        "You have access until {}. If they approve, the new access replaces it."),
                     InSentence(DayAndTime(ask->replaces_until_millis)));
    replaces_->set_text(replaces);
    replaces_->set_visible(!replaces.empty());
    const std::string why = ask->state_id == urnet::SidecarTeamStepFailed
                                ? RepoAccessError(ask->error_id, ask->project->answered_on_name)
                                : std::string();
    if (!why.empty() && why != why_->get_text().raw()) Announce(ask_.sheet(), why);
    why_->Show(why);
    ask_.ShowAct(ask->can_send, sends,
                 [this, id] { Act([id](const Controller& c) { c.sendAsk(id); }); },
                 // what they would lose is seen before it is asked for
                 replaces);
  }

  void MakeAsk(const Asking& ask) {
    const int64_t id = ask.id;
    form_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    if (const std::string answered = RepoAnsweredOn(ask.project->answered_on_name);
        !answered.empty())
      form_->append(*MakeParagraph(answered));
    form_->append(*MakeSectionTitle(T_("approval_field_access", "Access")));
    access_ = Gtk::make_managed<KeyedGroup>();
    form_->append(*access_);
    form_->append(*MakeSectionTitle(T_("repo_access_how_long", "For how long")));
    hours_ = Gtk::make_managed<KeyedGroup>();
    form_->append(*hours_);
    form_->append(
        *MakeNote(T_("repo_access_shorter", "They can give you less time, never more.")));
    const Glib::ustring reason = T_("repo_access_reason", "Why you need it (they read this)");
    form_->append(*MakeSectionTitle(reason));
    reason_ = Gtk::make_managed<bot::AnswerField>(reason, [this, id](const std::string& text) {
      Act([id, text](const Controller& c) { c.setAskReason(id, text); });
    });
    form_->append(*reason_);
    tooLong_ = Gtk::make_managed<Why>();
    form_->append(*tooLong_);
    replaces_ = bot::MakeWords({}, "ur-sc-warned");
    form_->append(*replaces_);
    ask_.column().append(*form_);
    why_ = Gtk::make_managed<Why>();
    ask_.column().append(*why_);
    ask_.SetAct(T_("send", "Send"), false);
  }

  bool leaves_ = false;
  std::string open_;  // the repository whose page is open
  Gtk::Label* about_ = nullptr;
  Gtk::Label* facts_ = nullptr;
  KeyedGroup inside_;
  MessageCard notice_;
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead read_;
  Gtk::Label* noMatch_ = nullptr;
  KeyedGroup projects_;
  KeyedGroup more_;
  // the sheet that asks
  StepSheet ask_;
  int64_t askId_ = 0;
  Gtk::Box* form_ = nullptr;
  KeyedGroup* access_ = nullptr;
  KeyedGroup* hours_ = nullptr;
  bot::AnswerField* reason_ = nullptr;
  Why* tooLong_ = nullptr;
  Gtk::Label* replaces_ = nullptr;
  Why* why_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kSampleUntil = 1'798'300'000'000;

Project SampleProject(const std::string& name, const char* state) {
  Project project;
  project.key = "019b5a10-0000-0000-0000-" + name;
  project.name = name;
  project.description = "What we ship, and how it is built";
  project.member_id = "sam";
  project.person_name = "sam@example.com";
  project.answered_on_name = "office-desktop";
  project.state_id = state;
  return project;
}

// One of each state, and then as many as asked for.
Snapshot SampleProjects(size_t count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>(count == 0 ? "empty" : "content");
  std::vector<Project> all;
  for (const char* state :
       {urnet::SidecarTeamProjectNone, urnet::SidecarTeamProjectWaiting,
        urnet::SidecarTeamProjectApproved, urnet::SidecarTeamProjectAllowed,
        urnet::SidecarTeamProjectDenied, urnet::SidecarTeamProjectExpired,
        urnet::SidecarTeamProjectEnded, urnet::SidecarTeamProjectOwn}) {
    all.push_back(SampleProject(std::string("site-") + state, state));
  }
  all[0].can_ask = all[3].can_ask = all[4].can_ask = all[5].can_ask = all[6].can_ask = true;
  all[1].answer_until_millis = all[3].until_millis = kSampleUntil;
  all[1].can_take_back = true;
  all[3].access_id = urnet::SidecarAccessReader;
  Project closed = SampleProject("a-repository-with-a-very-long-name-of-its-own",
                                 urnet::SidecarTeamProjectNone);
  closed.closed = true;
  closed.person_name = closed.description = {};
  all.push_back(closed);
  while (all.size() < count) {
    all.push_back(SampleProject("site-" + std::to_string(all.size()),
                                urnet::SidecarTeamProjectNone));
    all.back().can_ask = true;
  }
  if (count == 1) all.resize(1);
  if (count == 0) all.clear();
  snapshot.project_count = snapshot.match_count = static_cast<int64_t>(all.size());
  snapshot.size_id = all.size() < 13 ? urnet::SidecarSizeSmall : "medium";
  snapshot.more_projects = all.size() > 50;
  if (all.size() > 50) all.resize(50);
  snapshot.projects = std::move(all);
  return snapshot;
}

Asking SampleAsk(const Project& project) {
  Asking ask;
  ask.id = 1;
  ask.project = project;
  ask.state_id = urnet::SidecarTeamStepEdit;
  ask.access_ids =
      std::vector<std::string>{urnet::SidecarAccessReader, urnet::SidecarAccessWriter};
  ask.access_id = urnet::SidecarAccessReader;
  ask.hour_choices = std::vector<int64_t>{1, 24, 168, 720};
  ask.hours = 24;
  ask.can_send = true;
  return ask;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamProjectsScreen>(sample)});
  };
  add("team-repositories-none", SampleProjects(0));
  add("team-repositories-one", SampleProjects(1));
  const Snapshot all = SampleProjects(9);
  add("team-repositories", all);
  Snapshot many = SampleProjects(100);
  add("team-repositories-many", many);
  many.query = "zzz";
  many.match_count = 0;
  many.more_projects = false;
  many.projects.reset();
  add("team-repositories-no-match", many);
  Snapshot old = all;
  old.read = SampleRead<urnet::SidecarReadState>("content", "offline", true);
  add("team-repositories-offline", old);
  Snapshot told = all;
  told.notice.emplace();
  told.notice->act_id = urnet::SidecarTeamProjectActAsk;
  told.notice->answered_on_name = "office-desktop";
  add("team-repositories-asked", told);
  told.notice->error_id = urnet::SidecarTeamProjectErrorUnsure;
  add("team-repositories-unsure", told);
  Snapshot ask = all;
  ask.ask = SampleAsk(all.projects->front());
  add("team-repository-ask", ask);
  ask.ask->access_ids->resize(1);
  add("team-repository-ask-read", ask);
  ask.ask = SampleAsk(all.projects->at(3));
  ask.ask->replaces = true;
  ask.ask->replaces_until_millis = kSampleUntil;
  add("team-repository-ask-replaces", ask);
  ask.ask = SampleAsk(all.projects->front());
  ask.ask->reason = "I fix the build there, and need to see how the pictures are made.";
  ask.ask->reason_too_long = true;
  ask.ask->can_send = false;
  add("team-repository-ask-long", ask);
  ask.ask->reason_too_long = false;
  ask.ask->can_send = true;
  ask.ask->state_id = urnet::SidecarTeamStepFailed;
  ask.ask->error_id = urnet::SidecarTeamProjectErrorLimit;
  add("team-repository-ask-failed", ask);
}
#endif

}  // namespace

void AddTeamProjects(Areas& areas) {
  areas.AddScreen(kTeamProjects, MakesScreen<TeamProjectsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
