// Join a Team with an invitation (TM2, A4). It needs the person's sign-in alone, so it
// shows without a sidecar. The invitation is a secret: this page's entry has it, and
// lets go of it once it is used. What the page holds then goes to the page that asks the
// Team to let this device in, once this app is signed in to the Team.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/JoinedInvite.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamJoinViewController;
using Snapshot = urnet::SidecarTeamJoinSnapshot;

class TeamJoinScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamJoinScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_join", "Join a Team")),
        invite_(T_("team_join_invitation", "Invitation"), LineField::Kind::Address) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(joined_);
    column().AddCard(role_);
    column().AddBlock(invite_);
    column().AddCard(unread_);
    column().AddCard(invitation_);
    column().AddCard(report_);
    column().AddCard(as_);
    invite_.onEdit = [this](const std::string& text) {
      Act([text](const Controller& c) { c.setInvite(text); });
    };
    invite_.onEnter = [this] {
      if (canJoin_) Join();
    };
    OpenByApi([](const urnet::Api& api) { return api.openSidecarTeamJoinViewController(); });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ReadWords words = TeamReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ReadViewFor(snapshot, words);
    read_.Show(view);
    const bool shown = snapshot && view.body == ReadBody::Content;
    const bool joined = shown && snapshot->state_id == urnet::SidecarTeamStepDone;
    const bool sending = shown && snapshot->state_id == urnet::SidecarTeamStepSending;
    canJoin_ = shown && !joined && !sending && snapshot->can_join;
    if (joined) invite_.Clear();
    std::string end = !joined ? ""
                 : snapshot->was_member
                     ? T_("team_invitation_already_member", "You’re in this team already.")
                 : snapshot->waiting_for_seat
                     ? T_("team_seat_waiting_self",
                          "Every seat in the team is taken. You get access once one is free or "
                          "added.")
                     : T_("team_join_done",
                          "You’re in the team. This device gets access once someone there "
                          "approves it.");
    if (joined && snapshot->not_kept)
      end += "\n" + std::string(T_("team_join_not_kept",
                                   "This device couldn’t save the invitation. Keep it until "
                                   "someone lets this device in."));
    joined_.Show(end);
    role_.Show(joined && !snapshot->role_id.empty()
                   ? FactsCard::Facts{{T_("team_join_role", "Your role"),
                                       TeamRole(snapshot->role_id)}}
                   : FactsCard::Facts{});
    invite_.set_visible(shown && !joined);
    invite_.set_sensitive(!sending);
    invite_.SetWrong(shown && !snapshot->invite_error_id.empty(),
                     T_("team_join_invalid", "This isn’t an invitation to a team."));
    DrawInvitation(shown && !joined ? snapshot->invitation : std::nullopt);
    std::string addresses;
    if (shown && !joined) {
      for (const std::string& address : ValuesOf(snapshot->addresses))
        addresses += (addresses.empty() ? "" : "\n") + Outside(address);
    }
    as_.Show(addresses.empty() ? std::vector<std::string>{} : std::vector<std::string>{"as"},
             [&addresses](Row& row, size_t) {
               row.SetTitle(T_("team_join_as", "You join as"));
               row.SetNoteLines(-1);
               row.SetNote(addresses);
             });
    if (!shown) {
      ShowFoot({});
    } else if (joined) {
      ShowOpen(*snapshot);
    } else {
      ShowFoot({{ButtonKind::Primary,
                 {T_("bot_sessions_join", "Join"), [this] { Join(); }, false, canJoin_},
                 sending}},
               snapshot->sign_in_reason_id == urnet::SidecarTeamJoinNoAddress
                   ? T_("team_join_no_address",
                        "An invitation is for an email address, and this sign-in has none. Add "
                        "one to your account first.")
                   : RefusalText(snapshot->error_id, snapshot->error_message));
    }
  }

 private:
  // What it is for, before the person says yes to it.
  void DrawInvitation(const std::optional<urnet::SidecarTeamInvitation>& invitation) {
    const std::string state = invitation ? invitation->state_id : std::string();
    std::string unread;
    std::optional<Action> again;
    if (state == urnet::SidecarTeamInvitationReading) {
      unread = T_("team_invitation_reading", "Reading the invitation…");
    } else if (state == urnet::SidecarTeamInvitationRefused) {
      unread = InvitationRefusal(invitation->error_id);
      if (unread.empty()) unread = T_("team_invitation_invalid",
                                      "This invitation doesn’t exist any more, or the link "
                                      "isn’t whole. Ask for a new one.");
    } else if (state == urnet::SidecarTeamInvitationFailed) {
      unread = invitation->error_id == "rate_limited"
                   ? T_("team_invitation_limited",
                        "Too many tries. Wait a few minutes and try again.")
                   : T_("team_invitation_failed", "Couldn’t read the invitation.");
      again = Action{T_("try_again", "Try again"),
                     [this] { Act([](const Controller& c) { c.refresh(); }); }};
    }
    unread_.Show(unread, again);
    ShowReportName(report_, urnet::SidecarNameReportPlaceInvite,
                   state == urnet::SidecarTeamInvitationReady ? invitation->team_name
                                                              : std::string(),
                   context().open);
    std::vector<std::string> keys;
    if (state == urnet::SidecarTeamInvitationReady) {
      keys = {"to"};
      if (0 < invitation->name_changed_millis) keys.push_back("changed");
      keys.push_back("role");
      if (!invitation->inviter_email.empty()) keys.push_back("from");
      keys.push_back("until");
    }
    invitation_.Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      if (keys[at] == "to") {
        row.SetTitle(Format(T_("team_invitation_to",
                               "You’re invited to {}"), InSentence(Outside(invitation->team_name))));
      } else if (keys[at] == "changed") {
        row.SetIcon("dialog-warning-symbolic");
        row.SetTitle(Format(T_("team_invitation_name_changed",
                               "This name changed hands on {}. Make sure that it’s the team "
                               "you mean."),
                            InSentence(DayText(invitation->name_changed_millis))));
      } else if (keys[at] == "role") {
        row.SetTitle(T_("team_join_role", "Your role"));
        row.SetValue(TeamRole(invitation->role_id));
      } else if (keys[at] == "from") {
        row.SetTitle(Format(T_("team_invitation_from", "Invited by {}"),
                            InSentence(Outside(invitation->inviter_email))));
      } else {
        row.SetTitle(invitation->accepted
                         ? std::string(T_("team_invitation_accepted",
                                          "You’ve accepted this invitation. Joining again adds "
                                          "this device."))
                         : Format(T_("team_invitation_until", "Until {}"),
                                  InSentence(DayText(invitation->expires_millis))));
      }
    });
  }

  void Join() {
    invited_.Keep(invite_.text());
    Act([text = invite_.text()](const Controller& c) { c.join(text); });
  }

  // The way into the Team, which signs this app out of the person's own network.
  void ShowOpen(const Snapshot& snapshot) {
    const auto& opening = snapshot.opening;
    // the person stayed, and may open it again
    if (!opening) went_ = false;
    if (opening && !opening->by_jwt.empty() && !went_) {
      went_ = true;
      if (const auto& go = context().host.window().switchNetwork)
        go(
            opening->by_jwt,
            [this, alive = alive()] {
              if (!alive.expired()) Act([](const Controller& c) { c.stayHere(); });
            },
            Arrival(snapshot.waiting_for_seat));
    }
    const std::string refused =
        opening ? RefusalText(opening->error_id, opening->error_message) : std::string();
    ShowFoot({{ButtonKind::Primary,
               {T_("team_join_open", "Open the team"),
                [this] { Act([](const Controller& c) { c.openTeam(); }); }},
               went_ || (opening && refused.empty())}},
             refused.empty()
                 ? Format(T_("team_switch_effect",
                             "This signs you out of {} on this device. You can switch back."),
                          InSentence(Outside(snapshot.network_name)))
                 : refused);
  }

  // What opens in the Team first: asking to be let in, with the invitation, unless every
  // seat is taken.
  std::function<std::vector<Route>()> Arrival(bool waitsForSeat) const {
    if (invited_.text().empty() || waitsForSeat) return {};
    const auto invite = std::make_shared<JoinedInvite>();
    invite->Keep(invited_.text());
    return [invite] {
      JoinedInvite::Held().Keep(invite->text());
      return std::vector<Route>{Route{kTeam}, Route{kTeamAsk}};
    };
  }

  HeadRead read_;
  MessageCard joined_;
  FactsCard role_;
  LineField invite_;
  MessageCard unread_;
  KeyedGroup invitation_;
  KeyedGroup report_;
  KeyedGroup as_;
  JoinedInvite invited_;  // what the person joined with
  bool canJoin_ = false;
  bool went_ = false;  // to the Team: this network's pages are on their way out
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const char* step) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.addresses = urnet::StringList{"sam@northwind.example"};
  snapshot.network_name = "sam";
  snapshot.state_id = step;
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamJoinScreen>(sample)});
  };
  add("team-join", Sample(urnet::SidecarTeamStepEdit));
  Snapshot read = Sample(urnet::SidecarTeamStepEdit);
  read.has_invite = read.can_join = true;
  read.invitation = urnet::SidecarTeamInvitation{};
  read.invitation->state_id = urnet::SidecarTeamInvitationReady;
  read.invitation->team_name = "northwind";
  read.invitation->role_id = urnet::SidecarTeamRoleMember;
  read.invitation->inviter_email = "dana@northwind.example";
  read.invitation->expires_millis = g_get_real_time() / 1000 + int64_t{5} * 24 * 3600 * 1000;
  read.invitation->name_changed_millis = g_get_real_time() / 1000 - int64_t{9} * 24 * 3600 * 1000;
  add("team-join-invitation", read);
  Snapshot ended = Sample(urnet::SidecarTeamStepEdit);
  ended.invitation = urnet::SidecarTeamInvitation{};
  ended.invitation->state_id = urnet::SidecarTeamInvitationRefused;
  ended.invitation->error_id = urnet::SidecarTeamErrorInviteExpired;
  add("team-join-ended", ended);
  Snapshot wrong = Sample(urnet::SidecarTeamStepEdit);
  wrong.invite_error_id = "invalid";
  add("team-join-wrong", wrong);
  Snapshot none = Sample(urnet::SidecarTeamStepEdit);
  none.addresses.reset();
  none.sign_in_reason_id = urnet::SidecarTeamJoinNoAddress;
  add("team-join-no-address", none);
  Snapshot joined = Sample(urnet::SidecarTeamStepDone);
  joined.role_id = urnet::SidecarTeamRoleMember;
  add("team-joined", joined);
  Snapshot waits = Sample(urnet::SidecarTeamStepDone);
  waits.waiting_for_seat = true;
  add("team-joined-waits", waits);
  joined.was_member = joined.not_kept = true;
  add("team-joined-again", joined);
  Snapshot here = Sample(urnet::SidecarTeamStepFailed);
  here.error_id = urnet::SidecarTeamErrorInviteHere;
  here.can_join = false;
  add("team-join-here", here);
}
#endif

}  // namespace

void AddTeamJoin(Areas& areas) {
  areas.AddScreen(kTeamJoin, MakesScreen<TeamJoinScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
