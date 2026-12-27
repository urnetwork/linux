// The Team's people: everyone in it, a person's page, changing their role, taking them out
// of it, and ending their access at once where that has to wait (TM1).
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/InboxLoss.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamPeopleViewController;
using Snapshot = urnet::SidecarTeamPeopleSnapshot;
using Person = urnet::SidecarTeamPersonRow;
using Removal = urnet::SidecarTeamRemoval;
using Suspension = urnet::SidecarTeamSuspension;

// What keeps a person out: a seat, an admin until now, or the end of their access. The sdk
// never says two of them.
std::string OutFor(const Person& person) {
  if (person.suspended) return T_("team_suspended", "Suspended");
  if (person.waiting_for_seat) return T_("team_seat_waiting", "Waiting for a seat");
  return person.pending ? T_("team_people_pending", "Pending") : "";
}

// The person's own mark, what tells one without an address apart, the role, and what is
// not finished about them.
std::string Facts(const Person& person) {
  return JoinFacts({person.me ? T_("team_people_you", "You") : "",
                    PersonId(person.email, person.key), TeamRole(person.role_id),
                    OutFor(person)});
}

// Why a removal was not made, where the Team has to do something first.
std::string RemovalWaits(const Removal& removal) {
  if (removal.can_suspend && removal.error_id == urnet::SidecarTeamErrorAdminsUnsigned)
    return T_("team_remove_waits_unsigned",
              "Nobody was removed. An admin who left or was removed still counts in this Team. "
              "Sign that removal first.");
  if (removal.can_suspend && removal.error_id == urnet::SidecarTeamErrorTooFewAdmins)
    return T_("team_remove_waits_too_few",
              "Nobody was removed. Without this person, too few admins are left to change the "
              "Team’s admins. Let somebody else become an Owner or Admin first, or lower the "
              "number of signatures.");
  if (removal.can_suspend && removal.error_id == urnet::SidecarTeamErrorLogUnread)
    return T_("team_remove_waits_log",
              "Nobody was removed. The Team’s log couldn’t be read just now. Please try again.");
  return RefusalText(removal.error_id, removal.error_message);
}

class TeamPeopleScreen : public ListScreen<Controller, Snapshot, Person> {
 public:
  explicit TeamPeopleScreen(const ScreenContext& context)
      : ListScreen(context, T_("team_people", "People")),
        roleChange_(*this,
                    {[this](int64_t id, const std::string& role) {
                       Act([id, role](const Controller& c) { c.chooseRole(id, role); });
                     },
                     [this](int64_t id, bool loses) {
                       Act([id, loses](const Controller& c) { c.setRoleChangeLosesKeys(id, loses); });
                     },
                     [this](int64_t id) {
                       Act([id](const Controller& c) { c.confirmRoleChange(id); });
                     },
                     [this](int64_t id) {
                       Act([id](const Controller& c) { c.cancelRoleChange(id); });
                     }}),
        removal_(*this),
        suspension_(*this) {
    head().AddCard(short_);
    head().AddBlock(owed_);
    oneOwner_ = head().AddNote(
        T_("team_one_owner_advice",
           "This team has only one Owner. If they lose their devices and have no recovery key, nobody "
           "can name a new Owner. Make a second person an Owner too."));
    oneOwner_->set_visible(false);
    search_ =
        MakeSearch(T_("team_people_search", "Search people"), [this](const std::string& query) {
          Act([query](const Controller& c) { c.setQuery(query); });
        });
    search_->set_visible(false);
    head().AddBlock(*search_);
    head().AddBlock(read());
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
    list().MakeCards([this](Row& row, const Person& person) {
      row.SetTitle(PersonName(person.email));
      row.SetNote(Facts(person));
      row.SetGo();
      row.SetSelected(person.key == openKey());
      row.OnPress(
          [this, key = person.key] { Act([key](const Controller& c) { c.openPerson(key); }); });
    });

    inner().AddCard(suspended_);
    inner().AddCard(person_);
    inner().AddCard(changeRole_);
    inner().AddCard(remove_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamPeopleViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ReadWords words = TeamReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "",
                                    T_("team_people_empty", "No people to show"));
    words.notAllowed =
        T_("team_people_role_refused", "You don’t have permission to view this team’s people.");
    ShowRows(snapshot, words);
    search_->set_visible(snapshot && snapshot->show_search);
    short_.Show(snapshot ? AdminsShort(snapshot->admins_standing_id) : "");
    ShowOwed(snapshot);
    oneOwner_->set_visible(snapshot && snapshot->one_owner);
    if (snapshot && snapshot->person && snapshot->person->row) {
      ShowPerson(*snapshot->person->row, snapshot->person->role_reason_id,
                 snapshot->person->remove_reason_id);
      ShowSuspended(*snapshot->person, snapshot->suspension);
    } else {
      CloseInner();
    }
    roleChange_.Show(snapshot ? snapshot->role_change : std::nullopt);
    ShowEnd(snapshot ? snapshot->removal : std::nullopt,
            snapshot ? snapshot->suspension : std::nullopt);
  }

