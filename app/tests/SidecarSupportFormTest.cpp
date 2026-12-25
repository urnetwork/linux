// Support while this computer's Sidecar can't start (S20): one field at the foot, the one
// that can send, and what is written there moves with the person.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/support/SupportFormRules.hpp"
#include "sidecar/support/SupportText.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::support;

constexpr const char* kScreen = "sidecar/support/SupportScreen.cpp";

}  // namespace

UR_TEST(SidecarSupportForm_OneFieldTheOneThatCanSend) {
  UR_EXPECT_TRUE(FieldFor(true, "", false) == Field::Conversation);
  UR_EXPECT_TRUE(FieldFor(false, "", false) == Field::None);
  // why there is no Sidecar is known: the conversation would send nothing
  UR_EXPECT_TRUE(FieldFor(true, "no_store", true) == Field::Form);
  UR_EXPECT_TRUE(FieldFor(true, "no_store", false) == Field::None);
}

UR_TEST(SidecarSupportForm_SaysWhatBecameOfThePress) {
  UR_EXPECT_TRUE(WhatFormSays("writing", "", false) == FormSays::Nothing);
  UR_EXPECT_TRUE(WhatFormSays("writing", "", true) == FormSays::Offline);
  UR_EXPECT_TRUE(WhatFormSays("writing", "failed", false) == FormSays::Failed);
  UR_EXPECT_TRUE(WhatFormSays("writing", "of_a_later_core", false) == FormSays::Failed);
  UR_EXPECT_TRUE(WhatFormSays("sent", "", false) == FormSays::Sent);
  // a lost answer stays said, also without a network
  UR_EXPECT_TRUE(WhatFormSays("writing", "unknown", true) == FormSays::Unknown);
}

UR_TEST(SidecarSupportForm_TheTextMovesBothWaysOnTheWorker) {
  const std::string screen = wiring::ReadCode(kScreen);
  UR_EXPECT_TRUE(wiring::Contains(screen, "if (!kept->empty()) controller.restore(*kept);"));
  UR_EXPECT_TRUE(wiring::Contains(screen, "if (!kept->empty()) c.restore(*kept);"));
  // each of the two is kept: the conversation's while it is written, the form's with each key
  // and with what became of it
  UR_EXPECT_EQ(size_t{3}, wiring::CountOf(screen, "*kept = c.save();"));
}

UR_TEST(SidecarSupportForm_ATextLeftForItKeepsWhatWasBegun) {
  UR_EXPECT_TRUE(WithLeftText("", "It stopped.") == "It stopped.");
  UR_EXPECT_TRUE(WithLeftText("Hello", "") == "Hello");
  UR_EXPECT_TRUE(WithLeftText("Hello", "It stopped.") == "Hello\n\nIt stopped.");
  // the same way taken twice says it once
  UR_EXPECT_TRUE(WithLeftText("Hello\n\nIt stopped.", "It stopped.") == "Hello\n\nIt stopped.");
}
