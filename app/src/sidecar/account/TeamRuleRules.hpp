// What the pages that change a Team's access rules (TM7, TM6) decide by themselves. GTK-free:
// tests/SidecarTeamRuleEditTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "sidecar/StateWords.hpp"

namespace urnw::sidecar::account {

// One of the Team's settings that somebody else changed and that a save touches too
// (SidecarTeamRecord*).
inline Words RecordWords(const std::string& id) {
  if (id == "service_settings") return {"team_rules_left_services", "Service settings"};
  if (id == "versioning_rules") return {"team_rules_left_versions", "Rules for earlier versions"};
  if (id == "policy.hujson") return {"team_scope_policy", "Access rules"};
  if (id == "bridge/block") return {"team_rules_left_bridge", "The team’s Bridge addresses"};
  return {"team_rules_left_other", "Other settings"};
}

// What a rule's page offers, by its mark in the draft ("added", "changed", "removed", "moved",
// "conflict") and what the person wanted of a conflict.
struct RuleActs {
  bool edit = false;
  bool move = false;
  bool remove = false;
  bool undo = false;
  bool keep = false;  // a conflict as a rule of its own
};
inline RuleActs RuleActsOf(bool mayEdit, const std::string& mark, const std::string& wanted) {
  RuleActs acts;
  if (!mayEdit) return acts;
  const bool conflict = mark == "conflict";
  const bool stands = !conflict && mark != "removed";
  acts.edit = acts.move = acts.remove = stands;
  acts.undo = !mark.empty();
  acts.keep = conflict && wanted == "changed";
  return acts;
}

}  // namespace urnw::sidecar::account
