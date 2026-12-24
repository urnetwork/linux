// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/PeoplePicker.hpp"

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"

namespace urnw::sidecar::burner {
namespace {

std::string RoleText(const std::string& role) {
  if (role == "owner") return T_("team_people_role_owner", "Owner");
  if (role == "admin") return T_("team_people_role_admin", "Admin");
  if (role == "guest") return T_("guest", "Guest");
  return T_("team_people_role_member", "Member");
}

}  // namespace

std::string PersonName(const urnet::SidecarMailPerson& person) {
  if (person.me) return T_("route_you", "You");
  const std::string name = TheirText(person.name);
  if (!name.empty()) return name;
  return person.address.empty() ? RoleText(person.role) : AddressText(person.address);
}

std::string PersonLine(const urnet::SidecarMailPerson& person) {
  const bool named = person.me || !person.name.empty();
  return JoinFacts({named ? AddressText(person.address) : std::string(),
                    !person.role.empty() && (named || !person.address.empty())
                        ? RoleText(person.role)
                        : std::string()});
}

Words GroupUnconfirmed() { return {"burner_group_write_unknown", "Couldn’t confirm the change."}; }

PeoplePicker::PeoplePicker() {
  set_margin(0);
  search_ = MakeSearch(T_("burner_search_title", "Search"),
                       [this](const std::string& query) { onSearch(query); });
  AddBlock(*search_);
  rows_ = Gtk::make_managed<KeyedRows>();
  AddCard(*rows_);
  more_ = Gtk::make_managed<MoreRows>([this] { onMore(); });
  AddBlock(*more_);
  message_ = Gtk::make_managed<MessageCard>();
  AddCard(*message_);
  way_ = AddGroup();
  wayRow_ = Gtk::make_managed<Row>();
  wayRow_->SetGo();
  wayRow_->OnPress([this] { onTeam(); });
  way_->Add(*wayRow_);
}

void PeoplePicker::Show(const std::optional<urnet::SidecarMailPeople>& people,
                        const std::optional<urnet::SidecarListWindow>& list,
                        const std::optional<urnet::SidecarMailPersonList>& rows) {
  held_.Take(list, rows);
  if (!people) return;
  const bool team = people->scope == urnet::SidecarMailPeopleTeam;
  const bool alone = people->scope == urnet::SidecarMailPeopleAlone;
  const bool signedOut = people->scope == urnet::SidecarMailPeopleNotSignedIn;
  search_->set_visible(team && people->can_search);
  std::vector<KeyedRows::Item> items;
  if (team) {
    for (const auto& person : held_.rows()) {
      items.push_back({person.key, std::to_string(person.version), [this, person](Row& row) {
                         row.SetTitle(PersonName(person));
                         row.ShowWhole();
                         row.SetNote(JoinFacts(
                             {PersonLine(person),
                              TaskText(person.task, {GroupUnconfirmed(), [](const std::string&) {
                                                       return Words{"burner_group_partial",
                                                                    "Some people couldn’t be "
                                                                    "added."};
                                                     }})}));
                         row.SetSwitch(person.chosen, [this, key = person.key](bool chosen) {
                           onChoose(key, chosen);
                         });
                       }});
    }
  }
  rows_->Show(items);
  more_->Show(team ? held_.end() : ListEnd::None);

  const bool nobody = team && people->count == 0;
  message_->set_visible(nobody || !(team || alone || signedOut));
  if (nobody) {
    message_->Say(T_("burner_group_nobody", "No people yet"));
  } else if (message_->get_visible()) {
    const bool reading = people->read && people->read->state == "loading";
    message_->Say(
        T_("burner_group_team_status_unavailable", "Team status unavailable"),
        reading ? std::nullopt : std::optional<Action>(Action{T_("retry", "Retry"), onRefresh}));
  }
  way_->set_visible(alone || signedOut || (team && people->can_invite));
  wayRow_->SetTitle(
      team    ? T_("burner_group_invite", "Invite someone new")
      : alone ? T_("burner_group_create_team_to_add_people", "Create a team to add people")
              : T_("burner_group_member_sign_in", "Sign in as a team member to add other people"));
  wayRow_->SetNote(team ? T_("burner_group_invite_line",
                             "They join the network first. Then you can add them to this group.")
                        : "");
}

}  // namespace urnw::sidecar::burner
