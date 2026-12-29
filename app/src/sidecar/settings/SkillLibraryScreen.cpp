// Skills (T87): SkillHub's library on this device, the person's own skills, and the report
// of the commands that ur bash is missing. Each stands on its own card with what went wrong
// with it. Nothing here goes on to a next step, so no button is filled.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/settings/Settings.hpp"
#include "sidecar/settings/SkillLibraryRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarSkillLibraryViewController;
using Snapshot = urnet::SidecarSkillLibrarySnapshot;
using Report = urnet::SidecarMissingCommandsReport;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// Words of the core's behind ours, which say what they are about.
std::string Because(const std::string& words, const std::string& reason) {
  return JoinFacts({words, Shown(reason)});
}

ReadWords Unread(const std::string& failed) {
  ReadWords words;
  words.failed = failed;
  return words;
}

std::string LibraryLine(int64_t count) {
  if (count <= 0) {
    return T_("skill_library_line_unknown",
              "New sessions can use guides from SkillHub, which agents open when their work needs "
              "one. This device searches them, and nobody at URnetwork read them.");
  }
  return Format(TN_("skill_library_line",
                    "New sessions can use {} guide from SkillHub, which agents open when their "
                    "work needs it. This device searches it, and nobody at URnetwork read it.",
                    "New sessions can use {} guides from SkillHub, which agents open when their "
                    "work needs one. This device searches them, and nobody at URnetwork read "
                    "them.",
                    static_cast<unsigned long>(count)),
                bot::CountText(count));
}

// Where the library is, "" for a state this version has no words for.
std::string LibraryPlace(const Snapshot& now) {
  const std::string& stateId = now.library_state_id;
  if (LibraryDownloadFailed(now))
    return T_("skill_library_failed_download", "Couldn’t download");
  if (stateId == urnet::SidecarSkillLibraryHere)
    return T_("storage_on_this_device", "On this device");
  if (LibraryIsDownloading(now)) return T_("skill_library_coming", "Downloading");
  if (stateId == urnet::SidecarSkillLibraryWaiting)
    return T_("skill_library_waiting", "Waiting for Wi-Fi");
  if (stateId == urnet::SidecarSkillLibraryDeleted)
    return T_("skill_library_not_here", "Not on this device");
  return {};
}

// All that a report says, word for word: each name with how often it was missing.
std::string ReportWords(const Report& report) {
  const auto counted = [](const std::string& name, int64_t count) {
    return Format(T_("bot_sessions_group_count", "{0} ({1})"), name, bot::CountText(count));
  };
  std::vector<std::string> facts;
  for (const auto& command : ValuesOf(report.commands))
    facts.push_back(counted(InSentence(command.name), command.count));
  if (0 < report.other_count) {
    facts.push_back(
        counted(T_("missing_commands_other", "Others, without their names"), report.other_count));
  }
  return JoinFacts(facts);
}

class SkillLibraryScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit SkillLibraryScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("skills_kind_skills", "Skills")) {
    for (Column* part : {&page_, &own_}) {
      part->set_margin(0);
      part->SetUnder(0);
    }
    page_.AddCard(libraryRead_);
    page_.AddTitle(T_("skills_own", "Your skills"));
    own_.AddCard(ownSaid_);
    own_.AddCard(ownRows_);
    page_.AddCard(ownRead_);
    page_.AddBlock(reportRead_);
    column().AddBlock(whole_);
    for (ReadBox* read : {&whole_, &libraryRead_, &ownRead_, &reportRead_})
      read->OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openSkillLibraryViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    static const Snapshot kNone;
    const Snapshot& now = snapshot ? *snapshot : kNone;
    const ReadView library = ReadViewFor(
        snapshot, Unread(T_("skill_library_alone_unread", "The skill library couldn’t be read.")));
    ReadView own = ReadViewFor(
        snapshot, Unread(T_("skills_own_failed", "Your skills couldn’t be read.")));
    const ReadWords unread = Unread(T_("missing_commands_failed",
                                       "The report of missing commands couldn’t be read."));
    const ReadView report = snapshot && snapshot->report_read
                                ? ReadViewOf(*snapshot->report_read, unread)
                                : UnavailableView(unread);
    const ReadView page = ViewOfCards({library, own, report});
    whole_.Show(page);
    if (page.body != ReadBody::Content) return;

    // each is drawn before it is shown: a row's role is settled once it is on the screen
    const bool hasLibrary = HasLibraryCard(now);
    DrawLibrary(now);
    libraryRead_.set_visible(hasLibrary);
    libraryRead_.Show(library);

