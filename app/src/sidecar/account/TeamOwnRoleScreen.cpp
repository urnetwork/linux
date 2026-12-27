// A role that a Team made itself (TM5, TM6). Its two halves are pages of their own, since they
// are saved apart: what the role is, in the draft that the access rules (TM7) and a group's
// people share, and what its people may manage, which Owners and Admins sign.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamGroupParts.hpp"
#include "sidecar/account/TeamNameFill.hpp"
#include "sidecar/account/TeamOwnRoleParts.hpp"
#include "sidecar/account/TeamOwnRoleRules.hpp"
#include "sidecar/account/TeamRoleChange.hpp"
#include "sidecar/account/TeamRuleWords.hpp"
#include "sidecar/account/TeamRulesChange.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamRoleEditViewController;
using Snapshot = urnet::SidecarTeamRoleEditSnapshot;
using OwnRole = urnet::SidecarTeamOwnRole;
using Right = urnet::SidecarTeamRoleRight;
using Holder = urnet::SidecarTeamRightHolder;

// The most people that the rights' page shows before the person asks for all of them.
constexpr size_t kPeopleShown = 50;

ReadView ReadOf(const Snapshot* snapshot) {
  return ReadViewFor(snapshot, TeamAccessReadWords(snapshot && snapshot->read
                                                       ? snapshot->read->error_id
                                                       : std::string()));
}

// What both pages have: the read over them, and the question whether to turn own roles on.
class OwnRoleScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  OwnRoleScreen(const ScreenContext& context, const Glib::ustring& title)
      : ControllerScreen(context, title),
        turnOn_(*this,
                {[this](int64_t id) { Act([id](const Controller& c) { c.confirmTurnOn(id); }); },
                 [this](int64_t id) { Act([id](const Controller& c) { c.cancelTurnOn(id); }); }}) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(gone_);
  }

 protected:
  // Whether there is a role to show.
  bool ShowRead(const Snapshot* snapshot) {
    const ReadView view = ReadOf(snapshot);
    read_.Show(view);
    turnOn_.Show(snapshot ? snapshot->turn_on : std::nullopt);
    return snapshot && view.body == ReadBody::Content && snapshot->role;
  }
  void ShowGone(bool gone) {
    gone_.Show(gone ? T_("team_role_gone", "The policy doesn’t have this any more.") : "");
  }
  // Closes this page, from inside a draw of it.
  void Leave() {
    Glib::signal_idle().connect_once([this, alive = alive()] {
      if (!alive.expired()) context().back();
    });
  }

 private:
  Gtk::Box nothing_;
  ReadBox read_{nothing_, 3};
  MessageCard gone_;
  TurnOnSheet turnOn_;
};

