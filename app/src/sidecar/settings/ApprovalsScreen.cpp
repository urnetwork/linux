// Pending approvals: what waits for this device's decision, and one of them whole.
// What it does stands before its decisions, which stay in view under it.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <string>
#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AgentAccessWords.hpp"
#include "sidecar/account/RepoAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/settings/ApprovalFiles.hpp"
#include "sidecar/settings/ApprovalLines.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/Settings.hpp"
#include "sidecar/settings/ToConfirm.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarApprovalsViewController;
using Snapshot = urnet::SidecarApprovalsSnapshot;
using Item = urnet::SidecarApprovalRow;
using Detail = urnet::SidecarApprovalDetail;
using Field = urnet::SidecarApprovalField;

std::string Name(const std::string& name) { return SanitizeExternalDisplayText(name); }

// What a row says it is about: somebody's own words, on one line and never so long that
// the row's age is lost under them.
std::string SubjectOf(const std::string& subject) {
  constexpr size_t kMostLetters = 60;
  Glib::ustring line = Name(subject);
  for (const char* space : {"\n", "\t"}) {
    for (size_t at; (at = line.find(space)) != Glib::ustring::npos;) line.replace(at, 1, " ");
  }
  if (line.size() > kMostLetters) line = line.substr(0, kMostLetters - 1) + "…";
  return InSentence(line);
}

// Whether the agent read something from outside, as an access request says it: a line
// where the others have a warning.
bool IsTainted(const Field& field) {
  return field.label_id == urnet::SidecarApprovalFieldTainted && field.text == "true";
}

// What the item warns of. What one of its events warns of stands with the event.
std::vector<ApprovalSentence> WarningsOf(const Detail& detail) {
  std::vector<ApprovalSentence> warnings = ApprovalSentencesOf(detail.warnings);
  if (detail.agent && detail.agent->agent_name.empty())
    warnings.insert(warnings.begin(),
                    ApprovalSentence{T_("agent_access_agent_unknown",
                                        "This device doesn't know this session"),
                                     {}});
  const auto& fields = ValuesOf(detail.fields);
  if (std::any_of(fields.begin(), fields.end(), IsTainted)) {
    warnings.insert(
        warnings.begin(),
        ApprovalSentence{ApprovalNoteWords(urnet::SidecarApprovalNoteRequestReadOutside, {}), {}});
  }
  return warnings;
}

bool OfCalendar(const Detail& detail) { return detail.action_id == "calendar_write"; }

// The item's lines, or those that say to support which item it was: a proposal's id is
// one of them.
std::vector<ApprovalLine> LinesOf(const ApprovalFields& fields, bool support,
                                  bool calendar = false) {
  urnet::SidecarApprovalFieldList chosen;
  for (const Field& field : ValuesOf(fields)) {
    if ((field.label_id == urnet::SidecarApprovalFieldProposal) == support) chosen.push_back(field);
  }
  return ApprovalLinesOf(chosen, calendar);
}

void AddLine(std::vector<ApprovalLine>& lines, const char* label, const std::string& value,
             bool code = false) {
  if (!value.empty()) lines.push_back({label, {ApprovalLine::Value{value, code}}});
}

using Access = urnet::SidecarApprovalAccess;

// Who asks, by address or by device, and "" where the network has a name for neither.
std::string AsksOf(const Access& access) {
  return Name(access.person_name.empty() ? access.device_name : access.person_name);
}

// Whether the names say it: the request's own lines have ids, and stay where they don't.
bool IsNamed(const Detail& detail) {
  return detail.access && !AsksOf(*detail.access).empty() && !detail.access->project_name.empty();
}

// Whether one of the request's own lines says what a named access says better. One that this
// version has no words for stays as the core wrote it.
bool SaysAccess(const Detail& detail, const Field& field) {
  if (!IsNamed(detail)) return false;
  if (field.label_id == urnet::SidecarApprovalFieldAccess)
    return !account::RepoAccessText(detail.access->access_id).empty();
  // a device's name doesn't say whose it is: the person's id stays, which nothing else has then
  if (field.label_id == urnet::SidecarApprovalFieldFor) return !detail.access->person_name.empty();
  for (const char* label : {urnet::SidecarApprovalFieldTarget, urnet::SidecarApprovalFieldUntil,
                            urnet::SidecarApprovalFieldReason}) {
    if (field.label_id == label) return true;
  }
  return false;
}

// What a teammate asks for in a repository. The reason is their own words, never a link.
void AddAccess(std::vector<ApprovalLine>& lines, const Access& access) {
  AddLine(lines, T_("approval_field_repository", "Repository"), Name(access.project_name));
  AddLine(lines, T_("approval_field_access", "Access"),
          JoinFacts({account::RepoAccessText(access.access_id),
                     access.one_device ? Format(T_("repo_access_one_device", "Only on {}"),
                                                InSentence(Name(access.device_name)))
                                       : ""}));
  if (access.reason.empty()) return;
  ApprovalLine reason{T_("approval_field_reason", "Reason"),
                      {ApprovalLine::Value{"“" + Name(access.reason) + "”"}}};
  reason.under = true;
  lines.push_back(std::move(reason));
}

// What the person has there now, which an approval ends. Empty for nothing.
std::vector<ApprovalSentence> ReplacesOf(const Access& access) {
  if (!access.replaces) return {};
  const std::string text = account::RepoAccessText(access.replaces_access_id);
  const std::string has = text.empty() ? Name(access.replaces_access_id) : text;
  std::vector<ApprovalSentence> sentences;
  sentences.push_back(
      {access.replaces_until_millis == 0
           ? Format(T_("repo_access_replaces_theirs_open",
                       "They have access now: {}, with no end. If you approve, the new access "
                       "replaces it."),
                    InSentence(has))
           : Format(T_("repo_access_replaces_theirs",
                       "They have access now: {0}, until {1}. If you approve, the new access "
                       "replaces it."),
                    InSentence(has),
                    InSentence(account::DayAndTime(access.replaces_until_millis))),
       {}});
  if (access.replaces_more)
    sentences.push_back(
        {T_("repo_access_replaces_less", "They would have less than they have now."), {}});
  return sentences;
}

using SessionAsk = urnet::SidecarApprovalAgent;

// A teammate's request for one of the person's sessions. What it asks is `detail.agent`:
// without that there is nothing to say yes to.
bool AsksSession(const Detail& detail) {
  return detail.kind_id == urnet::SidecarApprovalKindAgentRequest ||
         detail.action_id == urnet::SidecarApprovalKindAgentRequest;
}