    // both cards are of one read, so how old it is stands over the first
    if (hasLibrary) own.stale = Staleness::None;
    DrawOwn(now);
    ownRead_.Show(own);

    DrawReport(now);
    reportRead_.Show(report);
    Hear(now);
  }

 private:
  // Why the last act of this kind wasn't done, "" for nothing.
  static std::string Problem(const Snapshot& now, const std::string& act) {
    if (now.error_act_id != act) return {};
    if (act == urnet::SidecarSkillLibraryActRemoveSkill &&
        now.error_id == urnet::SidecarSkillLibraryErrorFailed)
      return Because(T_("skills_own_remove_failed", "The skill wasn’t removed. Try again."),
                     now.error_text);
    // a download has nothing to confirm
    if (act == urnet::SidecarSkillLibraryActUpdate &&
        now.error_id == urnet::SidecarStaleOffline)
      return T_("load_failed", "Couldn't load. Check your connection and try again.");
    return SkillLibraryErrorWords(now.error_id, now.error_text);
  }

  void DrawLibrary(const Snapshot& now) {
    const std::string place = LibraryPlace(now);
    std::vector<std::string> keys = {"switch"};
    if (!place.empty()) keys.push_back("place");
    library_.Show(keys, [&](Row& row, size_t index) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (index == 0) {
        row.SetTitle(T_("skill_library_title", "Skill library"));
        row.SetNote(LibraryLine(now.skill_count));
        row.SetCaution(Problem(now, urnet::SidecarSkillLibraryActSetOn));
        row.SetSwitch(now.library_on,
                      [this](bool on) { Act([on](const Controller& c) { c.setLibraryOn(on); }); });
        row.set_sensitive(now.can_set_library_on);
      } else {
        DrawPlace(row, now, place);
      }
    });
  }

  // Where it is, and the one thing that can be done about it.
  void DrawPlace(Row& row, const Snapshot& now, const std::string& place) {
    row.SetTitle(place);
    row.SetNote(now.library_state_id == urnet::SidecarSkillLibraryHere
                    ? JoinFacts({DayText(now.made_at_millis),
                                 0 < now.byte_count ? StoredSize(now.byte_count) : std::string()})
                    : std::string());
    std::string problem;
    for (const char* act :
         {urnet::SidecarSkillLibraryActDelete, urnet::SidecarSkillLibraryActBringBack,
          urnet::SidecarSkillLibraryActUpdate}) {
      if (problem.empty()) problem = Problem(now, act);
    }
    // the title says that it failed
    if (problem.empty() && LibraryDownloadFailed(now)) problem = Shown(now.problem_text);
    row.SetCaution(problem);
    const std::string erase = T_("delete", "Delete");
    switch (LibraryActOf(now)) {
      case LibraryAct::Delete:
        row.SetAction({erase, [this] { AskDelete(); }, true, now.can_delete});
        break;
      case LibraryAct::Download:
        row.SetAction({T_("models_pull", "Download"),
                       [this] { Act([](const Controller& c) { c.bringLibraryBack(); }); }, false,
                       now.can_bring_back});
        break;
      case LibraryAct::DownloadNow:
        row.SetAction({T_("auto_approvals_check_get", "Download now"),
                       [this] { Act([](const Controller& c) { c.updateLibrary(); }); }});
        break;
      case LibraryAct::None:
        row.SetValue({});
        break;
    }
    const bool menu = LibraryDeletesFromMenu(now);
    row.SetMore(menu ? "delete" : "",
                menu ? std::vector<Action>{{erase, [this] { AskDelete(); }, true}}
                     : std::vector<Action>{});
    row.SetBusy(now.deleting || now.bringing_back || now.updating);
  }

  void AskDelete() {
    Confirm(*this,
            {T_("skill_library_delete_title", "Delete the skill library?"),
             T_("skill_library_delete_body",
                "New sessions won’t use it, and you can download it again. Your own skills "
                "stay."),
             T_("delete", "Delete"), true},
            [this] { Act([](const Controller& c) { c.deleteLibrary(); }); });
  }

  void DrawOwn(const Snapshot& now) {
    const auto& skills = ValuesOf(now.own_skills);
    // on a card, as high as what stood in for it. What wasn't read is read again by itself, so
    // there is nothing to press
    ownSaid_.Show(!now.own_problem_text.empty()
                      ? Because(T_("skills_own_failed", "Your skills couldn’t be read."),
                                now.own_problem_text)
                  : skills.empty()
                      ? std::string(T_("skills_own_none", "No skills of your own yet"))
                      : std::string());
    std::vector<std::string> keys;
    for (const auto& skill : skills) keys.push_back(skill.key);
    ownRows_.Show(keys, [&](Row& row, size_t index) {
      const auto& skill = skills[index];
      row.ShowWhole();
      row.SetTitle(Shown(skill.name));
      row.SetCaution(now.error_key == skill.key
                         ? Problem(now, urnet::SidecarSkillLibraryActRemoveSkill)
                         : std::string());
      row.SetAction({T_("remove", "Remove"),
                     [this, key = skill.key, name = skill.name] { AskRemove(key, name); }, true,
                     !skill.removing});
      row.SetBusy(skill.removing);
    });
  }

  void AskRemove(const std::string& key, const std::string& name) {
    Confirm(*this,
            {Format(T_("models_remove_title", "Remove {}?"), InSentence(name)),
             T_("skills_own_remove_body",
                "It goes from all your devices, and your agents no longer find it. This can’t be "
                "undone."),
             T_("remove", "Remove"), true},
            [this, key] { Act([key](const Controller& c) { c.removeOwnSkill(key); }); });
  }

  void DrawReport(const Snapshot& now) {
    const auto& sent = ValuesOf(now.reports_sent);
    std::vector<std::string> keys = {"switch"};
    if (now.report_waiting) keys.push_back("waiting");
    const size_t before = keys.size();
    for (size_t i = 0; i < sent.size(); ++i)
      keys.push_back("sent/" + std::to_string(sent[i].sent_at_millis) + "/" + std::to_string(i));
    report_.Show(keys, [&](Row& row, size_t index) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (index == 0) {
        row.SetTitle(T_("missing_commands", "Missing commands"));
        row.SetNote(T_("missing_commands_line",
                       "When a script asks for a command we don’t have, tell URnetwork its name "
                       "and how often. Never the script."));
        row.SetCaution(Problem(now, urnet::SidecarSkillLibraryActSetReport));
        row.SetSwitch(now.report_on,
                      [this](bool on) { Act([on](const Controller& c) { c.setReportOn(on); }); });
        row.set_sensitive(now.can_set_report_on);
      } else if (index < before) {
        row.SetTitle(T_("missing_commands_waiting", "Waiting to be sent"));
        row.SetNote(ReportWords(*now.report_waiting));
      } else {
        const Report& report = sent[index - before];
        row.SetTitle(
            Format(T_("missing_commands_sent", "Sent {}"), DayText(report.sent_at_millis)));
        row.SetNote(ReportWords(report));
      }
    });
  }

  // What went wrong is heard once, wherever on the page it stands.
  void Hear(const Snapshot& now) {
    const std::string words = Problem(now, now.error_act_id);
    const std::string heard = now.error_act_id + "/" + now.error_key + "/" + words;
    if (std::exchange(heard_, heard) != heard && !words.empty()) Announce(*this, words);
  }

  std::string heard_;
  KeyedGroup library_;
  ReadBox libraryRead_{library_, 2};
  Column own_;
  MessageCard ownSaid_;  // that there are none, or why they can't be read
  KeyedGroup ownRows_;
  ReadBox ownRead_{own_, 1};
  KeyedGroup report_;
  ReadBox reportRead_{report_, 1};
  Column page_;
  ReadBox whole_{page_, 4};
};

