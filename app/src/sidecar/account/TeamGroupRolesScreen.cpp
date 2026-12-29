// Groups and roles (TM8): which group at the Team's identity provider stands for which role,
// whom the provider says should get one, and who kept one after leaving their group. Nobody
// gets a role through this page but by a person's own press on the names that it shows; the
// controller has every rule. A group's and a person's name are other people's words.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/InboxLoss.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamGroupParts.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamRulesChange.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamGroupRolesViewController;
using Snapshot = urnet::SidecarTeamGroupRolesSnapshot;
using ProviderGroup = urnet::SidecarTeamProviderGroup;
using Person = urnet::SidecarTeamGroupPerson;
using Change = urnet::SidecarTeamGroupRolesChange;

std::string RoleName(const std::optional<urnet::SidecarTeamAccessChoice>& role) {
  return role ? ChoiceTitle(*role) : T_("team_groups_no_role", "No role");
}

std::string GroupFacts(const ProviderGroup& group) {
  std::string text = JoinFacts(
      {Format(TN_("team_groups_people", "{} person", "{} people", group.person_count),
              CountText(group.person_count)),
       RoleName(group.role)});
  if (group.gone)
    text += "\n" + std::string(T_("team_groups_gone",
                                  "The provider no longer lists this group."));
  if (group.unsigned_)
    text += "\n" + std::string(T_("team_groups_unsigned",
                                  "Not signed. Nobody loses the role by leaving this group."));
  return text;
}

std::string GiveText(int64_t count) {
  return Format(TN_("team_groups_give", "Give {} person their role", "Give {} people their role",
                    count),
                CountText(count));
}

struct ActWords {
  std::string title;
  std::string act;
  std::vector<std::string> effect;
};

ActWords WordsFor(const Change& change) {
  const std::string role = InSentence(RoleName(change.role));
  const std::string group = InSentence(Outside(change.group));
  const std::string& act = change.act_id;
  if (act == urnet::SidecarTeamGroupFollow) {
    ActWords words{Format(T_("team_groups_follow_title", "Let {0} follow {1}?"), role, group),
                   T_("continue_txt", "Continue"),
                   {T_("team_groups_follow_effect",
                       "People who leave the group lose the role by themselves. People who join "
                       "it get the role once you confirm them.")}};
    if (change.manages)
      words.effect.push_back(
          T_("team_groups_follow_manages",
             "This role manages the team. One Owner’s or Admin’s device can then take it from "
             "somebody who left the group."));
    if (0 < change.lack_count)
      words.effect.push_back(Format(
          TN_("team_groups_follow_lack", "{} person in the group doesn’t have the role.",
              "{} people in the group don’t have the role.", change.lack_count),
          CountText(change.lack_count)));
    if (0 < change.beside_count)
      words.effect.push_back(
          Format(TN_("team_groups_follow_beside",
                     "{} person has the role and was never in the group. They keep it.",
                     "{} people have the role and were never in the group. They keep it.",
                     change.beside_count),
                 CountText(change.beside_count)));
    return words;
  }
  if (act == urnet::SidecarTeamGroupUnfollow)
    return {Format(T_("team_groups_unfollow_title", "Stop {0} from following {1}?"), role, group),
            T_("continue_txt", "Continue"),
            {T_("team_groups_unfollow_effect", "Everybody who has the role keeps it.")}};
  if (act == urnet::SidecarTeamGroupGive)
    return {T_("team_groups_give_title", "Give these people their role?"),
            GiveText(static_cast<int64_t>(ValuesOf(change.people).size())),
            {}};
  if (act == urnet::SidecarTeamGroupTake)
    return {T_("team_groups_take_title", "Take this role?"),
            T_("team_groups_take", "Take the role"),
            {T_("team_groups_take_effect",
                "They lose what the role lets them reach and manage.")}};
  return {};
}

