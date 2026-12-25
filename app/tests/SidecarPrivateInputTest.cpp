// Which request for private input the window shows, and when what was typed for one goes
// (sidecar/settings/PrivateInputRules.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/settings/PrivateInputRules.hpp"

using urnw::sidecar::settings::IsLongCall;
using urnw::sidecar::settings::PrivateShown;
using urnw::sidecar::settings::PrivateShownOf;
using urnw::sidecar::settings::PrivateUse;
using urnw::sidecar::settings::Switched;
namespace wiring = urnw::testing::wiring;

namespace {

struct Asked {
  int64_t version = 1;
  std::string request_id = "one";
  int64_t request_version = 1;
  std::string answer = "here";
  std::string ended_reason;
};

}  // namespace

// Another one that waits behind it raises the snapshot's version alone, and the fields stay.
UR_TEST(SidecarPrivateInputKeepsItsRequest) {
  Asked asked;
  const PrivateShown first = PrivateShownOf(&asked, false);
  UR_EXPECT_TRUE(first.kind == PrivateShown::Kind::Request);
  asked.version = 2;
  UR_EXPECT_TRUE(PrivateShownOf(&asked, false) == first);
  asked.request_version = 2;
  UR_EXPECT_TRUE(PrivateShownOf(&asked, false) != first);
  asked = {};
  asked.request_id = "two";
  UR_EXPECT_TRUE(PrivateShownOf(&asked, false) != first);
}

UR_TEST(SidecarPrivateInputGoesWithTheLock) {
  Asked asked;
  UR_EXPECT_TRUE(PrivateShownOf(&asked, true) == PrivateShown{});
  UR_EXPECT_TRUE(PrivateShownOf(static_cast<const Asked*>(nullptr), false) == PrivateShown{});
}

UR_TEST(SidecarPrivateInputSaysWhyItEnded) {
  Asked asked;
  asked.answer.clear();
  UR_EXPECT_TRUE(PrivateShownOf(&asked, false).kind == PrivateShown::Kind::Nothing);
  asked.ended_reason = "expired";
  const PrivateShown ended = PrivateShownOf(&asked, false);
  UR_EXPECT_TRUE(ended.kind == PrivateShown::Kind::Ended && ended.why == "expired");
  // the next request comes before the end of the last
  asked.answer = "unavailable";
  UR_EXPECT_TRUE(PrivateShownOf(&asked, false).kind == PrivateShown::Kind::Request);
}

UR_TEST(SidecarPrivateInputUses) {
  UR_EXPECT_TRUE(Switched(PrivateUse::Run, true) == PrivateUse::Run);
  UR_EXPECT_TRUE(Switched(PrivateUse::Save, false) == PrivateUse::Once);
  UR_EXPECT_TRUE(!IsLongCall(600) && IsLongCall(601));
}

// What is typed never becomes a text of ours, which would stay in memory and could be shown.
UR_TEST(SidecarPrivateInputNeverHoldsItsText) {
  const std::string source = wiring::ReadCode("sidecar/settings/PrivateInput.cpp");
  UR_EXPECT_TRUE(!source.empty());
  UR_EXPECT_TRUE(source.find("->get_text()") == std::string::npos);
  UR_EXPECT_TRUE(source.find("CopyText") == std::string::npos);
  UR_EXPECT_TRUE(source.find("set_show_peek_icon(false)") != std::string::npos);
}
