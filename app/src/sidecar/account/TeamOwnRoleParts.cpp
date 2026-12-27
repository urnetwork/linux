// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamOwnRoleParts.hpp"

#include <algorithm>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamGroupParts.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

// The rights on one line, or none where one of them has no words here.
std::optional<std::string> RightsLine(const std::optional<urnet::StringList>& ids) {
  std::vector<std::string> names;
  for (const std::string& id : ValuesOf(ids)) {
    names.push_back(RightTitle(id));
    if (names.back().empty()) return std::nullopt;
  }
  return JoinFacts(names);
}

// Those of `ids` that `others` hasn't.
urnet::StringList NotIn(const std::optional<urnet::StringList>& ids,
                        const std::optional<urnet::StringList>& others) {
  const auto& known = ValuesOf(others);
  urnet::StringList rest;
  for (const std::string& id : ValuesOf(ids))
    if (std::find(known.begin(), known.end(), id) == known.end()) rest.push_back(id);
  return rest;
}

std::string GetsAndLoses(const std::optional<urnet::StringList>& gains,
                         const std::optional<urnet::StringList>& loses) {
  std::string lines;
  const auto add = [&lines](const char* form, const std::string& rights) {
    if (!rights.empty()) lines += (lines.empty() ? "" : "\n") + Format(form, rights);
  };
  add(T_("team_right_gains", "Gets: {}"), RightsLine(gains).value_or(""));
  add(T_("team_right_loses", "Loses: {}"), RightsLine(loses).value_or(""));
  return lines;
}

// Why own roles weren't turned on.
std::string NotTurnedOn(const urnet::SidecarTeamRolesTurnOn& question) {
  if (question.error_id == urnet::SidecarTeamRolesOnNotYet)
    return T_("sidecar_state_unavailable", "Not available right now");
  if (question.error_id == urnet::SidecarTeamAccessUpgrade)
    return OlderProgramLine();
  return SignatureError(question.error_id, question.presence_id);
}

Row* AddRow(Group& card, const std::string& title, const std::string& note = {}) {
  auto* row = Gtk::make_managed<Row>(title);
  row->ShowWhole();
  row->SetNoteLines(-1);
  row->SetNote(note);
  card.Add(*row);
  return row;
}

}  // namespace

std::string RightTitle(const std::string& id) {
  if (id == urnet::SidecarTeamRightRead)
    return T_("team_right_read", "See the team’s settings, devices and audit log");
  if (id == urnet::SidecarTeamRightPolicy)
    return T_("team_right_policy", "Change the access rules, groups, tags, roles and DNS");
  if (id == urnet::SidecarTeamRightDevices)
    return T_("team_right_devices", "Let devices in and remove them");
  if (id == urnet::SidecarTeamRightPeople)
    return T_("team_right_people",
              "Invite people as Members, and remove people who manage nothing");
  if (id == urnet::SidecarTeamRightKeys)
    return T_("team_right_keys", "Make and end auth keys, API keys and OAuth clients");
  if (id == urnet::SidecarTeamRightBilling)
    return T_("team_right_billing", "See and change the plan, seats and payment");
  return {};
}

std::string RightReason(const std::string& id) {
  if (id == urnet::SidecarTeamRightNotYours)
    return T_("team_right_not_yours",
              "You can’t change this, because your own role doesn’t have it.");
  if (id == urnet::SidecarTeamRightNoAdmin)
    return T_("team_right_no_admin", "Only Owners and Admins give rights.");
  if (id == urnet::SidecarTeamRightTooFew)
    return T_("team_right_too_few", "Too few people in the team could sign this.");
  if (id == urnet::SidecarTeamRightNeedsRead)
    return T_("team_right_needs_read", "Comes with every other right.");
  if (id == urnet::SidecarTeamRightNoPeople)
    return T_("team_right_no_people", "A role for devices only has no rights.");
  if (id == urnet::SidecarTeamRightOff)
    return T_("team_right_off", "The team has to turn on its own roles first.");
  if (id == urnet::SidecarTeamRightNoDevice)
    return T_("team_right_no_device", "None of their devices is in the team’s network yet.");
  if (id == urnet::SidecarTeamRightNotSaved) return T_("team_right_not_saved", "Save the role first.");
  return TeamReason(id);
}

