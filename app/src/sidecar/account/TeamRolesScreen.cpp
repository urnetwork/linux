// The Team's roles (TM5), and one role's page (TM6): who has a role, what it reaches and
// what it manages, as the policy that the Team signed has them. The policy's groups of
// people and tags of devices have a page like it, and are never called roles. Nothing here
// changes any of it.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamRolesViewController;
using Snapshot = urnet::SidecarTeamRolesSnapshot;
// not Role, which a widget has a type of
using RoleRow = urnet::SidecarTeamAccessRoleRow;
using RolePage = urnet::SidecarTeamAccessRolePage;
using Rule = urnet::SidecarTeamAccessRuleRow;
using Holder = urnet::SidecarTeamAccessHolderRow;

// Only a large list has a search over it, which stays while something is searched.
template <typename List>
bool WantsSearch(const std::optional<List>& list, const std::string& query) {
  return !query.empty() || (list && KitSettings().mediumCount < list->total_count);
}

std::string DeviceStateWords(const std::string& id) {
  if (id == urnet::SidecarTeamAccessDeviceSuspended) return T_("bridge_device_suspended", "Device suspended");
  if (id == urnet::SidecarTeamAccessDeviceParked) return T_("waiting_for_approval", "Waiting for approval");
  if (id == urnet::SidecarTeamAccessDeviceExpired) return T_("claim_expired", "Expired");
  return {};
}

std::string DevicesText(int64_t count) {
  return Format(TN_("team_roles_devices", "{} device", "{} devices", count), CountText(count));
}

void DrawHolder(Row& row, const Holder& holder) {
  if (holder.is_person) {
    row.SetTitle(PersonName(holder.email));
    row.SetNote(JoinFacts(
        {holder.me ? T_("team_people_you", "You") : "", PersonId(holder.email, holder.member_id),
         0 < holder.device_count ? DevicesText(holder.device_count) : std::string(),
         holder.in_team ? "" : T_("team_role_not_in_team", "Not in the team"),
         holder.in_team && !holder.in_force
             ? T_("team_role_not_in_force", "Counts once the policy is saved again")
             : ""}));
    return;
  }
  row.SetTitle(holder.device_name.empty() ? ShortId(holder.device_id)
                                          : Outside(holder.device_name));
  row.SetNote(JoinFacts({Outside(holder.address), Outside(holder.email),
                         holder.ephemeral ? T_("team_role_temporary_device", "Temporary device") : "",
                         DeviceStateWords(holder.state_id)}));
}

// Names on one line, under a title of their own. Neither shows without any.
class NameLine {
 public:
  NameLine(Column& column, const Glib::ustring& title)
      : title_(column.AddTitle(title)), names_(MakeParagraph({})) {
    column.AddBlock(*names_);
    Show({});
  }
  void Show(const std::vector<std::string>& names) {
    title_->set_visible(!names.empty());
    names_->set_visible(!names.empty());
    names_->set_text(JoinFacts(names));
  }

 private:
  Gtk::Label* const title_;
  Gtk::Label* const names_;
};

// What it can reach: its first rules, and how many there are.
class Reaches {
 public:
  Reaches(Column& column, std::function<void()> showAll)
      : title_(column.AddTitle(T_("approval_field_reaches", "Can reach"))),
        showAll_(std::move(showAll)) {
    column.AddCard(rules_);
    note_ = column.AddNote({});
    column.AddCard(all_);
  }
  void Show(const urnet::SidecarTeamAccessRuleRowList& rules, int64_t total, bool has) {
    std::vector<std::string> keys;
    for (const Rule& rule : rules) keys.push_back(rule.key);
    rules_.Show(keys, [&rules](Row& row, size_t i) {
      row.SetTitle(RuleTitle(rules[i]));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(RuleLines(rules[i]));
    });
    title_->set_visible(has);
    const int64_t shown = static_cast<int64_t>(rules.size());
    note_->set_visible(has && (shown == 0 || shown < total));
    note_->set_text(
        shown == 0 ? std::string(T_("team_role_no_rules", "No rule lets it reach anything."))
                   : Format(T_("team_role_rules_shown", "The first {0} of {1} rules"),
                            CountText(shown), CountText(total)));
    all_.Show(has && shown < total ? std::vector<std::string>{"all"} : std::vector<std::string>{},
              [this](Row& row, size_t) {
                row.SetTitle(T_("bot_agents_show_all", "Show all"));
                row.SetGo();
                row.OnPress([this] { showAll_(); });
              });
  }

