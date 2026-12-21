// "Split rules" sheet: the sdk's SplitRulesViewController drawn (sdk
// SPLIT-TUNNEL.md). Its host rules in every mode (bypass, use the tunnel, keep
// on one provider, block, allow), a typed host with the controller's check and
// a mode, the presets, and the live block-action activity feed, whose rows open
// an editor over the controller's choices for them. The activity searches by
// host or address (ConnectionFilter.hpp's match, as the connect page's list),
// and its Local chips are amber like the connect page's bypass dots. Before
// the first device of a run there is no controller, and the sheet says to
// connect once. SPDX-License-Identifier: MPL-2.0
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
    std::string mode;  // urnet::SplitMode*
    bool operator==(const RuleItem& o) const {
      return id == o.id && hosts == o.hosts && mode == o.mode;
    }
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
  // the typed host's check, its mode, and the presets, from the snapshot
  void RebuildEditorBar();
  void CheckTypedHost();
  void AddTypedHost();
  void OpenEditorForRule(const RuleItem& rule);
  // routeLocally is the "Route locally" offer: every host value pre-checked;
  // a row tap leaves them unchecked. Either way the rule is the controller's
  // bypass (the hosts routed locally and allowed), or the mode picked.
  void OpenEditorForAction(const ActionItem& action, bool routeLocally = false);
  // ruleId empty -> create a new rule from the selected candidates in `mode`.
  void OpenEditor(const std::vector<std::string>& candidates,
                  const std::set<std::string>& selected, const std::string& ruleId,
                  const std::string& mode);

  SdkHost& host_;
  Gtk::Label countsLabel_;      // "A allowed · B blocked"
  // the controller's snapshot as last drawn
  urnet::SplitRulesSnapshot snapshot_;
  // shown while there is no controller yet
  Gtk::Label loadNote_;
  // the typed host, its mode, its check's message and Add; the presets
  Gtk::Box editorBar_{Gtk::Orientation::VERTICAL, 6};
  Gtk::Entry hostEntry_;
  Gtk::DropDown* hostMode_ = nullptr;
  std::vector<std::string> hostModes_;  // the dropdown's modes, in order
  Gtk::Label hostError_;
  Gtk::Button addHost_;
  Gtk::Box presetsBox_{Gtk::Orientation::HORIZONTAL, 6};
  Gtk::Box rulesBox_{Gtk::Orientation::VERTICAL, 4};
  Gtk::SearchEntry activitySearch_;  // filters the activity, never the rules
  Gtk::Box activityBox_{Gtk::Orientation::VERTICAL, 4};

  bool built_ = false;
  std::vector<RuleItem> rules_;
  std::vector<ActionItem> actions_;  // newest first
  // the block actions as read, by id, for the controller's editor choices
  std::vector<urnet::BlockAction> blockActions_;
  int64_t allowedCount_ = 0;
  int64_t blockedCount_ = 0;

  std::unique_ptr<Gtk::Window> editor_;
};

}  // namespace urnw
