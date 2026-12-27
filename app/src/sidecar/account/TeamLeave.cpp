// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamLeave.hpp"

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {

namespace {

// Why the person can't leave, or why they are still in the Team. "" for none.
std::string LeaveRefusal(const std::string& errorId) {
  if (errorId.empty()) return {};
  if (errorId == urnet::SidecarTeamErrorLastOwner)
    return T_("team_leave_error_last_owner",
              "You are the Team’s last Owner. Make somebody else an Owner first, or delete the "
              "Team.");
  if (errorId == urnet::SidecarTeamErrorAdminsUnsigned)
    return T_("team_leave_error_admins_unsigned",
              "An admin who left or was removed still counts in this Team. Ask the other admins to "
              "confirm that first. Then you can leave.");
  if (errorId == urnet::SidecarTeamErrorTooFewAdmins)
    return T_("team_leave_error_too_few_admins",
              "Without you, too few admins are left to change the Team’s admins. Let somebody else "
              "become an Owner or Admin first, or lower the number of signatures.");
  if (errorId == urnet::SidecarTeamErrorChanged)
    return T_("team_leave_error_changed",
              "The Team or your place in it changed. You are still in the Team. Please look "
              "again.");
  if (errorId == urnet::SidecarTeamErrorOffline)
    return T_("team_leave_error_offline",
              "You are offline. Nothing was sent, and you are still in the Team.");
  if (errorId == urnet::SidecarTeamErrorSignInAgain)
    return T_("api_error_sign_in_again", "Sign in again, then try once more.");
  if (errorId == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  return T_("team_leave_error_failed", "It did not work. You are still in the Team.");
}

}  // namespace

TeamLeaveSheet::TeamLeaveSheet(Gtk::Widget& over, Acts acts)
    : acts_(std::move(acts)), sheet_(over) {}

void TeamLeaveSheet::Open(const std::string& team, bool keyAtRisk) {
  ++opening_;
  open_ = true;
  lost_ = false;
  team_ = Outside(team);
  keyAtRisk_ = keyAtRisk;
  Show(nullptr);
}

void TeamLeaveSheet::Close() {
  open_ = false;
  why_ = nullptr;
  backUp_ = nullptr;
  sheet_.Show(std::nullopt);
}

void TeamLeaveSheet::Show(const Snapshot* snapshot) {
  if (!open_) return;
  const std::string step = snapshot ? snapshot->state_id : urnet::SidecarTeamStepChecking;
  if (step == urnet::SidecarTeamStepDone) {
    // the window hears of it by itself, and says it where the sign-in ends
    Close();
    return;
  }
  const bool sending = step == urnet::SidecarTeamStepSending;
  const bool failed = step == urnet::SidecarTeamStepFailed;
  // a lost answer is looked up where it was told
  if (!sending) lost_ = step == urnet::SidecarTeamStepUnknown;
  const bool asks = !lost_ && (sending || step == urnet::SidecarTeamStepConfirm);
  const bool signsIn = failed && snapshot->error_id == urnet::SidecarTeamErrorSignInAgain;

  ActSheet::Face face;
  face.id = opening_;
  face.title = Format(T_("team_leave_title", "Leave {}?"), team_);
  face.busy = sending;
  if (lost_) {
    face.phase = urnet::SidecarTeamStepUnknown;
    face.act = Action{T_("team_leave_check_again", "Check again"), [this] { acts_.retry(); }};
  } else if (signsIn) {
    face.phase = "sign-in";
    face.act = Action{T_("sign_in", "Sign in"), [this] {
                        sheet_.Leave();
                        acts_.signIn();
                      }};
  } else if (failed) {
    face.phase = step + " " + snapshot->error_id;
    face.act = Action{T_("try_again", "Try again"), [this] { acts_.retry(); }};
  } else {
    // each confirmation is read for itself
    face.phase = asks ? "ask " + std::to_string(snapshot->id) : step;
    face.act = Action{T_("team_leave_action", "Leave the Team"),
                      [this, id = asks ? snapshot->id : 0] { acts_.confirm(id); }, true,
                      asks && snapshot->can_confirm};
    face.act->approves = asks;
  }
  face.left = [this] {
    open_ = false;
    acts_.left();
  };
  if (sheet_.Show(face)) {
    why_ = nullptr;
    backUp_ = nullptr;
    if (lost_) {
      sheet_.column().append(*MakeParagraph(
          T_("team_leave_error_unknown",
             "The answer was lost. Check again to see whether you left.")));
    } else if (failed) {
      sheet_.column().append(*MakeParagraph(LeaveRefusal(snapshot->error_id)));
    } else if (asks) {
      Ask(*snapshot);
    } else {
      sheet_.column().append(*MakeSkeletonRows(3));
    }
  }
  if (why_) why_->Show(sending ? std::string() : LeaveRefusal(snapshot->error_id));
  if (backUp_) backUp_->set_sensitive(!sending);
}

void TeamLeaveSheet::Ask(const Snapshot& now) {
  Gtk::Box& words = sheet_.column();
  words.append(*MakeParagraph(
      T_("team_leave_access",
         "Your access ends now, on all your devices. Your own account stays.")));
  words.append(*MakeParagraph(
      T_("team_leave_keeps", "The Team keeps its files, mail and agents, also those you made.")));
  words.append(*MakeParagraph(T_("team_leave_keys_change",
                                 "The Team’s keys change once an admin confirms that you left.")));
  words.append(*MakeParagraph(T_("team_leave_return", "Only an invite brings you back.")));
  if (now.signs_for_admins)
    words.append(*MakeParagraph(
        T_("team_leave_signs", "You no longer sign changes for this Team.")));
  if (0 < now.waiting_count)
    words.append(*MakeParagraph(
        Format(TN_("team_leave_waiting",
                   "{} change waits for your signature. Another admin has to sign it.",
                   "{} changes wait for your signature. Another admin has to sign them.",
                   now.waiting_count),
               CountText(now.waiting_count))));
  if (keyAtRisk_) {
    words.append(*MakeParagraph(
        T_("team_leave_key_warning",
           "This device has the Team’s Bittensor key, and it isn’t saved. Once you leave, you "
           "can’t get to it here any more.")));
    backUp_ = MakeButton(ButtonKind::Secondary, {T_("bittensor_key_back_up_first", "Back up first"),
                                                 [this] {
                                                   sheet_.Leave();
                                                   acts_.backUpKey();
                                                 }});
    words.append(*backUp_);
  }
  why_ = Gtk::make_managed<Why>();
  words.append(*why_);
}

}  // namespace urnw::sidecar::account
