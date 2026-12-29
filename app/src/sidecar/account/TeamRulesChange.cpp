// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamRulesChange.hpp"

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamGroupParts.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamRuleRules.hpp"
#include "sidecar/account/TeamRuleWords.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

using Change = urnet::SidecarTeamRulesChange;
using Effect = urnet::SidecarTeamRulesEffect;
using Subjects = std::optional<urnet::SidecarTeamAccessSubjectList>;

// The person's own edits, or the first policy of the Team's own: said rule by rule, and by who
// gains and who loses.
bool IsEdit(const Change& change) {
  return change.change_id == urnet::SidecarTeamRulesEdits ||
         change.change_id == urnet::SidecarTeamRulesPeople ||
         change.change_id == urnet::SidecarTeamRulesStart;
}

// What the page's own switches do, for people's own Bot sessions and for a computer's own
// unlock, "" for another change.
std::string SwitchWords(const Change& change) {
  if (change.change_id == urnet::SidecarTeamRulesUnlockOn)
    return T_("team_rules_unlock_ask_on",
              "People can then approve with their computer’s unlock. It counts for the one request "
              "that they see.");
  if (change.change_id == urnet::SidecarTeamRulesUnlockOff)
    return T_("team_rules_unlock_ask_off",
              "A computer’s unlock then approves nothing, open requests included. Those stay open "
              "for the person’s other devices.");
  if (change.change_id == urnet::SidecarTeamRulesOwnSessionsOn)
    return T_("team_rules_own_sessions",
              "People can open their own Bot sessions on their other devices and cloud "
              "computers.");
  if (change.change_id == urnet::SidecarTeamRulesOwnSessionsOff)
    return T_("team_rules_own_sessions_off",
              "When this is off, a person can’t watch or steer a session that runs on another of "
              "their devices or cloud computers. Their devices still sync their own sessions, so "
              "they can read them and continue them there.");
  return {};
}

Glib::ustring TitleOf(const Change& change) {
  if (change.change_id == urnet::SidecarTeamRulesStart)
    return T_("team_rules_start", "Give the team its own policy");
  if (IsEdit(change)) return T_("team_rules_review", "Review your changes");
  return T_("team_rules_change", "Change the access rules?");
}

