// Find a login (sidecar/burner/QuickLogin.hpp) and its shortcut: where the desktop's portal
// answers, how Up and Down go through the list, what Enter copies, and by the sources what
// may never change: nothing is typed into a window, no secret stays on the clipboard, and
// the desktop is asked for a shortcut only where the person turned it on.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/burner/QuickLoginRules.hpp"

using namespace urnw::sidecar::burner::quick;
namespace wiring = urnw::testing::wiring;

UR_TEST(QuickLoginPortalAnswersAtThePathOfItsCaller) {
  UR_EXPECT_EQ(std::string("/org/freedesktop/portal/desktop/request/1_42/t"),
               RequestPath(":1.42", "t"));
  UR_EXPECT_EQ(std::string("/org/freedesktop/portal/desktop/request/1_0_7/t"),
               RequestPath(":1.0.7", "t"));
}

UR_TEST(QuickLoginUpAndDownGoRound) {
  UR_EXPECT_TRUE(Step(0, 1, 3) == 1 && Step(2, 1, 3) == 0);
  UR_EXPECT_TRUE(Step(0, -1, 3) == 2 && Step(2, -1, 3) == 1);
  // none, and a choice past a list that became shorter
  UR_EXPECT_TRUE(Step(0, 1, 0) == 0 && Step(0, -1, 0) == 0);
  UR_EXPECT_TRUE(Step(7, 1, 3) == 0 && Step(7, -1, 3) == 2);
}

UR_TEST(QuickLoginEnterCopiesTheMostUsefulThingOfALogin) {
  UR_EXPECT_TRUE(EnterCopies(true, true) == Copies::Password);
  UR_EXPECT_TRUE(EnterCopies(false, true) == Copies::Code);
  UR_EXPECT_TRUE(EnterCopies(false, false) == Copies::UserName);
}

UR_TEST(QuickLoginKeepsNoSecretAndTypesNone) {
  const std::string window = wiring::ReadCode("sidecar/burner/QuickLogin.cpp");
  const std::string shortcut = wiring::ReadCode("sidecar/burner/QuickShortcut.cpp");
  UR_EXPECT_TRUE(!window.empty() && !shortcut.empty());
  UR_EXPECT_TRUE(window.find("x-kde-passwordManagerHint") != std::string::npos);
  UR_EXPECT_TRUE(window.find("signal_shutdown") != std::string::npos);
  UR_EXPECT_TRUE(window.find("SidecarQuickType") == std::string::npos);
  for (const std::string& source : {window, shortcut}) {
    UR_EXPECT_TRUE(source.find("g_message") == std::string::npos &&
                   source.find("g_warning") == std::string::npos &&
                   source.find("std::cerr") == std::string::npos);
  }
  // the person's own switch, off where it was never pressed
  UR_EXPECT_TRUE(shortcut.find("prefs::Get(kPref, false)") != std::string::npos);
}
