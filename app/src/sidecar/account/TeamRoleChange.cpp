// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamRoleChange.hpp"

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/InboxLoss.hpp"
#include "sidecar/account/TeamGroupParts.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {

std::string SignatureError(const std::string& errorId, const std::string& presenceId) {
  if (errorId == urnet::SidecarTeamErrorPresence) {
    if (presenceId == urnet::SidecarPresenceKeyNoPasscode)
      return T_("unlock_not_set_up",
                "Your account on this computer has no password to unlock with. Set one in the "
                "system’s settings, then try again.");
    if (presenceId == urnet::SidecarPresenceKeyLockedOut)
      return T_("unlock_too_many",
                "Too many unlock prompts in a short time. Wait a few minutes, then try again.");
    if (presenceId == urnet::SidecarPresenceKeyUnsupported)
      return T_("other_device_no_key_here",
                "This needs a presence check, and this device has no key for it. Use another "
                "device.");
    return T_("set_up_error_presence", "We couldn’t confirm it’s you. Try again.");
  }
  if (errorId == urnet::SidecarTeamErrorLastOwner)
    return T_("team_role_change_last_owner",
              "This is the team’s last Owner. Make someone else an Owner first.");
  if (errorId == urnet::SidecarTeamErrorMemberFirst)
    return T_("team_role_change_member_first",
              "An admin can’t get this role directly. Make them a Member first.");
  if (errorId == urnet::SidecarTeamErrorNoDevice)
    return T_("team_role_change_no_device",
              "They have no device in the team yet, so they can’t be an admin.");
  if (errorId == urnet::SidecarTeamErrorTooFewAdmins)
    return T_("team_role_change_too_few", "There aren’t enough other admins who can sign this.");
  if (errorId == urnet::SidecarTeamErrorAddressUnconfirmed) return AddressWords(errorId);
  if (errorId == urnet::SidecarTeamRoleNotAdmitted || errorId == urnet::SidecarTeamErrorRole)
    return TeamReason(errorId);
  // no answer came, so it may be signed all the same: a second one isn't the way to find out
  if (errorId == urnet::SidecarTeamErrorUnknown)
    return T_("connections_check",
              "It may have been done. Check the list before you try again.");
  // the sdk's message is for a log
  return RefusalText(errorId, {});
}

std::string AddressWords(const std::string& addressId) {
  return addressId.empty()
             ? ""
             : T_("team_address_unconfirmed",
                  "The server doesn’t confirm that this address belongs to this person, so they "
                  "can’t get a role or rights.");
}

std::string DeviceNames(const std::optional<urnet::SidecarTeamAccessSubjectList>& devices) {
  std::string names;
  for (const urnet::SidecarTeamAccessSubject& device : ValuesOf(devices))
    names += (names.empty() ? "" : ", ") + SubjectTitle(device);
  return names;
}

std::vector<std::string> SignedWords(const std::string& signatureId, const std::string& done,
                                     int64_t endsMillis) {
  if (signatureId == urnet::SidecarTeamSignaturePending)
    return {T_("team_sign_pending",
               "Signed on this device. We couldn’t confirm that it arrived, so it’s sent again "
               "once you’re online.")};
  if (signatureId != urnet::SidecarTeamSignatureProposed) return {done};
  std::vector<std::string> words = {
      T_("team_sign_waits",
         "You signed this. It takes effect once enough other admins have signed too.")};
  if (0 < endsMillis)
    words.push_back(Format(T_("team_change_ends", "Ends by itself: {}"), DayAndTime(endsMillis)));
  return words;
}

void RoleChangeSheet::Show(const std::optional<Change>& change) {
  if (!change) {
    choices_ = nullptr;
    chose_ = false;
    sheet_.Show(std::nullopt);
    return;
  }
  const std::string& step = change->state_id;
  const int64_t id = change->id;
  const bool told = step == urnet::SidecarTeamStepDone || step == urnet::SidecarTeamStepFailed;
  const bool sending = step == urnet::SidecarTeamStepSending;
  const bool asks = step == urnet::SidecarTeamStepConfirm || sending;
  ActSheet::Face face;
  face.id = id;
  // each role is a question of its own, whose end has to be seen
  face.phase = told ? step
                    : (asks ? "confirm " : "choose " + step + " ") + change->to_role_id +
                          InboxLossMark(change->inbox_keys);
  face.title = change->email.empty() ? T_("team_role_change", "Change role")
                                     : PersonName(change->email);
  if (!told) {
    face.act = Action{T_("team_role_change", "Change role"), [this, id] { acts_.confirm(id); },
                      false, change->can_confirm};
    face.act->approves = asks;
    face.busy = sending;
  }
  face.left = [this, id] { acts_.cancel(id); };
  if (sheet_.Show(face)) {
    choices_ = nullptr;
    Fill(*change, told);
  }
  if (choices_) choices_->set_sensitive(!sending);
}

