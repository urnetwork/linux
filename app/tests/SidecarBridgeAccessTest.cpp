// Asking for access at a blocked endpoint (BR4): who decides stands before the button, and the
// page's four calls are the controller's.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarBridgeAccess_WhoDecidesStandsBeforeTheButton) {
  const std::string part = wiring::ReadCode("sidecar/account/BridgeAccess.cpp");
  UR_EXPECT_TRUE(wiring::Before(part, "body_.AddCard(deciders_);", "body_.AddBlock(*ask_);"));
  UR_EXPECT_TRUE(wiring::Before(part, "body_.AddBlock(*reason_);", "body_.AddBlock(*ask_);"));
  for (const char* key :
       {"bridge_access_title", "bridge_access_deciders", "bridge_access_owner",
        "bridge_access_sponsor", "bridge_access_role", "bridge_access_more", "bridge_access_count",
        "bridge_access_admin_too", "bridge_access_for", "bridge_access_reason", "bridge_access_ask",
        "bridge_access_waiting", "bridge_access_cancel", "bridge_access_approved",
        "bridge_access_granted", "bridge_access_refused", "bridge_access_refused_plain",
        "bridge_access_no_rule", "bridge_access_changed", "bridge_access_too_many",
        "bridge_access_failed"})
    UR_EXPECT_TRUE(wiring::Contains(part, std::string("\"") + key + "\""));
}

UR_TEST(SidecarBridgeAccess_ThePageCallsTheController) {
  const std::string page = wiring::ReadCode("sidecar/account/BridgeScreen.cpp");
  for (const char* call : {"c.setAccessHours(hours);", "c.askAccess(reason);", "c.cancelAccess();"})
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, call));
  UR_EXPECT_TRUE(wiring::Contains(page, "access_.Show(snapshot ? snapshot->access : std::nullopt,"));
  UR_EXPECT_TRUE(wiring::Before(page, "ruleSaid_ = inner().AddNote({});",
                                "inner().AddBlock(access_);"));
}