// Why nothing was saved, or that no answer came, when it may have been.
std::string RefusedWords(const std::string& errorId) {
  if (errorId == urnet::SidecarTeamErrorUnknown) return RefusalText(errorId, {});
  if (errorId == urnet::SidecarTeamRulesErrorDevice)
    return T_("team_rules_not_here",
              "This device can’t save the team’s access rules. Use another device.");
  if (errorId == urnet::SidecarTeamRulesErrorTests)
    return T_("team_rules_tests_fail",
              "A test in the policy fails, so nothing can be saved. Change the test or the rule "
              "first.");
  if (errorId == urnet::SidecarTeamErrorRole)
    return T_("team_reason_role", "Your role doesn’t include this.");
  if (errorId == urnet::SidecarTeamOwnSessionsEnclavesOff ||
      errorId == urnet::SidecarTeamRulesNoPolicy)
    return OwnSessionsReason(errorId);
  if (errorId == urnet::SidecarViewNotBuilt)
    return T_("sidecar_state_unavailable", "Not available right now");
  if (errorId == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  return T_("storage_act_refused", "That change didn’t go through.");
}

std::string OutcomeWords(const Change& change) {
  const std::string& step = change.state_id;
  if (step == urnet::SidecarTeamRulesStepDone)
    return T_("team_rules_saved",
              "Saved. Each device follows the new rules as soon as it has them.");
  if (step == urnet::SidecarTeamRulesStepSame)
    return T_("team_rules_same", "The rules already say this. There was nothing to save.");
  if (step == urnet::SidecarTeamRulesStepChanged)
    return IsEdit(change) ? T_("team_rules_changed_draft",
                               "Someone else saved the access rules first, so nothing was saved. "
                               "Your changes are still here.")
                          : T_("team_rules_changed",
                               "Nothing was saved. The access rules changed, or they already say "
                               "this. Check them again.");
  if (change.error_id == urnet::SidecarTeamErrorPresence)
    return SignatureError(change.error_id, change.presence_id);
  return RefusedWords(change.error_id);
}

// The first of them by name, and how many more there are.
std::string SubjectsLine(const Subjects& subjects, int64_t count) {
  std::string names;
  const auto& shown = ValuesOf(subjects);
  for (const urnet::SidecarTeamAccessSubject& subject : shown)
    names += (names.empty() ? "" : ", ") + SubjectTitle(subject);
  const int64_t more = count - static_cast<int64_t>(shown.size());
  return more <= 0 ? names
                   : Format(T_("team_rules_and_more", "{0} and {1} more"), InSentence(names),
                            CountText(more));
}

// What somebody gains or loses, "" for one that this version has no words for.
std::string EffectWords(const Effect& effect) {
  const std::string& id = effect.kind_id;
  const std::string to = InSentence(SubjectsLine(effect.to, effect.to_count));
  const std::string ports = PortsLine(effect.ports);
  if (id == urnet::SidecarTeamRulesEffectReach)
    return JoinFacts({Format(T_("team_rules_effect_reach", "Reach {}"), to), ports});
  if (id == urnet::SidecarTeamRulesEffectRoute)
    return Format(T_("team_rules_effect_route", "Reach other networks through {}"), to);
  if (id == urnet::SidecarTeamRulesEffectOwn)
    return JoinFacts({T_("team_rules_effect_own", "Reach their own devices"), ports});
  if (id == urnet::SidecarTeamRulesEffectOwnRoute)
    return T_("team_rules_effect_own_route", "Reach other networks through their own devices");
  const std::string what = InSentence(effect.what ? PartTitle(*effect.what) : to);
  const std::string ways = InSentence(WaysLine(effect.ways));
  if (id == urnet::SidecarTeamRulesEffectResource)
    return JoinFacts({Format(T_("team_rules_effect_resource", "{0}: {1}"), what, ways), ports});
  if (id == urnet::SidecarTeamRulesEffectAsk)
    return JoinFacts({Format(T_("team_rules_effect_ask", "Ask for {0}: {1}"), what, ways), ports});
  if (id == urnet::SidecarTeamRulesEffectTag)
    return Format(T_("team_rules_effect_tag", "Let devices in with the tag {}"), what);
  if (id == urnet::SidecarTeamRulesEffectApprove)
    return Format(T_("team_rules_effect_approve", "Approve requests for {0}: {1}"), what, ways);
  if (id == urnet::SidecarTeamRulesEffectApproveOwn)
    return Format(T_("team_rules_effect_approve_own", "Approve their own requests for {0}: {1}"),
                  what, ways);
  return {};
}

std::string WarningWords(const urnet::SidecarTeamRulesWarning& warning) {
  const std::string& id = warning.warning_id;
  std::string who = SubjectsLine(warning.subjects, warning.subject_count);
  if (who.empty()) who = PartsLine(warning.parts);
  who = InSentence(who);
  if (id == urnet::SidecarTeamRulesWarnYou)
    return T_("team_rules_warn_you", "You lose access that you have now.");
  if (id == urnet::SidecarTeamRulesWarnAdmins)
    return Format(T_("team_rules_warn_admins", "No admin can reach these anymore: {}"), who);
  if (id == urnet::SidecarTeamRulesWarnNobody)
    return T_("team_rules_warn_nobody", "No rule is left, so nobody can reach anything.");
  if (id == urnet::SidecarTeamRulesWarnOwn)
    return Format(T_("team_rules_warn_own", "They can’t reach their own devices anymore: {}"),
                  who);
  if (id == urnet::SidecarTeamRulesWarnOutside)
    return Format(T_("team_rules_warn_outside", "Someone outside the team gets access: {}"), who);
  if (id == urnet::SidecarTeamRulesWarnEveryone)
    return T_("team_rules_warn_everyone", "Everyone in the team can reach every device.");
  if (id == urnet::SidecarTeamRulesWarnApprover)
    return Format(T_("team_rules_warn_approver", "People can ask, but nobody can approve: {}"),
                  who);
  if (id == urnet::SidecarTeamRulesWarnFollows)
    return Format(T_("team_rules_warn_follows_group",
                     "{0}: the role follows the group {1} at your sign-in provider. A person who "
                     "has left that group loses the role again, usually within minutes. An Admin, "
                     "Billing admin or Auditor may keep it for up to a day."),
                  who, InSentence(PartsLine(warning.parts)));
  return {};
}

// Whether this version of the app has words for all that it does. Nobody confirms another here.
bool SaysAll(const Change& change) {
  if (!IsEdit(change) && SwitchWords(change).empty()) return false;
  for (const auto* effects : {&change.gains, &change.loses}) {
    for (const Effect& effect : ValuesOf(*effects)) {
      if (EffectWords(effect).empty()) return false;
    }
  }
  return KnowsRulesWarnings(change.warnings);
}

std::string CheckWords(const urnet::SidecarTeamRulesFailedCheck& failed) {
  const std::string check = InSentence(failed.check);
  if (failed.unknown)
    return Format(T_("team_rules_test_unknown", "This device can’t run a test: {}"), check);
  const std::string who = InSentence(failed.asker ? PartTitle(*failed.asker) : std::string());
  return failed.wants_allowed
             ? Format(T_("team_rules_test_allow", "A test wants this allowed: {0}, {1}"), who,
                      check)
             : Format(T_("team_rules_test_refuse", "A test wants this refused: {0}, {1}"), who,
                      check);
}

// A line that is read whole, with an action under it or none.
Row* AddLine(Group& card, const std::string& title, const std::string& note = {}) {
  auto* row = Gtk::make_managed<Row>(title);
  row->ShowWhole();
  row->SetNoteLines(-1);
  row->SetNote(note);
  card.Add(*row);
  return row;
}

void AddEffects(Gtk::Box& words, const char* title,
                const std::optional<urnet::SidecarTeamRulesEffectList>& effects) {
  if (ValuesOf(effects).empty()) return;
  words.append(*MakeSectionTitle(title));
  auto* card = Gtk::make_managed<Group>();
  words.append(*card);
  AddEffectRows(*card, effects);
}

// Exactly as the policy has it.
void AddText(Gtk::Box& words, const char* title, const std::string& text) {
  if (text.empty()) return;
  words.append(*MakeNote(title));
  words.append(*MakeCode(text));
}

// Settings that others changed, each with whose change it is.
void AddRecords(Gtk::Box& words, const char* title, const char* about,
                const std::optional<urnet::SidecarTeamLeftOutList>& records) {
  if (!records || records->empty()) return;
  words.append(*MakeSectionTitle(title));
  words.append(*MakeNote(about));
  std::vector<std::pair<Glib::ustring, Glib::ustring>> facts;
  for (const urnet::SidecarTeamLeftOut& record : *records) {
    const Words name = RecordWords(record.record_id);
    facts.emplace_back(T_(name.key, name.english),
                       record.signer ? SubjectTitle(*record.signer) : std::string());
  }
  words.append(*MakeFacts(facts));
}

}  // namespace

