// SPDX-License-Identifier: MPL-2.0
#include "sidecar/AccountList.hpp"

#include <optional>

#include "BrandIcons.hpp"
#include "I18n.hpp"
#include "ProtocolBoardPresentation.hpp"
#include "sidecar/Icons.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/NameParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
namespace {

using Controller = urnet::SidecarAccountRowsViewController;
using Snapshot = urnet::SidecarAccountRowsSnapshot;
using RowState = urnet::SidecarAccountRow;

// What a row opens, and its name and icon: the tab icon of a page that had one in
// today's rail, or one of Icons.hpp's.
struct Page {
  Route route;
  Glib::ustring title;
  std::optional<NavIcon::Kind> tabIcon;
  const Icon* icon = nullptr;

  Gtk::Widget* MakeIt() const {
    if (tabIcon) return Gtk::make_managed<NavIcon>(*tabIcon, 24);
    return MakeIcon(*icon);
  }
};

// The page of a row, or none for one this app has no page for.
std::optional<Page> PageOf(const std::string& id) {
  if (id == urnet::SidecarAccountRowAccount) {
    return Page{{"account"}, T_("account", "Account"), NavIcon::Kind::Person};
  }
  if (id == urnet::SidecarAccountRowLeaderboard) {
    return Page{
        {"earnings", "leaderboard"}, T_("leaderboard", "Leaderboard"), {}, &icons::kLeaderboard};
  }
  if (id == urnet::SidecarAccountRowComputeBalance) {
    return Page{
        {"T7"}, T_("account_compute_balance", "Compute balance"), {}, &icons::kComputeBalance};
  }
  if (id == urnet::SidecarAccountRowTeam) {
    return Page{{"TM1"}, T_("account_team", "Team"), {}, &icons::kTeam};
  }
  if (id == urnet::SidecarAccountRowBridge) {
    return Page{{"BR1"}, T_("account_bridge", "Bridge"), {}, &icons::kBridge};
  }
  if (id == urnet::SidecarAccountRowConnectedApps) {
    return Page{{"A5"}, T_("account_connected_apps", "Connected apps"), {}, &icons::kConnectedApps};
  }
  if (id == urnet::SidecarAccountRowPlans) {
    return Page{{"A6"}, T_("account_plans", "Plans"), {}, &icons::kPlans};
  }
  if (id == urnet::SidecarAccountRowStorage) {
    return Page{{"ST3"}, T_("account_storage", "Storage"), {}, &icons::kStorage};
  }
  if (id == urnet::SidecarAccountRowNetwork) {
    return Page{{"network"}, T_("network", "Network"), NavIcon::Kind::Globe};
  }
  if (id == urnet::SidecarAccountRowEarnings) {
    return Page{{"earnings"}, T_("earnings", "Earnings"), NavIcon::Kind::Wallet};
  }
  if (id == urnet::SidecarAccountRowSettings) {
    return Page{{"settings"}, T_("settings", "Settings"), NavIcon::Kind::Gear};
  }
  if (id == urnet::SidecarAccountRowDeveloper) {
    return Page{{"developer"}, T_("developer", "Developer"), NavIcon::Kind::DevTools};
  }
  return std::nullopt;
}

std::string ValueWords(const RowState& row) {
  if (row.value_id == urnet::SidecarAccountValueProjected) {
    // as the Protocol card has it: "#173 projected"
    return InOwnDigits(protocol_board::PositionText(row.count)) + " " +
           T_("leaderboard_protocol_projected", "projected");
  }
  if (row.value_id == urnet::SidecarAccountValueWaiting) {
    return JoinFacts({T_("network_menu_badge_waiting", "Waiting"), CountText(row.count)});
  }
  if (row.value_id == urnet::SidecarAccountValueTeamName) {
    return SanitizeExternalDisplayText(row.name);
  }
  if (row.value_id == urnet::SidecarAccountValueDevices) return CountText(row.count);
  return {};
}

// The list where the sdk gives none: the way to today's pages stays.
Snapshot WithoutController(bool developer) {
  Snapshot snapshot;
  snapshot.rows = urnet::SidecarAccountRowList{};
  const auto add = [&snapshot](const char* group, std::initializer_list<const char*> ids) {
    for (const char* id : ids) {
      RowState row;
      row.id = id;
      row.group_id = group;
      row.enabled = true;
      snapshot.rows->push_back(row);
    }
  };
  add(urnet::SidecarAccountGroupAccount,
      {urnet::SidecarAccountRowAccount, urnet::SidecarAccountRowLeaderboard});
  add(urnet::SidecarAccountGroupApp,
      {urnet::SidecarAccountRowNetwork, urnet::SidecarAccountRowEarnings,
       urnet::SidecarAccountRowSettings});
  if (developer) add(urnet::SidecarAccountGroupApp, {urnet::SidecarAccountRowDeveloper});
  return snapshot;
}

}  // namespace

