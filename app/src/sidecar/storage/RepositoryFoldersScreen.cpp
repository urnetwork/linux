// Who can change files in which folders of a repository. Every rule and every choice is the
// sdk's (sidecar_repository_folders_view_controller.go): this draws its snapshot and passes
// taps on. The names of people, roles, devices, branches and folders are other people's
// words. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/storage/RepositoryFolders.hpp"
#include "sidecar/storage/Storage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using account::Outside;
using Controller = urnet::SidecarRepositoryFoldersViewController;
using Snapshot = urnet::SidecarRepositoryFoldersSnapshot;
using Who = urnet::SidecarFoldersWho;
using Rule = urnet::SidecarFoldersRule;
using Person = urnet::SidecarFoldersPerson;
using Folder = urnet::SidecarFoldersFolder;
using Browse = urnet::SidecarFoldersBrowse;
using FolderSheet = urnet::SidecarFoldersSheet;

// ---- words ----

std::string WhoName(const Who& who) {
  const std::string& kind = who.kind_id;
  if (kind == urnet::SidecarFoldersWhoEveryone)
    return T_("repo_folders_who_everyone", "Everybody with access");
  if (kind == urnet::SidecarFoldersWhoPeople)
    return T_("repo_folders_who_people", "Every person with access");
  if (kind == urnet::SidecarFoldersWhoServers)
    return T_("repo_folders_who_servers", "Every server");
  if (kind == urnet::SidecarFoldersWhoTemporary)
    return T_("repo_folders_who_temporary", "Every temporary device");
  if (kind == urnet::SidecarFoldersWhoRole && !who.role_id.empty())
    return account::TeamRole(who.role_id);
  if (kind == urnet::SidecarFoldersWhoDevice && who.own)
    return T_("manage_devices_this_device", "This device");
  return who.name.empty() ? std::string(T_("repo_folders_who_unnamed", "No name"))
                          : Outside(who.name);
}

std::string WhoFacts(const Who& who) {
  std::string count;
  if (who.kind_id == urnet::SidecarFoldersWhoRole) {
    count = Format(TN_("repo_folders_who_people_count", "{} person", "{} people",
                       static_cast<unsigned long>(who.people_count)),
                   CountText(who.people_count));
  } else if (who.kind_id == urnet::SidecarFoldersWhoTag) {
    count = Format(TN_("repo_folders_who_device_count", "{} device", "{} devices",
                       static_cast<unsigned long>(who.device_count)),
                   CountText(who.device_count));
  }
  return JoinFacts(
      {who.kind_id == urnet::SidecarFoldersWhoPerson && who.own ? T_("team_people_you", "You")
                                                                : "",
       count, who.gone ? T_("repo_folders_who_gone", "No longer in the network") : "",
       who.can_change_rules ? T_("repo_folders_who_changes_rules", "Can change the rules") : ""});
}

std::string Lines(const std::vector<std::string>& lines) {
  std::string all;
  for (const std::string& line : lines) {
    if (!line.empty()) all += (all.empty() ? "" : "\n") + line;
  }
  return all;
}

// Each on a line of its own, whole: a long one wraps.
std::string FolderLines(const std::optional<urnet::StringList>& folders) {
  std::vector<std::string> lines;
  for (const std::string& folder : ValuesOf(folders)) lines.push_back(Outside(folder));
  return Lines(lines);
}

std::string PersonName(const std::string& name) {
  return name.empty() ? std::string(T_("repo_folders_somebody", "Somebody")) : Outside(name);
}

std::string NoteText(const std::string& id) {
  if (id == urnet::SidecarFoldersNoteReadsAll)
    return T_("repo_folders_note_reads_all",
              "Everybody with access can still read all of this repository.");
  if (id == urnet::SidecarFoldersNoteAgents)
    return T_("repo_folders_note_agents",
              "The rule holds for their agents and cloud computers too.");
  if (id == urnet::SidecarFoldersNoteChangesRules)
    return T_("repo_folders_note_changes_rules",
              "They can change these rules, so this one holds them only as long as they leave it.");
  if (id == urnet::SidecarFoldersNoteOthersAll)
    return T_("repo_folders_note_others_all",
              "Whoever has no rule can change files in every folder.");
  if (id == urnet::SidecarFoldersNoteOthersNone)
    return T_("repo_folders_note_others_none", "Whoever has no rule can’t change any files.");
  if (id == urnet::SidecarFoldersNoteRoleFollows)
    return T_("repo_folders_note_role_follows",
              "When the role’s people change, the rule follows within half an hour, once an "
              "admin’s device is online.");
  if (id == urnet::SidecarFoldersNoteServers)
    return T_("repo_folders_note_servers", "Servers need a rule of their own.");
  return {};
}

std::string Notes(const std::optional<urnet::StringList>& ids) {
  std::vector<std::string> lines;
  for (const std::string& id : ValuesOf(ids)) lines.push_back(NoteText(id));
  return Lines(lines);
}

std::string ErrorText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  if (id == urnet::SidecarFoldersErrorElsewhere)
    return T_("repo_folders_error_elsewhere",
              "Only an owner, an admin or an admin of this repository can do this.");
  if (id == urnet::SidecarFoldersErrorFull)
    return T_("repo_folders_error_full",
              "The rules of this repository were changed as often as they can be. A new "
              "repository can have new rules.");
  if (id == urnet::SidecarFoldersErrorGone)
    return T_("repo_folders_error_gone", "They, or this repository, are no longer here.");
  if (id == urnet::SidecarFoldersErrorMoved)
    return T_("repo_folders_error_moved",
              "Somebody else changed the rules just now. Look at them, then try again.");
  if (id == urnet::SidecarFoldersErrorNotAllowed)
    return T_("repo_folders_error_not_allowed",
              "This device can’t put files back here. Try it on another one.");
  if (id == urnet::SidecarFoldersErrorNotConfirmed)
    return T_("repo_folders_error_not_confirmed",
              "Nothing was changed, because it wasn’t confirmed.");
  if (id == urnet::SidecarFoldersErrorOff)
    return T_("repo_folders_error_off", "This repository takes no rules for folders.");
  if (id == urnet::SidecarFoldersErrorOffline)
    return T_("repo_folders_error_offline", "This device is offline. Nothing was changed.");
  if (id == urnet::SidecarFoldersErrorTooMany)
    return T_("repo_folders_error_too_many",
              "That is more than one repository’s rules can hold. Use fewer folders or smaller "
              "roles.");
  if (id == urnet::SidecarFoldersErrorUnsure)
    return T_("repo_folders_error_unsure", "No answer came. The page shows what holds now.");
  if (id == urnet::SidecarFoldersErrorUpdate)
    return T_("repo_folders_error_update",
              "The rules were made with a newer version of the app. Update this one first.");
  if (id == urnet::SidecarFoldersErrorWaiting)
    return T_("repo_folders_error_waiting",
              "The newest rules can’t be opened on this device, so nothing was changed.");
  return T_("repo_folders_error_failed", "That didn’t work. Try again.");
}