// Whether one of the request's own lines says what the page says better.
bool SaysSession(const Detail& detail, const Field& field) {
  if (!detail.agent) return false;
  if (field.label_id == urnet::SidecarApprovalFieldAccess)
    return !account::AgentLevelText(detail.agent->level_id).empty();
  if (field.label_id == urnet::SidecarApprovalFieldUntil) return detail.agent->until_millis > 0;
  return field.label_id == urnet::SidecarApprovalFieldReason && !detail.agent->reason.empty();
}

// What a teammate asks for in a session: yes or no to all of it. The reason is their own
// words, never a link.
void AddSession(std::vector<ApprovalLine>& lines, const SessionAsk& agent) {
  AddLine(lines, T_("agent_access_agent", "Session"), Name(agent.agent_name));
  const std::string level = account::AgentLevelText(agent.level_id);
  AddLine(lines, T_("approval_field_access", "Access"),
          level.empty() ? Name(agent.level_id) : level);
  if (!agent.limit_text.empty()) {
    ApprovalLine limit{T_("agent_access_limit", "Spending limit"),
                       {ApprovalLine::Value{Name(agent.limit_text)},
                        ApprovalLine::Value{T_("agent_access_limit_note_yours",
                                               "Only AI models that you pay for by use cost "
                                               "money here. Models on your plans aren't used "
                                               "for them.")}}};
    limit.under = true;
    lines.push_back(std::move(limit));
  }
  AddLine(lines, T_("approval_field_until", "Until"),
          agent.until_millis > 0 ? account::DayAndTime(agent.until_millis) : std::string());
  if (agent.reason.empty()) return;
  ApprovalLine reason{T_("approval_field_reason", "Reason"),
                      {ApprovalLine::Value{"“" + Name(agent.reason) + "”"}}};
  reason.under = true;
  lines.push_back(std::move(reason));
}

// What stands directly over Approve: what they have now, which it ends, and what the session
// does and doesn't do for them. The second only a look alone goes without.
std::vector<ApprovalSentence> SessionTermsOf(const SessionAsk& agent) {
  std::vector<ApprovalSentence> terms;
  if (agent.replaces)
    terms.push_back({Format(T_("agent_access_replaces_theirs",
                               "They have access until {}. If you approve, the new access "
                               "replaces it."),
                            InSentence(account::DayAndTime(agent.replaces_until_millis))),
                     {}});
  if (agent.is_copied) terms.push_back({account::AgentCopyAsked(agent.harness_name), {}});
  if (agent.level_id != urnet::SidecarAgentLevelLook)
    terms.push_back({account::AgentCantYours(), {}});
  return terms;
}

// What the request holds, between what it is and how it came.
std::vector<ApprovalLine> AboutOf(const Detail& detail) {
  std::vector<ApprovalLine> lines;
  if (IsNamed(detail)) AddAccess(lines, *detail.access);
  if (detail.agent) AddSession(lines, *detail.agent);
  AddLine(lines, T_("approval_field_act", "Action"),
          UnnamedApprovalAct(detail.kind_id, detail.action_id));
  if (detail.template_ || detail.use_count > 1)
    AddLine(lines, T_("settings_approval_uses", "Number of uses"), CountText(detail.use_count));
  ApprovalFields fields = detail.fields;
  if (fields)
    fields->erase(std::remove_if(fields->begin(), fields->end(),
                                 [&](const Field& field) {
                                   return SaysAccess(detail, field) || SaysSession(detail, field);
                                 }),
                  fields->end());
  for (ApprovalLine& line : LinesOf(fields, false, OfCalendar(detail)))
    lines.push_back(std::move(line));
  if (detail.asks_presence) {
    AddLine(lines, T_("approval_field_confirm", "Confirmation"),
            T_("other_device_presence_required", "Presence check required"));
  }
  // who asks stands in the first line, but where the session has no name to say there
  const std::string person = detail.agent && detail.agent->agent_name.empty()
                                 ? Name(detail.agent->person_name)
                                 : std::string();
  AddLine(lines, T_("device", "Device"), JoinFacts({person, Name(detail.device_name)}));
  if (detail.at_millis)
    AddLine(lines, T_("approval_field_raised", "Requested"), AgoText(detail.at_millis));
  return lines;
}

// The name that a new device gave itself, and whose it is said to be.
std::vector<ApprovalLine> ClaimsOf(const Detail& detail) {
  std::vector<ApprovalLine> lines;
  AddLine(lines, T_("name_label", "Name"), Name(detail.claimed_device_name));
  AddLine(lines, T_("approval_claims_whose", "Whose device"),
          detail.claimed_member_mine ? T_("approval_claims_yours", "It’s yours")
                                     : SanitizeExternalDisplayText(detail.claimed_member_email));
  return lines;
}

// An id tells a person nothing, and says to support which item it was.
std::vector<ApprovalLine> IdsOf(const Detail& detail) {
  std::vector<ApprovalLine> lines;
  AddLine(lines, T_("settings_approval_id", "Approval ID"), detail.approval_id, true);
  AddLine(lines, T_("approval_field_device_id", "Device ID"), detail.device_id, true);
  AddLine(lines, T_("team_people_member_id", "Member ID"), detail.member_id, true);
  for (ApprovalLine& line : LinesOf(detail.fields, true)) lines.push_back(std::move(line));
  for (ApprovalLine& line : ApprovalLinesOf(detail.support_fields))
    lines.push_back(std::move(line));
  return lines;
}

// All that the page says of the item, and nothing of what the person did there or of how
// long ago it was: the same request read again stays read.
std::string RequestOf(const Detail& detail) {
  std::string request;
  const auto add = [&request](const std::string& part) {
    request += std::to_string(part.size()) + ":" + part;
  };
  for (const std::string& part :
       {detail.key, detail.kind_id, detail.action_id, detail.approval_id, detail.device_id,
        detail.member_id, detail.device_name, detail.safety_number, detail.text}) {
    add(part);
  }
  add(std::to_string(detail.template_ ? 0 : detail.use_count));
  add(ApprovalDigest(ApprovalSentencesOf(detail.meanings)));
  add(ApprovalDigest(WarningsOf(detail)));
  add(ApprovalDigest(ApprovalLinesOf(detail.fields)));
  add(ApprovalDigest(ApprovalLinesOf(detail.support_fields)));
  if (detail.access) {
    const Access& access = *detail.access;
    for (const std::string& part :
         {access.person_name, access.device_name, access.project_name, access.access_id,
          access.reason})
      add(part);
    add(std::to_string(access.asked_until_millis));
    add(access.one_device ? "one" : "all");
    add(ApprovalDigest(ReplacesOf(access)));
  }
  if (detail.agent) {
    const SessionAsk& agent = *detail.agent;
    for (const std::string& part : {agent.agent_name, agent.person_name, agent.device_name,
                                    agent.level_id, agent.limit_text, agent.reason})
      add(part);
    add(std::to_string(agent.until_millis));
    add(agent.replaces_level_id);
    add(ApprovalDigest(SessionTermsOf(agent)));
  }
  for (const auto& event : ValuesOf(detail.events)) {
    add(event.operation_id);
    add(event.title);
    add(ApprovalDigest(ApprovalLinesOf(event.fields)));
    add(ApprovalDigest(ApprovalSentencesOf(event.warnings)));
  }
  for (const auto& worker : ValuesOf(detail.workers)) add(worker.device_id);
  add(account::LetsPersonIn(detail));
  return request;
}

