// Which files a Go app is built from (sidecar/bot/goapps/GoSource.hpp), and the ways to its
// log and to a line of its source (sidecar/bot/BotLink.hpp).
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/goapps/GoSource.hpp"

using namespace urnw::sidecar;
using namespace urnw::sidecar::bot;

UR_TEST(OnlyAFileOfGoLeadsToABuild) {
  for (const char* path : {"home/api/main.go", "home/api/go.mod", "go.mod", "x.go"})
    UR_EXPECT_TRUE(IsGoSource(path));
  for (const char* path : {"home/api/notes.md", "home/api/go.sum", "home/logo.png", "home/ergo.mod",
                           "home/main.go/notes", ".go", ""})
    UR_EXPECT_FALSE(IsGoSource(path));
}

UR_TEST(ALogsRouteKeepsWhoseItIs) {
  // a device's name is from outside, and may hold anything
  const GoAppLogOf log = GoAppLogOfRoute(GoAppLogRoute({"repo:notes", "d-1", "nas\nin/the hall"}));
  UR_EXPECT_TRUE(log.key == "repo:notes");
  UR_EXPECT_TRUE(log.device == "d-1");
  UR_EXPECT_TRUE(log.device_name == "nas\nin/the hall");

  const GoAppLogOf own = GoAppLogOfRoute(GoAppLogRoute({"repo:notes", {}, {}}));
  UR_EXPECT_TRUE(own.key == "repo:notes");
  UR_EXPECT_TRUE(own.device == "");
  UR_EXPECT_TRUE(own.device_name == "");
  UR_EXPECT_TRUE(GoAppLogOfRoute({"go_app_log", "repo:notes"}).key == "repo:notes");
}

UR_TEST(ALineOfAFileStandsBeforeItsPath) {
  UR_EXPECT_TRUE(FileLineRoute("home/notes-api/main.go", 14).argument ==
                 "14/home/notes-api/main.go");
}