std::string RightsLines(const urnet::SidecarTeamRightsPerson& person) {
  // who that is: an address alone can name the wrong person
  std::string lines =
      JoinFacts({person.me ? T_("team_people_you", "You") : "",
                 person.email.empty() ? ShortId(person.member_id) : std::string(),
                 person.role_id.empty() ? std::string() : std::string(TeamRole(person.role_id)),
                 DeviceNames(person.devices)});
  for (const std::string& line :
       {GetsAndLoses(person.gains, person.loses), AddressWords(person.address_id)})
    if (!line.empty()) lines += (lines.empty() ? "" : "\n") + line;
  return lines;
}

std::string RightsMovedLines(const std::optional<urnet::StringList>& before,
                             const std::optional<urnet::StringList>& after) {
  return GetsAndLoses(NotIn(after, before), NotIn(before, after));
}

bool SaysRights(const std::optional<urnet::StringList>& before,
                const std::optional<urnet::StringList>& after,
                const std::optional<urnet::SidecarTeamRightsPersonList>& people) {
  const auto& all = ValuesOf(people);
  if (!RightsLine(before) || !RightsLine(after)) return false;
  if (all.empty() && RightsMovedLines(before, after).empty()) return false;
  return std::all_of(all.begin(), all.end(), [](const auto& person) {
    return RightsLine(person.gains) && RightsLine(person.loses);
  });
}

std::string RangeSizeWords(int64_t size) {
  return size <= 0 ? T_("team_roles_range_none", "Not set up")
                   : Format(T_("team_own_role_addresses", "Room for {} devices"), CountText(size));
}

void TurnOnSheet::Show(const std::optional<urnet::SidecarTeamRolesTurnOn>& question) {
  // once it is on, the page under it goes on
  if (!question || question->state_id == urnet::SidecarTeamStepDone) {
    sheet_.Show(std::nullopt);
    return;
  }
  const int64_t id = question->id;
  const bool sending = question->state_id == urnet::SidecarTeamStepSending;
  const bool failed = question->state_id == urnet::SidecarTeamStepFailed;
  const bool asks = sending || question->state_id == urnet::SidecarTeamStepConfirm;
  ActSheet::Face face;
  face.id = id;
  // the devices that pause are known once it asks, so the words are made anew then
  face.phase = asks ? "confirm" : question->state_id;
  face.title = T_("team_own_roles_turn_on", "Turn on the team’s own roles?");
  if (!failed) {
    face.act = Action{T_("turn_on", "Turn on"), [this, id] { acts_.confirm(id); }, false,
                      question->state_id == urnet::SidecarTeamStepConfirm};
    face.act->approves = asks;
    face.busy = sending;
  }
  face.left = [this, id] { acts_.cancel(id); };
  if (sheet_.Show(face)) Fill(*question);
}

void TurnOnSheet::Fill(const urnet::SidecarTeamRolesTurnOn& question) {
  Gtk::Box& words = sheet_.column();
  if (question.state_id == urnet::SidecarTeamStepFailed) {
    words.append(*MakeParagraph(NotTurnedOn(question)));
    return;
  }
  if (question.state_id != urnet::SidecarTeamStepConfirm &&
      question.state_id != urnet::SidecarTeamStepSending) {
    words.append(*MakeSkeletonRows(2));
    return;
  }
  words.append(*MakeParagraph(
      T_("team_own_roles_turn_on_about", "This can’t be turned off again.")));
  const auto& devices = ValuesOf(question.devices);
  if (devices.empty() && question.device_count <= 0 && !question.more_devices) return;
  words.append(*MakeSectionTitle(
      T_("team_own_roles_turn_on_devices", "These devices pause until they’re updated")));
  if (!devices.empty()) {
    auto* card = Gtk::make_managed<Group>();
    for (const urnet::SidecarTeamAccessSubject& device : devices)
      AddRow(*card, SubjectTitle(device), Outside(device.email));
    words.append(*card);
  }
  // the server's own list was cut: how many more there are, nobody knows
  const int64_t more = question.device_count - static_cast<int64_t>(devices.size());
  if (question.more_devices)
    words.append(*MakeNote(
        T_("team_own_roles_turn_on_more", "More devices pause than are listed here.")));
  else if (0 < more)
    words.append(*MakeNote(Format(
        T_("team_rules_effects_more", "Not all of them are listed. {} more"), CountText(more))));
  words.append(*MakeNote(
      T_("team_own_roles_turn_on_removals",
         "Until then, these devices don’t learn who was removed from the team.")));
}

