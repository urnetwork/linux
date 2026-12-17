// SPDX-License-Identifier: MPL-2.0
#include "SplitRulesSheet.hpp"

#include <algorithm>
#include <unordered_set>

#include <glib.h>

#include "ConnectionFilter.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"

namespace urnw {
namespace {

// a horizontal, wrapping flow of host/ip chips (item 1's chip row). It sits
// in a row's button, so it takes neither focus nor clicks: Tab goes from row
// to row, and a click on a chip is the row's.
Gtk::FlowBox* MakeChipFlow() {
  auto* flow = Gtk::make_managed<Gtk::FlowBox>();
  flow->set_orientation(Gtk::Orientation::HORIZONTAL);
  flow->set_selection_mode(Gtk::SelectionMode::NONE);
  flow->set_max_children_per_line(100);
  flow->set_row_spacing(6);
  flow->set_column_spacing(6);
  flow->set_hexpand(true);
  flow->set_can_focus(false);
  flow->set_can_target(false);
  return flow;
}

// A row that opens the editor: a button around the row's content, so the row
// is in the tab order, Enter or Space opens it and a screen reader hears a
// button. Its content is a box, which GTK names from nothing, so the caller
// names the button from what the row shows, and the content is hidden so
// nothing is read twice. Another action on the row (Remove, Route locally)
// sits beside the button in `row`, never inside it.
struct EditorRow {
  Gtk::Box* row = nullptr;
  Gtk::Button* button = nullptr;
  Gtk::Box* content = nullptr;
};

EditorRow MakeEditorRow() {
  EditorRow out;
  out.row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  out.row->set_margin_top(2);
  out.row->set_margin_bottom(2);
  out.button = Gtk::make_managed<Gtk::Button>();
  out.button->add_css_class("ur-card-tappable");
  out.button->set_hexpand(true);
  SetPointerCursor(*out.button);
  out.content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  kit::MarkDecorative(*out.content);
  out.button->set_child(*out.content);
  out.row->append(*out.button);
  return out;
}

// A row's name: what it shows, in order, joined with ", ".
std::string JoinRowName(const std::vector<std::string>& parts) {
  std::string name;
  for (const auto& part : parts) {
    if (part.empty()) continue;
    if (!name.empty()) name += ", ";
    name += part;
  }
  return name;
}

// a + b deduped, preserving first-seen order
std::vector<std::string> OrderedUnion(const std::vector<std::string>& a,
                                      const std::vector<std::string>& b) {
  std::unordered_set<std::string> seen;
  std::vector<std::string> values;
  for (const auto* list : {&a, &b}) {
    for (const auto& value : *list) {
      if (seen.insert(value).second) values.push_back(value);
    }
  }
  return values;
}

int64_t NowMs() { return g_get_real_time() / 1000; }

}  // namespace

SplitRulesSheet::SplitRulesSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
  EnsureDrawerCss();
  set_title(T_("split_rules", "Split rules"));
  set_transient_for(parent);
  set_modal(true);
  set_default_size(480, 540);
  set_hide_on_close(true);
  AddEscapeToClose(*this);

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  set_child(*scroller);

  auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  content->set_margin(16);
  scroller->set_child(*content);

  // what a split rule does, in one sentence, before how it works
  auto* note = Gtk::make_managed<Gtk::Label>(
      T_("adv_split_rules_note",
         "Split rules let the sites you choose connect directly, outside the VPN, and the "
         "activity below shows how each connection was routed."));
  note->add_css_class("dim-label");
  note->set_wrap(true);
  note->set_xalign(0);
  content->append(*note);

  // info banner: how exclusions work
  auto* banner = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
  banner->add_css_class("ur-banner");
  auto* bannerLabel = Gtk::make_managed<Gtk::Label>(
      T_("split_rules_info_note",
         "Exclusions apply to the whole co-associated network cluster, so related traffic is "
         "caught together."));
  bannerLabel->add_css_class("dim-label");
  bannerLabel->set_wrap(true);
  bannerLabel->set_xalign(0);
  banner->append(*bannerLabel);
  content->append(*banner);

  content->append(*MakeCaption(T_("rules", "Rules")));
  content->append(rulesBox_);

