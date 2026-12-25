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
    joined_.Show(!joined ? ""
                 : snapshot->waiting_for_seat
                     ? T_("team_seat_waiting_self",
                          "Every seat in the team is taken. You get access once one is free or "
                          "added.")
                     : T_("team_join_done",
                          "You’re in the team. This device gets access once someone there "
                          "approves it."));
    role_.Show(joined && !snapshot->role_id.empty()
                   ? FactsCard::Facts{{T_("team_join_role", "Your role"),
                                       TeamRole(snapshot->role_id)}}
                   : FactsCard::Facts{});
    invite_.set_visible(shown && !joined);
    invite_.set_sensitive(!sending);
    invite_.SetWrong(shown && !snapshot->invite_error_id.empty(),
                     T_("team_join_invalid", "This isn’t an invitation to a team."));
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
