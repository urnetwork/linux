// Ask to be let in to a Team (TM2): a person's first device waits outside the Team's
// network until somebody there lets it in. It asks with the invitation they were sent, and
// shows its safety number, which the two people compare by another way than the invitation
// came. The page opens by itself after the person joined, with the invitation they joined
// with. The invitation is a secret: this page's entry has it, and lets go of it once it is
// used.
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

using Controller = urnet::SidecarTeamAskViewController;
using Snapshot = urnet::SidecarTeamAskSnapshot;

// Why the invitation is none that this device can ask with, "" for one that is.
std::string InviteWords(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarTeamAskPartInvite)
    return T_("team_ask_part", "The end of this invitation is missing. Paste the whole link.");
  if (id == urnet::SidecarTeamAskOtherTeam)
    return T_("team_ask_other_team", "This invitation is for another team.");
  return T_("team_join_invalid", "This isn’t an invitation to a team.");
}

class TeamAskScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamAskScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_ask", "Ask to be let in")),
        invite_(T_("team_join_invitation", "Invitation"), LineField::Kind::Address) {
    LeadsIntoNetwork();
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    refused_ = column().AddNote(
        T_("device_key_refused",
           "This key no longer lets devices in. Somebody has to approve this device."));
    stands_ = MakeParagraph({});
    column().AddBlock(*stands_);
    compare_ = column().AddNote(
        T_("team_ask_compare",
           "The person who invited you sees a safety number for this device. Call or meet them, "
           "and check that it’s this one. Don’t compare it in the chat or mail that the "
           "invitation came in."));
    number_ = MakeSafetyNumber();
    column().AddBlock(*number_);
    // asking anew, with another invitation, is behind a press while the first one waits
    again_ = MakeButton(ButtonKind::Text, {T_("team_ask_again", "Ask again"), [this] {
                                             opened_ = true;
                                             DrawFields();
                                             invite_.child_focus(Gtk::DirectionType::TAB_FORWARD);
                                           }});
    again_->set_halign(Gtk::Align::START);
    column().AddBlock(*again_);
    column().AddBlock(invite_);
    invite_.onEdit = [this](const std::string&) { Tell(); };
    invite_.Fill(JoinedInvite::Held().text());
    invite_.onEnter = [this] {
      if (canAsk_) Ask();
    };
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamAskViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, snapshot ? TeamReadWords(snapshot->read) : TeamReadWords(std::string()));
    read_.Show(view);
    const bool shown = snapshot && view.body == ReadBody::Content;
    const bool in = shown && snapshot->device_id == urnet::SidecarTeamAskIn;
    const bool asked = shown && snapshot->state_id == urnet::SidecarTeamStepDone;
    // it asked, also before the read after it is here
    const bool waits = shown && !in && (snapshot->device_id == urnet::SidecarTeamAskWaits || asked);
    // a controller that just opened hears what stands in the field
    if (!snapshot) told_ = false;
    if (snapshot && !told_) {
      told_ = true;
      if (!invite_.text().empty()) Tell();
    }
    if (in || (asked_ && asked)) {
      asked_ = opened_ = false;
      invite_.Clear();
      JoinedInvite::Held().Drop();
    }
    refused_->set_visible(shown && !in && snapshot->key_refused);
    stands_->set_visible(shown);
    const std::string stands =
        in      ? T_("team_ask_in", "This device is in the team’s network.")
        : waits ? T_("team_ask_waits", "Waiting for somebody to let this device in")
                : T_("team_ask_about",
                     "You’re in the team, but this device isn’t in its network yet. Paste your "
                     "invitation to ask the person who sent it.");
    if (shown && stands_->get_text().raw() != stands) {
      // it was let in while the person looked on
      if (!stands_->get_text().empty()) Announce(*this, stands);
      stands_->set_text(stands);
    }
    const std::string number =
        waits ? NumberLines(ValuesOf(snapshot->safety_number)) : std::string();
    ShowSafetyNumber(*number_, number);
    compare_->set_visible(!number.empty());
    now_ = shown ? *snapshot : Snapshot{};
    waits_ = waits;
    asks_ = shown && !in;
    DrawFields();
  }

 private:
  // The invitation and the one press that asks with it.
  void DrawFields() {
    const bool fields = asks_ && (!waits_ || opened_);
    const bool sending = now_.state_id == urnet::SidecarTeamStepSending;
    canAsk_ = fields && !sending && now_.can_ask;
    again_->set_visible(asks_ && !fields);
    invite_.set_visible(fields);
    invite_.set_sensitive(!sending);
    const std::string wrong = InviteWords(now_.invite_error_id);
    invite_.SetWrong(!wrong.empty(), wrong);
    if (!fields) {
      ShowFoot({});
      return;
    }
    ShowFoot({{ButtonKind::Primary,
               {waits_ ? T_("team_ask_again", "Ask again") : T_("team_ask", "Ask to be let in"),
                [this] { Ask(); }, false, canAsk_},
               sending}},
             RefusalText(now_.error_id, now_.error_message));
  }

  void Tell() {
    Act([text = invite_.text()](const Controller& c) { c.setInvite(text); });
  }

  void Ask() {
    asked_ = true;
    Act([text = invite_.text()](const Controller& c) { c.ask(text); });
  }

  HeadRead read_;
  Gtk::Label* refused_ = nullptr;
  Gtk::Label* stands_ = nullptr;
  Gtk::Label* number_ = nullptr;
  Gtk::Label* compare_ = nullptr;
  Gtk::Button* again_ = nullptr;
  LineField invite_;
  Snapshot now_;         // without a read, one that says nothing
  bool asks_ = false;    // this device is still outside
  bool waits_ = false;   // and asked already
  bool opened_ = false;  // the person asks anew
  bool canAsk_ = false;
  bool asked_ = false;  // with what stands in the field
  bool told_ = false;   // the controller heard what stood there when it opened
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const char* device) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.device_id = device;
  snapshot.state_id = urnet::SidecarTeamStepEdit;
  // written for this preview: no device's
  snapshot.safety_number = urnet::StringList{"12345", "23456", "34567", "45678", "56789", "67890",
                                             "78901", "89012", "90123", "01234", "13579", "24680"};
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamAskScreen>(sample)});
  };
  add("team-ask", Sample(urnet::SidecarTeamAskNone));
  Snapshot part = Sample(urnet::SidecarTeamAskNone);
  part.invite_error_id = urnet::SidecarTeamAskPartInvite;
  add("team-ask-part", part);
  Snapshot other = Sample(urnet::SidecarTeamAskNone);
  other.invite_error_id = urnet::SidecarTeamAskOtherTeam;
  add("team-ask-other-team", other);
  add("team-ask-waits", Sample(urnet::SidecarTeamAskWaits));
  // before the read after it, and before this device knows its number
  Snapshot asked = Sample(urnet::SidecarTeamAskNone);
  asked.state_id = urnet::SidecarTeamStepDone;
  asked.safety_number.reset();
  add("team-ask-asked", asked);
  Snapshot failed = Sample(urnet::SidecarTeamAskNone);
  failed.has_invite = failed.can_ask = true;
  failed.state_id = urnet::SidecarTeamStepFailed;
  failed.error_id = urnet::SidecarTeamErrorFailed;
  add("team-ask-failed", failed);
  add("team-ask-in", Sample(urnet::SidecarTeamAskIn));
}
#endif

}  // namespace

void AddTeamAsk(Areas& areas) {
  areas.AddScreen(kTeamAsk, MakesScreen<TeamAskScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
