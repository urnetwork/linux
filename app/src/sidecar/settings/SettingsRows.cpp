// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/SettingsRows.hpp"

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"

namespace urnw::sidecar {
namespace {

std::string GroupTitle(const std::string& id) {
  if (id == "approvals") return T_("settings_group_approvals", "Approvals");
  if (id == "privacy") return T_("private_title", "Privacy");
  if (id == "devices") return T_("settings_group_devices", "Devices and services");
  if (id == "agents") return T_("bot_agents_title", "Agents");
  return {};
}

std::string RowTitle(const std::string& id) {
  if (id == "pending_approvals") return T_("settings_pending_approvals", "Pending approvals");
  if (id == "automatic_approvals") return T_("settings_auto_approval_title", "Automatic approvals");
  if (id == "lasting_approvals") return T_("approvals_lasting_title", "Lasting approvals");
  if (id == "privacy") return T_("private_title", "Privacy");
  if (id == "disclosures") return T_("disclosures_title", "Disclosures");
  if (id == "other_devices") return T_("other_device_title", "Other devices");
  if (id == "recovery_code") return T_("recovery_code", "Recovery code");
  if (id == "connected_services") return T_("settings_connected_services", "Connected services");
  if (id == "calendars") return T_("calendar_links_title", "Calendars");
  if (id == "agents") return T_("bot_harness_title", "Harness");
  if (id == "assistants") return T_("assistants_title", "Assistants");
  if (id == "models") return T_("models_title", "Models");
  if (id == "model_providers") return T_("overrun_title", "Model providers");
  if (id == "memory") return T_("amp_memory", "Memory");
  if (id == "skills") return T_("skills_kind_skills", "Skills");
  if (id == "default_mentor") return T_("amp_default", "Default mentor for cheaper models");
  return {};
}

}  // namespace

std::vector<SettingsGroup> SettingsGroupsOf(const std::vector<ShellRow>& rows,
                                            const std::function<bool(const Route&)>& hasScreen,
                                            std::optional<int64_t> toConfirm) {
  std::vector<SettingsGroup> groups;
  std::string open;  // the id of the last group
  if (toConfirm) {
    open = "approvals";
    groups.push_back(
        {GroupTitle(open),
         {{JoinFacts({T_("settings_confirm_title", "Settings to confirm"),
                      0 < *toConfirm ? CountText(*toConfirm) : std::string()}),
           Route{"settings_to_confirm"}}}});
  }
  for (const ShellRow& row : rows) {
    const std::string group = GroupTitle(row.group);
    const std::string title = RowTitle(row.id);
    if (!row.enabled || group.empty() || title.empty()) continue;
    const std::optional<Route> route = RouteOfScreen(row.id);
    if (!route || !hasScreen(*route)) continue;
    if (groups.empty() || open != row.group) groups.push_back({group, {}});
    open = row.group;
    groups.back().rows.push_back({title, *route});
  }
  return groups;
}

}  // namespace urnw::sidecar