std::string PathError(const std::string& id) {
  if (id == urnet::SidecarFoldersPathDeep)
    return T_("repo_folders_path_deep", "That is too many folders inside one another.");
  if (id == urnet::SidecarFoldersPathTwice)
    return T_("repo_folders_path_twice", "The list has this folder already.");
  return id.empty() ? ""
                    : T_("repo_folders_path_name", "That can’t be the name of a folder.");
}

std::string NoticeText(const urnet::SidecarFoldersNotice& notice) {
  if (!notice.error_id.empty()) return ErrorText(notice.error_id);
  const std::string& act = notice.act_id;
  const std::string name = notice.who ? InSentence(WhoName(*notice.who)) : std::string();
  if (act == urnet::SidecarFoldersActSave)
    return Format(T_("repo_folders_done_save", "The rule for {} holds."), name);
  if (act == urnet::SidecarFoldersActRemove)
    return Format(T_("repo_folders_done_remove", "The rule for {} is gone."), name);
  if (act == urnet::SidecarFoldersActLift)
    return T_("repo_folders_done_lift", "All rules are gone.");
  if (act == urnet::SidecarFoldersActOthersOn)
    return T_("repo_folders_done_others_on", "Everybody else can change every folder.");
  if (act == urnet::SidecarFoldersActOthersOff)
    return T_("repo_folders_done_others_off", "Nobody else can change files.");
  if (act == urnet::SidecarFoldersActReset)
    return T_("repo_folders_done_reset", "The branch is set back.");
  if (act == urnet::SidecarFoldersActRoles)
    return T_("repo_folders_done_roles", "The rules have the role’s people of now.");
  if (act != urnet::SidecarFoldersActPutBack) return {};
  const std::string done =
      notice.count == 0
          ? std::string(T_("repo_folders_done_put_back_none", "Nothing had to be put back."))
          : Format(TN_("repo_folders_done_put_back", "{} file put back", "{} files put back",
                       static_cast<unsigned long>(notice.count)),
                   CountText(notice.count));
  return Lines({done, notice.left_count <= 0
                          ? std::string()
                          : Format(TN_("repo_folders_left_put_back",
                                       "{} file couldn’t be put back from this device.",
                                       "{} files couldn’t be put back from this device.",
                                       static_cast<unsigned long>(notice.left_count)),
                                   CountText(notice.left_count))});
}

std::string RolesText(const std::string& id) {
  if (id == urnet::SidecarFoldersRolesAsk)
    return T_("repo_folders_roles_ask",
              "The people of a role changed. The rules still have the ones from before.");
  if (id == urnet::SidecarFoldersRolesElsewhere)
    return T_("repo_folders_roles_elsewhere",
              "The people of a role changed. The rules follow once an admin’s device is online.");
  if (id == urnet::SidecarFoldersRolesSoon)
    return T_("repo_folders_roles_soon",
              "The people of a role changed. The rules follow by themselves within half an hour.");
  return {};
}

std::string OwnText(const Person& own) {
  if (own.writes_id == urnet::SidecarFoldersWritesAll)
    return T_("repo_folders_own_all", "You can change files in every folder.");
  if (own.writes_id == urnet::SidecarFoldersWritesSome)
    return Lines({T_("repo_folders_own_some", "You can change files in these folders:"),
                  FolderLines(own.folders)});
  return own.why_id == urnet::SidecarFoldersWhyReads
             ? T_("repo_folders_own_reads", "You can read here, but not change files.")
             : T_("repo_folders_own_none", "A rule lets you change no files here.");
}

std::string WhyText(const std::string& id) {
  if (id == urnet::SidecarFoldersWhyOthers)
    return T_("repo_folders_why_others", "No rule about them");
  if (id == urnet::SidecarFoldersWhyReads)
    return T_("repo_folders_why_reads", "Can only read this repository");
  if (id == urnet::SidecarFoldersWhyRole) return T_("repo_folders_why_role", "By a role’s rule");
  if (id == urnet::SidecarFoldersWhyRule) return T_("repo_folders_why_rule", "By their own rule");
  return {};
}

std::string BranchText(const urnet::SidecarFoldersBranch& branch) {
  if (branch.state_id == urnet::SidecarFoldersBranchHeld)
    return T_("repo_folders_branch_held", "The newest rules hold");
  if (branch.state_id == urnet::SidecarFoldersBranchNext)
    return T_("repo_folders_branch_next", "The newest rules hold from its next change on");
  if (branch.state_id != urnet::SidecarFoldersBranchStopped) return {};
  const std::string person = InSentence(PersonName(branch.person_name));
  return branch.path.empty()
             ? Format(T_("repo_folders_branch_stopped_no_path",
                         "Stopped: {} pushed a change that the rules don’t allow."),
                      person)
             : Format(T_("repo_folders_branch_stopped",
                         "Stopped: {0} pushed a change in {1} that the rules don’t allow."),
                      person, InSentence(Outside(branch.path)));
}