  auto* activityHeader = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* activityTitle = MakeCaption(T_("activity", "Activity"));
  activityTitle->set_hexpand(true);
  activityHeader->append(*activityTitle);
  countsLabel_.add_css_class("dim-label");
  countsLabel_.add_css_class("caption");
  activityHeader->append(countsLabel_);
  activityHeader->set_margin_top(8);
  content->append(*activityHeader);
  // search-as-you-type over the activity (the window of routing decisions
  // runs long); the rules above stay unfiltered, and a push keeps the filter
  activitySearch_.set_placeholder_text(T_("adv_search_activity_placeholder", "Search activity"));
  // a placeholder is not an accessible name
  kit::SetAccessibleLabel(activitySearch_,
                          T_("adv_search_activity_placeholder", "Search activity"));
  activitySearch_.signal_search_changed().connect([this] { RebuildActivity(); });
  content->append(activitySearch_);
  content->append(activityBox_);
}

void SplitRulesSheet::Open() {
  built_ = false;  // relative times go stale while hidden; always rebuild
  activitySearch_.set_text("");  // a new visit reads the whole feed
  Refresh();
  present();
}

void SplitRulesSheet::Refresh() {
  // split rules = overrides whose route override forces local
  std::vector<RuleItem> rules;
  if (auto overrides = host_.BlockActionOverrides()) {
    for (const auto& override_ : *overrides) {
      if (!override_.OverrideId) continue;
      if (!override_.RouteOverride || !override_.RouteOverride->Local) continue;
      RuleItem rule;
      rule.id = *override_.OverrideId;
      if (override_.Hosts) rule.hosts = *override_.Hosts;
      rules.push_back(std::move(rule));
    }
  }

  // live activity, newest first
  std::vector<ActionItem> actions;
  if (auto blockActions = host_.BlockActions()) {
    actions.reserve(blockActions->size());
    for (auto it = blockActions->rbegin(); it != blockActions->rend(); ++it) {
      ActionItem item;
      item.id = it->BlockActionId ? *it->BlockActionId : std::string();
      item.timeMs = it->Time;
      if (it->Hosts) item.hosts = *it->Hosts;
      if (it->Ips) item.ips = *it->Ips;
      if (it->MatchedHosts) item.matchedHosts = *it->MatchedHosts;
      if (it->MatchedIps) item.matchedIps = *it->MatchedIps;
      item.block = it->Block;
      item.local = it->Local;
      item.overrideId = it->OverrideId ? *it->OverrideId : std::string();
      item.hasBlockOverride = it->BlockOverride.has_value();
      item.hasRouteOverride = it->RouteOverride.has_value();
      item.byteCount = it->ByteCount;
      // the controller's reading of the row: the chip, and whether to offer
      // "Route locally"
      item.safetyRule = it->SafetyRule;
      item.offersRouteLocal = it->OffersRouteLocal;
      actions.push_back(std::move(item));
    }
  }

  int64_t allowed = 0;
  int64_t blocked = 0;
  if (auto stats = host_.BlockStatsSnapshot()) {
    allowed = stats->AllowedCount;
    blocked = stats->BlockedCount;
  }
  if (allowed != allowedCount_ || blocked != blockedCount_ || !built_) {
    allowedCount_ = allowed;
    blockedCount_ = blocked;
    countsLabel_.set_text(
        0 < allowed || 0 < blocked
            ? Format(T_("allowed_blocked_counts", "{0} allowed · {1} blocked"), allowed, blocked)
            : std::string());
  }

  // the SDK re-emits per routing decision; only rebuild the changed sections
  if (!built_ || rules != rules_) {
    rules_ = std::move(rules);
    RebuildRules();
  }
  if (!built_ || actions != actions_) {
    actions_ = std::move(actions);
    RebuildActivity();
  }
  built_ = true;
}