 private:
  Gtk::Label* const title_;
  const std::function<void()> showAll_;
  KeyedGroup rules_;
  KeyedGroup all_;
  Gtk::Label* note_ = nullptr;
};

// One role's page, with who has it: the holders are its rows, and all else is over them.
class RoleParts {
 public:
  // `onRules` shows every rule of the role with the key.
  RoleParts(std::function<void(const std::string& query)> onSearch,
            std::function<void(const std::string& key)> onRules)
      : reaches_(head_, [this, onRules = std::move(onRules)] { onRules(key_); }),
        manages_(head_, T_("team_role_manages", "Can manage")),
        owners_(head_, T_("team_role_tag_owners", "Who may give this tag")) {
    head_.SetUnder(12);
    holdersTitle_ = head_.AddTitle({});
    search_ = MakeSearch(T_("team_people_search", "Search people"), std::move(onSearch));
    head_.AddBlock(*search_);
    nobody_ = head_.AddNote({});
    holders.SetHead(head_);
    holders.failed = T_("team_failed", "The team couldn’t be read.");
    holders.MakeCards([](Row& row, const Holder& holder) { DrawHolder(row, holder); });
  }

  void Show(const RolePage& page, const Snapshot& now) {
    key_ = page.key;
    gone_.Show(page.row ? "" : T_("team_role_gone", "The policy doesn’t have this any more."));
    const RoleRow none;
    const RoleRow& role = page.row ? *page.row : none;
    const bool has = page.row.has_value();
    const bool tag = IsPolicyTag(role);
    const bool group = IsPolicyGroup(role);
    FactsCard::Facts facts;
    if (role.range_id == urnet::SidecarTeamRangeNone)
      facts.emplace_back(T_("team_roles_range", "Address range"),
                         T_("team_roles_range_none", "Not set up"));
    facts_.Show(facts);
    directory_->set_visible(role.directory);

    std::vector<std::string> manages;
    for (const std::string& id : ValuesOf(page.manages)) {
      if (const std::string words = ManagesWords(id); !words.empty()) manages.push_back(words);
    }
    reaches_.Show(ValuesOf(page.rules), role.rule_count, has);
    manages_.Show(manages);
    owners_.Show(PolicyNames(page.owners));

    holdersTitle_->set_visible(has);
    holdersTitle_->set_text(tag     ? T_("team_role_tag_devices", "Devices with this tag")
                            : group ? T_("team_role_group_people", "Who is in this group")
                                    : T_("team_role_people", "Who has this role"));
    search_->set_visible(has && WantsSearch(now.holders, now.holder_query));
    const Glib::ustring searches = tag ? T_("bridge_search_devices", "Search devices")
                                       : T_("team_people_search", "Search people");
    search_->set_placeholder_text(searches);
    kit::SetAccessibleLabel(*search_, searches);
    const bool nobody = has && (!now.holders || now.holders->total_count == 0);
    nobody_->set_visible(nobody);
    nobody_->set_text(
        !now.holder_query.empty()
            ? T_("bot_agents_no_match", "Nothing here matches.")
        : tag   ? T_("team_role_tag_empty", "No device has this tag.")
        : group ? T_("team_role_group_empty", "Nobody is in this group.")
                : T_("team_role_empty", "Nobody has this role."));
  }
  // Another role's page starts at its top, and with no search.
  void Begin() {
    if (!search_->get_text().empty()) search_->set_text({});
    holders.JumpToNewest();
  }

  WindowedList<Holder> holders{ListWindow::Newest::Top, T_("team_role_people", "Who has this role")};

 private:
  // The first three stand before what the constructor's list adds.
  struct Head : Column {
    Head(Gtk::Widget& gone, Gtk::Widget& facts) {
      AddCard(gone);
      AddCard(facts);
    }
  };
  MessageCard gone_;
  FactsCard facts_;
  Head head_{gone_, facts_};
  Gtk::Label* const directory_ =
      head_.AddNote(T_("team_role_directory", "Kept by the identity provider"));
  std::string key_;  // of the role that is open
  Reaches reaches_;
  NameLine manages_;
  NameLine owners_;
  Gtk::Label* holdersTitle_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* nobody_ = nullptr;
};