 private:
  // A person the server removed, whose devices keep their access until this person signs it.
  void ShowOwed(const Snapshot* snapshot) {
    std::string shown;
    std::vector<std::pair<std::string, std::string>> owed;
    std::string standing;
    if (snapshot) {
      shown = standing = AdminsOneLeft(snapshot->admins_standing_id);
      for (const std::string& id : ValuesOf(snapshot->owed_member_ids)) {
        const Person* person = list().Find(id);
        owed.emplace_back(id, person ? person->email : std::string());
        shown += id + " " + owed.back().second + "\n";
      }
    }
    if (shown == shownOwed_) return;
    shownOwed_ = shown;
    while (Gtk::Widget* child = owed_.get_first_child()) owed_.remove(*child);
    for (const auto& [id, email] : owed) {
      AttentionParts parts;
      parts.title = PersonName(email);
      parts.text = JoinFacts(
          {PersonId(email, id), T_("team_removal_owed",
                                   "Removed at the server. Their devices keep access until an "
                                   "admin signs it.")});
      // it is the Team's, so it is said once
      if (!standing.empty()) parts.text += "\n" + std::exchange(standing, {});
      parts.actions = {{T_("other_device_review", "Review"), [this, id = id] {
                          Act([id](const Controller& c) { c.openRemoval(id); });
                        }}};
      owed_.append(*MakeAttention(parts));
    }
    owed_.set_visible(!owed.empty());
  }

  // An act on the person that opens a sheet, absent where it is never theirs to do, and off
  // with why where it can't be done now.
  void ShowAct(KeyedGroup& card, const Glib::ustring& title, const std::string& reason,
               const std::function<void()>& open) {
    const bool offered = reason != urnet::SidecarTeamNotRole && reason != urnet::SidecarTeamNotMe;
    card.Show(offered ? std::vector<std::string>{reason.empty() ? "on" : "off"}
                      : std::vector<std::string>{},
              [&](Row& row, size_t) {
                row.SetTitle(title);
                if (!reason.empty()) {
                  row.SetOff(TeamReason(reason));
                  return;
                }
                row.SetGo();
                row.OnPress(open);
              });
  }