std::string BreachText(const urnet::SidecarFoldersBreach& breach) {
  const char* text = breach.kind_id == urnet::SidecarFoldersBreachAdded
                         ? T_("repo_folders_breach_added", "{0} added {1}")
                     : breach.kind_id == urnet::SidecarFoldersBreachRemoved
                         ? T_("repo_folders_breach_removed", "{0} removed {1}")
                         : T_("repo_folders_breach_changed", "{0} changed {1}");
  return Format(text, InSentence(PersonName(breach.person_name)),
                InSentence(Outside(breach.path)));
}

std::string FolderTitle(const std::string& path) {
  return path.empty() ? std::string(T_("repo_folders_folder_top", "The whole repository"))
                      : Outside(path);
}

// The path one folder up, and of one in it.
std::string Above(const std::string& path) {
  const size_t cut = path.rfind('/');
  return cut == std::string::npos ? std::string() : path.substr(0, cut);
}
std::string Within(const std::string& path, const std::string& name) {
  return path.empty() ? name : path + "/" + name;
}

// ---- rows that stand in more than one place ----

void DrawWho(Row& row, const Who& who) {
  row.ShowWhole();
  row.SetTitle(WhoName(who));
  row.SetNoteLines(-1);
  row.SetNote(WhoFacts(who));
}

void DrawPerson(Row& row, const Person& person, bool foldersAlone) {
  row.ShowWhole();
  row.SetTitle(person.name.empty() ? std::string(T_("repo_folders_who_unnamed", "No name"))
                                   : Outside(person.name));
  row.SetNoteLines(-1);
  if (foldersAlone) {
    row.SetNote(Lines({person.own ? T_("team_people_you", "You") : "",
                       FolderLines(person.folders)}));
    return;
  }
  const std::string writes =
      person.writes_id == urnet::SidecarFoldersWritesAll
          ? T_("repo_folders_writes_all", "Every folder")
      : person.writes_id == urnet::SidecarFoldersWritesNone
          ? std::string(T_("repo_folders_writes_none", "No folder"))
          : FolderLines(person.folders);
  row.SetNote(Lines(
      {writes, JoinFacts({person.own ? T_("team_people_you", "You") : "", WhyText(person.why_id),
                          person.device_differs ? T_("repo_folders_device_differs",
                                                     "Differs on one of their devices")
                                                : ""})}));
}

template <typename T>
std::vector<std::string> KeysOf(const std::vector<T>& rows) {
  std::vector<std::string> keys;
  for (const T& row : rows) keys.push_back(row.key);
  return keys;
}

const std::vector<std::string> kOne = {"one"};
std::vector<std::string> OneIf(bool shown) { return shown ? kOne : std::vector<std::string>{}; }

// The folders of a repository from one of them on: a tap looks into one, and where `adds`
// is there the button at it picks it.
class FolderList : public Gtk::Box {
 public:
  using Path = std::function<void(const std::string& path)>;
  FolderList(Path opens, Path adds)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 8), opens_(std::move(opens)), adds_(std::move(adds)) {
    append(up_);
    append(rows_);
    append(says_);
  }
  void Show(const Browse* browse) {
    set_visible(browse != nullptr);
    if (!browse) return;
    const std::string path = browse->path;
    up_.Show(OneIf(!path.empty()), [&](Row& row, size_t) {
      row.ShowWhole();
      row.SetTitle(FolderTitle(Above(path)));
      row.SetIcon("go-up-symbolic");
      row.OnPress([this, path] { opens_(Above(path)); });
    });
    const auto& names = ValuesOf(browse->names);
    rows_.Show(names, [&](Row& row, size_t at) {
      const std::string into = Within(path, names[at]);
      row.ShowWhole();
      row.SetTitle(Outside(names[at]));
      row.SetIcon("folder-symbolic");
      row.OnPress([this, into] { opens_(into); });
      if (adds_) {
        row.SetAction({T_("repo_folders_add_folder", "Add folder"),
                       [this, into] { adds_(into); }});
      } else {
        row.SetGo();
      }
    });
    const std::string& read = browse->read_id;
    says_.Show(
        read == urnet::SidecarReadLoading ? std::string(T_("loading", "Loading..."))
        : read == urnet::SidecarReadContent || read == urnet::SidecarReadEmpty
            ? (browse->more  ? T_("repo_folders_browse_more",
                                  "There are more folders. Write the name of one that isn’t here.")
               : names.empty() ? T_("repo_folders_folder_none", "No folders in it")
                               : "")
            : T_("repo_folders_browse_unavailable",
                 "This device can’t list the folders of this repository. Write the folder’s "
                 "name."));
  }

 private:
  const Path opens_;
  const Path adds_;
  KeyedGroup up_;
  KeyedGroup rows_;
  account::Why says_;
};

// ---- the page ----

class RepositoryFoldersScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit RepositoryFoldersScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("repo_folders_title", "Rules for folders")),
        folders_([this](const std::string& path) { OpenFolder(path); }, {}),
        sheet_(*this),
        question_(*this) {
    name_ = column().AddNote("");
    notes_ = column().AddNote("");
    column().AddCard(notice_);
    column().AddCard(ownRepository_);
    column().AddBlock(read_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddCard(state_);
    column().AddCard(own_);
    column().AddCard(roles_);
    rulesTitle_ = column().AddTitle(T_("rules", "Rules"));
    column().AddCard(rules_);
    column().AddCard(others_);
    lift_ = MakeButton(ButtonKind::Text, {T_("repo_folders_lift", "Take all rules away"),
                                          [this] { Act([](const Controller& c) { c.askLift(); }); },
                                          true});
    lift_->set_halign(Gtk::Align::START);
    column().AddBlock(*lift_);
    branchesTitle_ = column().AddTitle(T_("skills_branches", "Branches"));
    column().AddCard(branches_);
    breachesTitle_ = column().AddTitle(T_("repo_folders_breaches", "Changed against the rules"));
    breachesNote_ = column().AddNote(
        T_("repo_folders_breaches_note",
           "No device takes these changes on: everybody still sees the files as they were. "
           "Computers put them back by themselves."));
    column().AddCard(breaches_);
    putBack_ = MakeButton(ButtonKind::Secondary,
                          {T_("repo_folders_put_back", "Put back now"),
                           [this] { Act([](const Controller& c) { c.putBack(); }); }});
    putBack_->set_halign(Gtk::Align::START);
    column().AddBlock(*putBack_);
    peopleTitle_ = column().AddTitle(T_("repo_folders_people", "What each person can change"));
    column().AddCard(look_);
    search_ = MakeSearch(T_("team_people_search", "Search people"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setPersonQuery(query); });
                         });
    column().AddBlock(*search_);
    column().AddCard(people_);
    column().AddCard(morePeople_);
    changesTitle_ = column().AddTitle(T_("repo_folders_changes", "Changes to the rules"));
    column().AddCard(changes_);

    everybody_ = inner().AddNote(
        T_("repo_folders_folder_everybody",
           "Everybody who can change files here can change them in this folder."));
    nobody_ = inner().AddNote(
        T_("repo_folders_folder_nobody", "Nobody can change files here."));
    writersTitle_ = inner().AddTitle(T_("repo_folders_folder_writers", "Can change files here"));
    inner().AddCard(writers_);
    partlyTitle_ = inner().AddTitle(
        T_("repo_folders_folder_partly", "Can change some folders in it"));
    inner().AddCard(partly_);
    folderRulesTitle_ =
        inner().AddTitle(T_("repo_folders_folder_rules", "Rules for servers and devices"));
    inner().AddCard(folderRules_);
    startHere_ = MakeButton(ButtonKind::Secondary, {T_("repo_folders_start", "Add a rule"), [this] {
                                                      Act([path = folder_](const Controller& c) {
                                                        c.startRuleFor(path);
                                                      });
                                                    }});
    startHere_->set_halign(Gtk::Align::START);
    inner().AddBlock(*startHere_);
    inner().AddBlock(folders_);

    const std::string& of = route().argument;
    const size_t cut = of.find('\n');
    Open(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openRepositoryFoldersViewController(api);
        },
        [key = of.substr(0, cut),
         name = cut == std::string::npos ? std::string() : of.substr(cut + 1)](
            const Controller& c) { c.openPage(key, name); });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    ShowText(*name_, Outside(now.name));
    // what stays readable is said in every state, and never behind a tap
    ShowText(*notes_, Notes(now.note_ids));
    notice_.Show(now.notice ? NoticeText(*now.notice) : "",
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    ownRepository_.Show(
        now.offers_repository
            ? T_("repo_folders_new_repository",
                 "For files that not everybody may read, make a repository of their own.")
            : "",
        Action{T_("storage_repository_new", "New repository"),
               [this] { context().open(Route{"ST3", kNewRepository}); }});
    read_.Show(ReadViewFor(
        snapshot,
        ReadWords{"", T_("storage_repositories_failed", "Your repositories couldn’t be read.")}));
    const bool waits = now.state_id == urnet::SidecarFoldersWaiting;
    const bool old = now.state_id == urnet::SidecarFoldersUpdate;
    const bool has = now.read && (now.read->state == urnet::SidecarReadContent ||
                                  now.read->state == urnet::SidecarReadEmpty);
    const bool rules = has && !waits && !old;
    state_.Show(
        waits ? T_("repo_folders_waiting",
                   "The newest rules can’t be opened on this device. Until they can, it changes "
                   "nothing in this repository.")
        : old ? T_("repo_folders_update",
                   "The rules were made with a newer version of the app. Update this one to see "
                   "them and to change files here.")
        : now.state_id == urnet::SidecarFoldersFree && has
            ? T_("repo_folders_free",
                 "Everybody who can change files here can change them in every folder.")
            : "");
    own_.Show(rules && now.own ? OwnText(*now.own) : "");
    roles_.Show(rules ? RolesText(now.role_change_id) : "",
                now.role_change_id == urnet::SidecarFoldersRolesAsk
                    ? std::optional<Action>(
                          Action{T_("repo_folders_roles_update", "Update the rules"),
                                 [this] { Act([](const Controller& c) { c.updateRoles(); }); },
                                 false, !now.is_updating_role})
                    : std::nullopt);
    ShowRules(rules_, *rulesTitle_, rules ? ValuesOf(now.rules) : std::vector<Rule>{});
    DrawOthers(rules ? &now : nullptr);
    lift_->set_visible(rules && now.can_lift);
    ShowBranches(rules ? ValuesOf(now.branches)
                       : std::vector<urnet::SidecarFoldersBranch>{});
    ShowBreaches(now, rules);
    ShowPeople(now, rules);
    ShowChanges(ValuesOf(now.changes));
    ShowFolder(now);
    ShowFoot(now.can_change && rules
                 ? std::vector<FootButton>{{ButtonKind::Primary,
                                            {T_("repo_folders_start", "Add a rule"),
                                             [this] {
                                               Act([](const Controller& c) { c.startRule(); });
                                             },
                                             false, now.can_start}}}
                 : std::vector<FootButton>{});
    ShowSheet(now.sheet ? &*now.sheet : nullptr);
    ShowQuestion(now);
  }

 private:
  static void ShowText(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  void OpenFolder(const std::string& path) {
    Act([path](const Controller& c) { c.openFolder(path); });
  }

  void ShowRules(KeyedGroup& group, Gtk::Label& title, const std::vector<Rule>& rules) {
    title.set_visible(!rules.empty());
    group.Show(KeysOf(rules), [&](Row& row, size_t at) {
      const Rule& rule = rules[at];
      DrawWho(row, rule.who.value_or(Who{}));
      row.SetNote(Lines({rule.everywhere
                             ? std::string(T_("repo_folders_writes_all", "Every folder"))
                             : FolderLines(rule.folders),
                         rule.who ? WhoFacts(*rule.who) : std::string()}));
      if (rule.can_change) {
        row.OnPress([this, key = rule.key] {
          Act([key](const Controller& c) { c.editRule(key); });
        });
        row.SetMenu({{T_("repo_folders_take_away", "Take away"),
                      [this, key = rule.key] {
                        Act([key](const Controller& c) { c.askRemove(key); });
                      },
                      true}});
      } else {
        row.OnPress({});
        row.SetValue({});
      }
      row.SetBusy(rule.is_changing);
    });
  }

  // It turns only when the rules do: a press asks first.
  void DrawOthers(const Snapshot* now) {
    others_.Show(OneIf(now && now->state_id == urnet::SidecarFoldersHeld),
                 [this, now](Row& row, size_t) {
                   row.ShowWhole();
                   row.SetTitle(T_("repo_folders_others", "Everybody else can change every folder"));
                   row.SetSwitch(now->others_write, [this](bool on) {
                     Act([on](const Controller& c) { c.askOthersWrite(on); });
                     if (const Snapshot* last = lastSnapshot()) DrawOthers(last);
                   });
                   row.set_sensitive(now->can_set_others && !now->is_saving_others);
                   row.SetBusy(now->is_saving_others);
                 });
  }

  void ShowBranches(const std::vector<urnet::SidecarFoldersBranch>& branches) {
    branchesTitle_->set_visible(!branches.empty());
    branches_.Show(KeysOf(branches), [&](Row& row, size_t at) {
      const auto& branch = branches[at];
      row.ShowWhole();
      row.SetTitle(branch.name.empty() ? std::string(T_("repo_folders_branch_files", "All files"))
                                       : Outside(branch.name));
      row.SetNoteLines(-1);
      row.SetNote(Lines(
          {BranchText(branch), Outside(branch.device_name),
           branch.reset_elsewhere ? T_("repo_folders_reset_elsewhere",
                                       "An admin of the repository can set it back.")
                                  : ""}));
      if (branch.can_reset) {
        row.SetAction({T_("repo_folders_reset", "Set back"),
                       [this, key = branch.key] {
                         Act([key](const Controller& c) { c.askReset(key); });
                       },
                       false, !branch.is_resetting});
      } else {
        row.SetValue({});
      }
      row.SetBusy(branch.is_resetting);
    });
  }

  void ShowBreaches(const Snapshot& now, bool rules) {
    const bool any = rules && now.breach_count > 0;
    const auto& breaches = ValuesOf(now.breaches);
    breachesTitle_->set_visible(any);
    breachesTitle_->set_text(
        static_cast<int64_t>(breaches.size()) < now.breach_count
            ? JoinFacts({T_("repo_folders_breaches", "Changed against the rules"),
                         CountText(now.breach_count)})
            : std::string(T_("repo_folders_breaches", "Changed against the rules")));
    breachesNote_->set_visible(any);
    breaches_.Show(any ? KeysOf(breaches) : std::vector<std::string>{}, [&](Row& row, size_t at) {
      const auto& breach = breaches[at];
      row.ShowWhole();
      row.SetTitle(BreachText(breach));
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({Outside(breach.device_name),
                             breach.at_millis == 0 ? "" : AgoText(breach.at_millis)}));
    });
    putBack_->set_visible(any && now.can_put_back);
    SetButtonBusy(*putBack_, now.is_putting_back);
  }

  void ShowPeople(const Snapshot& now, bool rules) {
    const auto& people = ValuesOf(now.people);
    const bool any = rules && (!people.empty() || !now.person_query.empty());
    peopleTitle_->set_visible(any);
    look_.Show(OneIf(any), [this](Row& row, size_t) {
      row.SetTitle(T_("repo_folders_folder_look", "Look at a folder"));
      row.SetGo();
      row.OnPress([this] { OpenFolder(""); });
    });
    search_->set_visible(any);
    people_.Show(any ? KeysOf(people) : std::vector<std::string>{},
                 [&](Row& row, size_t at) { DrawPerson(row, people[at], false); });
    morePeople_.Show(OneIf(any && now.more_people), [this](Row& row, size_t) {
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      row.OnPress([this] { Act([](const Controller& c) { c.loadMorePeople(); }); });
    });
  }

  void ShowChanges(const std::vector<urnet::SidecarFoldersChange>& changes) {
    changesTitle_->set_visible(!changes.empty());
    changes_.Show(KeysOf(changes), [&](Row& row, size_t at) {
      const auto& change = changes[at];
      row.ShowWhole();
      row.SetTitle(Format(T_("repo_folders_change", "{} changed the rules"),
                          InSentence(PersonName(change.person_name))));
      row.SetNoteLines(-1);
      row.SetNote(Lines(
          {JoinFacts({Outside(change.device_name),
                      change.at_millis == 0 ? "" : AgoText(change.at_millis),
                      change.now ? T_("repo_folders_change_now", "In force") : ""}),
           change.unreadable ? T_("repo_folders_change_unreadable",
                                  "Can’t be read, so the rules before it hold")
                             : ""}));
    });
  }

  void ShowFolder(const Snapshot& now) {
    if (!now.folder) {
      CloseInner();
      return;
    }
    const Folder& folder = *now.folder;
    folder_ = folder.path;
    const auto& writers = ValuesOf(folder.writers);
    const auto& partly = ValuesOf(folder.partly);
    everybody_->set_visible(folder.everybody);
    nobody_->set_visible(!folder.everybody && writers.empty() && partly.empty());
    writersTitle_->set_visible(!folder.everybody && !writers.empty());
    writers_.Show(folder.everybody ? std::vector<std::string>{} : KeysOf(writers),
                  [&](Row& row, size_t at) {
                    DrawPerson(row, writers[at], true);
                    row.SetNote(writers[at].own ? T_("team_people_you", "You") : "");
                  });
    partlyTitle_->set_visible(!partly.empty());
    partly_.Show(KeysOf(partly),
                 [&](Row& row, size_t at) { DrawPerson(row, partly[at], true); });
    ShowRules(folderRules_, *folderRulesTitle_, ValuesOf(folder.rules));
    startHere_->set_visible(now.can_change && !folder.path.empty());
    startHere_->set_sensitive(now.can_start);
    folders_.Show(folder.browse ? &*folder.browse : nullptr);
    OpenInner("folder " + folder.path, FolderTitle(folder.path),
              [this] { Act([](const Controller& c) { c.closeFolder(); }); });
  }

  // ---- one rule ----

  void ShowSheet(const FolderSheet* now) {
    if (!now) {
      sheet_.Close();
      sheetId_ = 0;
      return;
    }
    if (now->id != sheetId_) sheet_.Close();
    sheetId_ = now->id;
    if (sheet_.Open(now->is_new ? T_("repo_folders_start", "Add a rule")
                                : T_("repo_folders_edit", "Change the rule"),
                    [this] { Act([](const Controller& c) { c.closeSheet(); }); }))
      MakeSheet();
    const int64_t id = now->id;
    const bool sends = now->state_id == "sending";
    form_->set_sensitive(!sends);
    const bool chosen = now->who.has_value();
    whoSearch_->set_visible(!chosen);
    const auto& choices = ValuesOf(now->choices);
    std::vector<std::string> keys;
    if (!chosen) {
      keys = KeysOf(choices);
      if (now->more_choices) keys.push_back("\nmore");
    } else {
      keys.push_back("\nchosen");
    }
    who_->Show(keys, [&, id](Row& row, size_t at) {
      if (chosen) {
        DrawWho(row, *now->who);
        if (now->is_new) {
          row.SetGo();
          row.OnPress([this, id] { Act([id](const Controller& c) { c.setWho(id, ""); }); });
        }
      } else if (at < choices.size()) {
        DrawWho(row, choices[at]);
        row.OnPress([this, id, key = choices[at].key] {
          Act([id, key](const Controller& c) { c.setWho(id, key); });
        });
      } else {
        row.SetTitle(T_("bot_run_show_more", "Show more"));
        row.OnPress([this, id] { Act([id](const Controller& c) { c.loadMoreChoices(id); }); });
      }
    });
    const auto& folders = ValuesOf(now->folders);
    chosenFolders_->Show(folders, [&, id](Row& row, size_t at) {
      row.ShowWhole();
      row.SetTitle(Outside(folders[at]));
      row.SetAction({T_("remove", "Remove"), [this, id, path = folders[at]] {
                       Act([id, path](const Controller& c) { c.removeFolder(id, path); });
                     }});
    });
    // what was typed goes once the list has it
    if (!sent_.empty() && now->path_error_id.empty() && folders.size() > folderCount_) {
      if (typed_->text() == sent_) typed_->Clear();
      sent_.clear();
    }
    folderCount_ = folders.size();
    typed_->SetWrong(!now->path_error_id.empty(), PathError(now->path_error_id));
    pick_->Show(now->browse ? &*now->browse : nullptr);
    ShowText(*sheetNotes_, Notes(now->note_ids));
    const std::string why = now->state_id == "failed" ? ErrorText(now->error_id) : std::string();
    if (!why.empty() && why != why_->get_text().raw()) Announce(sheet_.sheet(), why);
    why_->Show(why);
    sheet_.ShowAct(now->can_save, sends,
                   [this, id] { Act([id](const Controller& c) { c.saveRule(id); }); });
  }

  void MakeSheet() {
    sheet_.Clear();
    sent_.clear();
    folderCount_ = 0;
    Gtk::Box& words = sheet_.column();
    form_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    words.append(*form_);
    form_->append(*MakeSectionTitle(T_("repo_folders_who", "Who")));
    whoSearch_ = MakeSearch(T_("repo_folders_who_search", "Search people, roles and devices"),
                            [this](const std::string& query) {
                              Act([id = sheetId_, query](const Controller& c) {
                                c.setWhoQuery(id, query);
                              });
                            });
    form_->append(*whoSearch_);
    who_ = Gtk::make_managed<KeyedGroup>();
    form_->append(*who_);
    form_->append(*MakeSectionTitle(T_("repo_folders_may_change", "Can change files only in")));
    chosenFolders_ = Gtk::make_managed<KeyedGroup>();
    form_->append(*chosenFolders_);
    typed_ = Gtk::make_managed<account::LineField>(T_("repo_folders_add_folder", "Add folder"),
                                                   account::LineField::Kind::Exact);
    typed_->SetPlaceholder(T_("repo_folders_folder_hint", "design/logos"));
    typed_->onEnter = [this] { AddTyped(); };
    form_->append(*typed_);
    auto* add = MakeButton(ButtonKind::Secondary, {T_("repo_folders_add_folder", "Add folder"),
                                                   [this] { AddTyped(); }});
    add->set_halign(Gtk::Align::START);
    form_->append(*add);
    pick_ = Gtk::make_managed<FolderList>(
        [this](const std::string& path) {
          Act([id = sheetId_, path](const Controller& c) { c.browseTo(id, path); });
        },
        [this](const std::string& path) {
          Act([id = sheetId_, path](const Controller& c) { c.addFolder(id, path); });
        });
    form_->append(*pick_);
    sheetNotes_ = MakeNote("");
    words.append(*sheetNotes_);
    why_ = Gtk::make_managed<account::Why>();
    words.append(*why_);
    sheet_.SetAct(T_("save", "Save"), false);
  }

  void AddTyped() {
    sent_ = typed_->text();
    if (sent_.empty()) return;
    Act([id = sheetId_, path = sent_](const Controller& c) { c.addFolder(id, path); });
  }

  // ---- the question before what takes away, or lets in ----

  void ShowQuestion(const Snapshot& now) {
    if (!now.question) {
      question_.Show(std::nullopt);
      return;
    }
    const auto& asked = *now.question;
    const std::string& act = asked.act_id;
    std::string title;
    std::string text;
    std::string yes;
    bool danger = true;
    if (act == urnet::SidecarFoldersActRemove) {
      title = Format(T_("repo_folders_ask_remove", "Take away the rule for {}?"),
                     InSentence(WhoName(asked.who.value_or(Who{}))));
      text = now.others_write
                 ? T_("repo_folders_ask_remove_others_on",
                      "They can then change files in every folder, unless another rule names them.")
                 : T_("repo_folders_ask_remove_others_off",
                      "They can then change no files, unless another rule names them.");
      yes = T_("repo_folders_take_away", "Take away");
    } else if (act == urnet::SidecarFoldersActLift) {
      title = T_("repo_folders_ask_lift", "Take all rules away?");
      text = T_("repo_folders_ask_lift_text",
                "Everybody who can change files here can then change them in every folder.");
      yes = T_("repo_folders_lift", "Take all rules away");
    } else if (act == urnet::SidecarFoldersActOthersOn) {
      title = T_("repo_folders_ask_others_on", "Let everybody else change every folder?");
      text = T_("repo_folders_ask_others_on_text",
                "The rules then hold only those whom they name.");
      yes = T_("repo_folders_others_on", "Let them");
      danger = false;
    } else if (act == urnet::SidecarFoldersActOthersOff) {
      title = T_("repo_folders_ask_others_off", "Stop everybody else from changing files?");
      text = T_("repo_folders_ask_others_off_text",
                "Whoever has no rule can then only read, also people who get access later.");
      yes = T_("repo_folders_others_off", "Stop them");
      danger = false;
    } else if (act == urnet::SidecarFoldersActReset) {
      title = Format(T_("repo_folders_ask_reset", "Set {} back?"),
                     InSentence(asked.branch_name.empty()
                                    ? std::string(T_("repo_folders_branch_files", "All files"))
                                    : Outside(asked.branch_name)));
      text = T_("repo_folders_ask_reset_text",
                "The branch goes back to where it was before the refused push. Everything pushed "
                "after that is gone from it. Whoever made those commits still has them.");
      yes = T_("repo_folders_reset", "Set back");
    } else {
      question_.Show(std::nullopt);
      return;
    }
    account::ActSheet::Face face;
    face.id = asked.id;
    face.phase = "asks";
    face.title = title;
    face.act = Action{yes,
                      [this, id = asked.id] {
                        Act([id](const Controller& c) { c.confirmQuestion(id); });
                      },
                      danger};
    face.left = [this] { Act([](const Controller& c) { c.cancelQuestion(); }); };
    if (question_.Show(face)) question_.column().append(*MakeNote(text));
  }

  Gtk::Label* name_ = nullptr;
  Gtk::Label* notes_ = nullptr;
  MessageCard notice_;
  MessageCard ownRepository_;
  HeadRead read_;
  MessageCard state_;
  TextCard own_;
  MessageCard roles_;
  Gtk::Label* rulesTitle_ = nullptr;
  KeyedGroup rules_;
  KeyedGroup others_;
  Gtk::Button* lift_ = nullptr;
  Gtk::Label* branchesTitle_ = nullptr;
  KeyedGroup branches_;
  Gtk::Label* breachesTitle_ = nullptr;
  Gtk::Label* breachesNote_ = nullptr;
  KeyedGroup breaches_;
  Gtk::Button* putBack_ = nullptr;
  Gtk::Label* peopleTitle_ = nullptr;
  KeyedGroup look_;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedGroup people_;
  KeyedGroup morePeople_;
  Gtk::Label* changesTitle_ = nullptr;
  KeyedGroup changes_;

  std::string folder_;
  Gtk::Label* everybody_ = nullptr;
  Gtk::Label* nobody_ = nullptr;
  Gtk::Label* writersTitle_ = nullptr;
  KeyedGroup writers_;
  Gtk::Label* partlyTitle_ = nullptr;
  KeyedGroup partly_;
  Gtk::Label* folderRulesTitle_ = nullptr;
  KeyedGroup folderRules_;
  Gtk::Button* startHere_ = nullptr;
  FolderList folders_;

  account::StepSheet sheet_;
  int64_t sheetId_ = 0;
  std::string sent_;  // the folder that was typed, until the list has it
  size_t folderCount_ = 0;
  // the sheet's
  Gtk::Box* form_ = nullptr;
  Gtk::SearchEntry* whoSearch_ = nullptr;
  KeyedGroup* who_ = nullptr;
  KeyedGroup* chosenFolders_ = nullptr;
  account::LineField* typed_ = nullptr;
  FolderList* pick_ = nullptr;
  Gtk::Label* sheetNotes_ = nullptr;
  account::Why* why_ = nullptr;

  account::ActSheet question_;
};