class ApprovalsScreen : public ListScreen<Controller, Snapshot, Item> {
 public:
  // `planRequests`: what members ask an admin to buy (T66), which the network's billing
  // holds and this page's read does not.
  explicit ApprovalsScreen(const ScreenContext& context, const Areas::Part& planRequests = {})
      : ListScreen(context, T_("settings_pending_approvals", "Pending approvals")),
        toConfirm_(context) {
    head().AddCard(outcome_);
    head().AddCard(ways_);
    head().AddCard(toConfirm_);
    if (planRequests) head().AddBlock(*planRequests(*this, this->context()));
    // what a session answered a teammate, over the requests: its own page has all of it
    head().AddCard(answers_);
    head().AddBlock(read());
    list().MakeCards([this](Row& row, const Item& item) {
      row.SetTitle(ApprovalTitle(item.kind_id, item.action_id));
      row.SetNote(JoinFacts(
          {UnnamedApprovalAct(item.kind_id, item.action_id), SubjectOf(item.subject),
           SubjectOf(item.device_name), item.at_millis ? AgoText(item.at_millis) : "",
           item.retired ? ApprovalRetiredWords() : std::string(),
           item.answer_unsent ? ApprovalOutcome(urnet::SidecarApprovalsOutcomeUnsent, {}, {})
                              : std::string(),
           item.refused ? T_("approval_refused_here", "This device can’t approve this") : ""}));
      row.SetGo();
      row.SetSelected(item.key == openKey());
      row.OnPress([this, key = item.key] { Act([key](const Controller& c) { c.open(key); }); });
    });
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };

    inner().AddCard(innerOutcome_);
    inner().AddCard(innerWays_);
    inner().AddBlock(meanings_);
    // before what they are about, so they are read first
    inner().AddBlock(warnings_);
    inner().AddCard(about_);
    hoursTitle_ = inner().AddTitle(T_("repo_access_how_long", "For how long"));
    inner().AddCard(hours_);
    claimsNote_ = inner().AddNote(T_(
        "approval_claims_note", "The request says this about the device. Nobody has checked it."));
    inner().AddCard(claims_);
    safetyTitle_ = inner().AddTitle(T_("team_wait_number", "Safety number"));
    inner().AddCard(safety_);
    inner().AddCard(compare_);
    inner().AddCard(text_);
    inner().AddBlock(files_);
    inner().AddBlock(events_);
    workersTitle_ = inner().AddTitle(T_("approval_old_devices", "Devices to remove"));
    inner().AddCard(workers_);
    inner().AddBlock(reasons_);
    // the last over the buttons: the yes is for the person too
    letsIn_ = MakeParagraph({});
    inner().AddBlock(*letsIn_);
    idsTitle_ = inner().AddTitle(T_("approval_for_support", "For support"));
    inner().AddCard(ids_);
    SetFootRequestEnd(*idsTitle_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openApprovalsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ReadWords words{T_("settings_approvals_empty", "Nothing waits for your approval."),
                    T_("approvals_failed", "Couldn’t load approvals.")};
    words.emptyMustBeNew = true;
    ShowRows(snapshot, words);
    ShowAnswers(snapshot);
    // the one request that the page was opened for, once; one that went meanwhile is told of
    if (snapshot && snapshot->read && WasRead(*snapshot->read) &&
        !std::exchange(started_, true) && !route().argument.empty())
      Act([key = std::string(urnet::SidecarApprovalKindRequest) + ":" + route().argument](
              const Controller& c) { c.open(key); });
    const bool notUnlocked =
        snapshot && snapshot->outcome_id == urnet::SidecarApprovalsOutcomeUnlock;
    const std::string outcome =
        notUnlocked ? ApprovalUnlockWords(snapshot->outcome_unlock_id)
        : snapshot
            ? ApprovalOutcome(snapshot->outcome_id, snapshot->outcome_text, snapshot->closed_id)
            : "";
    PasswordRefused(notUnlocked && snapshot->outcome_unlock_id == urnet::SidecarUnlockNotInstalled);
    if (snapshot && snapshot->detail && snapshot->detail->asks_unlock) AsksPassword(true);
    const Action dismiss{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissOutcome(); }); }};
    outcome_.Show(outcome, dismiss);
    ShowWays(ways_, snapshot);
    OpenLoss(snapshot);
    if (!snapshot || !snapshot->detail) {
      shown_ = 0;
      ShowFoot({});
      SetFootWarning({});
      SetFootRequest({});
      CloseInner();
      return;
    }
    innerOutcome_.Show(outcome, dismiss);
    ShowWays(innerWays_, snapshot);
    ShowDetail(*snapshot->detail, snapshot->deciding_id);
  }

 private:
  // What a person can do where this computer couldn't ask for its unlock. The request waits.
  void ShowWays(KeyedGroup& group, const Snapshot* snapshot) {
    std::vector<std::string> ways;
    if (snapshot) {
      for (const auto& way : ValuesOf(snapshot->outcome_unlock_ways))
        if (!UnlockWayWords(way).empty()) ways.push_back(way);
    }
    group.Show(ways, [&](Row& row, size_t at) {
      const std::string way = ways[at];
      row.ShowWhole();
      row.SetTitle(UnlockWayWords(way));
      if (way == urnet::SidecarUnlockWayKey) {
        row.SetGo();
        row.OnPress([this] { context().open(Route{"privacy"}); });
      } else if (way == urnet::SidecarUnlockWayBrowser) {
        row.SetGo();
        row.OnPress([this] { ext_launch::OpenUri("https://ur.io"); });
      }
    });
  }

  // Nothing was signed, since files would open on no device any more: the removal's own page
  // shows which, and asks again. Told before that page opens, so that coming back doesn't
  // open it once more.
  void OpenLoss(const Snapshot* snapshot) {
    const bool loses =
        snapshot && snapshot->outcome_id == urnet::SidecarApprovalsOutcomeLosesFiles;
    const bool wasOpened = std::exchange(lossOpened_, loses);
    if (!loses || wasOpened) return;
    Act([](const Controller& c) { c.dismissOutcome(); });
    context().open(Route{"other_devices",
                         snapshot->outcome_alarm_id + "/" + snapshot->outcome_device_key});
  }

  // One row for each answer that waits for the person's word. It opens the session's page,
  // where the whole answer is read before it goes out: nothing is sent from here.
  void ShowAnswers(const Snapshot* snapshot) {
    static const std::vector<urnet::SidecarTeamAgentWaitingAnswer> none;
    const auto& answers = snapshot ? ValuesOf(snapshot->answers) : none;
    std::vector<std::string> keys;
    for (const auto& answer : answers) keys.push_back(answer.id);
    answers_.Show(keys, [&](Row& row, size_t at) {
      const auto& answer = answers[at];
      row.ShowWhole();
      row.SetTitle(Format(T_("agent_access_answer_ready", "{0} has an answer for {1}"),
                          InSentence(account::OneLineOf(answer.agent_name)),
                          account::AgentPerson(answer.person_name, {})));
      row.SetGo();
      row.OnPress(
          [this, name = answer.agent_name] { context().open(bot::AgentRoute(name)); });
    });
    // "Nothing waits" is not so then
    if (!answers.empty() && snapshot->read &&
        snapshot->read->state == urnet::SidecarReadEmpty)
      read().set_visible(false);
  }

  void ShowDetail(const Detail& detail, const std::string& deciding) {
    const bool idle = deciding.empty();
    std::vector<ApprovalSentence> meanings = ApprovalSentencesOf(detail.meanings);
    if (IsNamed(detail))
      meanings.insert(meanings.begin(),
                      {Format(T_("repo_access_wants", "{0} asks for access to {1}"),
                              InSentence(AsksOf(*detail.access)),
                              InSentence(Name(detail.access->project_name))),
                       {}});
    if (detail.agent && !detail.agent->agent_name.empty())
      meanings.insert(
          meanings.begin(),
          {Format(T_("agent_access_wants", "{0} asks to use your session {1}"),
                  account::AgentPerson(detail.agent->person_name, detail.agent->device_name),
                  InSentence(account::OneLineOf(detail.agent->agent_name))),
           {}});
    meanings_.Show(meanings);
    warnings_.Show(WarningsOf(detail));
    about_.Show(AboutOf(detail));
    ShowHours(detail, idle);
    const std::vector<ApprovalLine> claims = ClaimsOf(detail);
    claimsNote_->set_visible(!claims.empty());
    claims_.Show(claims);
    safety_.Show(detail.safety_number);
    safetyTitle_->set_visible(!detail.safety_number.empty());
    compare_.Show(
        detail.asks_compare ? std::vector<std::string>{"compare"} : std::vector<std::string>{},
        [&](Row& row, size_t) {
          row.SetTitle(
              T_("team_wait_compare", "I compared the safety number with the other device."));
          row.ShowWhole();
          row.SetSwitch(detail.compared, [this, version = detail.version](bool on) {
            Act([version, on](const Controller& c) { c.setCompared(version, on); });
          });
          row.SetSaving(!idle);
        });
    // the core's own English, where the parts don't say all of it
    text_.Show(detail.worded ? std::string() : SanitizeExternalDisplayText(detail.text));
    files_.Show(detail.approval_id, detail.files);
    ShowEvents(detail, idle);
    ShowWorkers(ValuesOf(detail.workers));
    const std::string letsIn =
        detail.offers_approve ? account::LetsPersonIn(detail) : std::string();
    letsIn_->set_text(letsIn);
    letsIn_->set_visible(!letsIn.empty());
    const std::vector<ApprovalLine> ids = IdsOf(detail);
    ids_.Show(ids);
    idsTitle_->set_visible(!ids.empty());
    SetFootRequest(detail.offers_approve ? RequestOf(detail) : "");
    ShowDecisions(detail, deciding);
    shown_ = detail.version;
    OpenInner(detail.key, ApprovalTitle(detail.kind_id, detail.action_id),
              [this] { Act([](const Controller& c) { c.closeDetail(); }); });
    ShowWarningOverApprove(detail);
  }

  // As long as was asked, or less: more is never offered, and neither is another access.
  void ShowHours(const Detail& detail, bool idle) {
    std::vector<int64_t> hours;
    if (detail.access) {
      hours.push_back(0);
      if (detail.offers_approve)
        for (const int64_t each : ValuesOf(detail.access->hour_choices)) hours.push_back(each);
    }
    std::vector<std::string> keys;
    for (const int64_t each : hours) keys.push_back(std::to_string(each));
    hoursTitle_->set_visible(!keys.empty());
    hours_.Show(keys, [&](Row& row, size_t at) {
      const int64_t each = hours[at], until = detail.access->asked_until_millis;
      row.ShowWhole();
      row.SetTitle(each != 0    ? account::RepoAccessHours(each)
                   : until == 0 ? account::RepoAccessEnd(0)
                                : Format(T_("repo_access_as_asked", "As asked, until {}"),
                                         InSentence(account::DayAndTime(until))));
      if (hours.size() < 2) return;
      row.SetChoice(each == detail.access->hours);
      row.OnPress([this, each, version = detail.version] {
        Act([version, each](const Controller& c) { c.setAccessHours(version, each); });
      });
      row.set_sensitive(idle);
    });
  }

  // An event far down warns there too, while the page goes on past the window.
  void ShowWarningOverApprove(const Detail& detail) {
    std::vector<ApprovalSentence> warnings;
    if (detail.offers_approve) {
      warnings = WarningsOf(detail);
      for (const auto& event : ValuesOf(detail.events)) {
        for (ApprovalSentence& sentence : ApprovalSentencesOf(event.warnings)) {
          const auto same = [&sentence](const ApprovalSentence& held) {
            return held.words == sentence.words;
          };
          if (std::none_of(warnings.begin(), warnings.end(), same))
            warnings.push_back(std::move(sentence));
        }
      }
    }
    SetFootWarning(ApprovalWordsOf(warnings));
  }

  // A calendar write's events, each a card of its own with the switch that says
  // whether it goes. A new version of the item makes them anew.
  void ShowEvents(const Detail& detail, bool idle) {
    const auto& events = ValuesOf(detail.events);
    events_.set_visible(!events.empty());
    const bool choose = detail.offers_approve && events.size() > 1;
    if (openKey() != detail.key || shown_ != detail.version || eventRows_.size() != events.size()) {
      while (auto* child = events_.get_first_child()) events_.remove(*child);
      eventRows_.clear();
      for (const auto& event : events) {
        auto* card = Gtk::make_managed<Group>();
        auto* row =
            Gtk::make_managed<Row>(event.title.empty() ? T_("none", "None") : Name(event.title));
        row->ShowWhole();
        row->SetNote(ApprovalOperation(event.operation_id));
        card->Add(*row);
        const auto sentences = ApprovalSentencesOf(event.warnings);
        if (!sentences.empty()) {
          auto* warnings = Gtk::make_managed<ApprovalSentences>(true);
          warnings->Show(sentences);
          card->AddBlock(*warnings);
        }
        const auto lines = ApprovalLinesOf(event.fields, true);
        if (!lines.empty()) card->AddBlock(*MakeApprovalLines(lines));
        events_.append(*card);
        eventRows_.push_back(row);
      }
    }
    for (size_t i = 0; i < events.size(); ++i) {
      if (choose) {
        eventRows_[i]->SetSwitch(events[i].on, [this, index = events[i].index](bool on) {
          Act([index, on](const Controller& c) { c.setEventOn(index, on); });
        });
      }
      eventRows_[i]->SetSaving(!idle);
    }
  }

  void ShowWorkers(const std::vector<urnet::SidecarApprovalWorker>& workers) {
    std::vector<std::string> keys;
    for (const auto& worker : workers) keys.push_back(worker.device_id);
    workersTitle_->set_visible(!keys.empty());
    workers_.Show(keys, [&workers](Row& row, size_t index) {
      const auto& worker = workers[index];
      row.SetTitle(worker.device_id);
      row.ShowWhole();
      row.SetNote(Format(T_("approval_device_added", "Added {}"),
                         InSentence(AgoText(worker.admitted_at_millis))));
    });
  }

  void Decide(int64_t version, const char* decision) {
    // the version goes with it, so a decision is of what the person read
    Act([version, decision = std::string(decision)](const Controller& c) {
      c.decide(version, decision);
    });
  }

  void ShowDecisions(const Detail& detail, const std::string& deciding) {
    const bool idle = deciding.empty();
    const int64_t version = detail.version;
    // a request for a session whose facts aren't there takes no yes, whatever else is said of it
    const bool offers = detail.offers_approve && (!AsksSession(detail) || detail.agent);
    const FootButton deny{ButtonKind::Secondary,
                          {T_("bot_run_deny", "Deny"),
                           [this, version] { Decide(version, urnet::SidecarDecisionDeny); }, false,
                           detail.can_deny && idle},
                          deciding == urnet::SidecarDecisionDeny};
    const auto approves = detail.mail_session ? T_("approval_mail_send_one", "Send only this one")
                                             : T_("bot_run_approve", "Approve");
    const FootButton approve{detail.mail_session ? ButtonKind::Secondary : ButtonKind::Primary,
                             {approves,
                              [this, version, unlocks = detail.asks_unlock] {
                                if (unlocks && !CanAskPassword()) return;
                                Decide(version, urnet::SidecarDecisionApprove);
                              },
                              false,
                              detail.can_approve && idle,
                              {},
                              true},
                             deciding == urnet::SidecarDecisionApprove};
    const FootButton revoke{
        ButtonKind::Primary,
        {T_("agent_prefs_revoke", "Revoke"),
         [this, version, hint = detail.sign_out_hint_id] { AskRevoke(version, hint); }, true, idle},
        deciding == urnet::SidecarDecisionRevoke};
    std::vector<FootButton> buttons;
    if (detail.can_revoke) {
      if (detail.can_deny) {
        buttons.push_back(deny);
      } else if (offers) {
        buttons.push_back(approve);
        buttons.back().kind = ButtonKind::Secondary;
      }
      buttons.push_back(revoke);
    } else {
      if (detail.can_deny) buttons.push_back(deny);
      if (offers) buttons.push_back(approve);
      if (offers && detail.mail_session) {
        FootButton session = approve;
        session.kind = ButtonKind::Primary;
        session.action.label = T_("burner_send", "Send");
        session.action.run = [this, version, unlocks = detail.asks_unlock] {
          if (unlocks && !CanAskPassword()) return;
          Decide(version, urnet::SidecarDecisionMailSession);
        };
        session.busy = deciding == urnet::SidecarDecisionMailSession;
        buttons.push_back(std::move(session));
      }
    }
    std::vector<ApprovalSentence> reasons = ApprovalReasonsOf(detail);
    // the buttons stay what they are: whether it can be decided is the core's
    if (detail.retired) reasons.insert(reasons.begin(), {ApprovalRetiredWords(), {}});
    // what an approval takes from the person stands over the button that does it
    if (detail.access && detail.offers_approve) {
      std::vector<ApprovalSentence> replaces = ReplacesOf(*detail.access);
      reasons.insert(reasons.begin(), replaces.begin(), replaces.end());
    }
    if (detail.agent && offers) {
      std::vector<ApprovalSentence> terms = SessionTermsOf(*detail.agent);
      reasons.insert(reasons.begin(), terms.begin(), terms.end());
    }
    // the system's prompt, which follows Approve, has the same code
    if (detail.asks_unlock && detail.offers_approve) {
      const std::string ask = ApprovalAskWords(
          detail.unlock_code, detail.asks_key && (deciding == urnet::SidecarDecisionApprove ||
                                                   deciding == urnet::SidecarDecisionMailSession));
      if (!ask.empty()) reasons.push_back({ask, {}});
    }
    ShowReasons(std::move(reasons), buttons);
  }

  // Why this device takes no approval of it stands where Approve would be, over what is
  // there instead. What a reason is about stands in the page, and so do all of them where
  // nothing can be decided here.
  void ShowReasons(std::vector<ApprovalSentence> reasons, const std::vector<FootButton>& buttons) {
    ShowFoot(buttons, ApprovalWordsOf(reasons));
    if (!buttons.empty()) {
      const auto isAlone = [](const ApprovalSentence& reason) { return reason.lines.empty(); };
      reasons.erase(std::remove_if(reasons.begin(), reasons.end(), isAlone), reasons.end());
    }
    reasons_.Show(reasons);
  }

  void AskRevoke(int64_t version, const std::string& hint) {
    const std::string signs = SignsOutText(hint);
    Confirm(*this,
            {T_("approval_revoke_title", "Revoke this device?"),
             std::string(T_("other_device_lost_effect",
                            "The device will receive nothing new and cannot act for you. It keeps "
                            "what it already downloaded.")) +
                 (signs.empty() ? "" : "\n") + signs,
             T_("agent_prefs_revoke", "Revoke"), true},
            [this, version] { Decide(version, urnet::SidecarDecisionRevoke); });
  }

  bool started_ = false;  // the request that the page was opened for
  bool lossOpened_ = false;  // the page of the removal, for the answer that is shown
  int64_t shown_ = 0;  // the open item's version, 0 for none
  MessageCard outcome_;
  KeyedGroup ways_;
  ToConfirmRow toConfirm_;
  KeyedGroup answers_;  // of the person's sessions, for teammates
  MessageCard innerOutcome_;
  KeyedGroup innerWays_;
  ApprovalSentences meanings_;
  ApprovalSentences warnings_{true};
  ApprovalLinesCard about_;
  Gtk::Label* hoursTitle_ = nullptr;
  KeyedGroup hours_;
  Gtk::Label* claimsNote_ = nullptr;
  ApprovalLinesCard claims_;
  Gtk::Label* safetyTitle_ = nullptr;
  TextCard safety_{true};
  KeyedGroup compare_;
  TextCard text_;
  ApprovalFiles files_{*this, context().host};
  Gtk::Box events_{Gtk::Orientation::VERTICAL, kGapBlock};
  std::vector<Row*> eventRows_;
  Gtk::Label* workersTitle_ = nullptr;
  KeyedGroup workers_;
  ApprovalSentences reasons_{true};
  Gtk::Label* letsIn_ = nullptr;
  Gtk::Label* idsTitle_ = nullptr;
  ApprovalLinesCard ids_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(int count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  urnet::SidecarApprovalRowList rows;
  const std::pair<const char*, const char*> items[] = {{"request", "mail_send"},
                                                       {"request", "calendar_write"},
                                                       {"admission", ""},
                                                       {"request", "something_new"},
                                                       {"recovery_window", ""}};
  for (int i = 0; i < count; ++i) {
    Item item;
    item.key = std::to_string(i);
    item.kind_id = items[i % 5].first;
    item.action_id = items[i % 5].second;
    item.device_name = i % 5 == 2 ? "sam-phone" : "";
    if (i % 5 < 2) item.subject = i % 5 ? "Planning" : "billing@example.com";
    item.at_millis = 1'766'000'000'000;
    item.refused = i % 7 == 3;
    rows.push_back(item);
  }
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}

