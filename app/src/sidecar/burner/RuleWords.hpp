// The words for a rule that a model on this computer carries out, by the sdk's ids for it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "I18n.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

// Its name, which a message it was used on says too; "" for one this build doesn't know.
inline std::string RuleName(const std::string& ruleId) {
  if (ruleId == urnet::SidecarMailRuleUnopenedLists)
    return T_("burner_rule_unopened_lists", "Unsubscribe from lists I never open");
  return {};
}

// By which rule a list was left, "" for one that the person left themselves.
inline std::string ByRuleWords(const std::string& ruleId) {
  const std::string name = RuleName(ruleId);
  return name.empty() ? name : Format(T_("burner_rule_by", "Your rule: {}"), name);
}

// Why it doesn't run on this computer, on or off; "" where it does.
inline std::string NotHereWords(const urnet::SidecarMailRule& rule) {
  if (rule.not_here_id.empty()) return {};
  // off, one that only needs a model here offers to get it, and that says it
  if (!rule.on && rule.not_here_id == urnet::SidecarMailRuleModelNotReady) return {};
  if (rule.not_here_id == urnet::SidecarMailRuleModelUnread)
    return T_("burner_rule_model_unread", "Couldn’t check whether AI models can run on this device.");
  return rule.on ? T_("burner_rule_no_model_on",
                      "The rule doesn’t run on this device. It runs on your other devices.")
                 : T_("burner_rule_no_model",
                      "This device can’t run a model. Turn the rule on from one of your devices "
                      "that can.");
}

}  // namespace urnw::sidecar::burner