// What the role is. Each edit is in the shared draft at once, so there is no save here.
class RoleEditScreen : public OwnRoleScreen {
 public:
  explicit RoleEditScreen(const ScreenContext& context)
      : OwnRoleScreen(context, context.route.argument.empty()
                                   ? T_("team_own_role_new", "New role")
                                   : T_("programs_edit", "Edit")),
        name_(T_("name_label", "Name"), LineField::Kind::Exact),
        change_(*this, RulesChangeSheet::CallsOf<Controller>(
                           [this](std::function<void(const Controller&)> action) {
                             Act(std::move(action));
                           },
                           // a problem of a rule names what it is about itself
                           [](const std::string&) { return std::string(); })) {
    why_ = column().AddNote({});
    column().AddBlock(name_);
    name_.onEdit = [this](const std::string& name) {
      Act([name](const Controller& c) { c.setName(name); });
    };
    follows_ = column().AddNote({});
    column().AddCard(whom_);
    column().AddCard(range_);
    rangeAbout_ = column().AddNote(
        T_("team_own_role_addresses_about",
           "Devices of this role get an address from this range. It doesn’t prove the role, and "
           "gives no access."));
    shared_ = column().AddNote(
        T_("team_own_role_shared",
           "Name, people, devices and addresses are saved together with your other changes to the "
           "access rules."));
    // a sidecar that comes back finds the role that was begun
    Open([key = key_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      Controller controller = sidecar.openTeamRoleEditViewController(api);
      if (controller) key->empty() ? controller.newRole() : controller.openRole(*key);
      return controller;
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const bool has = ShowRead(snapshot);
    const bool content = snapshot && ReadOf(snapshot).body == ReadBody::Content;
    // also once it is on, until the role is there
    const bool asks = snapshot && snapshot->turn_on;
    // a new one that was discarded, or whose question was answered with no
    if (content && !has && !asks && isNew_ && began_) {
      began_ = false;
      Leave();
      return;
    }
    began_ = began_ || has || asks;
    ShowGone(content && !has && !isNew_);
    if (has) *key_ = snapshot->role->key;
    // the draft takes it away, or somebody else saved it otherwise: only Undo changes that
    const std::string mark = has ? snapshot->role->mark_id : std::string();
    const bool stands = mark != urnet::SidecarTeamRulesMarkRemoved &&
                        mark != urnet::SidecarTeamRulesMarkConflict;
    const bool edits = has && snapshot->edit_reason_id.empty();
    const bool may = edits && stands;
    if (undoes_ != (edits && !stands)) {
      undoes_ = !undoes_;
      SetMenu(undoes_ ? std::vector<Action>{{T_("burner_undo", "Undo"),
                                             [this] {
                                               Act([](const Controller& c) { c.restoreRole(); });
                                             }}}
                      : std::vector<Action>{});
    }
    const std::string why = !content  ? std::string()
                            : !stands ? MarkWords(mark)
                                      : TeamReason(snapshot->edit_reason_id);
    why_->set_text(why);
    why_->set_visible(!why.empty());
    name_.set_visible(has);
    name_.set_sensitive(may);
    shared_->set_visible(has);
    const OwnRole none;
    if (has && fill_.Takes(snapshot->role->name, EditsOf(snapshot), may))
      name_.Fill(snapshot->role->name);
    ShowRole(has ? *snapshot->role : none, has, may);
    ShowDraft(content ? snapshot : nullptr);
    change_.Show(snapshot ? snapshot->change : std::nullopt);
  }

 private:
  static int64_t EditsOf(const Snapshot* snapshot) {
    return snapshot && snapshot->draft ? snapshot->draft->edit_count : 0;
  }

  void ShowRole(const OwnRole& role, bool has, bool may) {
    // an empty one is no mistake yet: the review says that it is missing
    const std::string& wrong = role.name_error_id;
    const bool bad = !wrong.empty() && wrong != urnet::SidecarTeamRoleNameEmpty;
    name_.SetWrong(bad, !bad ? std::string()
                        : wrong == urnet::SidecarTeamRoleNameTaken
                            ? T_("team_own_role_name_taken", "Another role has this name already.")
                            : T_("team_own_role_name_bad", "A role can’t have this name."));
    using Setter = void (Controller::*)(bool) const;
    // the last of the two stays on
    const auto toggle = [this](Row& row, const char* title, bool on, bool last, Setter set) {
      row.SetTitle(title);
      row.SetSwitch(on, [this, set](bool now) {
        Act([set, now](const Controller& c) { (c.*set)(now); });
      });
      if (last)
        row.SetOff(T_("team_own_role_for_one", "A role is for people, for devices or for both."));
    };
    // whoever leaves that group loses the role
    follows_->set_text(has ? FollowsGroupWords(role.name, role.follows_group) : std::string());
    follows_->set_visible(!follows_->get_text().empty());
    const bool people = role.for_people, devices = role.for_devices;
    // a row that comes to work or stops is another one
    whom_.Show(has ? std::vector<std::string>{people && !devices ? "people off" : "people",
                                              devices && !people ? "devices off" : "devices"}
                   : std::vector<std::string>{},
               [&](Row& row, size_t index) {
                 if (index == 0) {
                   toggle(row, T_("team_own_role_people", "For people"), people, !devices,
                          &Controller::setForPeople);
                 } else {
                   toggle(row, T_("team_own_role_devices", "For devices"), devices, !people,
                          &Controller::setForDevices);
                 }
               });
    whom_.set_sensitive(may);
    // addresses are its devices'
    const bool range = has && (role.for_devices || 0 < role.range_size);
    range_.Show(range ? std::vector<std::string>{"range"} : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.SetTitle(T_("team_roles_range", "Address range"));
                  row.SetGo(RangeSizeWords(role.range_size));
                  row.OnPress([this, now = role.range_size, sizes = ValuesOf(role.range_sizes)] {
                    PickRange(now, sizes);
                  });
                });
    range_.set_sensitive(may);
    rangeAbout_->set_visible(range);
  }

  void PickRange(int64_t now, const std::vector<int64_t>& sizes) {
    std::vector<Option> options = {{"0", RangeSizeWords(0)}};
    for (const int64_t size : sizes) {
      if (0 < size) options.push_back({std::to_string(size), RangeSizeWords(size)});
    }
    pick_ = std::make_unique<bot::PickSheet>(
        *this, T_("team_roles_range", "Address range"), options, std::to_string(now),
        [this](const std::string& chosen) {
          Act([size = static_cast<int64_t>(std::stoll(chosen))](const Controller& c) {
            c.setRangeSize(size);
          });
        });
    pick_->present();
  }

  void ShowDraft(const Snapshot* snapshot) {
    const int64_t edits = EditsOf(snapshot);
    if (edits <= 0) {
      ShowFoot({});
      return;
    }
    const std::string& reason = snapshot->draft->review_reason_id;
    ShowFoot(DraftFoot(*this, edits, reason,
                       [this] {
                         fill_.Discarded();
                         Act([](const Controller& c) { c.discardDraft(); });
                       },
                       [this] { Act([](const Controller& c) { c.review(); }); }),
             DraftWords(edits, snapshot->draft->conflict_count, reason));
  }

  const bool isNew_ = route().argument.empty();
  // the role's, once there is one
  const std::shared_ptr<std::string> key_ = std::make_shared<std::string>(route().argument);
  bool began_ = false;
  bool undoes_ = false;  // the menu has Undo
  Gtk::Label* why_ = nullptr;
  LineField name_;
  TeamNameFill fill_;
  Gtk::Label* follows_ = nullptr;
  KeyedGroup whom_;
  KeyedGroup range_;
  Gtk::Label* rangeAbout_ = nullptr;
  Gtk::Label* shared_ = nullptr;
  std::unique_ptr<bot::PickSheet> pick_;
  RulesChangeSheet change_;
};

// What the role's people may manage, and who of them. Nothing of it counts before Owners and
// Admins signed, so what was chosen stands apart from what is.
class RoleRightsScreen : public OwnRoleScreen {
 public:
  explicit RoleRightsScreen(const ScreenContext& context)
      : OwnRoleScreen(context, T_("team_role_manages", "Can manage")),
        change_(*this,
                {[this](int64_t id) { Act([id](const Controller& c) { c.confirmRightsChange(id); }); },
                 [this](int64_t id) {
                   Act([id](const Controller& c) { c.cancelRightsChange(id); });
                 }}) {
    halves_ = column().AddNote(
        T_("team_own_role_halves",
           "People added to the role get its access at once. They get its rights only when Owners "
           "and Admins have signed."));
    column().AddCard(why_);
    column().AddCard(rights_);
    people_ = column().AddTitle(T_("team_right_holders", "Who has these rights"));
    search_ = MakeSearch(T_("team_people_search", "Search people"), [this](const std::string& query) {
      query_ = Glib::ustring(query).lowercase();
      DrawPeople();
    });
    column().AddBlock(*search_);
    column().AddCard(holders_);
    none_ = column().AddNote({});
    column().AddCard(all_);
    Open([key = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      Controller controller = sidecar.openTeamRoleEditViewController(api);
      if (controller) controller.openRole(key);
      return controller;
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const bool has = ShowRead(snapshot);
    ShowGone(snapshot && ReadOf(snapshot).body == ReadBody::Content && !has);
    halves_->set_visible(has);
    std::vector<OwnRoleChoice> choices;
    rightList_.clear();
    if (has) {
      for (const Right& right : ValuesOf(snapshot->rights)) {
        if (RightTitle(right.right_id).empty()) continue;
        rightList_.push_back(right);
        choices.push_back({right.on, right.chosen, right.reason_id});
      }
    }
    const std::string common = CommonReason(choices);
    DrawWhy(common);
    DrawRights(common);

    holderList_ = has ? ValuesOf(snapshot->right_holders) : std::vector<Holder>{};
    people_->set_visible(has && common != urnet::SidecarTeamRightNoPeople);
    DrawPeople();

    if (has && snapshot->rights_moved) {
      ShowFoot({{ButtonKind::Primary,
                 {T_("team_right_review", "Review the rights"),
                  [this] { Act([](const Controller& c) { c.openRightsChange(); }); }}}});
      SetStepBack([this] { AskToLeave(); });
    } else {
      ShowFoot({});
      SetStepBack({});
    }
    change_.Show(snapshot ? snapshot->rights_change : std::nullopt,
                 snapshot && snapshot->role ? Outside(snapshot->role->name) : std::string());
  }

 private:
  std::vector<OwnRoleChoice> HolderChoices() const {
    std::vector<OwnRoleChoice> choices;
    for (const Holder& holder : holderList_)
      choices.push_back({holder.on, holder.chosen, holder.reason_id});
    return choices;
  }

  void DrawWhy(const std::string& common) {
    std::optional<Action> act;
    if (common == urnet::SidecarTeamRightOff)
      act = Action{T_("turn_on", "Turn on"),
                   [this] { Act([](const Controller& c) { c.openTurnOn(); }); }};
    why_.Show(RightReason(common), act);
  }

  // One that can't be changed keeps its place, off or on, and says why.
  void DrawRights(const std::string& common) {
    std::vector<std::string> keys;
    for (const Right& right : rightList_)
      keys.push_back(right.right_id + (right.reason_id.empty() ? "" : " off"));
    rights_.Show(keys, [&](Row& row, size_t index) {
      const Right& right = rightList_[index];
      row.SetTitle(RightTitle(right.right_id));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetSwitch(right.chosen, [this, id = right.right_id](bool on) {
        Act([id, on](const Controller& c) { c.setRight(id, on); });
      });
      if (!right.reason_id.empty())
        row.SetOff(common.empty() ? RightReason(right.reason_id) : std::string());
    });
  }

  void DrawPeople() {
    std::vector<std::string> emails;
    for (const Holder& holder : holderList_)
      emails.push_back(Glib::ustring(holder.email).lowercase());
    const ShownPeople shown = PeopleShown(emails, HolderChoices(), query_,
                                          showsAll_ ? holderList_.size() : kPeopleShown);
    const bool people = people_->get_visible();
    std::vector<std::string> keys;
    if (people) {
      for (const size_t at : shown.rows)
        keys.push_back(holderList_[at].member_id +
                       (holderList_[at].reason_id.empty() ? "" : " off"));
    }
    holders_.Show(keys, [&](Row& row, size_t index) {
      const Holder& holder = holderList_[shown.rows[index]];
      const std::string note = JoinFacts(
          {holder.me ? T_("team_people_you", "You") : "",
           PersonId(holder.email, holder.member_id),
           !holder.in_role ? T_("team_right_left_role",
                                "Not in the role anymore, but still has its rights")
           : holder.has_access_only
               ? T_("team_right_access_only", "Has the access, not the rights")
               : "",
           RightReason(holder.reason_id), AddressWords(holder.address_id)});
      row.SetTitle(PersonName(holder.email));
      row.SetNoteLines(-1);
      row.SetSwitch(holder.chosen, [this, id = holder.member_id](bool on) {
        Act([id, on](const Controller& c) { c.setRightHolder(id, on); });
      });
      row.SetNote(note);
      if (!holder.reason_id.empty()) row.SetOff(note);
    });
    search_->set_visible(people && (!query_.empty() ||
                                    static_cast<size_t>(KitSettings().mediumCount) <
                                        holderList_.size()));
    none_->set_visible(people && keys.empty());
    none_->set_text(holderList_.empty() ? T_("team_role_empty", "Nobody has this role.")
                                        : T_("bot_agents_no_match", "Nothing here matches."));
    const bool more = people && shown.rows.size() < shown.matching;
    all_.Show(more ? std::vector<std::string>{"all"} : std::vector<std::string>{},
              [this, &shown](Row& row, size_t) {
                row.SetTitle(T_("bot_agents_show_all", "Show all"));
                row.SetGo(CountText(static_cast<int64_t>(shown.matching)));
                // out of the row's own press, since the row goes with it
                row.OnPress([this] {
                  Glib::signal_idle().connect_once([this, alive = alive()] {
                    if (alive.expired()) return;
                    showsAll_ = true;
                    DrawPeople();
                  });
                });
              });
  }

  void AskToLeave() {
    Confirm(*this,
            {T_("team_rules_discard_title", "Discard your changes?"),
             T_("team_right_discard_body", "Nobody’s rights change."),
             T_("programs_discard", "Discard"), true},
            [this] { context().back(); });
  }

  Gtk::Label* halves_ = nullptr;
  MessageCard why_;
  KeyedGroup rights_;
  Gtk::Label* people_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedGroup holders_;
  Gtk::Label* none_ = nullptr;
  KeyedGroup all_;
  std::vector<Right> rightList_;
  std::vector<Holder> holderList_;
  std::string query_;
  bool showsAll_ = false;
  RightsChangeSheet change_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot sample;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.draft = urnet::SidecarTeamRulesDraftState{};
  OwnRole role;
  role.key = "own:support";
  role.name = "Support";
  role.for_people = role.for_devices = true;
  role.range_sizes = std::vector<int64_t>{14, 30, 62, 126, 254};
  role.range_size = 30;
  role.follows_group = "support-team";
  sample.role = role;
  return sample;
}

Snapshot SampleRights() {
  Snapshot sample = Sample();
  const auto right = [](const char* id, bool on, const char* reason = "") {
    Right made;
    made.right_id = id;
    made.on = made.chosen = on;
    made.reason_id = reason;
    return made;
  };
  sample.rights = std::vector<Right>{
      right(urnet::SidecarTeamRightRead, true, urnet::SidecarTeamRightNeedsRead),
      right(urnet::SidecarTeamRightPolicy, false), right(urnet::SidecarTeamRightDevices, true),
      right(urnet::SidecarTeamRightPeople, false), right(urnet::SidecarTeamRightKeys, false),
      right(urnet::SidecarTeamRightBilling, false, urnet::SidecarTeamRightNotYours)};
  const auto person = [](const char* email, bool on) {
    Holder made;
    made.member_id = made.email = email;
    made.in_role = true;
    made.on = made.chosen = on;
    made.has_access_only = !on;
    return made;
  };
  sample.right_holders =
      std::vector<Holder>{person("ana@northwind.example", true),
                          person("sam@northwind.example", false),
                          person("lee@northwind.example", false),
                          person("kim@northwind.example", true)};
  (*sample.right_holders)[2].reason_id = urnet::SidecarTeamRightNoDevice;
  (*sample.right_holders)[0].me = true;
  (*sample.right_holders)[2].address_id = urnet::SidecarTeamAddressUnconfirmed;
  (*sample.right_holders)[3].in_role = false;
  return sample;
}

urnet::SidecarTeamRightsChange SampleChange(const char* state) {
  urnet::SidecarTeamRightsChange change;
  change.id = 1;
  change.state_id = state;
  change.signatures_needed = 2;
  change.rights_before = urnet::StringList{urnet::SidecarTeamRightDevices};
  change.rights_after = urnet::StringList{
      urnet::SidecarTeamRightRead, urnet::SidecarTeamRightDevices, urnet::SidecarTeamRightKeys};
  urnet::SidecarTeamRightsPerson gets;
  gets.email = "sam@northwind.example";
  gets.role_id = urnet::SidecarTeamRoleMember;
  urnet::SidecarTeamAccessSubject studio, phone;
  studio.device_id = studio.device_name = "studio";
  phone.device_id = phone.device_name = "sam-phone";
  gets.devices = urnet::SidecarTeamAccessSubjectList{studio, phone};
  gets.gains = urnet::StringList{urnet::SidecarTeamRightRead, urnet::SidecarTeamRightDevices,
                                 urnet::SidecarTeamRightKeys};
  urnet::SidecarTeamRightsPerson loses;
  loses.email = "kim@northwind.example";
  loses.loses = urnet::StringList{urnet::SidecarTeamRightDevices};
  change.people = std::vector<urnet::SidecarTeamRightsPerson>{gets, loses};
  return change;
}

void AddPreviews(Areas& areas) {
  const auto edit = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<RoleEditScreen>(sample)});
  };
  const auto rights = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<RoleRightsScreen>(sample)});
  };
  Snapshot sample = Sample();
  sample.draft->edit_count = 2;
  edit("team-own-role", sample);
  Snapshot taken = sample;
  taken.role->name = "Admin";
  taken.role->name_error_id = urnet::SidecarTeamRoleNameTaken;
  taken.role->for_devices = false;
  taken.role->range_size = 0;
  edit("team-own-role-name", taken);
  Snapshot clash = Sample();
  clash.role->mark_id = urnet::SidecarTeamRulesMarkConflict;
  edit("team-own-role-conflict", clash);
  Snapshot first = Sample();
  first.role.reset();
  first.turn_on = urnet::SidecarTeamRolesTurnOn{};
  first.turn_on->id = 1;
  first.turn_on->state_id = urnet::SidecarTeamStepConfirm;
  urnet::SidecarTeamAccessSubject laptop, build;
  laptop.device_id = laptop.device_name = "design-laptop";
  laptop.email = "ana@northwind.example";
  build.device_id = build.device_name = "build-1";
  first.turn_on->devices = urnet::SidecarTeamAccessSubjectList{laptop, build};
  first.turn_on->device_count = 2;
  edit("team-own-role-turn-on", first);
  first.turn_on->more_devices = true;
  edit("team-own-role-turn-on-more", first);

  rights("team-role-rights", SampleRights());
  Snapshot chosen = SampleRights();
  (*chosen.rights)[4].chosen = true;
  (*chosen.right_holders)[1].chosen = true;
  (*chosen.right_holders)[3].chosen = false;
  chosen.rights_moved = true;
  rights("team-role-rights-chosen", chosen);
  chosen.rights_change = SampleChange(urnet::SidecarTeamStepConfirm);
  rights("team-role-rights-review", chosen);
  // one that nobody has yet
  chosen.rights_change->people.reset();
  chosen.rights_change->needs_owner = true;
  rights("team-role-rights-review-nobody", chosen);
  chosen.rights_change = SampleChange(urnet::SidecarTeamStepDone);
  chosen.rights_change->signature_id = urnet::SidecarTeamSignatureProposed;
  rights("team-role-rights-signed", chosen);
  Snapshot off = SampleRights();
  for (Right& right : *off.rights) {
    right.on = right.chosen = false;
    right.reason_id = urnet::SidecarTeamRightOff;
  }
  off.right_holders.reset();
  rights("team-role-rights-off", off);
}
#endif

}  // namespace

void AddTeamOwnRole(Areas& areas) {
  areas.AddScreen(kTeamRoleEdit, MakesScreen<RoleEditScreen>());
  areas.AddScreen(kTeamRoleRights, MakesScreen<RoleRightsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
