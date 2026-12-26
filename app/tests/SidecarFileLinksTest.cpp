// Sharing a file by link: only the person's press makes one, and the link itself is never drawn,
// written down or handed on. It goes to the clipboard as a secret, at the person's press.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Links() { return wiring::ReadCode("sidecar/account/FileLinks.cpp"); }

}  // namespace

UR_TEST(SidecarFileLinks_OnlyAPressMakesOne) {
  const std::string code = Links();
  UR_EXPECT_TRUE(wiring::CountOf(code, "c.makeLink(") == 1);
  const size_t button = code.find("T_(\"filelink_make_button\", \"Make link\"), [this] {");
  UR_EXPECT_TRUE(button != std::string::npos && button < code.find("c.makeLink("));
  // and no other file of the app asks for one
  for (const char* other : {"MainWindow.cpp", "main.cpp", "sidecar/account/BridgeScreen.cpp"})
    UR_EXPECT_TRUE(!wiring::Contains(wiring::ReadCode(other), "makeLink("));
}

UR_TEST(SidecarFileLinks_TheLinkIsNeverShown) {
  const std::string code = Links();
  UR_EXPECT_TRUE(wiring::CountOf(code, "getMadeLink(") == 1);
  UR_EXPECT_TRUE(wiring::Contains(code, "CopyText(make_->sheet(), text, true)"));
  for (const char* tells : {"g_message(", "g_warning(", "g_info(", "g_debug("})
    UR_EXPECT_TRUE(!wiring::Contains(code, tells));
}

UR_TEST(SidecarFileLinks_ThePastedLinkIsForgotten) {
  const std::string code = Links();
  // dots, in the buffer that overwrites what it drops
  UR_EXPECT_TRUE(wiring::Contains(code, "field_ = MakeSecretEntry(name);"));
  UR_EXPECT_TRUE(wiring::Contains(code, "~OpenSheet() { Forget(); }"));
  // as the person closes it
  UR_EXPECT_TRUE(wiring::Contains(code, "[this] {\n          Forget();\n"));
}

UR_TEST(SidecarFileLinks_EndingOneIsAskedFirst) {
  const std::string code = Links();
  const size_t asks = code.find("T_(\"filelink_end_title\", \"End this link?\")");
  const size_t ends = code.find("c.endLink(id)");
  UR_EXPECT_TRUE(asks != std::string::npos && ends != std::string::npos && asks < ends);
  UR_EXPECT_TRUE(wiring::CountOf(code, "endLink(") == 1);
}

// What was read says nothing of itself, so nothing stands between the title and the links.
UR_TEST(SidecarFileLinks_AReadThatWentWellTakesNoRoom) {
  const std::string show = urnw::testing::wiring::FunctionBody(
      urnw::testing::wiring::ReadCode("sidecar/account/FileLinks.cpp"), "void FileLinks::Show(");
  UR_EXPECT_TRUE(urnw::testing::wiring::Contains(
      show, "read_.set_visible(view.body == ReadBody::Message ||"));
}