#ifdef UR_DEVELOPER_SHELL
Who SampleWho(const char* key, const char* kind, const char* name) {
  Who who;
  who.key = key;
  who.kind_id = kind;
  who.name = name;
  return who;
}

Rule SampleRule(Who who, std::vector<std::string> folders) {
  Rule rule;
  rule.key = who.key;
  rule.who = std::move(who);
  rule.everywhere = folders.empty();
  rule.folders = std::move(folders);
  rule.can_change = true;
  return rule;
}

Person SamplePerson(const char* key, const char* name, const char* writes, const char* why) {
  Person person;
  person.key = key;
  person.name = name;
  person.writes_id = writes;
  person.why_id = why;
  if (person.writes_id == urnet::SidecarFoldersWritesSome)
    person.folders = std::vector<std::string>{"design/logos", "docs"};
  return person;
}

Snapshot FreeSample() {
  Snapshot sample;
  sample.version = 1;
  sample.key = "r1";
  sample.name = "website";
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.state_id = urnet::SidecarFoldersFree;
  sample.note_ids = std::vector<std::string>{urnet::SidecarFoldersNoteReadsAll};
  sample.offers_repository = true;
  sample.can_change = sample.can_start = true;
  sample.own =
      SamplePerson("me", "Sam", urnet::SidecarFoldersWritesAll, urnet::SidecarFoldersWhyOthers);
  sample.own->own = true;
  sample.people = std::vector<Person>{
      *sample.own, SamplePerson("p1", "Kim", urnet::SidecarFoldersWritesAll,
                                urnet::SidecarFoldersWhyOthers)};
  sample.person_count = 2;
  return sample;
}