void AddEffectRows(Group& card, const std::optional<urnet::SidecarTeamRulesEffectList>& effects) {
  for (const Effect& effect : ValuesOf(effects)) {
    // of a kind without words here, what it is about alone
    std::string about = EffectWords(effect);
    if (about.empty() && effect.what) about = PartTitle(*effect.what);
    AddLine(card, SubjectsLine(effect.who, effect.who_count), about);
  }
}

// The first repositories whose readers the save moves.
void AddRepos(Gtk::Box& words, const std::optional<urnet::SidecarTeamRulesRepoList>& repos) {
  if (ValuesOf(repos).empty()) return;
  words.append(*MakeSectionTitle(T_("team_rules_repos_moved", "Repositories this changes")));
  auto* card = Gtk::make_managed<Group>();
  for (const urnet::SidecarTeamRulesRepo& repo : ValuesOf(repos)) {
    std::string note;
    const auto add = [&note](int64_t count, const std::string& line) {
      if (count != 0) note += (note.empty() ? "" : "\n") + line;
    };
    add(repo.added_count, Format(T_("team_rules_repo_gains",
                                    "Devices that can read it from then on: {}"),
                                 CountText(repo.added_count)));
    add(repo.removed_count,
        Format(T_("team_rules_repo_loses", "Devices that can’t read it any more: {}"),
               CountText(repo.removed_count)));
    AddLine(*card, {}, note)->SetExact(repo.repo_id);
  }
  words.append(*card);
}