#ifdef UR_DEVELOPER_SHELL
Report ReportOf(int64_t sentAtMillis, urnet::SidecarMissingCommandList commands, int64_t others) {
  Report report;
  report.sent_at_millis = sentAtMillis;
  report.commands = std::move(commands);
  report.other_count = others;
  return report;
}

// A device whose library is here, with two skills of the person's, and a report that is on.
Snapshot Sample() {
  constexpr int64_t kDayMillis = 24 * 60 * 60 * 1000;
  constexpr int64_t kThenMillis = 1'766'000'000'000;
  Snapshot now;
  now.version = 1;
  now.read = now.report_read = SampleRead<urnet::SidecarReadState>("content");
  now.library_state_id = urnet::SidecarSkillLibraryHere;
  now.library_on = now.can_set_library_on = now.can_delete = true;
  now.skill_count = 2233;
  now.made_at_millis = kThenMillis;
  now.byte_count = 52'400'000;
  now.own_skills = urnet::SidecarOwnSkillList{{"seed-order", "seed-order", false},
                                              {"tide-tables", "tide-tables", false}};
  now.report_on = now.can_set_report_on = true;
  now.report_waiting = ReportOf(0, {{"xmllint", 3}, {"tac", 1}}, 2);
  now.reports_sent = urnet::SidecarMissingCommandsReportList{
      ReportOf(kThenMillis - kDayMillis, {{"xmllint", 12}, {"units", 1}}, 0),
      ReportOf(kThenMillis - 4 * kDayMillis, {{"cal", 2}}, 0)};
  return now;
}