Detail SampleDetail(const char* kind, const char* action) {
  Detail detail;
  detail.version = 1;
  detail.key = "0";
  detail.kind_id = kind;
  detail.action_id = action;
  detail.approval_id = "0e61c1f2-7f3a-4a53-9a7e-2b8f6f1b6a10";
  detail.device_name = "studio";
  detail.at_millis = 1'766'000'000'000;
  detail.use_count = 1;
  detail.worded = true;
  detail.can_deny = detail.offers_approve = detail.can_approve = true;
  return detail;
}

using NoteValue = urnet::SidecarApprovalNoteValue;

NoteValue SampleValue(const char* kind, const std::string& text, const char* id = "",
                      int64_t number = 0) {
  NoteValue value;
  value.id = id;
  value.kind_id = kind;
  value.text = text;
  value.number = number;
  return value;
}

Field SampleField(const char* label, std::vector<NoteValue> values, bool outside = false,
                  int64_t entry = 0) {
  Field field;
  field.label_id = label;
  field.values = std::move(values);
  field.outside = outside;
  field.entry_number = entry;
  return field;
}

// As a calendar's lines come: their text alone.
Field SampleText(const char* label, const std::string& text, const std::string& before = {},
                 bool changes = false) {
  Field field;
  field.label_id = label;
  field.text = text;
  field.before = before;
  field.changes = changes;
  return field;
}