// What the save does to the addresses of the Team's devices. One that moves connects again.
void AddAddresses(Gtk::Box& words, const urnet::SidecarTeamAddressMoves& addresses) {
  words.append(*MakeSectionTitle(T_("team_addresses_title", "Addresses")));
  if (addresses.state_id == urnet::SidecarTeamAddressesStay) {
    const auto& updates = ValuesOf(addresses.updates);
    words.append(*MakeParagraph(
        updates.empty()
            ? T_("team_role_moves_unknown",
                 "Devices keep their addresses. Whether every device can move yet isn’t known "
                 "here.")
            : T_("team_role_moves_update",
                 "Devices keep their addresses until these are updated:")));
    if (!updates.empty()) {
      auto* card = Gtk::make_managed<Group>();
      for (const auto& device : updates) AddLine(*card, SubjectTitle(device));
      words.append(*card);
    }
    if (addresses.more_updates) words.append(*MakeNote(T_("team_role_moves_more", "And more")));
    return;
  }
  if (addresses.state_id == urnet::SidecarTeamAddressesTurnOn)
    words.append(*MakeParagraph(
        T_("team_role_moves_save",
           "From this save on, a device’s address moves with its first role. This can’t be "
           "turned off again.")));
  const auto& moves = ValuesOf(addresses.moves);
  if (moves.empty()) return;
  bool reconnects = false;
  auto* card = Gtk::make_managed<Group>();
  for (const auto& move : moves) {
    const std::string role =
        !move.role_id.empty() ? TeamRole(move.role_id) : Outside(move.role);
    const std::string address = InSentence(move.address);
    const std::string range = InSentence(move.range);
    reconnects = reconnects || !move.waits;
    AddLine(*card, move.device ? SubjectTitle(*move.device) : move.address,
            move.waits
                ? Format(T_("team_address_waits",
                            "Keeps {0} for now, since no address in {1} is free or it changed too "
                            "often lately"),
                         address, range)
            : role.empty()
                ? Format(T_("team_address_moves_out",
                            "From {0} into the range for devices without a role, {1}"),
                         address, range)
                : Format(T_("team_address_moves_to", "From {0} into the range of {1}, {2}"),
                         address, InSentence(role), range));
  }
  words.append(*card);
  if (const int64_t more = addresses.move_count - static_cast<int64_t>(moves.size()); 0 < more)
    words.append(*MakeNote(Format(
        T_("team_rules_effects_more", "Not all of them are listed. {} more"), CountText(more))));
  if (reconnects)
    words.append(*MakeNote(
        T_("team_addresses_reconnect", "A device whose address changes connects again.")));
}

namespace {

void AddItem(Gtk::Box& words, const urnet::SidecarTeamRulesChangeItem& item) {
  words.append(*MakeSectionTitle(MarkWords(item.mark_id)));
  if (!item.email.empty()) {
    words.append(*MakeFacts({{Outside(item.email), Outside(item.group)}}));
    return;
  }
  AddText(words, T_("team_rules_before", "Before"), item.before);
  AddText(words, T_("team_rules_after", "After"), item.after);
  // a role that goes follows nothing any more
  if (item.mark_id == urnet::SidecarTeamRulesMarkRemoved) return;
  if (const std::string follows = FollowsGroupWords(item.group, item.follows_group);
      !follows.empty())
    words.append(*MakeParagraph(follows));
}

}  // namespace

std::string OwnSessionsReason(const std::string& id) {
  if (id == urnet::SidecarTeamOwnSessionsEnclavesOff)
    return T_("team_rules_enclaves_off",
              "The network hasn’t turned on cloud computers, which this needs.");
  if (id == urnet::SidecarTeamRulesNoPolicy)
    return T_("team_rules_no_policy",
              "The policy that every team starts with allows this. It can be changed once the "
              "team has a policy of its own.");
  return TeamReason(id);
}

RulesChangeSheet::RulesChangeSheet(Gtk::Widget& over, Calls calls)
    : calls_(std::move(calls)), sheet_(over) {}