class TeamRolesScreen : public ListScreen<Controller, Snapshot, RoleRow> {
 public:
  explicit TeamRolesScreen(const ScreenContext& context)
      : ListScreen(context, T_("team_roles", "Roles")),
        role_([this](const std::string& query) {
          Act([query](const Controller& c) { c.setHolderQuery(query); });
        }, [this](const std::string& key) { this->context().open(Route{kTeamRules, key}); }) {
    search_ = MakeSearch(T_("team_roles_search", "Search roles, groups and tags"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setQuery(query); });
                         });
    search_->set_visible(false);
    head().AddBlock(*search_);
    head().AddBlock(read());
    none_ = head().AddNote(T_("bot_agents_no_match", "Nothing here matches."));
    none_->set_visible(false);
    head().AddCard(addresses_);
    default_ = head().AddNote(T_("team_roles_default_policy",
                                 "This team uses the policy that every team starts with."));
    default_->set_visible(false);
    list().MakeCards(
        [this](Row& row, const RoleRow& role) {
          // the list's edits count every row, so one of a kind to come is there, unseen
          row.set_visible(IsKnownRole(role));
          row.SetTitle(RoleTitle(role));
          row.SetNote(RoleFacts(role));
          row.SetGo();
          row.SetSelected(role.key == openKey());
          row.OnPress(
              [this, key = role.key] { Act([key](const Controller& c) { c.openRole(key); }); });
        },
        // no roles, so they stand under words of their own
        [](const RoleRow& role) -> Glib::ustring {
          return IsPolicyGroup(role) || IsPolicyTag(role)
                     ? T_("team_roles_policy_groups", "Groups and tags in the policy")
                     : "";
        });
    role_.holders.onOlder = [this] { Act([](const Controller& c) { c.loadOlderHolders(); }); };
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamRolesViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadWords words =
        TeamAccessReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "");
    ShowRows(snapshot, words);
    const bool shown = snapshot && ReadViewFor(snapshot, words).body == ReadBody::Content;
    search_->set_visible(shown && WantsSearch(snapshot->list, snapshot->query));
    const bool searches = shown && !snapshot->query.empty();
    none_->set_visible(searches && (!snapshot->list || snapshot->list->total_count == 0));
    default_->set_visible(shown && !searches && !snapshot->has_policy);
    ShowAddresses(shown && !searches && snapshot->addresses ? &*snapshot->addresses : nullptr);
    ShowRole(snapshot);
  }

 private:
  // The Team's own block of addresses, and what of it no device takes.
  void ShowAddresses(const urnet::SidecarTeamAddresses* all) {
    addresses_.Show(all ? std::vector<std::string>{"block", "services"} : std::vector<std::string>{},
                    [all](Row& row, size_t i) {
                      if (i == 0) {
                        row.SetTitle(T_("team_roles_block", "The team’s addresses"));
                        row.SetNote(Format(
                            T_("team_roles_block_taken", "{0} of {1} addresses taken"),
                            CountText(all->taken_count), CountText(all->device_limit)));
                        row.SetValue(Outside(all->block));
                        return;
                      }
                      row.SetTitle(
                          T_("team_roles_block_services", "Kept for the team’s services"));
                      row.SetValue(Outside(all->services));
                    });
  }

  void ShowRole(const Snapshot* snapshot) {
    // each change of the rows reaches the list, also while no page is open
    if (snapshot && snapshot->holders)
      role_.holders.ShowRows(*snapshot->holders, snapshot->holder_rows);
    if (!snapshot || !snapshot->role) {
      CloseInner();
      return;
    }
    const RolePage& page = *snapshot->role;
    // one that the policy lost while its page is open keeps the name it had
    if (page.row) name_ = RoleTitle(*page.row);
    if (page.key != openKey()) role_.Begin();
    role_.Show(page, *snapshot);
    OpenInner(page.key, name_, [this] { Act([](const Controller& c) { c.closeRole(); }); },
              &role_.holders);
  }

  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  Gtk::Label* default_ = nullptr;
  KeyedGroup addresses_;
  RoleParts role_;
  std::string name_;  // of the role whose page is open
};

#ifdef UR_DEVELOPER_SHELL
RoleRow SampleRole(const char* key, const char* kind, const char* name, int64_t people,
                int64_t devices, int64_t rules) {
  RoleRow role;
  role.key = key;
  role.kind_id = kind;
  (role.kind_id == urnet::SidecarTeamAccessBuiltIn ? role.role_id : role.name) = name;
  role.person_count = people;
  role.device_count = devices;
  role.rule_count = rules;
  role.range_id = urnet::SidecarTeamRangeNone;
  return role;
}