urnet::SidecarApprovalNote SampleNote(const char* id, std::vector<NoteValue> values = {},
                                      const char* field = "") {
  urnet::SidecarApprovalNote note;
  note.id = id;
  note.field_id = field;
  note.values = std::move(values);
  note.text = "The core's own sentence.";
  return note;
}

void AddPreviews(Areas& areas) {
  constexpr auto kContent = urnet::SidecarApprovalValueContent;
  constexpr auto kCode = urnet::SidecarApprovalValueCode;
  constexpr auto kWord = urnet::SidecarApprovalValueWord;
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<ApprovalsScreen>(sample)});
  };
  add("approvals", Sample(5));
  add("approvals-many", Sample(400));
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  add("approvals-none", none);
  none.read = SampleRead<urnet::SidecarReadState>("empty", "offline");
  add("approvals-none-old", none);
  Snapshot old = Sample(5);
  old.read = SampleRead<urnet::SidecarReadState>("content", "offline");
  add("approvals-old", old);

  Snapshot mail = Sample(5);
  mail.detail = SampleDetail("request", "mail_send");
  mail.detail->meanings =
      urnet::SidecarApprovalNoteList{SampleNote(urnet::SidecarApprovalNoteDoesSendMail)};
  mail.detail->fields = urnet::SidecarApprovalFieldList{
      SampleField(urnet::SidecarApprovalFieldFrom,
                  {SampleValue(kContent, "sam@example.ur.network")}),
      SampleField(urnet::SidecarApprovalFieldTo, {SampleValue(kContent, "billing@example.com"),
                                                  SampleValue(kContent, "accounts@example.com")}),
      SampleField(urnet::SidecarApprovalFieldSubject, {SampleValue(kContent, "Invoice 4417")}),
      SampleField(urnet::SidecarApprovalFieldPreview,
                  {SampleValue(kContent,
                               "Hello,\n\nplease find the invoice for November "
                               "attached. It is due in 30 days.")},
                  true)};
  const std::string hash = "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08";
  mail.detail->support_fields = urnet::SidecarApprovalFieldList{
      SampleField(urnet::SidecarApprovalFieldContentHash, {SampleValue(kCode, hash)})};
  add("approval", mail);

  // as a newer core writes it: an answer with files, and everything that the mail has
  Snapshot answer = mail;
  answer.detail->fields = urnet::SidecarApprovalFieldList{
      SampleField(urnet::SidecarApprovalFieldFrom,
                  {SampleValue(kContent, "sam@example.ur.network")}),
      SampleField(urnet::SidecarApprovalFieldTo, {SampleValue(kContent, "billing@example.com")}),
      SampleField(urnet::SidecarApprovalFieldSubject, {SampleValue(kContent, "Re: Invoice 4417")},
                  true),
      SampleField(urnet::SidecarApprovalFieldConversation, {SampleValue(kContent, "Invoice 4417")},
                  true),
      SampleField(urnet::SidecarApprovalFieldAnswersTo,
                  {SampleValue(kContent, "accounts@example.org")}, true),
      SampleField(urnet::SidecarApprovalFieldFiles,
                  {SampleValue(urnet::SidecarApprovalValueCount, "", "", 14),
                   SampleValue(urnet::SidecarApprovalValueSize, "", "", 3'410'000)}),
      SampleField(urnet::SidecarApprovalFieldFileNames,
                  {SampleValue(kContent, "Invoice 4417.pdf, terms-and-conditions-2026.pdf")}, true),
      SampleField(urnet::SidecarApprovalFieldFilesUnnamed,
                  {SampleValue(urnet::SidecarApprovalValueCount, "", "", 12)}),
      SampleField(urnet::SidecarApprovalFieldUnshown,
                  {SampleValue(kWord, "", urnet::SidecarApprovalWordOtherText)}),
      SampleField(urnet::SidecarApprovalFieldContent,
                  {SampleValue(kContent, "Hello,\n\nthe corrected invoice is attached.")}, true)};
  add("approval-mail", answer);

  // it warns though the text goes on past the window
  Snapshot outside = mail;
  std::string longer = "Hello,\n";
  for (int i = 1; i <= 24; ++i) longer += "\nLine " + std::to_string(i) + " of a long message.";
  outside.detail->fields->back() =
      SampleField(urnet::SidecarApprovalFieldPreview, {SampleValue(kContent, longer)}, true);
  outside.detail->warnings = urnet::SidecarApprovalNoteList{
      SampleNote(urnet::SidecarApprovalNoteRequestReadOutside),
      SampleNote(urnet::SidecarApprovalNoteHostInternational,
                 {SampleValue(kContent, "xn--bcher-kva.example", "host")})};
  add("approval-outside", outside);

  Snapshot record = Sample(5);
  record.detail = SampleDetail("request", "dns_set");
  record.detail->subject = "www.example.ur.network";
  record.detail->meanings =
      urnet::SidecarApprovalNoteList{SampleNote(urnet::SidecarApprovalNoteDoesSetRecord)};
  record.detail->fields = urnet::SidecarApprovalFieldList{
      SampleField(urnet::SidecarApprovalFieldRecordName,
                  {SampleValue(kContent, "www.example.ur.network")}),
      SampleField(urnet::SidecarApprovalFieldRecordType, {SampleValue(kContent, "CNAME")}),
      SampleField(urnet::SidecarApprovalFieldRecordValue,
                  {SampleValue(kContent, "pages.example.com")}),
      SampleField(urnet::SidecarApprovalFieldRecordKept,
                  {SampleValue(urnet::SidecarApprovalValueCount, "", "", 3600)}),
      SampleField(urnet::SidecarApprovalFieldWhy,
                  {SampleValue(kWord, "", urnet::SidecarApprovalWordReadOutside),
                   SampleValue(kWord, "", urnet::SidecarApprovalWordWebTool)})};
  add("approval-record", record);

  // an id without words, a kind that this build doesn't know, and why it can't be approved
  Snapshot newer = record;
  newer.detail->worded = false;
  newer.detail->text = "Change a DNS record\nname: www.example.ur.network";
  Field unknown = SampleField("quorum", {SampleValue("share", "", "", 3)});
  unknown.name = "dns.quorum";
  unknown.text = "3 of 5";
  newer.detail->fields->push_back(unknown);
  newer.detail->reasons = urnet::SidecarApprovalNoteList{
      SampleNote(urnet::SidecarApprovalNoteRequestNewer), SampleNote("of_a_later_core")};
  newer.detail->offers_approve = newer.detail->can_approve = false;
  add("approval-newer", newer);

  // what this computer's own agent asks: the system's prompt follows Approve, with this code
  Snapshot unlock = mail;
  unlock.detail->asks_unlock = true;
  unlock.detail->unlock_code = "K7Q2M4";
  add("approval-unlock", unlock);
  unlock.outcome_id = urnet::SidecarApprovalsOutcomeUnlock;
  unlock.outcome_unlock_id = urnet::SidecarUnlockTooMany;
  add("approval-unlock-too-many", unlock);
  unlock.outcome_unlock_id = urnet::SidecarUnlockNotInstalled;
  add("approval-unlock-no-service", unlock);
  // one that the approval key approves, while the key waits for the finger
  Snapshot keyed = unlock;
  keyed.outcome_id.clear();
  keyed.outcome_unlock_id.clear();
  keyed.detail->asks_key = true;
  keyed.detail->meanings =
      urnet::SidecarApprovalNoteList{SampleNote(urnet::SidecarApprovalNoteKeyLasting)};
  add("approval-key", keyed);
  keyed.deciding_id = urnet::SidecarDecisionApprove;
  add("approval-key-waits", keyed);
  keyed.deciding_id.clear();
  keyed.outcome_id = urnet::SidecarApprovalsOutcomeUnlock;
  keyed.outcome_unlock_id = urnet::SidecarUnlockNoKey;
  keyed.outcome_unlock_ways = urnet::StringList{
      urnet::SidecarUnlockWayDevice, urnet::SidecarUnlockWayKey, urnet::SidecarUnlockWayBrowser};
  add("approval-key-none", keyed);
  // one that lasts, for which the unlock is not enough here
  Snapshot lasting = record;
  lasting.detail->reasons =
      urnet::SidecarApprovalNoteList{SampleNote(urnet::SidecarApprovalNoteUnlockLasting)};
  lasting.detail->instead = SampleNote(urnet::SidecarApprovalNoteInsteadDeviceKey);
  lasting.detail->offers_approve = lasting.detail->can_approve = false;
  add("approval-unlock-lasting", lasting);

  Snapshot calendar = Sample(5);
  calendar.detail = SampleDetail("request", "calendar_write");
  calendar.detail->asks_presence = true;
  urnet::SidecarApprovalEventList events;
  for (int i = 0; i < 2; ++i) {
    urnet::SidecarApprovalEvent event;
    event.index = i;
    event.on = i == 0;
    event.operation_id = i ? "change" : "add";
    event.title = i ? "Dentist" : "Planning";
    event.fields =
        urnet::SidecarApprovalFieldList{SampleText(urnet::SidecarApprovalFieldStart,
                                                   "2027-01-04 10:00", "2027-01-04 09:00", i == 1),
                                        SampleText(urnet::SidecarApprovalFieldAllDay, "false"),
                                        SampleText(urnet::SidecarApprovalFieldAttendees, "")};
    if (i == 1) {
      event.warnings = urnet::SidecarApprovalNoteList{
          SampleNote(urnet::SidecarApprovalNoteEventHidden, {}, urnet::SidecarApprovalFieldTitle)};
    }
    events.push_back(event);
  }
  calendar.detail->events = events;
  add("approval-calendar", calendar);

  Snapshot admission = Sample(5);
  admission.detail = SampleDetail("admission", "");
  admission.detail->meanings =
      urnet::SidecarApprovalNoteList{SampleNote(urnet::SidecarApprovalNoteDoesAdmitDevice)};
  admission.detail->safety_number =
      "04271 55830 19962 70418\n88105 32764 90031 45527\n61390 07745 22816 53904";
  admission.detail->claimed_device_name = "sam-laptop";
  admission.detail->claimed_member_email = "sam@example.com";
  admission.detail->invited = true;
  admission.detail->invited_email = "sam@example.com";
  admission.detail->gives_role_id = urnet::SidecarTeamRoleMember;
  admission.detail->asks_compare = true;
  admission.detail->can_approve = false;
  admission.detail->device_id = "a81f27c0-88f1-4a4f-9c5e-4a1f0c6bb0e4";
  add("approval-admission", admission);

  // somebody used a recovery code: whose, what becomes of it and who can stop it, in the
  // combinations that the sdk makes. Approve only takes the card away.
  const auto recovers = [&add](const std::string& name, const char* becomes, bool mine) {
    constexpr int64_t kAt = 1'735'819'200'000;
    Snapshot recovery = Sample(5);
    Item& row = recovery.rows->front();
    row.kind_id = "recovery_window";
    row.action_id.clear();
    row.subject.clear();
    row.at_millis = kAt;
    recovery.detail = SampleDetail("recovery_window", "");
    recovery.detail->device_name.clear();
    recovery.detail->at_millis = kAt;
    recovery.detail->meanings = urnet::SidecarApprovalNoteList{
        SampleNote(mine ? "does_recover_mine" : "does_recover_ask"), SampleNote(becomes),
        SampleNote("does_recover_from", {SampleValue(urnet::SidecarApprovalValueTime, "", "time",
                                                     kAt + 72 * 3'600'000)})};
    recovery.detail->claimed_device_name = "Noor’s new phone";
    recovery.detail->claimed_member_email = "noor@example.org";
    recovery.detail->claimed_member_mine = mine;
    recovery.detail->can_deny = mine;
    add("settings-approval-recovery-" + name, recovery);
  };
  recovers("mine", "does_recover_owner", true);
  recovers("owner", "does_recover_owner", false);
  recovers("cosign", "does_recover_cosign", false);
  recovers("signed", "does_recover_signed", false);
  // on a device that this code let in earlier, which can't stop it
  recovers("same-code", "does_recover_same_code", true);

  Snapshot asks = Sample(5);
  asks.detail = SampleDetail("access_request", "");
  asks.detail->device_name = "sam-laptop";
  asks.detail->access.emplace();
  auto& access = *asks.detail->access;
  access.person_name = "sam@example.com";
  access.device_name = "sam-laptop";
  access.project_name = "website";
  access.access_id = urnet::SidecarAccessReader;
  access.reason = "I fix the build there.\nSee https://example.com/ first.";
  access.asked_until_millis = 1'798'300'000'000;
  access.hour_choices = std::vector<int64_t>{1, 24};
  add("approval-access", asks);
  access.hours = 1;
  access.replaces = access.replaces_more = access.one_device = true;
  access.replaces_access_id = urnet::SidecarAccessWriter;
  access.replaces_until_millis = 0;
  add("approval-access-replaces", asks);

  Snapshot session = Sample(5);
  session.detail = SampleDetail(urnet::SidecarApprovalKindAgentRequest,
                                urnet::SidecarApprovalKindAgentRequest);
  session.detail->device_name = "ana-laptop";
  auto& wants = session.detail->agent.emplace();
  wants.agent_name = "site-pages";
  wants.person_name = "ana@example.com";
  wants.device_name = "ana-laptop";
  wants.level_id = urnet::SidecarAgentLevelLook;
  wants.until_millis = 1'798'300'000'000;
  wants.reason = "I wait for the new page.\nSee https://example.com/ first.";
  add("approval-session", session);
  wants.level_id = urnet::SidecarAgentLevelPrompt;
  wants.limit_text = "$10.00";
  add("approval-session-tasks", session);
  wants.replaces = true;
  wants.replaces_level_id = urnet::SidecarAgentLevelLook;
  wants.replaces_until_millis = 1'798'200'000'000;
  add("approval-session-replaces", session);
  wants.agent_name.clear();
  add("approval-session-unknown", session);
  Snapshot answers = Sample(2);
  answers.answers.emplace();
  for (const char* id : {"a1", "a2"}) {
    urnet::SidecarTeamAgentWaitingAnswer answer;
    answer.id = id;
    answer.agent_name = "site-pages";
    answer.person_name = id == std::string("a1") ? "ana@example.com" : "";
    answers.answers->push_back(answer);
  }
  add("approvals-answers", answers);
  answers.rows.reset();
  answers.list.reset();
  answers.read = SampleRead<urnet::SidecarReadState>("empty");
  add("approvals-answers-alone", answers);

  Snapshot retired = Sample(5);
  retired.rows->front().retired = true;
  retired.detail = SampleDetail("request", "mail_send");
  retired.detail->retired = retired.detail->can_approve = retired.detail->can_deny = true;
  retired.detail->offers_approve = true;
  add("approval-retired", retired);
  // one whose files are shown before it can be approved
  Snapshot files = Sample(5);
  files.detail = SampleDetail("request", "support_send");
  files.detail->can_approve = files.detail->can_deny = files.detail->offers_approve = true;
  files.detail->files.emplace().files = urnet::SidecarApprovalFileCardList{
      {0, "run.log", "text", 18'204, "a1", true}, {1, "screen.png", "png", 412'880, "b2", false}};
  files.outcome_id = urnet::SidecarApprovalsOutcomeFiles;
  add("approval-files", files);
  retired.outcome_id = urnet::SidecarApprovalsOutcomeEnded;
  add("approval-ended", retired);

  Snapshot revoke = Sample(5);
  revoke.detail = SampleDetail("recovery_unseen", "");
  revoke.detail->can_revoke = true;
  revoke.detail->offers_approve = false;
  revoke.outcome_id = "refused";
  add("approval-revoke", revoke);
}
#endif

}  // namespace

void AddApprovals(Areas& areas) {
  const auto make = [requests = areas.FindPart("plan_requests")](const ScreenContext& context) {
    return Gtk::make_managed<ApprovalsScreen>(context, requests);
  };
  // with a request's id as its argument, for that one
  areas.AddScreen("pending_approvals", make);
  // the sdk's name for where the menu's and a notification's "Needs you" lands
  areas.AddScreen("needs_you", make);
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::settings