void RulesChangeSheet::Show(const std::optional<Change>& change) {
  if (!change) {
    sheet_.Show(std::nullopt);
    return;
  }
  const std::string& step = change->state_id;
  const bool reading = step == urnet::SidecarTeamRulesStepReading;
  const bool saving = step == urnet::SidecarTeamRulesStepSaving;
  const bool asks = saving || step == urnet::SidecarTeamRulesStepConfirm;
  ActSheet::Face face;
  const int64_t id = face.id = change->id;
  face.phase = asks ? "confirm" : step;
  face.title = TitleOf(*change);
  if (asks || reading) {
    const bool unlock = change->change_id == urnet::SidecarTeamRulesUnlockOn;
    face.act = Action{unlock ? T_("turn_on", "Turn on")
                      : change->change_id == urnet::SidecarTeamRulesUnlockOff
                          ? T_("turn_off", "Turn off")
                          : T_("save", "Save"),
                      [this, id] { calls_.confirm(id); }, false,
                      asks && !saving && change->can_confirm && SaysAll(*change)};
    face.act->approves = asks;
    face.busy = saving;
  }
  face.left = [this, id] { calls_.close(id); };
  if (sheet_.Show(face)) Fill(*change);
}

void RulesChangeSheet::Fill(const Change& change) {
  const std::string& step = change.state_id;
  if (step == urnet::SidecarTeamRulesStepReading) {
    sheet_.column().append(*MakeSkeletonRows(2));
  } else if (step == urnet::SidecarTeamRulesStepBlocked) {
    FillBlocked(change);
  } else if (step == urnet::SidecarTeamRulesStepConfirm ||
             step == urnet::SidecarTeamRulesStepSaving) {
    FillAsked(change);
  } else {
    sheet_.column().append(*MakeParagraph(OutcomeWords(change)));
  }
}

// What has to be put right first. A press works the change out again, under another id.
void RulesChangeSheet::FillBlocked(const Change& change) {
  Gtk::Box& words = sheet_.column();
  const auto& problems = ValuesOf(change.problems);
  const auto& failed = ValuesOf(change.failed);
  words.append(*MakeSectionTitle(T_("team_rules_blocked", "This can’t be saved yet")));
  if (!problems.empty() || !failed.empty()) {
    auto* card = Gtk::make_managed<Group>();
    for (const urnet::SidecarTeamRuleProblem& problem : problems)
      AddLine(*card, ProblemWords(problem),
              problem.row_key.empty() ? std::string() : calls_.rowTitle(problem.row_key));
    for (const urnet::SidecarTeamRulesFailedCheck& check : failed)
      AddLine(*card, CheckWords(check))
          ->SetAction({T_("team_rules_test_remove", "Remove the test"),
                       [this, id = change.id, key = check.key] { calls_.removeCheck(id, key); }});
    words.append(*card);
  }
  const auto& departed = ValuesOf(change.departed);
  if (departed.empty()) return;
  words.append(*MakeSectionTitle(
      T_("team_rules_departed", "The rules name people who left the team")));
  auto* left = Gtk::make_managed<Group>();
  for (const std::string& email : departed) AddLine(*left, Outside(email));
  words.append(*left);
  words.append(*MakeButton(ButtonKind::Secondary,
                           {T_("team_rules_departed_drop", "Take them out of the rules"),
                            [this, id = change.id] { calls_.dropDeparted(id); }}));
}