std::string FailedText(const Change& change) {
  if (change.error_id == urnet::SidecarTeamGroupErrorPolicy)
    return T_("team_groups_error_policy",
              "The access rules don’t allow this change. Open them to see why.");
  if (change.error_id == urnet::SidecarTeamErrorPresence)
    return SignatureError(change.error_id, change.presence_id);
  return RefusalText(change.error_id, change.error_message);
}

class TeamGroupRolesScreen : public ListScreen<Controller, Snapshot, ProviderGroup> {
 public:
  explicit TeamGroupRolesScreen(const ScreenContext& context)
      : ListScreen(context, T_("team_groups_title", "Groups and roles")), change_(*this) {
    head().AddCard(connect_);
    syncNote_ = head().AddNote(
        T_("team_groups_sign_ins_only",
           "Without directory sync, a change of a group is known only when the person signs in "
           "again."));
    waitingTitle_ = head().AddTitle(T_("team_groups_waiting", "To confirm"));
    waitingText_ = head().AddNote(
        T_("team_groups_waiting_text",
           "Their group has a role that they don’t have. Check the names, then give it to them."));
    head().AddCard(waiting_);
    head().AddCard(give_);
    more_ = head().AddNote(T_("team_late_more",
                              "There are more people than shown here. They’re listed once these "
                              "are back in."));
    leavingTitle_ = head().AddTitle(T_("team_groups_leaving", "Left their group"));
    leavingText_ = head().AddNote(
        T_("team_groups_leaving_text",
           "They still have the role. Taking it from them needs a person."));
    head().AddCard(leaving_);
    groupsTitle_ = head().AddTitle(T_("burner_groups", "Groups"));
    search_ = MakeSearch(T_("team_groups_search", "Search groups"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setQuery(query); });
                         });
    head().AddBlock(*search_);
    head().AddBlock(read());
    list().MakeCards([this](Row& row, const ProviderGroup& group) {
      row.ShowWhole();
      row.SetTitle(Outside(group.name));
      row.SetNoteLines(-1);
      row.SetNote(GroupFacts(group));
      row.SetGo();
      row.SetSelected(group.key == openKey());
      row.OnPress([this, key = group.key] {
        Act([key](const Controller& c) { c.openGroup(key); });
      });
    });

    people_ = inner().AddNote({});
    inner().AddTitle(T_("team_change_role", "Role"));
    inner().AddCard(roles_);
    neverOwner_ = inner().AddNote(
        T_("team_groups_never_owner", "Nobody becomes an Owner through a group."));
    inner().AddBlock(why_);
    Draw(nullptr);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamGroupRolesViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const std::string none = snapshot && !snapshot->query.empty()
                                 ? T_("bot_agents_no_match", "Nothing here matches.")
                                 : T_("team_groups_empty", "Your provider hasn’t listed any groups.");
    ReadView view = ReadViewFor(
        snapshot, TeamReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "", none));
    // without a group there may still be people to confirm, or no provider at all
    const bool shown = snapshot && (view.body == ReadBody::Content ||
                                    (snapshot->read &&
                                     snapshot->read->state == urnet::SidecarReadEmpty));
    const bool connected = shown && snapshot->connected;
    if (snapshot && snapshot->list) list().ShowRows(*snapshot->list, snapshot->groups);
    if (shown) {
      view = ReadView{ReadBody::Content};
      if (connected && (!snapshot->list || snapshot->list->total_count == 0))
        view = ReadView{ReadBody::Message, none};
    }
    read().Show(view);
    connect_.Show(shown && !connected ? T_("team_groups_none",
                                           "Connect your sign-in provider to let roles follow its "
                                           "groups.")
                                      : "",
                  Action{T_("team_provider_connect", "Connect a provider"),
                         [this] { context().open(Route{kTeamSignIn}); }});
    syncNote_->set_visible(connected && snapshot->sign_ins_only);
    DrawWaiting(connected ? snapshot : nullptr);
    DrawLeaving(connected ? snapshot : nullptr);
    groupsTitle_->set_visible(connected);
    search_->set_visible(connected && WantsSearch(snapshot->list, snapshot->query));
    DrawGroup(connected ? snapshot : nullptr);
    ShowChange(snapshot ? snapshot->change : std::nullopt);
  }

 private:
  void DrawWaiting(const Snapshot* now) {
    const std::vector<Person> people = now ? ValuesOf(now->waiting) : std::vector<Person>{};
    std::vector<std::string> keys;
    bool some = false;  // one that a press can choose
    for (const Person& person : people) {
      keys.push_back((person.reason_id.empty() ? "" : "fixed ") + person.key);
      some = some || person.reason_id.empty();
    }
    for (Gtk::Label* part : {waitingTitle_, waitingText_}) part->set_visible(!people.empty());
    waiting_.Show(keys, [&](Row& row, size_t i) {
      const Person& person = people[i];
      row.ShowWhole();
      row.SetTitle(PersonName(person.email));
      row.SetNoteLines(-1);
      if (!person.reason_id.empty()) {
        row.SetNote(GroupPersonLines(person));
        row.SetValue({});
        return;
      }
      row.SetNote(GroupPersonLines(person));
      row.SetSwitch(person.chosen, [this, key = person.key](bool on) {
        Act([key, on](const Controller& c) { c.choosePerson(key, on); });
      });
    });
    std::vector<std::string> acts;
    if (some) acts.push_back("all");
    if (now && 0 < now->chosen_count) acts.push_back("give");
    give_.Show(acts, [&](Row& row, size_t i) {
      if (acts[i] == "all") {
        row.SetTitle(T_("burner_all", "All"));
        row.OnPress([this] { Act([](const Controller& c) { c.chooseAll(true); }); });
        return;
      }
      row.SetTitle(GiveText(now->chosen_count));
      row.SetGo();
      row.OnPress([this] { Act([](const Controller& c) { c.openGive(); }); });
    });
    more_->set_visible(now && now->has_more && !people.empty());
  }

  void DrawLeaving(const Snapshot* now) {
    const std::vector<Person> people = now ? ValuesOf(now->leaving) : std::vector<Person>{};
    std::vector<std::string> keys;
    for (const Person& person : people) keys.push_back(person.key);
    for (Gtk::Label* part : {leavingTitle_, leavingText_}) part->set_visible(!people.empty());
    leaving_.Show(keys, [&](Row& row, size_t i) {
      const Person& person = people[i];
      row.ShowWhole();
      row.SetTitle(PersonName(person.email));
      row.SetNoteLines(-1);
      row.SetNote(GroupPersonLines(person));
      if (!person.can_take) {
        row.SetValue({});
        return;
      }
      row.SetAction({T_("team_groups_take", "Take the role"),
                     [this, key = person.key] {
                       Act([key](const Controller& c) { c.openTake(key); });
                     },
                     true});
    });
  }

  // One group: who is in it, and which role follows it. An Owner is never among them.
  void DrawGroup(const Snapshot* now) {
    if (!now || !now->group) {
      CloseInner();
      return;
    }
    const ProviderGroup& group = *now->group;
    people_->set_text(
        GroupFacts(group) +
        (0 < group.outside_count
             ? "\n" + Format(TN_("team_groups_outside", "{} more isn’t in this team",
                                 "{} more aren’t in this team", group.outside_count),
                             CountText(group.outside_count))
             : std::string()));
    const auto& roles = ValuesOf(now->roles);
    std::vector<std::string> keys = {""};
    for (const auto& role : roles) keys.push_back(role.key);
    const std::string chosen = group.role ? group.role->key : std::string();
    const bool can = now->change_reason_id.empty();
    roles_.Show(keys, [&](Row& row, size_t i) {
      row.SetTitle(i == 0 ? T_("none", "None") : ChoiceTitle(roles[i - 1]));
      row.SetChoice(keys[i] == chosen);
      row.OnPress([this, key = keys[i]] {
        Act([key](const Controller& c) { c.chooseRole(key); });
      });
    });
    roles_.set_sensitive(can);
    why_.Show(TeamReason(now->change_reason_id));
    OpenInner(group.key, Outside(group.name),
              [this] { Act([](const Controller& c) { c.closeGroup(); }); });
  }

  // One sheet for the four acts. Only its button confirms.
  void ShowChange(const std::optional<Change>& change) {
    const ActWords words = change ? WordsFor(*change) : ActWords{};
    if (words.title.empty()) {
      change_.Show(std::nullopt);
      return;
    }
    const bool done = change->state_id == urnet::SidecarTeamStepDone;
    const bool failed = change->state_id == urnet::SidecarTeamStepFailed;
    ActSheet::Face face;
    const int64_t id = face.id = change->id;
    face.phase = done || failed ? change->state_id : "confirm";
    face.title = words.title;
    const bool known = KnowsRulesWarnings(change->warnings);
    if (!done && !failed && known) {
      face.act = Action{words.act,
                        [this, id] { Act([id](const Controller& c) { c.confirmChange(id); }); },
                        change->act_id == urnet::SidecarTeamGroupTake, change->can_send};
      face.busy = change->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeChange(id); }); };
    if (!change_.Show(face)) return;
    Gtk::Box& column = change_.column();
    if (failed) {
      column.append(*MakeParagraph(FailedText(*change)));
      return;
    }
    if (done) {
      column.append(*MakeParagraph(
          change->pending ? T_("team_sign_pending",
                               "Signed on this device. We couldn’t confirm that it arrived, so "
                               "it’s sent again once you’re online.")
          : change->waits
                                       ? T_("team_groups_waits", "Waiting for the other signatures.")
                                       : T_("done", "Done")));
      return;
    }
    if (!known) {
      column.append(*MakeParagraph(T_("team_change_not_shown",
                                      "This app can’t show all of this change, so you can’t agree "
                                      "to it here. Update the app.")));
      return;
    }
    // who loses the role comes before how many keep it
    for (const std::string& line : FollowLosses(change->losing, change->by_sign_in)) {
      auto* label = MakeParagraph(line);
      label->add_css_class("ur-sc-warned");
      column.append(*label);
    }
    for (const std::string& line : words.effect) column.append(*MakeParagraph(line));
    AddRulesWarnings(column, change->warnings, change->needs_understood, change->understood,
                     [this, id](bool on) {
                       Act([id, on](const Controller& c) { c.setChangeUnderstood(id, on); });
                     });
    // by name and whole: the press is a yes to each of them
    if (!ValuesOf(change->people).empty()) {
      auto* card = Gtk::make_managed<Group>();
      for (const Person& person : ValuesOf(change->people)) {
        auto* row = Gtk::make_managed<Row>(PersonName(person.email));
        row->ShowWhole();
        row->SetNoteLines(-1);
        row->SetNote(GroupPersonLines(person));
        card->Add(*row);
      }
      column.append(*card);
    }
    if (change->addresses) AddAddresses(column, *change->addresses);
    AddInboxLoss(column, change->inbox_keys,
                 {change->asks_lose_keys, change->loses_keys,
                  T_("team_role_change_anyway", "I read this. Change the role anyway."),
                  [this, id](bool loses) {
                    Act([id, loses](const Controller& c) { c.setChangeLosesKeys(id, loses); });
                  }});
    if (1 < change->needed_count)
      column.append(*MakeNote(
          Format(TN_("team_groups_signatures", "{} Owner or Admin has to sign.",
                     "{} Owners and Admins have to sign.", change->needed_count),
                 CountText(change->needed_count))));
  }

  MessageCard connect_;
  Gtk::Label* syncNote_ = nullptr;
  Gtk::Label* waitingTitle_ = nullptr;
  Gtk::Label* waitingText_ = nullptr;
  KeyedGroup waiting_;
  KeyedGroup give_;
  Gtk::Label* more_ = nullptr;
  Gtk::Label* leavingTitle_ = nullptr;
  Gtk::Label* leavingText_ = nullptr;
  KeyedGroup leaving_;
  Gtk::Label* groupsTitle_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* people_ = nullptr;
  KeyedGroup roles_;
  Gtk::Label* neverOwner_ = nullptr;
  Why why_;
  ActSheet change_;
};

