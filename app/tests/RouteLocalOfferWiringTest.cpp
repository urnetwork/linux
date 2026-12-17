// The split rules activity rows draw the sdk's reading of each block action
// (owner, 2026-12-08: "Fix now, through the SDK"): the "Safety rule" chip from
// urnet::BlockAction's SafetyRule and "Route locally" from its
// OffersRouteLocal, both set by the BlockActionViewController on its rows. The
// sheet kept its own copy of the sdk's IsSecurity and RouteLocalOverridable
// (SafetyRulePresentation.hpp), since methods do not cross the c abi, and its
// own offer rule. The sdk's rule is the one rule of all four apps: a safety
// drop the kill switch blocked, no override deciding it or matching its
// hosts, and a host value for the rule. Read from SplitRulesSheet.cpp and .hpp
// with their comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;
using urnw::testing::wiring::ReadRaw;

UR_TEST(RouteLocalOffer_RowsCarryTheSdksReading) {
  const std::string refresh =
      FunctionBody(ReadCode("SplitRulesSheet.cpp"), "void SplitRulesSheet::Refresh()");
  UR_EXPECT_TRUE(!refresh.empty());
  UR_EXPECT_TRUE(Contains(refresh, "item.safetyRule = it->SafetyRule;"));
  UR_EXPECT_TRUE(Contains(refresh, "item.offersRouteLocal = it->OffersRouteLocal;"));
  // the reason was read so the sheet could judge it itself
  UR_EXPECT_FALSE(Contains(refresh, "it->Reason"));

  // a row whose reading changed redraws
  const std::string header = ReadCode("SplitRulesSheet.hpp");
  UR_EXPECT_TRUE(Contains(header, "safetyRule == o.safetyRule"));
  UR_EXPECT_TRUE(Contains(header, "offersRouteLocal == o.offersRouteLocal"));
  UR_EXPECT_FALSE(Contains(header, "std::string reason;"));
}

UR_TEST(RouteLocalOffer_TheRowDrawsTheSdksChipAndOffer) {
  const std::string sheet = ReadCode("SplitRulesSheet.cpp");
  const std::string activity = FunctionBody(sheet, "void SplitRulesSheet::RebuildActivity()");
  UR_EXPECT_TRUE(!activity.empty());
  UR_EXPECT_TRUE(Contains(activity, "if (action.safetyRule) {"));
  UR_EXPECT_TRUE(Contains(activity, "if (action.offersRouteLocal) {"));
  // the sheet's own rule: it offered for any blocked overridable reason, its
  // block and override checks its own
  UR_EXPECT_FALSE(Contains(activity, "safety_rule::"));
  UR_EXPECT_FALSE(Contains(activity, "PresentActivityRow"));
  UR_EXPECT_FALSE(Contains(activity, "OverrideApplied"));
  UR_EXPECT_FALSE(Contains(activity, "action.reason"));
}

// The copy of the sdk's reason rules is gone, so nothing can reach for it.
UR_TEST(RouteLocalOffer_NoCopyOfTheReasonRules) {
  UR_EXPECT_TRUE(ReadRaw("SafetyRulePresentation.hpp").empty());
  const std::string sheet = ReadCode("SplitRulesSheet.cpp");
  UR_EXPECT_FALSE(Contains(sheet, "SafetyRulePresentation.hpp"));
  UR_EXPECT_FALSE(Contains(sheet, "RouteLocalOverridable"));
  UR_EXPECT_FALSE(Contains(sheet, "IsSecurity("));
}

// "Route locally" with the kill switch on makes the sdk's rule (owner,
// 2026-12-08: "User's choice wins"): the offer opens the editor as the offer,
// every host value checked, and Create takes the rule from
// urnet::newRouteLocallyOverride, the hosts routed locally and allowed. The
// offer made a plain local rule, a route override alone, which connect keeps
// blocked under the kill switch. A row tap still makes a plain local rule.
UR_TEST(RouteLocalOffer_TheOfferMakesTheSdksRule) {
  const std::string sheet = ReadCode("SplitRulesSheet.cpp");
  const std::string activity = FunctionBody(sheet, "void SplitRulesSheet::RebuildActivity()");
  UR_EXPECT_TRUE(Contains(activity, "[this, actionCopy] { OpenEditorForAction(actionCopy, true); }"));
  // the row tap is not the offer
  UR_EXPECT_TRUE(
      Contains(activity, "row.button->signal_clicked().connect([this, actionCopy] { OpenEditorForAction(actionCopy); });"));
  const std::string open = FunctionBody(sheet, "void SplitRulesSheet::OpenEditorForAction(");
  UR_EXPECT_TRUE(Contains(open, "if (routeLocally) selected.insert(hostValues.begin(), hostValues.end());"));
  // the offer checks the action's own host values; the sdk's "*.<base>"
  // choices are listed beside them, unchecked
  UR_EXPECT_TRUE(Contains(open, "OrderedUnion(hostValues, urnet::hostWildcardChoices(hostValues));"));
  UR_EXPECT_TRUE(Contains(open, "OpenEditor(candidates, selected, std::string(), routeLocally);"));
  const std::string editor = FunctionBody(sheet, "void SplitRulesSheet::OpenEditor(");
  UR_EXPECT_TRUE(Contains(editor, "} else if (!hosts.empty() && routeLocally) {"));
  UR_EXPECT_TRUE(Contains(editor, "urnet::newRouteLocallyOverride(urnet::newId(), hosts)"));
  UR_EXPECT_TRUE(Contains(editor, "host_.AddBlockActionOverride(*rule);"));
  // the sheet builds no allow of its own
  UR_EXPECT_FALSE(Contains(editor, "urnet::BlockOverride"));
}