void RoleChangeSheet::AddChoices(const Change& change) {
  std::vector<std::string> roles;
  if (change.choices) roles.assign(change.choices->begin(), change.choices->end());
  auto* group = Gtk::make_managed<KeyedGroup>();
  Row* chosen = nullptr;
  group->Show(roles, [&](Row& row, size_t index) {
    const std::string role = roles[index];
    row.SetTitle(TeamRole(role));
    row.SetChoice(role == change.to_role_id);
    if (role == change.to_role_id) chosen = &row;
    row.OnPress([this, id = change.id, role] {
      chose_ = true;
      acts_.choose(id, role);
    });
  });
  sheet_.column().append(*group);
  choices_ = group;
  // the rows are made anew with each choice, and the person goes on from the one they are on
  if (chosen && chose_) chosen->grab_focus();
}

void RoleChangeSheet::Fill(const Change& change, bool told) {
  Gtk::Box& words = sheet_.column();
  if (change.email.empty()) words.append(*MakeNote(ShortId(change.member_id)));
  if (change.state_id == urnet::SidecarTeamStepFailed) {
    words.append(*MakeParagraph(SignatureError(change.error_id, change.presence_id)));
    return;
  }
  if (told) {
    for (const std::string& line :
         SignedWords(change.signature_id, T_("team_role_change_done", "The role was changed."),
                     change.ends_millis))
      words.append(*MakeParagraph(line));
    return;
  }
  // whose role it is: an address alone can name the wrong person
  if (const std::string devices = DeviceNames(change.devices); !devices.empty())
    words.append(*MakeFacts({{T_("devices", "Devices"), devices}}));
  if (const std::string address = AddressWords(change.address_id); !address.empty())
    words.append(*MakeParagraph(address));
  AddChoices(change);
  if (change.state_id == urnet::SidecarTeamStepChecking) {
    words.append(*MakeSkeletonRows(1));
    return;
  }
  if (change.to_role_id.empty() || change.state_id == urnet::SidecarTeamStepEdit) return;
  words.append(*MakeFacts({{T_("team_change_role", "Role"),
                            Format(T_("team_change_from_to", "Now {0}, then {1}"),
                                   InSentence(TeamRole(change.from_role_id)),
                                   InSentence(TeamRole(change.to_role_id)))}}));
  if (1 < change.signatures_needed)
    words.append(*MakeParagraph(
        Format(T_("team_role_change_signatures",
                  "Admins who must sign: {}, including you. Nothing changes until they have."),
               CountText(change.signatures_needed))));
  if (change.needs_owner) words.append(*MakeParagraph(OwnerSigns()));
  if (const std::string follows =
          FollowsGroupWords(TeamRole(change.to_role_id), change.follows_group);
      !follows.empty())
    words.append(*MakeParagraph(follows));
  AddInboxLoss(words, change.inbox_keys,
              {change.asks_lose_keys, change.loses_keys,
               T_("team_role_change_anyway", "I read this. Change the role anyway."),
               [this, id = change.id](bool loses) { acts_.lose(id, loses); }});
  if (change.ends_invites)
    words.append(*MakeParagraph(
        T_("team_role_change_invites", "Open invites they sent end too.")));
  if (change.replaces_waiting)
    words.append(*MakeParagraph(
        T_("team_role_change_replaces",
           "Another change is waiting for signatures. This one takes its place.")));
  if (0 < change.needed_after)
    words.append(*MakeParagraph(
        Format(T_("team_role_change_needed",
                  "Signatures needed to change admins: {0} now, {1} after this."),
               CountText(change.needed_before), CountText(change.needed_after))));
}

}  // namespace urnw::sidecar::account