void SplitRulesSheet::RebuildRules() {
  RemoveAllChildren(rulesBox_);
  if (rules_.empty()) {
    auto* empty = Gtk::make_managed<Gtk::Label>(
        T_("split_rules_hint", "Tap traffic below to route it locally, bypassing the tunnel."));
    empty->add_css_class("dim-label");
    empty->set_wrap(true);
    empty->set_xalign(0);
    rulesBox_.append(*empty);
    return;
  }
  for (const auto& rule : rules_) {
    auto row = MakeEditorRow();
    std::vector<std::string> nameParts;

    // green chips: the rule's values, each exactly as it matches (an exact host as
    // itself, "*." only for a wildcard the user typed), then its exact ips (the whole
    // rule is active)
    std::vector<std::string> hostNames;
    std::vector<std::string> ips;
    for (const auto& value : rule.hosts) {
      (IsIpAddressValue(value) ? ips : hostNames).push_back(value);
    }
    auto* flow = MakeChipFlow();
    for (const auto& name : urnet::collapseHostNames(hostNames)) {
      flow->append(*MakeChip(name, "green", true));
      nameParts.push_back(name);
    }
    for (const auto& ip : ips) {
      flow->append(*MakeChip(ip, "green", true));
      nameParts.push_back(ip);
    }
    row.content->append(*flow);

    // Local = bypassed the tunnel: amber, as the Activity feed's verdict dots
    // paint it (green there means tunnelled and protected)
    row.content->append(*MakeChip(T_("local", "Local"), "amber", true));
    nameParts.push_back(T_("local", "Local"));
    kit::SetAccessibleLabel(*row.button, JoinRowName(nameParts));
    const RuleItem ruleCopy = rule;
    row.button->signal_clicked().connect([this, ruleCopy] { OpenEditorForRule(ruleCopy); });

    auto* remove = Gtk::make_managed<Gtk::Button>();
    remove->set_icon_name("user-trash-symbolic");
    remove->add_css_class("flat");
    remove->set_valign(Gtk::Align::CENTER);
    remove->set_tooltip_text(T_("remove", "Remove"));
    kit::SetAccessibleLabel(*remove, T_("remove", "Remove"));
    const std::string ruleId = rule.id;
    remove->signal_clicked().connect([this, ruleId] {
      host_.RemoveBlockActionOverride(ruleId);
      Refresh();  // no override-change event fires on the local-state fallback path
    });
    row.row->append(*remove);

    rulesBox_.append(*row.row);
  }
}

