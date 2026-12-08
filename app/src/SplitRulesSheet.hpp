// "Split rules" sheet (port of the apple SplitRulesView): the pinned split
// rules (block action overrides whose route override forces local) above the
// live block-action activity feed, with an editor sheet to create/update a
// rule from a host-value checklist. The activity searches by host or address
// (ConnectionFilter.hpp's match, as the connect page's list), and its Local
// chips are amber like the connect page's bypass dots. SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "SdkHost.hpp"

namespace urnw {

class SplitRulesSheet : public Gtk::Window {
 public:
  SplitRulesSheet(Gtk::Window& parent, SdkHost& host);

  void Open();
  // Re-read rules/activity/stats; rebuilds only the sections that changed.
  void Refresh();

 private:
  struct RuleItem {
    std::string id;
    std::vector<std::string> hosts;
    bool operator==(const RuleItem& o) const { return id == o.id && hosts == o.hosts; }
  };
  struct ActionItem {
    std::string id;
    int64_t timeMs = 0;
    std::vector<std::string> hosts;
    std::vector<std::string> ips;
    // the exact hosts/ips that matched an override rule, shown as green chips at the
    // front (disjoint from hosts/ips)
    std::vector<std::string> matchedHosts;
    std::vector<std::string> matchedIps;
    bool block = false;
    bool local = false;
    std::string overrideId;
    bool hasBlockOverride = false;
    bool hasRouteOverride = false;
    int64_t byteCount = 0;
    // the sdk's reading of the row (urnet::BlockAction SafetyRule and
    // OffersRouteLocal, set by the BlockActionViewController): the URnetwork
    // safety rules decided the action, and the row offers "Route locally"
    bool safetyRule = false;
    bool offersRouteLocal = false;
    bool operator==(const ActionItem& o) const {
      return id == o.id && timeMs == o.timeMs && hosts == o.hosts && ips == o.ips &&
             matchedHosts == o.matchedHosts && matchedIps == o.matchedIps &&
             block == o.block && local == o.local && overrideId == o.overrideId &&
             hasBlockOverride == o.hasBlockOverride && hasRouteOverride == o.hasRouteOverride &&
             byteCount == o.byteCount && safetyRule == o.safetyRule &&
             offersRouteLocal == o.offersRouteLocal;
    }
  };

  void RebuildRules();
  void RebuildActivity();
  void OpenEditorForRule(const RuleItem& rule);
  // routeLocally is the "Route locally" offer: every host value pre-checked,
  // and the rule it creates is the sdk's (urnet::newRouteLocallyOverride, the
  // hosts routed locally and allowed); a row tap leaves them unchecked and
  // creates a plain local rule.
  void OpenEditorForAction(const ActionItem& action, bool routeLocally = false);
  // ruleId empty -> create a new rule from the selected candidates.
  void OpenEditor(const std::vector<std::string>& candidates,
                  const std::set<std::string>& selected, const std::string& ruleId,
                  bool routeLocally = false);

  SdkHost& host_;
  Gtk::Label countsLabel_;      // "A allowed · B blocked"
  Gtk::Box rulesBox_{Gtk::Orientation::VERTICAL, 4};
  Gtk::SearchEntry activitySearch_;  // filters the activity, never the rules
  Gtk::Box activityBox_{Gtk::Orientation::VERTICAL, 4};

  bool built_ = false;
  std::vector<RuleItem> rules_;
  std::vector<ActionItem> actions_;  // newest first
  int64_t allowedCount_ = 0;
  int64_t blockedCount_ = 0;

  std::unique_ptr<Gtk::Window> editor_;
};

}  // namespace urnw
