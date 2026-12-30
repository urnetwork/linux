// A Team's access rules (TM7): the port of a check, and that an answer nobody has is no no.
// Their changes: tests/SidecarTeamRuleEditTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/account/TeamCheckRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::account::PortOf;

}  // namespace

UR_TEST(SidecarTeamRules_APortIsOneTo65535) {
  UR_EXPECT_EQ(int64_t{1}, PortOf("1", 1, 65535));
  UR_EXPECT_EQ(int64_t{443}, PortOf("443", 1, 65535));
  UR_EXPECT_EQ(int64_t{443}, PortOf("0443", 1, 65535));
  UR_EXPECT_EQ(int64_t{65535}, PortOf("65535", 1, 65535));
  UR_EXPECT_EQ(int64_t{0}, PortOf("", 1, 65535));
  UR_EXPECT_EQ(int64_t{0}, PortOf("0", 1, 65535));
  UR_EXPECT_EQ(int64_t{0}, PortOf("65536", 1, 65535));
  UR_EXPECT_EQ(int64_t{0}, PortOf("99999999999999999999999999", 1, 65535));
  UR_EXPECT_EQ(int64_t{0}, PortOf("+443", 1, 65535));
  UR_EXPECT_EQ(int64_t{0}, PortOf("44 3", 1, 65535));
}

UR_TEST(SidecarTeamRules_AnAnswerThatCantBeGivenIsNoNo) {
  const std::string words = wiring::ReadCode("sidecar/account/TeamAccessWords.cpp");
  const size_t denied = words.find("T_(\"team_rules_denied\"");
  const size_t unknown = words.find("return T_(\"team_rules_unknown\"");
  UR_EXPECT_TRUE(denied != std::string::npos && unknown != std::string::npos);
  // the last line, which an answer of a later sdk gets too
  UR_EXPECT_TRUE(denied < unknown);
}

// A change that this version can't name is signed by nobody here, whatever the sdk says of it.
// A cloud computer is named as what it is, and its key is part of what is agreed to.
UR_TEST(SidecarTeamRules_AChangeWithoutWordsIsNotSigned) {
  const std::string words = wiring::ReadCode("sidecar/account/TeamAccessWords.cpp");
  const std::string known = wiring::FunctionBody(words, "std::string KnownChange(");
  UR_EXPECT_TRUE(!wiring::Contains(known, "team_change_other"));
  UR_EXPECT_TRUE(wiring::Contains(known, "\"team_change_enclave_admit\""));
  const std::string page = wiring::ReadCode("sidecar/account/TeamRulesScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      page, "const bool may = found && found->reason_id.empty() && became_.empty();"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "std::string RequestOf("),
                                  "change.enclave_key_sha256"));
}

// The rules that a device took over after a long time offline stand above the rules, with what
// they allow more, and saying that it was looked at is the one call.
UR_TEST(SidecarTeamRules_RulesTakenOverAreShown) {
  const std::string page = wiring::ReadCode("sidecar/account/TeamRulesScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "head().AddCard(taken_);", "head().AddCard(waiting_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "taken_.Show(now_.taken);"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.seeRulesTaken(key);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "AddEffectRows(*this, taken->gains)"));
  for (const char* key :
       {"team_rules_taken_title", "team_rules_taken_body", "team_rules_taken_body_unknown",
        "team_rules_taken_signed", "team_rules_taken_more", "team_rules_taken_same",
        "team_rules_taken_unknown", "team_rules_taken_seen", "team_rules_taken_failed",
        "team_rules_effects_more"})
    UR_EXPECT_TRUE(wiring::Contains(page, std::string("\"") + key + "\""));
}

// What a shortened log decided stands after the audit log, only where there is something of it.
UR_TEST(SidecarTeamAudit_WhatAShortenedLogDecidedStandsAfterTheLog) {
  const std::string page = wiring::ReadCode("sidecar/account/TeamAuditScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "list().SetTail(decided_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "set_visible(shown && !decided.empty());"));
  UR_EXPECT_TRUE(wiring::Contains(page, "decided_.Show(snapshot && snapshot->show_decided,"));
  for (const char* key :
       {"team_audit_decided_title", "team_audit_decided_line", "team_audit_decided_add_device",
        "team_audit_decided_confirm_device", "team_audit_decided_remove_device",
        "team_audit_decided_remove_person", "team_audit_decided_other", "team_audit_decided_took",
        "team_audit_decided_not", "team_audit_decided_signed", "team_audit_decided_recovery",
        "team_audit_decided_list"})
    UR_EXPECT_TRUE(wiring::Contains(page, std::string("\"") + key + "\""));
}
