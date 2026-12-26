// The Team's open invitations: whom, as what, until when and by whom, and taking one back.
// The link of one is never here, and can't be seen again.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamInvitesViewController;
using Snapshot = urnet::SidecarTeamInvitesSnapshot;
using Invite = urnet::SidecarTeamInviteRow;
using TakeBack = urnet::SidecarTeamInviteTakeBack;

std::string InvitedBy(const Invite& invite) {
  if (invite.mine) return T_("team_people_you", "You");
  return invite.inviter_email.empty()
             ? std::string()
             : Format(T_("team_invite_by", "Invited by {}"),
                      InSentence(Outside(invite.inviter_email)));
}

std::string NotTakenBack(const TakeBack& back) {
  if (back.error_id == urnet::SidecarTeamErrorInviteAccepted)
    return T_("team_invite_take_back_accepted",
              "This person has joined already. To end their access, remove them from the team.");
  if (back.error_id == urnet::SidecarTeamErrorInviteNotOpen)
    return T_("team_invite_take_back_ended", "This invitation has already ended.");
  return RefusalText(back.error_id, back.error_message);
}

class TeamInvitesScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamInvitesScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_invites_open", "Open invitations")), back_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    why_ = Gtk::make_managed<Why>();
    column().AddBlock(*why_);
    column().AddCard(rows_);
    more_ = column().AddNote(T_("team_invites_more",
                                "There are more open invitations than are shown here."));
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamInvitesViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, TeamReadWords(snapshot ? snapshot->read : std::nullopt,
                                T_("team_invites_empty", "No open invitations")));
    read_.Show(view);
    const bool shown = snapshot && view.body == ReadBody::Content;
    const std::vector<Invite> invites =
        shown ? ValuesOf(snapshot->rows) : std::vector<Invite>{};
    const bool changes = snapshot && snapshot->change_reason_id.empty();
    why_->Show(shown && !changes ? TeamReason(snapshot->change_reason_id) : std::string());
    std::vector<std::string> keys;
    for (const Invite& invite : invites) keys.push_back(invite.key);
    rows_.Show(keys, [&](Row& row, size_t i) {
      const Invite& invite = invites[i];
      // as somebody typed it: text alone, and never a link
      row.SetTitle(Outside(invite.email));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({TeamRole(invite.role_id),
                             invite.expire_millis == 0
                                 ? std::string()
                                 : Format(T_("bot_thr_until", "Until {}"),
                                          InSentence(DayAndTime(invite.expire_millis))),
                             InvitedBy(invite)}));
      if (changes) {
        row.SetAction({T_("approvals_lasting_take_back", "Take back"),
                       [this, key = invite.key] {
                         Act([key](const Controller& c) { c.openTakeBack(key); });
                       },
                       true});
      } else {
        row.SetValue({});
      }
    });
    more_->set_visible(shown && snapshot->has_more);
    ShowTakeBack(snapshot ? snapshot->take_back : std::nullopt);
  }

 private:
  void ShowTakeBack(const std::optional<TakeBack>& back) {
    // one that is taken back has left the list, which says it
    if (!back || back->state_id.empty() || back->state_id == urnet::SidecarTeamStepDone) {
      if (back && back->state_id == urnet::SidecarTeamStepDone && done_ != back->id) {
        done_ = back->id;
        Act([id = back->id](const Controller& c) { c.cancelTakeBack(id); });
      }
      back_.Show(std::nullopt);
      return;
    }
    const bool failed = back->state_id == urnet::SidecarTeamStepFailed;
    ActSheet::Face face;
    const int64_t id = face.id = back->id;
    face.phase = failed ? back->state_id : "confirm";
    face.title = T_("team_invite_take_back_title", "Take back the invitation?");
    if (!failed) {
      face.act = Action{
          T_("approvals_lasting_take_back", "Take back"),
          [this, id] { Act([id](const Controller& c) { c.confirmTakeBack(id); }); }, true};
      face.busy = back->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.cancelTakeBack(id); }); };
    if (!back_.Show(face)) return;
    back_.column().append(*MakeParagraph(
        failed ? NotTakenBack(*back)
               : Format(T_("team_invite_take_back_effect",
                           "The link for {} stops working. You can invite this person again."),
                        InSentence(Outside(back->email)))));
  }

  HeadRead read_;
  Why* why_ = nullptr;
  KeyedGroup rows_;
  Gtk::Label* more_ = nullptr;
  ActSheet back_;
  int64_t done_ = 0;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  const auto invite = [](const char* key, const char* email, const char* role, bool mine,
                         const char* by) {
    Invite row;
    row.key = key;
    row.email = email;
    row.role_id = role;
    row.mine = mine;
    row.inviter_email = by;
    row.expire_millis = 1'798'761'600'000;
    return row;
  };
  snapshot.rows = {
      invite("i1", "dana@northwind.example", urnet::SidecarTeamRoleMember, true, ""),
      invite("i2", "a.very.long.address.of.somebody@engineering.northwind.example",
             urnet::SidecarTeamRoleAdmin, false, "maria@northwind.example"),
      invite("i3", "lee@northwind.example", "one-of-a-later-server", false, "")};
  snapshot.has_more = true;
  return snapshot;
}

Snapshot SampleBack(const char* step, const char* error = "") {
  Snapshot snapshot = Sample();
  TakeBack& back = snapshot.take_back.emplace();
  back.id = 1;
  back.key = "i1";
  back.email = "dana@northwind.example";
  back.state_id = step;
  back.error_id = error;
  return snapshot;
}
#endif

}  // namespace

void AddTeamInvites(Areas& areas) {
  areas.AddScreen(kTeamInvites, MakesScreen<TeamInvitesScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamInvitesScreen>(sample)});
  };
  add("team-invites", Sample());
  Snapshot offline = Sample();
  offline.change_reason_id = urnet::SidecarTeamNotOffline;
  offline.has_more = false;
  add("team-invites-offline", offline);
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  add("team-invites-empty", none);
  add("team-invites-take-back", SampleBack(urnet::SidecarTeamStepConfirm));
  add("team-invites-accepted",
      SampleBack(urnet::SidecarTeamStepFailed, urnet::SidecarTeamErrorInviteAccepted));
#endif
}

}  // namespace urnw::sidecar::account