  void ShowPerson(const Person& person, const std::string& roleReason,
                  const std::string& removeReason) {
    person_.Show({"role", "address", "id"}, [&](Row& row, size_t index) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (index == 0) {
        row.SetTitle(TeamRole(person.role_id));
        row.SetNote(
            JoinFacts({person.me ? T_("team_people_you", "You") : "",
                       person.role_signed ? T_("team_people_signed_role", "Signed role") : "",
                       OutFor(person)}));
      } else if (index == 1) {
        // the page's name is cut where it is long, and this one never
        row.SetTitle(T_("site_app_email", "Email"));
        row.SetNote(PersonName(person.email));
      } else {
        row.SetTitle(T_("team_people_member_id", "Member ID"));
        row.SetNote(Outside(person.key));
      }
    });
    ShowAct(changeRole_, T_("team_role_change", "Change role"), roleReason,
            [this, key = person.key] {
              Act([key](const Controller& c) { c.openRoleChange(key); });
            });
    ShowAct(remove_, T_("team_remove", "Remove from the team"), removeReason,
            [this, key = person.key] {
              Act([key](const Controller& c) { c.openRemoval(key); });
            });
    OpenInner(person.key, PersonName(person.email),
              [this] { Act([](const Controller& c) { c.closePerson(); }); });
  }

  // Their access was ended while they stay in the Team, and can be given back.
  void ShowSuspended(const urnet::SidecarTeamPerson& shown,
                     const std::optional<Suspension>& change) {
    const Person& person = *shown.row;
    const Suspension* back =
        change && !change->suspends && change->member_id == person.key ? &*change : nullptr;
    const bool sending = back && back->state_id == urnet::SidecarTeamStepSending;
    std::string text = person.suspended ? T_("team_suspended", "Suspended") : "";
    if (person.suspended && person.removal_waits)
      text += "\n" + std::string(
                         T_("team_suspended_removal_waits",
                            "Your identity provider removed this person. They have no access any "
                            "more. The removal goes on by itself once enough admins are left to "
                            "sign."));
    if (person.suspended && back && back->state_id == urnet::SidecarTeamStepFailed)
      text += "\n" + RefusalText(back->error_id, back->error_message);
    std::optional<Action> restore;
    if (shown.can_restore || sending)
      restore = Action{T_("team_restore", "Give access back"),
                       [this, key = person.key] {
                         Act([key](const Controller& c) { c.restorePerson(key); });
                       },
                       false, shown.can_restore && !sending};
    suspended_.Show(text, restore);
    // the page says it
    if (back && back->state_id == urnet::SidecarTeamStepDone) CloseSuspension();
  }

  void CloseSuspension() { Act([](const Controller& c) { c.closeSuspension(); }); }

  // One sheet at a time: the removal, or the end of the access that it offered.
  void ShowEnd(const std::optional<Removal>& removal, const std::optional<Suspension>& change) {
    const Suspension* sent = change && change->suspends ? &*change : nullptr;
    if (removal && removal->id != suspends_.removal) suspends_ = {};
    const bool asks = removal && removal->can_suspend && 0 < suspends_.removal;
    if (sent && sent->state_id == urnet::SidecarTeamStepDone) {
      // the person's page says it
      suspension_.Show(std::nullopt);
      CloseSuspension();
    } else if (sent || asks) {
      removal_.Show(std::nullopt);
      ShowSuspension(sent);
      return;
    } else {
      suspension_.Show(std::nullopt);
    }
    ShowRemoval(removal);
  }

  // Whether the access ends now, asked on its own, and then that it is on its way.
  void ShowSuspension(const Suspension* sent) {
    const bool failed = sent && sent->state_id == urnet::SidecarTeamStepFailed;
    ActSheet::Face face;
    face.id = suspends_.removal;
    face.phase = failed ? "failed" : "confirm";
    face.title = T_("team_suspend", "Suspend access");
    if (!failed) {
      face.act = Action{T_("team_suspend", "Suspend access"),
                        [this, key = suspends_.member] {
                          Act([key](const Controller& c) { c.suspendPerson(key); });
                        },
                        true};
      face.act->approves = true;
      face.busy = sent != nullptr;
    }
    face.left = [this, sent = sent != nullptr, id = suspends_.removal] {
      if (sent) {
        CloseSuspension();
      } else {
        Act([id](const Controller& c) { c.cancelRemoval(id); });
      }
    };
    if (!suspension_.Show(face)) return;
    Gtk::Box& words = suspension_.column();
    words.append(*MakeParagraph(JoinFacts(
        {PersonName(suspends_.email), PersonId(suspends_.email, suspends_.member)})));
    if (failed) {
      words.append(*MakeParagraph(RefusalText(sent->error_id, sent->error_message)));
      return;
    }
    words.append(*MakeParagraph(
        T_("team_suspend_effect",
           "Their access ends now, on all their devices. They stay in the Team, and you can give "
           "their access back.")));
    words.append(*MakeParagraph(
        T_("team_suspend_keeps",
           "The Team’s keys don’t change: only a removal does that. Apps they approved for the "
           "Team, and sites they let the Team pay at, have to be approved again.")));
  }

  // What removing the person signs, asked once, and then what became of it. One that has to
  // wait offers to end their access now.
  void ShowRemoval(const std::optional<Removal>& removal) {
    if (!removal) {
      removal_.Show(std::nullopt);
      return;
    }
    const std::string& step = removal->state_id;
    const bool told = step == urnet::SidecarTeamStepDone || step == urnet::SidecarTeamStepFailed;
    const bool checking = step == urnet::SidecarTeamStepChecking;
    ActSheet::Face face;
    const int64_t id = face.id = removal->id;
    const bool waits = step == urnet::SidecarTeamStepFailed && removal->can_suspend;
    // another loss is another question
    face.phase = waits      ? "waits"
                 : told     ? step
                 : checking ? "checking"
                            : "confirm" + InboxLossMark(removal->inbox_keys);
    face.title = removal->email.empty() ? T_("team_remove", "Remove from the team")
                                        : Format(T_("models_remove_title", "Remove {}?"),
                                                 InSentence(PersonName(removal->email)));
    if (!told) {
      face.act = Action{T_("remove", "Remove"),
                        [this, id] { Act([id](const Controller& c) { c.confirmRemoval(id); }); },
                        true, removal->can_confirm};
      face.act->approves = !checking;
      face.busy = step == urnet::SidecarTeamStepSending;
    } else if (waits) {
      face.act = Action{T_("team_suspend", "Suspend access"),
                        [this, asks = Suspends{id, removal->member_id, removal->email}] {
                          // after the press, whose sheet this takes away
                          this->context().host.loops().main([this, asks, alive = alive()] {
                            if (alive.expired()) return;
                            suspends_ = asks;
                            removal_.Show(std::nullopt);
                            ShowSuspension(nullptr);
                          });
                        },
                        true};
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.cancelRemoval(id); }); };
    if (removal_.Show(face)) FillRemoval(*removal, told, checking);
  }

  void FillRemoval(const Removal& removal, bool told, bool checking) {
    Gtk::Box& words = removal_.column();
    if (removal.email.empty()) words.append(*MakeNote(ShortId(removal.member_id)));
    if (checking) {
      words.append(*MakeSkeletonRows(1));
      return;
    }
    if (told && removal.state_id == urnet::SidecarTeamStepFailed) {
      words.append(*MakeParagraph(RemovalWaits(removal)));
      if (removal.can_suspend) AddFirst(words, removal);
      return;
    }
    if (told) {
      words.append(
          *MakeParagraph(removal.signature_id == urnet::SidecarTeamSignatureProposed
                             ? T_("other_device_pending", "Waiting for another admin")
                         : removal.signature_id == urnet::SidecarTeamSignaturePending
                             ? T_("team_remove_pending",
                                  "Signed on this device. It takes effect once you’re online.")
                             : T_("team_removed", "Removed. Their access has ended.")));
      if (removal.key_still_admits)
        words.append(*MakeParagraph(
            T_("team_remove_key_admits",
               "A copy of an auth key can still add a device until the key expires.")));
      return;
    }
    words.append(*MakeParagraph(
        T_("team_remove_effect",
           "They lose access to this team on all their devices. They keep their own account.")));
    words.append(*MakeParagraph(
        T_("team_remove_invites", "Open invites they sent or received end too.")));
    words.append(*MakeParagraph(
        T_("team_remove_keeps",
           "Their devices get nothing new from this network. They keep what they already "
           "downloaded.")));
    words.append(*MakeParagraph(
        T_("team_remove_services",
           "The network’s copy of their sign-ins to connected services is deleted. Google and "
           "Microsoft are not told.")));
    std::vector<std::pair<Glib::ustring, Glib::ustring>> facts = {
        {T_("team_remove_devices", "Devices that lose access"), CountText(removal.device_count)}};
    if (0 < removal.agent_count)
      facts.emplace_back(T_("team_remove_agents", "Agents that stay with the team"),
                         CountText(removal.agent_count));
    if (0 < removal.project_count)
      facts.emplace_back(T_("team_remove_projects", "Projects that get a new key"),
                         CountText(removal.project_count));
    if (1 < removal.signatures_needed)
      facts.emplace_back(T_("other_device_signatures", "Signatures required"),
                         CountText(removal.signatures_needed));
    words.append(*MakeFacts(facts));
    if (removal.needs_owner) words.append(*MakeParagraph(OwnerSigns()));
    AddInboxLoss(words, removal.inbox_keys,
                {removal.asks_lose_keys, removal.loses_keys,
                 T_("team_remove_anyway", "I read this. Remove them anyway."),
                 [this, id = removal.id](bool loses) {
                   Act([id, loses](const Controller& c) { c.setRemovalLosesKeys(id, loses); });
                 }});
  }

  // What comes before a removal that waits: whose removal is signed first, or the same again.
  void AddFirst(Gtk::Box& words, const Removal& removal) {
    const auto open = [this](const std::string& id) {
      Act([id](const Controller& c) { c.openRemoval(id); });
    };
    if (removal.error_id == urnet::SidecarTeamErrorLogUnread) {
      words.append(*MakeButton(ButtonKind::Secondary, {T_("try_again", "Try again"),
                                                       [open, id = removal.member_id] { open(id); }}));
      return;
    }
    const auto& ids = ValuesOf(removal.unsigned_member_ids);
    if (ids.empty()) return;
    auto* first = Gtk::make_managed<KeyedGroup>();
    first->Show(ids, [&](Row& row, size_t i) {
      const Person* person = list().Find(ids[i]);
      const std::string email = person ? person->email : std::string();
      row.SetTitle(PersonName(email));
      row.SetNote(PersonId(email, ids[i]));
      row.SetGo(T_("other_device_review", "Review"));
      row.OnPress([open, id = ids[i]] { open(id); });
    });
    words.append(*first);
  }

  // The removal whose person's access is to end now, as the person asked: 0 for none.
  struct Suspends {
    int64_t removal = 0;
    std::string member;
    std::string email;
  };

  MessageCard short_;
  Gtk::Box owed_{Gtk::Orientation::VERTICAL, 12};
  std::string shownOwed_ = "?";
  Gtk::Label* oneOwner_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  MessageCard suspended_;
  KeyedGroup person_;
  KeyedGroup changeRole_;
  KeyedGroup remove_;
  RoleChangeSheet roleChange_;
  ActSheet removal_;
  ActSheet suspension_;
  Suspends suspends_;
};