void SplitRulesSheet::RebuildActivity() {
  RemoveAllChildren(activityBox_);
  if (actions_.empty()) {
    auto* empty = Gtk::make_managed<Gtk::Label>(
        T_("split_rules_activity_hint", "Routing activity appears here while connected."));
    empty->add_css_class("dim-label");
    empty->set_wrap(true);
    empty->set_xalign(0);
    activityBox_.append(*empty);
    return;
  }
  // the search's substring, over every host and address the row can show
  const std::string query = connection_filter::NormalizeQuery(activitySearch_.get_text());
  const int64_t nowMs = NowMs();
  int shown = 0;
  for (const auto& action : actions_) {
    connection_filter::Decision decision;
    decision.hosts = &action.hosts;
    decision.ips = &action.ips;
    decision.matchedHosts = &action.matchedHosts;
    decision.matchedIps = &action.matchedIps;
    if (!connection_filter::QueryPasses(query, decision)) continue;
    ++shown;
    auto row = MakeEditorRow();
    std::vector<std::string> nameParts;

    auto* textColumn = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    textColumn->set_hexpand(true);
    // host/ip chips: matched (green) first, then the remaining hosts, each as itself
    // (muted), then a single "X IPs" pill for the remaining ips (muted)
    auto* flow = MakeChipFlow();
    for (const auto& name : action.matchedHosts) {
      flow->append(*MakeChip(name, "green", true));
      nameParts.push_back(name);
    }
    for (const auto& ip : action.matchedIps) {
      flow->append(*MakeChip(ip, "green", true));
      nameParts.push_back(ip);
    }
    for (const auto& name : urnet::collapseHostNames(action.hosts)) {
      flow->append(*MakeChip(name, "muted", false));
      nameParts.push_back(name);
    }
    if (!action.ips.empty()) {
      const std::string ipCount =
          Format(TN_("ip_count", "{} IP", "{} IPs", action.ips.size()), action.ips.size());
      flow->append(*MakeChip(ipCount, "muted", false));
      nameParts.push_back(ipCount);
    }
    textColumn->append(*flow);
    std::string caption = RelativeTime((nowMs - action.timeMs) / 1000);
    if (0 < action.byteCount) caption += "  " + FormatByteCountCompact(action.byteCount);
    auto* captionLabel = Gtk::make_managed<Gtk::Label>(caption);
    captionLabel->add_css_class("dim-label");
    captionLabel->add_css_class("ur-caption-11");
    captionLabel->set_xalign(0);
    textColumn->append(*captionLabel);
    row.content->append(*textColumn);

    // the URnetwork safety rules decided this action: say so, with the detail on
    // hover, and when the sdk offers a local rule for it, offer one through the
    // same editor a row tap opens
    const ActionItem actionCopy = action;
    if (action.safetyRule) {
      const auto detail = T_("safety_rule_detail",
                             "URnetwork safety rules keep this traffic off the network, for "
                             "example an encrypted protocol it cannot recognize. A local split "
                             "rule sends it outside the VPN from your own IP.");
      flow->insert(*MakeChip(T_("safety_rule", "Safety rule"), "coral", false), 0);
      nameParts.insert(nameParts.begin(), T_("safety_rule", "Safety rule"));
      // the chips take no pointer, so the detail rides the row's button
      row.button->set_tooltip_text(detail);
    }

    // the decision chips light solid when an override decided this action
    const std::string blockWord = action.block ? T_("blocked", "Blocked") : T_("allowed", "Allowed");
    row.content->append(*MakeChip(blockWord, action.block ? "coral" : "muted",
                                  action.hasBlockOverride));
    // amber for the same reason as the rule rows' Local chip
    const std::string localWord = action.local ? T_("local", "Local") : T_("remote", "Remote");
    row.content->append(*MakeChip(localWord, action.local ? "amber" : "muted",
                                  action.hasRouteOverride));
    nameParts.push_back(caption);
    nameParts.push_back(blockWord);
    nameParts.push_back(localWord);
    kit::SetAccessibleLabel(*row.button, JoinRowName(nameParts));
    row.button->signal_clicked().connect([this, actionCopy] { OpenEditorForAction(actionCopy); });

    // the offer opens the row's own editor, as a labelled second door beside
    // the row. The sdk's rule: a safety drop the kill switch blocked, with no
    // override, and a host value for the rule; with the kill switch off the
    // same traffic is routed locally already.
    if (action.offersRouteLocal) {
      auto* routeLocal =
          Gtk::make_managed<Gtk::Button>(T_("add_local_split_rule", "Route locally"));
      routeLocal->add_css_class("flat");
      routeLocal->set_valign(Gtk::Align::CENTER);
      // as the offer: its rule is the sdk's route-locally rule
      routeLocal->signal_clicked().connect(
          [this, actionCopy] { OpenEditorForAction(actionCopy, true); });
      row.row->append(*routeLocal);
    }

    activityBox_.append(*row.row);
  }
  if (shown == 0) {
    // a search that matches nothing says so, in the hint's voice, rather than
    // leaving the list blank
    auto* none = Gtk::make_managed<Gtk::Label>(
        T_("adv_no_activity_matches", "No activity matches this search."));
    none->add_css_class("dim-label");
    none->set_wrap(true);
    none->set_xalign(0);
    activityBox_.append(*none);
  }
}

void SplitRulesSheet::OpenEditorForRule(const RuleItem& rule) {
  OpenEditor(rule.hosts, std::set<std::string>(rule.hosts.begin(), rule.hosts.end()), rule.id);
}

void SplitRulesSheet::OpenEditorForAction(const ActionItem& action, bool routeLocally) {
  // every host value the editor can add, host names first (matched + unmatched),
  // then ips (matched + unmatched). the matched sets are DISJOINT from hosts/ips,
  // so the editor still sees the values an override already matched.
  std::vector<std::string> hostValues = action.matchedHosts;
  hostValues.insert(hostValues.end(), action.hosts.begin(), action.hosts.end());
  hostValues.insert(hostValues.end(), action.matchedIps.begin(), action.matchedIps.end());
  hostValues.insert(hostValues.end(), action.ips.begin(), action.ips.end());
  // then "*.<base>" for each of the action's sites as an explicit, unselected
  // choice (sdk HostWildcardChoices): a rule holds exactly what is picked, so
  // covering a site's future subdomains is never implied by the exact hosts
  const std::vector<std::string> candidates =
      OrderedUnion(hostValues, urnet::hostWildcardChoices(hostValues));

  // an action decided by a still-existing rule edits that rule
  const RuleItem* rule = nullptr;
  if (!action.overrideId.empty()) {
    for (const auto& r : rules_) {
      if (r.id == action.overrideId) {
        rule = &r;
        break;
      }
    }
  }
  if (rule) {
    OpenEditor(OrderedUnion(rule->hosts, candidates),
               std::set<std::string>(rule->hosts.begin(), rule->hosts.end()), rule->id);
  } else {
    // new rule from the action's host values, all initially UNSELECTED: the common
    // case is picking one or a few server names, so pre-selecting everything just
    // makes the user uncheck the rest. "Route locally" selects all: the user
    // asked for exactly this traffic to go local.
    std::set<std::string> selected;
    if (routeLocally) selected.insert(hostValues.begin(), hostValues.end());
    OpenEditor(candidates, selected, std::string(), routeLocally);
  }
}