Snapshot HeldSample() {
  Snapshot sample = FreeSample();
  sample.state_id = urnet::SidecarFoldersHeld;
  sample.note_ids->push_back(urnet::SidecarFoldersNoteOthersNone);
  sample.can_set_others = sample.can_lift = true;
  Who designers = SampleWho("w2", urnet::SidecarFoldersWhoRole, "Designers");
  designers.people_count = 3;
  Who gone = SampleWho("w3", urnet::SidecarFoldersWhoDevice, "");
  gone.gone = true;
  Who admins = SampleWho("w4", urnet::SidecarFoldersWhoRole, "");
  admins.role_id = urnet::SidecarTeamRoleAdmin;
  admins.can_change_rules = true;
  sample.rules = std::vector<Rule>{
      SampleRule(SampleWho("w1", urnet::SidecarFoldersWhoPerson, "Kim"), {"docs"}),
      SampleRule(designers, {"design/logos", "design/a-folder-whose-name-is-long/of-one-client"}),
      SampleRule(gone, {"build"}), SampleRule(admins, {}),
      SampleRule(SampleWho("w5", urnet::SidecarFoldersWhoServers, ""), {"release"})};
  sample.role_change_id = urnet::SidecarFoldersRolesAsk;
  urnet::SidecarFoldersBranch stopped;
  stopped.key = "b1";
  stopped.name = "main";
  stopped.state_id = urnet::SidecarFoldersBranchStopped;
  stopped.person_name = "Kim";
  stopped.device_name = "kim-laptop";
  stopped.path = "design/logos/one.svg";
  stopped.can_reset = true;
  urnet::SidecarFoldersBranch elsewhere = stopped;
  elsewhere.key = "b2";
  elsewhere.name = "";
  elsewhere.path = "";
  elsewhere.person_name = "";
  elsewhere.can_reset = false;
  elsewhere.reset_elsewhere = true;
  urnet::SidecarFoldersBranch held;
  held.key = "b3";
  held.name = "next";
  held.state_id = urnet::SidecarFoldersBranchHeld;
  sample.branches = std::vector<urnet::SidecarFoldersBranch>{stopped, elsewhere, held};
  urnet::SidecarFoldersBreach breach;
  breach.key = "c1";
  breach.path = "design/logos/one.svg";
  breach.kind_id = urnet::SidecarFoldersBreachChanged;
  breach.person_name = "Kim";
  breach.device_name = "kim-laptop";
  breach.at_millis = 1'766'000'000'000;
  sample.breaches = std::vector<urnet::SidecarFoldersBreach>{breach};
  sample.breach_count = 4;
  sample.can_put_back = true;
  urnet::SidecarFoldersChange change;
  change.key = "h1";
  change.person_name = "Sam";
  change.at_millis = 1'766'000'000'000;
  change.now = true;
  sample.changes = std::vector<urnet::SidecarFoldersChange>{change};
  sample.people->push_back(SamplePerson("p2", "", urnet::SidecarFoldersWritesSome,
                                        urnet::SidecarFoldersWhyRole));
  sample.people->push_back(SamplePerson("p3", "Alex", urnet::SidecarFoldersWritesNone,
                                        urnet::SidecarFoldersWhyReads));
  return sample;
}