// As a device is at first: nobody wanted the library, and nothing is reported.
Snapshot SampleFirst() {
  Snapshot now = Sample();
  now.library_state_id = urnet::SidecarSkillLibraryDeleted;
  now.library_on = now.can_delete = now.report_on = false;
  now.can_bring_back = true;
  now.skill_count = now.made_at_millis = now.byte_count = 0;
  now.own_skills.reset();
  now.report_waiting.reset();
  now.reports_sent.reset();
  return now;
}

// On its way here, where a person turned it on.
Snapshot SampleOnItsWay(const char* stateId) {
  Snapshot now = SampleFirst();
  now.library_state_id = stateId;
  now.library_on = now.can_delete = true;
  now.can_bring_back = false;
  return now;
}

// Nothing was read, for a reason of the sdk's.
Snapshot SampleUnread(const std::string& errorId) {
  Snapshot now;
  now.version = 1;
  now.read = SampleRead<urnet::SidecarReadState>("unavailable");
  now.read->error_id = errorId;
  now.report_read = now.read;
  return now;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const char* name, Snapshot sample) {
    areas.AddPreview(
        name, {Section::Account, {}, MakesSample<SkillLibraryScreen>(std::move(sample))});
  };
  add("skills", Sample());
  add("skills-first", SampleFirst());
  add("skills-coming", SampleOnItsWay(urnet::SidecarSkillLibraryComing));
  Snapshot waiting = SampleOnItsWay(urnet::SidecarSkillLibraryWaiting);
  waiting.can_update = true;
  add("skills-waiting", waiting);
  Snapshot heldUp = SampleOnItsWay(urnet::SidecarSkillLibraryComing);
  heldUp.can_update = true;
  heldUp.problem_text = "the answer ended early";
  add("skills-held-up", heldUp);
  heldUp.updating = true;
  heldUp.can_update = false;
  add("skills-trying-again", heldUp);
  waiting.updating = true;
  waiting.can_update = false;
  add("skills-waited", waiting);
  Snapshot browser = SampleFirst();
  browser.library_state_id = urnet::SidecarSkillLibraryNone;
  browser.can_set_library_on = browser.can_bring_back = false;
  add("skills-no-library", browser);

  Snapshot loading;
  loading.version = 1;
  loading.read = loading.report_read = SampleRead<urnet::SidecarReadState>("loading");
  add("skills-loading", loading);
  Snapshot offline = Sample();
  offline.read = SampleRead<urnet::SidecarReadState>("content", "offline", true);
  offline.report_read = SampleRead<urnet::SidecarReadState>("failed", "none", true);
  add("skills-report-unread", offline);
  Snapshot own = Sample();
  own.own_skills.reset();
  own.own_problem_text = "the repository is still on its way";
  add("skills-own-unread", own);
  add("skills-older", SampleUnread(urnet::SidecarViewUpdateRequired));

  Snapshot unsaved = Sample();
  unsaved.error_act_id = urnet::SidecarSkillLibraryActSetOn;
  unsaved.error_id = urnet::SidecarStaleOffline;
  add("skills-unsaved", unsaved);
  Snapshot unremoved = Sample();
  unremoved.error_act_id = urnet::SidecarSkillLibraryActRemoveSkill;
  unremoved.error_key = "tide-tables";
  unremoved.error_id = urnet::SidecarSkillLibraryErrorFailed;
  unremoved.error_text = "the repository is <b>locked</b>";
  add("skills-unremoved", unremoved);
}
#endif

}  // namespace

std::string SkillLibraryErrorWords(const std::string& id, const std::string& text) {
  if (id.empty()) return {};
  // that ur is older, and why the person's storage can't be used now
  if (const std::string line = ReadErrorLine(id, {}); !line.empty()) return line;
  if (id == urnet::SidecarStaleOffline)
    return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
  if (id == urnet::SidecarViewNotBuilt) return UnavailableLine({});
  if (id == urnet::SidecarSkillLibraryErrorNotAllowed)
    return T_("skill_library_error_agent",
              "An agent started this app, so it can’t change this. Close the app and open it "
              "yourself, then try again.");
  if (id == urnet::SidecarSkillLibraryErrorGone)
    return T_("bot_agent_gone", "This is no longer available");
  return Because(T_("go_app_error_failed", "That didn’t work."), text);
}

void AddSkillLibrary(Areas& areas) {
  areas.AddScreen("skills", MakesScreen<SkillLibraryScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::settings
