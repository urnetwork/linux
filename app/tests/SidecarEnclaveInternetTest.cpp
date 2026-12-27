// How a rented computer reaches the internet (1577): what the row says for every id of the
// snapshot, the version that was on the screen, and a question whose close is a no alone.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/account/InternetRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::account;

std::string Page() { return wiring::ReadCode("sidecar/account/BridgeScreen.cpp"); }
std::string Parts() { return wiring::ReadCode("sidecar/account/BridgeNetwork.cpp"); }

}  // namespace

UR_TEST(SidecarEnclaveInternet_EveryWayHasItsWords) {
  UR_EXPECT_TRUE(InternetWayOf("auto") == InternetWay::Exits);
  UR_EXPECT_TRUE(InternetWayOf("exit") == InternetWay::Exit);
  UR_EXPECT_TRUE(InternetWayOf("none") == InternetWay::None);
  UR_EXPECT_TRUE(InternetWayOf("direct") == InternetWay::Direct);
  UR_EXPECT_TRUE(InternetWayOf("") == InternetWay::Unknown);
  UR_EXPECT_TRUE(InternetWayOf("of_a_later_core") == InternetWay::Unknown);
}

UR_TEST(SidecarEnclaveInternet_SaysHowItStandsAndWhyThatIsntTheChoice) {
  UR_EXPECT_TRUE(InternetNoteOf("reading", "", "") == InternetNote::None);
  UR_EXPECT_TRUE(InternetNoteOf("ready", "", "auto") == InternetNote::None);
  UR_EXPECT_TRUE(InternetNoteOf("ready", "changing", "direct") == InternetNote::Changing);
  UR_EXPECT_TRUE(InternetNoteOf("ready", "unread", "") == InternetNote::Unread);
  UR_EXPECT_TRUE(InternetNoteOf("ready", "not_applied", "exit") == InternetNote::NotApplied);
  UR_EXPECT_TRUE(InternetNoteOf("unasked", "", "none") == InternetNote::Unasked);
  UR_EXPECT_TRUE(InternetNoteOf("unavailable", "", "auto") == InternetNote::Unavailable);
  // never a sentence with a hole where the choice should stand
  UR_EXPECT_TRUE(InternetNoteOf("unasked", "", "") == InternetNote::Unavailable);
  UR_EXPECT_TRUE(InternetNoteOf("ready", "changing", "") == InternetNote::None);
}

UR_TEST(SidecarEnclaveInternet_AWayThatIsOffSaysWhy) {
  UR_EXPECT_TRUE(InternetWhyNotOf(true, "") == InternetWhyNot::None);
  UR_EXPECT_TRUE(InternetWhyNotOf(false, "policy") == InternetWhyNot::Policy);
  UR_EXPECT_TRUE(InternetWhyNotOf(false, "after_input") == InternetWhyNot::AfterInput);
  UR_EXPECT_TRUE(InternetWhyNotOf(false, "unasked") == InternetWhyNot::Unasked);
  UR_EXPECT_TRUE(InternetWhyNotOf(false, "of_a_later_core") == InternetWhyNot::Unavailable);
  UR_EXPECT_TRUE(InternetWhyNotOf(false, "") == InternetWhyNot::Unavailable);
  UR_EXPECT_TRUE(InternetWarningOf("took_input") == InternetWarning::TookInput);
  UR_EXPECT_TRUE(InternetWarningOf("provider_sees") == InternetWarning::ProviderSees);
  UR_EXPECT_TRUE(InternetWarningOf("") == InternetWarning::None);
}

UR_TEST(SidecarEnclaveInternet_TheRowShowsWhatTheComputerSaysThatItHas) {
  const std::string row = wiring::FunctionBody(Parts(), "void DeviceNetwork::ShowInternet(");
  UR_EXPECT_TRUE(wiring::Contains(row, "WayText(internet.mode_id, internet.mode_name)"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(row, "chosen_id"));
  UR_EXPECT_TRUE(wiring::Contains(row, "row.SetBusy(checking);"));
  UR_EXPECT_TRUE(wiring::Contains(row, "internet.can_change && !checking"));
  // after what it is, and Delete stays by itself under it
  const std::string card = wiring::FunctionBody(Parts(), "void DeviceNetwork::ShowEnclave(");
  UR_EXPECT_TRUE(wiring::Before(card, "keys.push_back(\"price\")", "keys.push_back(\"internet\")"));
}

UR_TEST(SidecarEnclaveInternet_TheChoiceGoesWithTheVersionOnTheScreen) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "version = enclave_->version"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.chooseEnclaveInternet(id, version, key)"));
  // the question: its yes, and any other way out of it
  const std::string ask = wiring::FunctionBody(page, "void AskInternet(");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(ask, "c.confirmEnclaveInternet(id)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(ask, "c.cancelEnclaveInternet(id)"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(ask, "pprove("));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(page, "gressPlan("));
}