FolderSheet SampleSheet() {
  FolderSheet sheet;
  sheet.id = 4;
  sheet.is_new = true;
  sheet.choices = std::vector<Who>{
      SampleWho("w1", urnet::SidecarFoldersWhoPerson, "Kim"),
      SampleWho("e", urnet::SidecarFoldersWhoEveryone, ""),
      SampleWho("t", urnet::SidecarFoldersWhoTemporary, "")};
  Browse browse;
  browse.read_id = urnet::SidecarReadContent;
  browse.names = std::vector<std::string>{"design", "docs"};
  sheet.browse = browse;
  sheet.note_ids = std::vector<std::string>{urnet::SidecarFoldersNoteReadsAll};
  return sheet;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview("repository-folders-" + name,
                     {Section::Account, {}, MakesSample<RepositoryFoldersScreen>(sample)});
  };
  add("free", FreeSample());
  const Snapshot held = HeldSample();
  add("held", held);
  for (const char* state : {urnet::SidecarFoldersWaiting, urnet::SidecarFoldersUpdate}) {
    Snapshot closed = held;
    closed.state_id = state;
    add(state, closed);
  }
  Snapshot folder = held;
  folder.folder.emplace();
  folder.folder->path = "design/logos";
  folder.folder->partly = std::vector<Person>{SamplePerson(
      "p2", "Kim", urnet::SidecarFoldersWritesSome, urnet::SidecarFoldersWhyRole)};
  folder.folder->browse.emplace();
  folder.folder->browse->path = "design/logos";
  folder.folder->browse->read_id = urnet::SidecarReadUnavailable;
  add("folder", folder);
  Snapshot sheet = held;
  sheet.sheet = SampleSheet();
  add("sheet", sheet);
  sheet.sheet->who = sheet.sheet->choices->front();
  sheet.sheet->folders = std::vector<std::string>{"docs"};
  sheet.sheet->path_error_id = urnet::SidecarFoldersPathTwice;
  sheet.sheet->can_save = true;
  sheet.sheet->note_ids->push_back(urnet::SidecarFoldersNoteAgents);
  sheet.sheet->state_id = "failed";
  sheet.sheet->error_id = urnet::SidecarFoldersErrorMoved;
  add("sheet-failed", sheet);
  Snapshot asks = held;
  asks.question.emplace();
  asks.question->id = 9;
  asks.question->act_id = urnet::SidecarFoldersActReset;
  asks.question->branch_name = "main";
  add("question", asks);
}
#endif

}  // namespace

void AddRepositoryFolders(Areas& areas) {
  areas.AddScreen(kRepositoryFolders, MakesScreen<RepositoryFoldersScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
