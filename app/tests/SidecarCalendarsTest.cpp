// The Calendars page (sidecar/settings/CalendarsScreen.cpp) needs GTK and the sdk, so this
// reads its source: where a calendar's password goes, and that an event leads nowhere.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {
namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/settings/CalendarsScreen.cpp"); }
}  // namespace

// The password, or the secret address, leaves the field for the controller alone, and the copy
// on the way there is overwritten.
UR_TEST(CalendarsGiveTheSecretToTheControllerAlone) {
  const std::string page = Page();
  UR_EXPECT_EQ(1u, wiring::CountOf(page, "gtk_editable_get_text("));
  const std::string sends = wiring::FunctionBody(page, "void SendSecret()");
  UR_EXPECT_TRUE(wiring::Contains(sends, "gtk_editable_get_text("));
  UR_EXPECT_TRUE(wiring::Contains(sends, "explicit_bzero("));
  UR_EXPECT_TRUE(wiring::Contains(sends, "c.setSecret("));
  UR_EXPECT_TRUE(wiring::Contains(page, "secret_ = account::MakeSecretEntry("));
  // let go of with the page, and where the controller let go of it
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "~CalendarsScreen()"),
                                  "gtk_editable_set_text("));
}

// Anybody who sends an invitation writes its words: no link of theirs opens anything, and no
// markup of theirs is read.
UR_TEST(CalendarsShowAnEventAsText) {
  const std::string page = Page();
  for (const char* leads : {"OpenUri", "set_markup", "set_use_markup", "LinkButton"}) {
    UR_EXPECT_FALSE(wiring::Contains(page, leads));
  }
  const std::string event = wiring::FunctionBody(page, "void ShowEvent(");
  for (const char* words : {"Label(event.place)", "Label(event.organizer)", "Label(event.notes)"}) {
    UR_EXPECT_TRUE(wiring::Contains(event, words));
  }
}

// Taking one away is asked first, and says what stays.
UR_TEST(CalendarsAskBeforeOneIsRemoved) {
  const std::string page = Page();
  const size_t asks = page.find("void AskToRemove(");
  UR_EXPECT_TRUE(asks != std::string::npos);
  UR_EXPECT_EQ(1u, wiring::CountOf(page, "c.remove("));
  UR_EXPECT_TRUE(page.find("Confirm(*this,", asks) < page.find("c.remove(", asks));
}

// Settings shows the row once there is a page for it.
UR_TEST(CalendarsHaveTheirPage) {
  UR_EXPECT_TRUE(wiring::Contains(Page(), "areas.AddScreen(\"calendars\""));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/settings/SettingsArea.cpp"),
                                  "settings::AddCalendars(areas);"));
}