struct AccountList::Rows {
  Rows(const Loops& loops, std::function<void(const Snapshot*)> draw)
      : holder(loops, [draw = std::move(draw)](const auto& snapshot) { draw(snapshot.get()); }) {}
  ControllerHolder<Controller, Snapshot> holder;
  // the sdk gave no controller: asked again with the next change
  bool none = false;
  const std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

AccountList::AccountList(const ScreenContext& context)
    : Screen(context, T_("account", "Account")),
      rows_(std::make_unique<Rows>(context.host.loops(),
                                   [this](const Snapshot* snapshot) {
                                     rows_->none = !snapshot;
                                     Draw(snapshot);
                                   })),
      inSight_(*this, [this](bool shown) { rows_->holder.SetShown(shown); }) {
  ShowsWithoutSidecar();
  Host& host = context.host;
  connections_.push_back(host.signal_state().connect([this] { Follow(); }));
  // before the one there was closes, so nothing of it is held
  connections_.push_back(host.signal_sidecar().connect([this] { Follow(); }));
  column().AddBlock(*Gtk::make_managed<account::NameBanner>(
      host, [this] { this->context().open(Route{account::kName}); }));
  Draw(nullptr);
  Open();
}

AccountList::~AccountList() {
  for (sigc::connection& connection : connections_) connection.disconnect();
}

#ifdef UR_DEVELOPER_SHELL
void AccountList::ShowSample(const Snapshot& sample) {
  rows_->holder.Close();  // nothing it would say replaces the sample
  Draw(&sample);
}
#endif

void AccountList::Open() {
  rows_->none = false;
  rows_->holder.SetShown(get_mapped());
  rows_->holder.Open([api = context().host.api()] {
    const urnet::Api now = api();
    return now ? now.openSidecarAccountRowsViewController(urnet::SidecarAccountAppLinux)
               : Controller();
  });
  Give(/*mayBeAnothers=*/false);
}

// Gives the list what the app has now: the sidecar, and Advanced Mode. The Api may be
// another since, whose list is another.
void AccountList::Follow() {
  if (rows_->none) {
    Open();
  } else {
    Give(/*mayBeAnothers=*/true);
  }
}

// One that was just opened is not asked whose it is: with nobody signed in it is
// nobody's, and would be opened again without end.
void AccountList::Give(bool mayBeAnothers) {
  Host& host = context().host;
  rows_->holder.Act([this, mayBeAnothers, api = host.api(), sidecar = host.attached().sidecar,
                     developer = host.state().developer, main = host.loops().main,
                     alive = std::weak_ptr<bool>(rows_->alive)](const Controller& rows) {
    const urnet::Api now = mayBeAnothers ? api() : urnet::Api();
    if (mayBeAnothers && (!now || !rows.readsApi(now))) {
      main([this, alive] {
        if (!alive.expired()) Open();
      });
      return;
    }
    rows.setDeveloperOptions(developer);
    const urnet::Sidecar none;
    rows.attachSidecar(sidecar ? *sidecar : none);
  });
}

void AccountList::Draw(const Snapshot* snapshot) {
  const Snapshot without =
      snapshot ? Snapshot() : WithoutController(context().host.state().developer);
  std::vector<std::string> pages;
  if (snapshot)
    for (const RowState& page : ValuesOf(snapshot->page_rows))
      if (page.enabled) pages.push_back(page.id);
  if (const auto& tell = context().host.window().accountPageRows) tell(pages);
  drawn_.clear();
  std::vector<std::pair<std::string, std::vector<const RowState*>>> groups;
  for (const RowState& row : ValuesOf((snapshot ? *snapshot : without).rows)) {
    if (!PageOf(row.id)) continue;
    if (groups.empty() || groups.back().first != row.group_id) groups.push_back({row.group_id, {}});
    groups.back().second.push_back(&row);
  }
  // the groups keep their order, which the sdk's list has too
  for (const auto& [id, rows] : groups) {
    if (groups_.find(id) != groups_.end()) continue;
    auto* group = Gtk::make_managed<KeyedGroup>();
    column().AddCard(*group);
    groups_[id] = group;
  }
  for (const auto& [id, group] : groups_) {
    std::vector<const RowState*> shown;
    for (const auto& [other, rows] : groups) {
      if (other == id) shown = rows;
    }
    std::vector<std::string> keys;
    // a page that comes or goes is another row: it is pressed, or it is not
    for (const RowState* row : shown) keys.push_back(row->id + (row->enabled ? "" : " off"));
    group->Show(keys, [&](Row& row, size_t i) { DrawRow(row, *shown[i]); });
  }
}

void AccountList::DrawRow(Row& row, const RowState& state) {
  const Page page = *PageOf(state.id);
  row.SetTitle(page.title);
  row.SetIcon(*page.MakeIt());
  if (state.enabled) {
    row.SetGo(ValueWords(state));
    row.OnPress([this, route = page.route] { this->context().open(route); });
  } else {
    row.SetOff(T_("sidecar_state_unavailable", "Not available right now"));
  }
  row.SetSelected(page.route == opened_);
  drawn_.emplace_back(page.route, &row);
}

// The page open from here stays marked under whatever it led to.
void AccountList::OnOpened(const std::vector<Route>& screens) {
  opened_ = screens.empty() ? std::nullopt : std::optional<Route>(screens.front());
  for (const auto& [route, row] : drawn_) row->SetSelected(route == opened_);
}

}  // namespace urnw::sidecar
