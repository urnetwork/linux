// What a removed device may still sign in to: that it couldn't be read is said, each act has
// its question, nothing but the person's press takes an entry off, and only the service's own
// answer says that old sign-ins have ended. The pages need GTK and the SDK, so they are read
// as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/settings/ConnectionsScreen.cpp"); }
std::string Parts() { return wiring::ReadCode("sidecar/settings/RemovedAccess.cpp"); }

}  // namespace

UR_TEST(SidecarRemovedAccess_UnreadIsNeverPassedOver) {
  const std::string body = wiring::FunctionBody(Parts(), "RemovedAccessBody RemovedAccessBodyOf(");
  UR_EXPECT_TRUE(wiring::Contains(body, "read->state == urnet::SidecarReadFailed"));
  UR_EXPECT_TRUE(wiring::Contains(body, "read->state == urnet::SidecarReadUnavailable"));
  UR_EXPECT_TRUE(wiring::Before(body, "SidecarReadUnavailable", "RemovedAccessBody::Unread;"));
  const std::string shown = wiring::FunctionBody(Page(), "void ShowAccess(");
  UR_EXPECT_TRUE(wiring::Contains(shown, "set_visible(unread || !entries.empty())"));
  UR_EXPECT_TRUE(wiring::Contains(shown, "RemovedAccessUnread()"));
  const std::string row =
      wiring::FunctionBody(wiring::ReadCode("sidecar/settings/OtherDevicesScreen.cpp"),
                           "void ShowAccess(");
  UR_EXPECT_TRUE(wiring::Contains(row, "body == RemovedAccessBody::Unread || count > 0"));
  UR_EXPECT_TRUE(wiring::Contains(row, "Route{\"connected_services\"}"));
}

UR_TEST(SidecarRemovedAccess_EachActComesAfterItsQuestion) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.replace("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.dismissReplace("));
  const std::string ask = wiring::FunctionBody(page, "void AskReplace(");
  UR_EXPECT_TRUE(wiring::Before(ask, "Confirm(*this, ReplaceQuestion(entry)", "c.replace(key)"));
  // what the person read is what is done: a service that turned out to end no single sign-in
  // is asked anew
  UR_EXPECT_TRUE(wiring::Before(ask, "now->keeps_old != keeps) return;", "c.replace(key)"));
  const std::string shown = wiring::FunctionBody(page, "void ShowRemovedAccess(");
  UR_EXPECT_TRUE(wiring::Before(shown, "Confirm(*this, question", "c.dismissReplace(key)"));
  UR_EXPECT_TRUE(wiring::Contains(shown, "if (IsRemovedConnection(entry) && entry.can_replace)"));
}

// A person's own service may end no sign-in and name no page: the words go by what it ends,
// and only the button to its page goes by the page.
UR_TEST(SidecarRemovedAccess_AServiceThatEndsNothingSaysSoWithoutAPage) {
  const std::string words = wiring::ReadCode("sidecar/settings/RemovedAccess.cpp");
  const std::string replace = wiring::FunctionBody(words, "std::string ReplaceWords(");
  UR_EXPECT_TRUE(wiring::Before(replace, "access.keeps_old", "\"removed_access_page_first\""));
  UR_EXPECT_TRUE(
      wiring::Before(replace, "\"removed_access_page_first\"", "\"plans_replace_body\""));
  UR_EXPECT_FALSE(wiring::Contains(words, "page_url"));
}

UR_TEST(SidecarRemovedAccess_SettingACalendarUpAgainDismissesNothing) {
  const std::string shown = wiring::FunctionBody(Page(), "void ShowRemovedAccess(");
  UR_EXPECT_TRUE(wiring::Contains(shown, "context().open(Route{\"calendars\", key})"));
  const std::string calendars = wiring::ReadCode("sidecar/settings/CalendarsScreen.cpp");
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(calendars, "ismissReplace"));
  // the page opened for it starts it once, and not at each later answer
  UR_EXPECT_TRUE(wiring::Contains(calendars, "!std::exchange(startedAgain_, true)"));
}

UR_TEST(SidecarRemovedAccess_OnlyTheServicesAnswerSaysItEnded) {
  const std::string notice = wiring::FunctionBody(Page(), "std::string Notice(");
  UR_EXPECT_TRUE(wiring::Before(notice, "SidecarConnectionNoticeReplaced)", "removed_access_replaced\""));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(Page(), "\"removed_access_replaced\""));
  UR_EXPECT_TRUE(wiring::Before(notice, "SidecarConnectionNoticeReplacedOldStands)",
                                "removed_access_replaced_old_stands"));
  // a kind this build doesn't know has its name, its devices and no way of its own
  const std::string ways = wiring::FunctionBody(Parts(), "std::vector<std::string> RemovedAccessWays(");
  UR_EXPECT_TRUE(wiring::Contains(ways, "if (IsRemovedConnection(access)) {"));
  UR_EXPECT_TRUE(wiring::Contains(ways, "} else if (IsRemovedCalendar(access)) {"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(ways, "} else {"));
}