// Everything that a yes agrees to, what to think of twice first.
void RulesChangeSheet::FillAsked(const Change& change) {
  Gtk::Box& words = sheet_.column();
  if (!SaysAll(change)) {
    words.append(*MakeParagraph(T_("team_change_not_shown",
                                   "This app can’t show all of this change, so you can’t agree "
                                   "to it here. Update the app.")));
    return;
  }
  if (change.change_id == urnet::SidecarTeamRulesStart)
    words.append(*MakeParagraph(T_("team_rules_start_about",
                                   "The rules stay the same. After that they can be changed.")));
  if (const std::string turns = SwitchWords(change); !turns.empty())
    words.append(*MakeParagraph(turns));

  AddRulesWarnings(words, change.warnings, change.needs_understood, change.understood,
                   [this, id = change.id](bool on) { calls_.understand(id, on); });

  AddEffects(words, T_("team_rules_gains", "Who gets access"), change.gains);
  AddEffects(words, T_("team_rules_loses", "Who loses access"), change.loses);
  if (0 < change.more_effect_count)
    words.append(*MakeNote(Format(T_("team_rules_effects_more", "Not all of them are listed. {} more"),
                                  CountText(change.more_effect_count))));

  if (const auto& people = ValuesOf(change.people); !people.empty()) {
    words.append(*MakeSectionTitle(T_("team_rules_people", "Named for the first time")));
    auto* card = Gtk::make_managed<Group>();
    for (const urnet::SidecarTeamRulesPerson& person : people)
      AddLine(*card, PersonName(person.email),
              JoinFacts({TeamRole(person.role_id),
                         Format(TN_("team_roles_devices", "{} device", "{} devices",
                                    person.device_count),
                                CountText(person.device_count))}));
    words.append(*card);
  }
  if (change.addresses) AddAddresses(words, *change.addresses);
  if (0 < change.repo_count)
    words.append(*MakeNote(Format(
        T_("team_rules_repos", "Repositories that other devices can read after this: {}"),
        CountText(change.repo_count))));
  AddRepos(words, change.repos);

  if (const auto& closed = ValuesOf(change.closed_enclaves); !closed.empty()) {
    words.append(*MakeSectionTitle(T_("team_rules_closed_enclaves",
                                      "An SSH rule lets nobody into these cloud computers")));
    auto* card = Gtk::make_managed<Group>();
    for (const urnet::SidecarTeamRulePart& enclave : closed) AddLine(*card, PartTitle(enclave));
    words.append(*card);
    auto* why = MakeParagraph(T_("team_rules_closed_enclaves_why",
                                 "The rule asks for a sign-in check, and cloud computers can’t "
                                 "make one. Take the check out of the rule to let people in."));
    why->add_css_class("ur-sc-warned");
    words.append(*why);
  }

  for (const urnet::SidecarTeamRulesChangeItem& item : ValuesOf(change.items))
    AddItem(words, item);
  const auto rules = [&words](const char* title, const std::optional<urnet::StringList>& list) {
    if (!list || list->empty()) return;
    words.append(*MakeSectionTitle(title));
    for (const std::string& rule : *list) words.append(*MakeCode(rule));
  };
  rules(T_("team_rules_added", "Rules added"), change.added);
  rules(T_("team_rules_removed", "Rules removed"), change.removed);

  AddRecords(words, T_("team_rules_pending_title", "Saved with this"),
             T_("team_rules_pending",
                "Someone else changed these settings. They aren’t in force yet. Saving puts them "
                "in force too."),
             change.pending);
  AddRecords(words, T_("approval_field_left_out", "Left out"),
             T_("team_rules_left_out",
                "These settings aren’t saved again, because the person who signed them may no "
                "longer change them."),
             change.left_out);
}

std::vector<FootButton> DraftFoot(Gtk::Widget& over, int64_t edits,
                                  const std::string& reviewReasonId,
                                  std::function<void()> discard, std::function<void()> review) {
  if (edits <= 0) return {};
  return {{ButtonKind::Secondary,
           {T_("programs_discard", "Discard"),
            [&over, discard = std::move(discard)] {
              Confirm(over,
                      {T_("team_rules_discard_title", "Discard your changes?"),
                       T_("team_rules_discard_body", "The team’s access rules stay as they are."),
                       T_("programs_discard", "Discard"), true},
                      discard);
            }}},
          {ButtonKind::Primary,
           {T_("bot_thr_review", "Review"), std::move(review), false, reviewReasonId.empty()}}};
}

bool KnowsRulesWarnings(const std::optional<urnet::SidecarTeamRulesWarningList>& warnings) {
  for (const urnet::SidecarTeamRulesWarning& warning : ValuesOf(warnings)) {
    if (WarningWords(warning).empty()) return false;
  }
  return true;
}

void AddRulesWarnings(Gtk::Box& words,
                      const std::optional<urnet::SidecarTeamRulesWarningList>& warnings,
                      bool needsUnderstood, bool understood,
                      std::function<void(bool understood)> understand) {
  Group* warned = nullptr;
  for (const urnet::SidecarTeamRulesWarning& warning : ValuesOf(warnings)) {
    if (!warned) {
      warned = Gtk::make_managed<Group>();
      words.append(*warned);
    }
    AddLine(*warned, WarningWords(warning))->SetIcon("dialog-warning-symbolic");
  }
  if (!needsUnderstood) return;
  auto* card = Gtk::make_managed<Group>();
  AddLine(*card, T_("bot_run_understand", "I understand"))
      ->SetSwitch(understood, std::move(understand));
  words.append(*card);
}

}  // namespace urnw::sidecar::account