void RightsChangeSheet::Show(const std::optional<Change>& change, const std::string& role) {
  if (!change) {
    sheet_.Show(std::nullopt);
    return;
  }
  const std::string& step = change->state_id;
  const bool told = step == urnet::SidecarTeamStepDone || step == urnet::SidecarTeamStepFailed;
  const bool sending = step == urnet::SidecarTeamStepSending;
  const bool asks = sending || step == urnet::SidecarTeamStepConfirm;
  ActSheet::Face face;
  const int64_t id = face.id = change->id;
  face.phase = asks ? "confirm" : step;
  face.title = T_("team_right_change", "Change who can manage what?");
  if (!told) {
    face.act = Action{T_("save", "Save"), [this, id] { acts_.confirm(id); }, false,
                      step == urnet::SidecarTeamStepConfirm &&
                          SaysRights(change->rights_before, change->rights_after, change->people)};
    face.act->approves = asks;
    face.busy = sending;
  }
  face.left = [this, id] { acts_.cancel(id); };
  if (sheet_.Show(face)) Fill(*change, role);
}

void RightsChangeSheet::Fill(const Change& change, const std::string& role) {
  Gtk::Box& words = sheet_.column();
  const std::string& step = change.state_id;
  if (step == urnet::SidecarTeamStepFailed) {
    words.append(*MakeParagraph(SignatureError(change.error_id, change.presence_id)));
    return;
  }
  if (step == urnet::SidecarTeamStepDone) {
    for (const std::string& line :
         SignedWords(change.signature_id, T_("team_right_done", "The rights were changed."),
                     change.ends_millis))
      words.append(*MakeParagraph(line));
    return;
  }
  if (step != urnet::SidecarTeamStepConfirm && step != urnet::SidecarTeamStepSending) {
    words.append(*MakeSkeletonRows(2));
    return;
  }
  if (!SaysRights(change.rights_before, change.rights_after, change.people)) {
    words.append(*MakeParagraph(T_("team_change_not_shown",
                                   "This app can’t show all of this change, so you can’t agree "
                                   "to it here. Update the app.")));
    return;
  }
  auto* card = Gtk::make_managed<Group>();
  // the role itself first: whoever gets it later gets these too
  if (const std::string rights = RightsMovedLines(change.rights_before, change.rights_after);
      !rights.empty())
    AddRow(*card, T_("team_role_manages", "Can manage"), rights);
  for (const urnet::SidecarTeamRightsPerson& person : ValuesOf(change.people))
    AddRow(*card, PersonName(person.email), RightsLines(person));
  words.append(*card);
  if (1 < change.signatures_needed)
    words.append(*MakeParagraph(
        Format(T_("team_role_change_signatures",
                  "Admins who must sign: {}, including you. Nothing changes until they have."),
               CountText(change.signatures_needed))));
  if (change.needs_owner) words.append(*MakeParagraph(OwnerSigns()));
  if (const std::string follows = FollowsGroupWords(role, change.follows_group); !follows.empty())
    words.append(*MakeParagraph(follows));
  if (change.replaces_waiting)
    words.append(*MakeParagraph(
        T_("team_role_change_replaces",
           "Another change is waiting for signatures. This one takes its place.")));
}

}  // namespace urnw::sidecar::account
