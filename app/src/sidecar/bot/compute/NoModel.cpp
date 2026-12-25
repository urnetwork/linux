// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/NoModel.hpp"

#include <string>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string WhyWords(const std::string& whyId) {
  if (whyId == urnet::SidecarNoModelNoneYet)
    return T_("model_none_yet", "URnetwork has no models of its own to offer yet.");
  if (whyId == urnet::SidecarNoModelNetworkRules)
    return T_("model_none_network_rules",
              "Your network’s rules don’t allow any of URnetwork’s models.");
  if (whyId == urnet::SidecarNoModelOwnSettings)
    return T_("model_none_own_settings",
              "Your own settings don’t allow any of URnetwork’s models.");
  return T_("model_none_unread", "URnetwork’s models can’t be read right now. Try again later.");
}

}  // namespace

NoModelView::NoModelView(Acts acts, bool page)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), acts_(std::move(acts)) {
  why_ = MakeWords({}, page ? "ur-sc-body" : "ur-sc-detail");
  g_object_set(why_->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  append(*why_);
  const Glib::ustring heading = T_("model_none_ways", "What you can use now:");
  heading_ = page ? MakeSectionTitle(heading) : MakeWords(heading, "ur-sc-detail");
  append(*heading_);
  append(ways_);
  set_visible(false);
}

void NoModelView::Show(const std::optional<urnet::SidecarNoModel>& state) {
  set_visible(state.has_value());
  std::vector<urnet::SidecarNoModelWay> ways;
  if (state) {
    SetWords(*why_, WhyWords(state->why_id));
    for (const auto& way : ValuesOf(state->ways)) {
      if (Offers(way.way_id)) ways.push_back(way);
    }
  }
  heading_->set_visible(!ways.empty());
  std::vector<std::string> keys;
  for (const auto& way : ways) keys.push_back(way.way_id);
  ways_.Show(keys, [&](Row& row, size_t index) { Draw(row, ways[index]); });
}

bool NoModelView::Offers(const std::string& wayId) const {
  if (wayId == urnet::SidecarNoModelWayDownload) return acts_.download || acts_.models;
  if (wayId == urnet::SidecarNoModelWayPlans) return static_cast<bool>(acts_.plans);
  return wayId == urnet::SidecarNoModelWayComputer && acts_.computers;
}

void NoModelView::Draw(Row& row, const urnet::SidecarNoModelWay& way) {
  row.ShowWhole();
  row.SetNoteLines(-1);
  if (way.way_id == urnet::SidecarNoModelWayDownload) {
    row.SetTitle(T_("model_none_download", "Download a model to this device"));
    row.SetNote(JoinFacts({Shown(way.model_name),
                           way.byte_count > 0 ? StoredSize(way.byte_count) : std::string()}));
    if (acts_.download) {
      acts_.download(row, way);
      return;
    }
    row.OnPress(acts_.models);
  } else if (way.way_id == urnet::SidecarNoModelWayPlans) {
    row.SetTitle(T_("model_none_plans", "Connect your own plan or provider key"));
    row.OnPress(acts_.plans);
  } else {
    row.SetTitle(T_("model_none_computer", "Use another of your computers"));
    row.OnPress(acts_.computers);
  }
  row.SetGo();
}

}  // namespace urnw::sidecar::bot
