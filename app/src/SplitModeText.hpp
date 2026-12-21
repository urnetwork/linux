// The words for the sdk's split tunnel modes and quick action labels
// (urnet::SplitMode*, urnet::SplitQuickLabel*; sdk SPLIT-TUNNEL.md): the rule
// rows' chips, the editors' mode choices and the inspector's buttons. The
// decisions are the sdk controllers'; this only names them in the user's
// language.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include <urnetwork_sdk.hpp>

#include "I18n.hpp"

namespace urnw::split_text {

// A host rule's mode on its row: what the rule does to the hosts.
inline std::string HostModeChip(const std::string& mode) {
  if (mode == urnet::SplitModeBypass) return T_("local", "Local");
  if (mode == urnet::SplitModeTunnel) return T_("adv_always_tunnel", "Always tunnel");
  if (mode == urnet::SplitModePin) return T_("pinned", "Pinned");
  if (mode == urnet::SplitModeBlock) return T_("blocked", "Blocked");
  if (mode == urnet::SplitModeAllow) return T_("allowed", "Allowed");
  return T_("remote", "Remote");
}

// The rule editor's choice of a host mode.
inline std::string HostModeChoice(const std::string& mode) {
  if (mode == urnet::SplitModeBypass) return T_("adv_bypass_tunnel", "Bypass the tunnel");
  if (mode == urnet::SplitModeTunnel) return T_("adv_always_tunnel", "Always tunnel");
  if (mode == urnet::SplitModePin) {
    return T_("split_rule_mode_pinned_title", "Keep on one provider");
  }
  if (mode == urnet::SplitModeBlock) return T_("split_rule_mode_block_title", "Block");
  if (mode == urnet::SplitModeAllow) return T_("allowed", "Allowed");
  return mode;
}

// An app row's mode choice; Default ("") removes the app's rule.
inline std::string AppModeChoice(const std::string& mode) {
  if (mode == urnet::SplitModeBypass) return T_("bypass_vpn", "Bypass VPN");
  if (mode == urnet::SplitModeInclude) return T_("include_in_vpn", "Include in VPN");
  if (mode == urnet::SplitModePin) return T_("pin_app", "Pin to one provider");
  return T_("default_option", "Default");
}

// A quick action's button: what the press leaves behind. An active rule's
// removal undoes it, so its label is the inverse of the rule.
inline std::string QuickActionLabel(const std::string& label) {
  if (label == urnet::SplitQuickLabelBlock || label == urnet::SplitQuickLabelRemoveAllow) {
    return T_("adv_block_host", "Block this host");
  }
  if (label == urnet::SplitQuickLabelAllow || label == urnet::SplitQuickLabelRemoveBlock) {
    return T_("adv_allow_host", "Allow this host");
  }
  if (label == urnet::SplitQuickLabelTunnel || label == urnet::SplitQuickLabelRemoveBypass) {
    return T_("adv_always_tunnel", "Always tunnel");
  }
  return T_("adv_bypass_tunnel", "Bypass the tunnel");
}

// The toast a quick action's press confirms with, by the label it showed.
inline std::string QuickActionToast(const std::string& label, bool active) {
  if (active) return T_("adv_rule_removed", "Rule removed");
  if (label == urnet::SplitQuickLabelBlock) {
    return T_("adv_host_blocked", "This host will be blocked");
  }
  if (label == urnet::SplitQuickLabelAllow) {
    return T_("adv_host_allowed", "This host will be allowed");
  }
  if (label == urnet::SplitQuickLabelTunnel) {
    return T_("adv_host_tunnelled", "This host will use the tunnel");
  }
  return T_("adv_host_bypassed", "This host will bypass the tunnel");
}

}  // namespace urnw::split_text
