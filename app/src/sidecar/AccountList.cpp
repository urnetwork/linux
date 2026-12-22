// SPDX-License-Identifier: MPL-2.0
#include "sidecar/AccountList.hpp"

#include "BrandIcons.hpp"
#include "I18n.hpp"
#include "sidecar/Icons.hpp"

namespace urnw::sidecar {
namespace {

std::string RowName(const Route& route) { return route.screen + "/" + route.argument; }

}  // namespace

AccountList::AccountList(const ScreenContext& context)
    : Screen(context, T_("account", "Account")) {
  ShowsWithoutSidecar();
  const auto drawn = [](NavIcon::Kind kind) -> Gtk::Widget& {
    return *Gtk::make_managed<NavIcon>(kind, 24);
  };
  Group& pages = *column().AddGroup();
  AddRow(pages, {"account"}, T_("account", "Account"), drawn(NavIcon::Kind::Person));
  AddRow(pages, {"earnings", "leaderboard"}, T_("leaderboard", "Leaderboard"),
         *MakeIcon(icons::kLeaderboard));
  AddRow(pages, {"T7"}, T_("account_compute_balance", "Compute balance"),
         *MakeIcon(icons::kComputeBalance));
  AddRow(pages, {"TM1"}, T_("account_team", "Team"), *MakeIcon(icons::kTeam));
  AddRow(pages, {"BR1"}, T_("account_bridge", "Bridge"), *MakeIcon(icons::kBridge));
  AddRow(pages, {"A5"}, T_("account_connected_apps", "Connected apps"),
         *MakeIcon(icons::kConnectedApps));
  AddRow(pages, {"A6"}, T_("account_plans", "Plans"), *MakeIcon(icons::kPlans));
  AddRow(pages, {"ST3"}, T_("account_storage", "Storage"), *MakeIcon(icons::kStorage));

  // what today's rail has beside Connect and Account
  Group& app = *column().AddGroup();
  AddRow(app, {"network"}, T_("network", "Network"), drawn(NavIcon::Kind::Globe));
  AddRow(app, {"earnings"}, T_("earnings", "Earnings"), drawn(NavIcon::Kind::Wallet));
  AddRow(app, {"settings"}, T_("settings", "Settings"), drawn(NavIcon::Kind::Gear));
  developer_ = &AddRow(app, {"developer"}, T_("developer", "Developer"),
                       drawn(NavIcon::Kind::DevTools));
  AddRow(app, {"support"}, T_("settings_rate_urnetwork", "Rate URnetwork"),
         *MakeIcon(icons::kRate));

  Host& host = context.host;
  stateConnection_ = host.signal_state().connect(
      [this, &host] { developer_->set_visible(host.state().developer); });
  developer_->set_visible(host.state().developer);
}

AccountList::~AccountList() { stateConnection_.disconnect(); }

Row& AccountList::AddRow(Group& group, const Route& route, const Glib::ustring& title,
                         Gtk::Widget& icon) {
  auto* row = Gtk::make_managed<Row>(title);
  row->SetIcon(icon);
  row->SetGo();
  row->OnPress([this, route] { this->context().open(route); });
  group.Add(*row);
  rows_[RowName(route)] = row;
  return *row;
}

void AccountList::OnDetail(const std::optional<Route>& detail) {
  // today's pages opened from Account's own keep its row
  std::string open = detail ? RowName(*detail) : "";
  for (const char* tag : {"referrals", "sessions", "api_keys"}) {
    if (detail && detail->screen == tag) open = RowName({"account"});
  }
  for (const auto& [name, row] : rows_) row->SetSelected(name == open);
}

}  // namespace urnw::sidecar