#ifdef UR_DEVELOPER_SHELL
Person SamplePerson(const char* key, const char* email, const char* role) {
  Person person;
  person.key = key;
  person.email = email;
  person.role_id = role;
  person.role_signed = true;
  return person;
}

Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.show_search = true;
  urnet::SidecarTeamPersonRowList people = {
      SamplePerson("0190a1f2-88f1-7a4f-9d10-2f6c1b7e0001", "sam@northwind.example",
                   urnet::SidecarTeamRoleOwner),
      SamplePerson("0190a1f2-88f1-7a4f-9d10-2f6c1b7e0002", "dana@northwind.example",
                   urnet::SidecarTeamRoleAdmin),
      SamplePerson("0190a1f2-88f1-7a4f-9d10-2f6c1b7e0003",
                   "somebody.with-a-very-long-address@design.northwind.example",
                   urnet::SidecarTeamRoleMember),
      SamplePerson("4be81c70-88f1-7a4f-9d10-2f6c1b7e0004", "", urnet::SidecarTeamRoleMember),
      SamplePerson("0190a1f2-88f1-7a4f-9d10-2f6c1b7e0005", "lee@northwind.example",
                   urnet::SidecarTeamRoleAuditor)};
  people[0].me = true;
  people[3].pending = true;
  people[4].waiting_for_seat = true;
  SampleRows(snapshot.list, snapshot.rows, std::move(people));
  return snapshot;
}