#ifdef UR_DEVELOPER_SHELL
urnet::SidecarTeamAccessChoice SampleRole(const char* name) {
  urnet::SidecarTeamAccessChoice role;
  role.key = std::string("tag:") + name;
  role.kind_id = urnet::SidecarTeamAccessTag;
  role.name = name;
  return role;
}

Person SamplePerson(const char* key, const char* email, const char* reason) {
  Person person;
  person.key = key;
  person.email = email;
  person.group = "Engineering";
  person.role = SampleRole("build");
  person.reason_id = reason;
  return person;
}

Snapshot Sample() {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.connected = now.sign_ins_only = true;
  std::vector<ProviderGroup> groups;
  for (const char* name : {"Engineering", "Finance", "Support"}) {
    ProviderGroup group;
    group.key = group.name = name;
    group.source_id = urnet::SidecarTeamGroupBySignIn;
    group.person_count = 12;
    group.outside_count = 3;
    groups.push_back(group);
  }
  groups[0].role = SampleRole("build");
  groups[0].unsigned_ = true;
  groups[2].gone = true;
  SampleRows(now.list, now.groups, std::move(groups));
  now.roles = std::vector<urnet::SidecarTeamAccessChoice>{SampleRole("build"), SampleRole("kiosk")};
  Person chosen = SamplePerson("1", "alex@northwind.example", "");
  chosen.chosen = true;
  now.waiting = std::vector<Person>{
      chosen, SamplePerson("2", "robin@northwind.example", ""),
      SamplePerson("3", "sam@northwind.example", urnet::SidecarTeamGroupNoDevice)};
  now.chosen_count = 1;
  now.leaving = std::vector<Person>{
      SamplePerson("4", "kim@northwind.example", urnet::SidecarTeamGroupSignatures)};
  now.leaving->front().can_take = true;
  return now;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamGroupRolesScreen>(sample)});
  };
  add("team-groups", Sample());
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("content");
  add("team-groups-none", none);
  Snapshot group = Sample();
  group.group = group.groups->front();
  add("team-group-role", group);
  const auto changes = [&add](const char* name, const char* act) {
    Snapshot now = Sample();
    now.change = Change{};
    Change& change = *now.change;
    change.id = 1;
    change.act_id = act;
    change.state_id = urnet::SidecarTeamStepConfirm;
    change.group = "Engineering";
    change.role = SampleRole("build");
    change.manages = true;
    change.lack_count = 4;
    if (std::string(act) == urnet::SidecarTeamGroupFollow) {
      change.losing = std::vector<Person>{SamplePerson("2", "sam@northwind.example", "")};
      change.by_sign_in = true;
    }
    change.beside_count = 2;
    change.needed_count = 2;
    change.can_send = true;
    if (std::string(act) == urnet::SidecarTeamGroupGive ||
        std::string(act) == urnet::SidecarTeamGroupTake)
      change.people = std::vector<Person>{SamplePerson("1", "alex@northwind.example", "")};
    add(name, now);
  };
  changes("team-groups-follow", urnet::SidecarTeamGroupFollow);
  changes("team-groups-unfollow", urnet::SidecarTeamGroupUnfollow);
  changes("team-groups-give", urnet::SidecarTeamGroupGive);
  changes("team-groups-take", urnet::SidecarTeamGroupTake);
}
#endif

}  // namespace

void AddTeamGroupRoles(Areas& areas) {
  areas.AddScreen(kTeamGroupRoles, MakesScreen<TeamGroupRolesScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
