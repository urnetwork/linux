// A document as a page, a grid, a picture or a PDF (T44): what is refused puts the row's own
// text back, a copy goes to another app once and only as the sdk made it, and what can be
// changed is the sdk's word. The parts need GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Read(const std::string& name) {
  return wiring::ReadCode("sidecar/bot/files/" + name + ".cpp");
}

}  // namespace

// After a refusal the sdk counts the row's revision up, and only that puts its text in again:
// a row that was only drawn anew never loses what is being typed.
UR_TEST(bot_document_row_follows_its_revision) {
  const std::string show =
      wiring::FunctionBody(Read("PageRow"), "void PageRow::Show(const urnet::FilePageRow&");
  UR_EXPECT_TRUE(wiring::Contains(show, "row_.revision == row.revision"));
  UR_EXPECT_TRUE(wiring::Before(show, "if (same) {", "DrawText(canEdit)"));
}

UR_TEST(bot_document_says_each_refusal) {
  const std::string refuse = wiring::FunctionBody(Read("DocumentView"), "void DocumentView::Refuse(");
  UR_EXPECT_TRUE(wiring::Contains(refuse, "FileRefusedWords(refusedId_)"));
  UR_EXPECT_TRUE(wiring::Contains(refuse, "Announce(*refused_, words);"));
}

// The copy alone, in the app's own folder that no other user reads, and each path once.
UR_TEST(bot_document_hands_over_the_copy_alone) {
  const std::string view = Read("DocumentView");
  const std::string show = wiring::FunctionBody(view, "void DocumentView::Show(");
  UR_EXPECT_TRUE(wiring::Contains(show, "document.elsewhere_path != handed_"));
  UR_EXPECT_TRUE(wiring::Contains(show, "HandOver(document.elsewhere_path);"));
  UR_EXPECT_TRUE(wiring::CountOf(view, "HandOver(") == 2);
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(view, "void DocumentView::HandOver("), "handed_ = path;"));
  // the launcher starts the other app, whose traffic then stays in the tunnel
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(view, "bool OpenElsewhere("),
                                  "ext_launch::OpenUri(uri)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(view, "std::string ElsewhereFolder("),
                                  "0700"));
  // no other part starts a program with a file
  for (const char* file : {"PagePart", "GridPart", "PicturePart", "PdfPart", "DocumentParts"}) {
    const std::string part = Read(file);
    for (const char* way : {"FileLauncher", "UriLauncher", "OpenUri(", "RunCommand("})
      UR_EXPECT_TRUE_MSG(std::string(file) + " " + way, !wiring::Contains(part, way));
  }
}
