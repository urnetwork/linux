// What the app hands to another program is a file that only this user can read, under the name
// it was given, and the next one takes its place (sidecar/HandedFile.hpp).
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>

#include "TestHarness.hpp"
#include "sidecar/HandedFile.hpp"

using urnw::sidecar::HandedFile;

namespace {

std::string ContentOf(const std::string& path) {
  gchar* text = nullptr;
  if (!g_file_get_contents(path.c_str(), &text, nullptr, nullptr)) return "none";
  const std::string content = text;
  g_free(text);
  return content;
}

int ModeOf(const std::string& path) {
  struct stat found{};
  return stat(path.c_str(), &found) == 0 ? static_cast<int>(found.st_mode & 0777) : -1;
}

}  // namespace

UR_TEST(SidecarHandedFile_OnlyThisUserReadsItAndTheNextTakesItsPlace) {
  const std::string first = HandedFile("test-handed", "Dentist.ics", "BEGIN:VCALENDAR");
  UR_EXPECT_EQ(ContentOf(first), std::string("BEGIN:VCALENDAR"));
  UR_EXPECT_EQ(ModeOf(first), 0600);
  UR_EXPECT_EQ(first.substr(first.rfind('/')), std::string("/Dentist.ics"));

  // a name can't lead out of the folder
  const std::string second = HandedFile("test-handed", "../../outside.ics", "two");
  UR_EXPECT_EQ(second.substr(0, second.rfind('/')), first.substr(0, first.rfind('/')));
  UR_EXPECT_EQ(ContentOf(second), std::string("two"));
  UR_EXPECT_EQ(ContentOf(first), std::string("none"));

  g_unlink(second.c_str());
  g_rmdir(second.substr(0, second.rfind('/')).c_str());
}
