// Forwarding, an agent's address and an answer from a category: copies leave the network
// only after a question, and what may be done is the sdk's word. The pages need GTK and the
// SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/burner/ForwardingScreen.cpp"); }

}  // namespace

// Both ways to send copies on go through the question that names the address.
UR_TEST(SidecarMailForwarding_AsksBeforeCopiesLeave) {
  const std::string page = Page();
  for (const char* act : {"c.sendCode()", "c.save()"}) {
    UR_EXPECT_TRUE_MSG(act, wiring::CountOf(page, act) == 1);
    UR_EXPECT_TRUE_MSG(
        act, wiring::Contains(page, std::string("[](const Forwarding& c) { ") + act + "; });"));
  }
  UR_EXPECT_TRUE(wiring::Contains(page, "Ask(address_->text(), "));
  UR_EXPECT_TRUE(wiring::Contains(page, "Ask(to_, "));
  const std::string ask = wiring::FunctionBody(page, "void Ask(const std::string& address");
  UR_EXPECT_TRUE(wiring::Contains(ask, "Confirm(*this,"));
  UR_EXPECT_TRUE(wiring::Contains(ask, "\"burner_forwarding_ask_line\""));
}

// A code is typed anew for each address that one was sent to.
UR_TEST(SidecarMailForwarding_ACodeIsForOneAddress) {
  const std::string acts = wiring::FunctionBody(Page(), "void DrawActs(");
  UR_EXPECT_TRUE(wiring::Before(acts, "if (codeTo_ != snapshot.code_to) {", "typed_->Fill(\"\");"));
}

UR_TEST(SidecarMailForwarding_AnAgentsAddressIsAskedFor) {
  const std::string part = wiring::ReadCode("sidecar/bot/AgentAddress.cpp");
  for (const char* act : {"c.create()", "c.delete_()"})
    UR_EXPECT_TRUE_MSG(act, wiring::CountOf(part, act) == 1);
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(part, "void AgentAddress::AskCreate("), "c.create()"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(part, "void AgentAddress::AskDelete("), "c.delete_()"));
}

// An answer from a category never offers another address, which would say who the person is.
UR_TEST(SidecarMailForwarding_ACategoryAnswersAsItself) {
  const std::string compose = wiring::ReadCode("sidecar/burner/ComposeScreen.cpp");
  const std::string from = wiring::FunctionBody(compose, "void DrawFrom(");
  UR_EXPECT_TRUE(wiring::Contains(from, "!snapshot.locked && !snapshot.from_category"));
  UR_EXPECT_TRUE(wiring::Contains(from, "\"burner_reply_as_category\""));
}