Snapshot SampleOpen(size_t index, const char* reason) {
  Snapshot snapshot = Sample();
  snapshot.person = urnet::SidecarTeamPerson{};
  snapshot.person->row = snapshot.rows->at(index);
  snapshot.person->role_reason_id = snapshot.person->remove_reason_id = reason;
  return snapshot;
}

Snapshot SampleRemoval(const char* step) {
  Snapshot snapshot = SampleOpen(2, "");
  snapshot.removal = Removal{};
  Removal& removal = *snapshot.removal;
  removal.id = 1;
  removal.member_id = snapshot.person->row->key;
  removal.email = snapshot.person->row->email;
  removal.state_id = step;
  removal.device_count = 3;
  removal.agent_count = 2;
  removal.signatures_needed = 2;
  removal.signature_id = urnet::SidecarTeamSignaturePending;
  removal.key_still_admits = true;
  return snapshot;
}

Snapshot SampleRoleChange(const char* step) {
  Snapshot snapshot = SampleOpen(2, "");
  urnet::SidecarTeamRoleChange change;
  change.id = 1;
  change.member_id = snapshot.person->row->key;
  change.email = snapshot.person->row->email;
  change.state_id = step;
  change.choices = {urnet::SidecarTeamRoleOwner, urnet::SidecarTeamRoleAdmin,
                    urnet::SidecarTeamRoleAuditor};
  change.from_role_id = urnet::SidecarTeamRoleMember;
  if (change.state_id != urnet::SidecarTeamStepEdit)
    change.to_role_id = urnet::SidecarTeamRoleAdmin;
  change.signatures_needed = 2;
  change.needed_before = 2;
  change.needed_after = 3;
  change.ends_invites = change.replaces_waiting = true;
  change.signature_id = urnet::SidecarTeamSignatureProposed;
  change.ends_millis = 1766836800000;
  snapshot.role_change = change;
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamPeopleScreen>(sample)});
  };
  add("team-people", Sample());
  Snapshot owed = Sample();
  owed.owed_member_ids = {owed.rows->at(3).key};
  add("team-people-owed", owed);
  Snapshot oneOwner = Sample();
  oneOwner.one_owner = true;
  add("team-people-one-owner", oneOwner);
  add("team-person", SampleOpen(2, ""));
  add("team-person-off", SampleOpen(3, urnet::SidecarTeamNotOffline));
  add("team-role-choose", SampleRoleChange(urnet::SidecarTeamStepEdit));
  add("team-role-confirm", SampleRoleChange(urnet::SidecarTeamStepConfirm));
  add("team-role-signed", SampleRoleChange(urnet::SidecarTeamStepDone));
  Snapshot ownerSigns = SampleRoleChange(urnet::SidecarTeamStepConfirm);
  ownerSigns.role_change->to_role_id = urnet::SidecarTeamRoleOwner;
  ownerSigns.role_change->needs_owner = true;
  add("team-role-owner-signs", ownerSigns);
  Snapshot lastOwner = SampleRoleChange(urnet::SidecarTeamStepFailed);
  lastOwner.role_change->error_id = urnet::SidecarTeamErrorLastOwner;
  add("team-role-last-owner", lastOwner);
  add("team-remove", SampleRemoval(urnet::SidecarTeamStepConfirm));
  add("team-removed", SampleRemoval(urnet::SidecarTeamStepDone));
  const auto waits = [](const char* errorId) {
    Snapshot snapshot = SampleRemoval(urnet::SidecarTeamStepFailed);
    snapshot.removal->error_id = errorId;
    snapshot.removal->can_suspend = true;
    if (snapshot.removal->error_id == urnet::SidecarTeamErrorAdminsUnsigned) {
      snapshot.owed_member_ids = {snapshot.rows->at(1).key, snapshot.rows->at(3).key};
      snapshot.removal->unsigned_member_ids = snapshot.owed_member_ids;
      snapshot.admins_standing_id = urnet::SidecarTeamAdminsOneLeft;
    }
    return snapshot;
  };
  add("team-remove-waits", waits(urnet::SidecarTeamErrorAdminsUnsigned));
  add("team-remove-waits-few", waits(urnet::SidecarTeamErrorTooFewAdmins));
  add("team-remove-waits-log", waits(urnet::SidecarTeamErrorLogUnread));
  Snapshot suspending = SampleOpen(2, "");
  suspending.suspension = Suspension{};
  suspending.suspension->member_id = suspending.person->row->key;
  suspending.suspension->suspends = true;
  suspending.suspension->state_id = urnet::SidecarTeamStepSending;
  add("team-suspend", suspending);
  Snapshot suspended = SampleOpen(2, "");
  suspended.rows->at(2).suspended = suspended.person->row->suspended = true;
  suspended.person->can_restore = true;
  add("team-person-suspended", suspended);
  suspended.person->row->removal_waits = true;
  suspended.suspension = Suspension{};
  suspended.suspension->member_id = suspended.person->row->key;
  suspended.suspension->state_id = urnet::SidecarTeamStepFailed;
  suspended.suspension->error_id = urnet::SidecarTeamErrorFailed;
  add("team-person-suspended-waits", suspended);
  Snapshot tooFew = Sample();
  tooFew.admins_standing_id = urnet::SidecarTeamAdminsShort;
  add("team-people-short", tooFew);
  Snapshot refused;
  refused.read = SampleRead<urnet::SidecarReadState>("not_allowed");
  add("team-people-refused", refused);
}
#endif

}  // namespace

void AddTeamPeople(Areas& areas) {
  areas.AddScreen(kTeamPeople, MakesScreen<TeamPeopleScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