urnet::SidecarTeamAccessRoleRowList SampleRoles() {
  constexpr const char* kBuiltIn = urnet::SidecarTeamAccessBuiltIn;
  urnet::SidecarTeamAccessRoleRowList roles = {
      SampleRole("owner", kBuiltIn, urnet::SidecarTeamRoleOwner, 1, 3, 1),
      SampleRole("admin", kBuiltIn, urnet::SidecarTeamRoleAdmin, 2, 5, 1),
      SampleRole("member", kBuiltIn, urnet::SidecarTeamRoleMember, 20, 33, 2),
      SampleRole("group:design", urnet::SidecarTeamAccessGroup, "group:design", 6, 9, 2),
      SampleRole("tag:db", urnet::SidecarTeamAccessTag, "tag:db", 0, 3, 0)};
  roles[3].directory = true;
  return roles;
}

Snapshot Sample(urnet::SidecarTeamAccessRoleRowList roles = SampleRoles()) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.has_policy = true;
  snapshot.addresses = urnet::SidecarTeamAddresses{};
  snapshot.addresses->block = "100.80.0.0/16";
  snapshot.addresses->services = "100.80.0.0/24";
  snapshot.addresses->device_limit = 65'280;
  snapshot.addresses->taken_count = 41;
  SampleRows(snapshot.list, snapshot.rows, std::move(roles));
  return snapshot;
}

Rule SampleRule(const char* key, int64_t number, const char* name, urnet::StringList to,
                urnet::StringList ports) {
  Rule rule;
  rule.key = key;
  rule.kind_id = urnet::SidecarTeamAccessRuleGrant;
  rule.number = number;
  rule.name = name;
  rule.to = std::move(to);
  rule.ports = std::move(ports);
  return rule;
}

// The page of row `at`, with its holders.
Snapshot SampleOpen(size_t at) {
  Snapshot snapshot = Sample();
  RolePage page;
  page.row = snapshot.rows->at(at);
  page.key = page.row->key;
  if (page.row->role_id == urnet::SidecarTeamRoleAdmin) {
    page.manages =
        urnet::StringList{urnet::SidecarTeamManagesPeople, urnet::SidecarTeamManagesDevices,
                          urnet::SidecarTeamManagesAccessRules, urnet::SidecarTeamManagesAuthKeys};
  }
  const bool tag = IsPolicyTag(*page.row);
  if (tag) page.owners = urnet::StringList{"group:design"};
  urnet::SidecarTeamAccessRuleRowList rules;
  if (0 < page.row->rule_count)
    rules.push_back(SampleRule("1", 1, "db-for-design", {"tag:db"}, {"5432"}));
  if (1 < page.row->rule_count) {
    rules.push_back(SampleRule("2", 4, "", {"tag:web"}, {"80", "443"}));
    rules.back().kind_id = urnet::SidecarTeamAccessRuleRequest;
  }
  page.rules = std::move(rules);
  snapshot.role = std::move(page);
  urnet::SidecarTeamAccessHolderRowList holders(2);
  holders[0].key = "1";
  holders[1].key = "2";
  if (tag) {
    holders[0].device_name = "db-1";
    holders[0].address = "100.80.1.7";
    holders[1].device_name = "db-2";
    holders[1].ephemeral = true;
    holders[1].state_id = urnet::SidecarTeamAccessDeviceSuspended;
  } else {
    holders[0].is_person = holders[0].me = holders[0].in_team = holders[0].in_force = true;
    holders[0].email = "sam@northwind.example";
    holders[0].device_count = 2;
    holders[1].is_person = holders[1].in_team = true;
    holders[1].email = "ana@northwind.example";
  }
  SampleRows(snapshot.holders, snapshot.holder_rows, std::move(holders));
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamRolesScreen>(sample)});
  };
  add("team-roles", Sample());
  urnet::SidecarTeamAccessRoleRowList builtIn = SampleRoles();
  builtIn.resize(3);
  Snapshot plain = Sample(std::move(builtIn));
  plain.has_policy = false;
  add("team-roles-default", plain);
  for (const char* error : {urnet::SidecarTeamAccessNotHeld, urnet::SidecarTeamAccessUpgrade,
                            urnet::SidecarTeamAccessForked}) {
    Snapshot refused;
    refused.read = SampleRead<urnet::SidecarReadState>("unavailable");
    refused.read->error_id = error;
    add(std::string("team-roles-") + error, refused);
  }
  add("team-role", SampleOpen(1));
  add("team-role-group", SampleOpen(3));
  add("team-role-tag", SampleOpen(4));
  Snapshot gone = SampleOpen(3);
  gone.role->row.reset();
  add("team-role-gone", gone);
}
#endif

}  // namespace

void AddTeamRoles(Areas& areas) {
  areas.AddScreen(kTeamRoles, MakesScreen<TeamRolesScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