void SplitRulesSheet::OpenEditor(const std::vector<std::string>& candidates,
                                 const std::set<std::string>& selected,
                                 const std::string& ruleId, bool routeLocally) {
  const bool editing = !ruleId.empty();

  editor_ = std::make_unique<Gtk::Window>();
  editor_->set_title(editing ? T_("edit_split_rule", "Edit split rule")
                             : T_("new_split_rule", "New split rule"));
  editor_->set_transient_for(*this);
  editor_->set_modal(true);
  editor_->set_default_size(400, 380);
  editor_->set_hide_on_close(true);
  AddEscapeToClose(*editor_);

  auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  content->set_margin(16);
  editor_->set_child(*content);

  auto* subtitle = Gtk::make_managed<Gtk::Label>(
      T_("split_rule_description", "Selected hosts are routed locally and bypass the tunnel."));
  subtitle->add_css_class("dim-label");
  subtitle->set_wrap(true);
  subtitle->set_xalign(0);
  content->append(*subtitle);

  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_vexpand(true);
  auto* checklist = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  scroller->set_child(*checklist);
  content->append(*scroller);

  auto* updateBtn =
      Gtk::make_managed<Gtk::Button>(editing ? T_("update", "Update") : T_("create", "Create"));
  updateBtn->add_css_class("suggested-action");
  updateBtn->add_css_class("pill");

  // the checklist of candidate host values
  auto checks = std::make_shared<std::vector<std::pair<std::string, Gtk::CheckButton*>>>();
  auto updateSensitivity = [updateBtn, checks, editing] {
    bool any = false;
    for (const auto& entry : *checks) {
      if (entry.second->get_active()) {
        any = true;
        break;
      }
    }
    updateBtn->set_sensitive(editing || any);
  };
  for (const auto& candidate : candidates) {
    auto* check = Gtk::make_managed<Gtk::CheckButton>(candidate);
    check->set_active(selected.count(candidate) != 0);
    check->signal_toggled().connect(updateSensitivity);
    checklist->append(*check);
    checks->emplace_back(candidate, check);
  }
  updateSensitivity();

  updateBtn->signal_clicked().connect([this, checks, ruleId, editing, routeLocally] {
    urnet::StringList hosts;
    for (const auto& entry : *checks) {
      if (entry.second->get_active()) hosts.push_back(entry.first);
    }
    if (editing) {
      if (hosts.empty()) {
        // an empty selection removes the rule
        host_.RemoveBlockActionOverride(ruleId);
      } else {
        host_.SetBlockActionOverrideHosts(ruleId, hosts);
      }
    } else if (!hosts.empty() && routeLocally) {
      // the offer's rule is the sdk's: the hosts routed locally AND allowed, so
      // a safety drop the kill switch blocked leaves from this device's
      // address (owner 2026-12-08: "User's choice wins")
      if (const auto rule = urnet::newRouteLocallyOverride(urnet::newId(), hosts)) {
        host_.AddBlockActionOverride(*rule);
      }
    } else if (!hosts.empty()) {
      urnet::BlockActionOverride override_;
      override_.OverrideId = urnet::newId();
      override_.Hosts = hosts;
      urnet::RouteOverride route;
      route.Local = true;
      override_.RouteOverride = route;
      host_.AddBlockActionOverride(override_);
    }
    editor_->set_visible(false);
    Refresh();  // no override-change event fires on the local-state fallback path
  });
  content->append(*updateBtn);

  if (editing) {
    auto* removeBtn = Gtk::make_managed<Gtk::Button>(T_("remove_rule", "Remove rule"));
    removeBtn->add_css_class("flat");
    removeBtn->add_css_class("destructive-action");
    removeBtn->signal_clicked().connect([this, ruleId] {
      host_.RemoveBlockActionOverride(ruleId);
      editor_->set_visible(false);
      Refresh();
    });
    content->append(*removeBtn);
  }

  editor_->present();
}

}  // namespace urnw
