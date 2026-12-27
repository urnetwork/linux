// The rented computer that receives a network's mail (B1, B10, B11, T67): every member is told at
// once, the warning of who could read the mail there is never folded away, and nothing calls it
// checked or secure. Its pages need GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/burner/BurnerRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::burner;

constexpr const char* kNotice = "sidecar/burner/IndexerNotice.cpp";
constexpr const char* kHome = "sidecar/burner/HomeScreen.cpp";
constexpr const char* kPage = "sidecar/burner/IndexerScreen.cpp";
constexpr const char* kStart = "sidecar/bot/compute/LaunchBody.cpp";

}  // namespace

UR_TEST(SidecarMailIndexer_SaysWhenItReceives) {
  UR_EXPECT_TRUE(ReceivesOf(true, 0, 1000) == Receives::Now);
  UR_EXPECT_TRUE(ReceivesOf(true, 2000, 1000) == Receives::Now);
  UR_EXPECT_TRUE(ReceivesOf(false, 2000, 1000) == Receives::Later);
  // its time came, and no word that it does: neither is said
  UR_EXPECT_TRUE(ReceivesOf(false, 1000, 1000) == Receives::Unsaid);
  UR_EXPECT_TRUE(ReceivesOf(false, 0, 1000) == Receives::Unsaid);
}

UR_TEST(SidecarMailIndexer_TheWarningStandsRightUnderTheTitle) {
  const std::string notice = wiring::ReadCode(kNotice);
  const std::string show = wiring::FunctionBody(notice, "void IndexerNotice::Show(");
  UR_EXPECT_TRUE(wiring::Before(show, "MakeReadersWarning(notice->readers)", "say(SetUpText("));
  // whole, in the page's own size, with its sign
  const std::string warning = wiring::FunctionBody(notice, "Gtk::Widget* MakeReadersWarning(");
  UR_EXPECT_TRUE(wiring::Contains(warning, "MakeParagraph(text)"));
  UR_EXPECT_TRUE(wiring::Contains(warning, "SetTone(*words, Tone::Caution)"));
  UR_EXPECT_TRUE(wiring::Contains(warning, "dialog-warning-symbolic"));
  // nor is it lost for somebody that this version has no name for
  UR_EXPECT_TRUE(wiring::Contains(notice, "\"compute_holder_indexer\""));
  for (const char* folds : {"FoldSection", "Expander", "SetNoteLines(", "set_ellipsize("})
    UR_EXPECT_FALSE(wiring::Contains(notice, folds));
}

UR_TEST(SidecarMailIndexer_NothingCallsItChecked) {
  const std::string notice = wiring::ReadCode(kNotice);
  for (const char* claims : {"verified", "secure", "genuine", "shield", "security-high",
                             "emblem-ok", "object-select", "channel-secure"})
    UR_EXPECT_FALSE(wiring::Contains(notice, claims));
}

UR_TEST(SidecarMailIndexer_GotItIsForTheNoticeThatWasRead) {
  const std::string home = wiring::ReadCode(kHome);
  UR_EXPECT_TRUE(wiring::Contains(home, "home.dismissIndexerNotice(key)"));
  UR_EXPECT_TRUE(wiring::Contains(home, "notice_->Show(held_.indexer_notice);"));
  // why the mail is off goes first
  UR_EXPECT_TRUE(wiring::Before(home, "page_->AddCard(*off_);", "page_->AddCard(*notice_);"));
  UR_EXPECT_TRUE(wiring::Before(home, "page_->AddCard(*notice_);", "page_->AddBlock(*mail_);"));
  const std::string notice = wiring::ReadCode(kNotice);
  UR_EXPECT_TRUE(wiring::Contains(notice, "key = notice->key"));
  // the indexer's own page always has it, first, and nothing there takes it away
  const std::string page = wiring::ReadCode(kPage);
  UR_EXPECT_TRUE(wiring::Contains(page, "Gtk::make_managed<IndexerNotice>();"));
  UR_EXPECT_TRUE(
      wiring::Before(page, "standing_->AddCard(*notice_);", "standing_->AddGroup();"));
}

UR_TEST(SidecarMailIndexer_EveryMemberHasTheirOwnSwitch) {
  const std::string page = wiring::ReadCode(kPage);
  const std::string saved = wiring::FunctionBody(page, "void DrawSaved(");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "indexer.reviewMailbox(on)"));
  // it hangs on no computer in the list and on no right to change one
  UR_EXPECT_FALSE(wiring::Contains(saved, "machines"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(saved, "held_.can_change)"));
  // but what was let in is taken back also while nobody can say who reads it there
  UR_EXPECT_TRUE(
      wiring::Contains(saved, "can = held_.can_share_mail || (shared && held_.can_change);"));
  // the press alone never shows it as given or taken back
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void SetSavedSwitch("),
                                "SetSavedSwitch(row, shared);", "indexer.reviewMailbox(on)"));
  // both ways are asked first, and the warning is in the question that lets it in
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "indexer.confirm(number)"));
  // by the question's own word, also where the notice couldn't be read
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "class ReviewSheet"),
                                  "MakeReadersWarning(review.readers)"));
  UR_EXPECT_FALSE(wiring::Contains(page, "notice->readers"));
}

UR_TEST(SidecarMailIndexer_TheStartWarnsAndSaysWhatIsMissing) {
  const std::string start =
      wiring::FunctionBody(wiring::ReadCode(kStart), "void LaunchBody::DrawTerms(");
  // only where the sdk says that somebody could read the mail
  UR_EXPECT_TRUE(wiring::Before(start, "MakeReadersWarning(terms.mail_readers)",
                                "\"burner_indexer_receives_now\""));
  const std::string sheet = wiring::ReadCode("sidecar/bot/compute/PlanSheet.cpp");
  // the button waits until the end of the terms was on screen, and the warning is there
  UR_EXPECT_TRUE(wiring::Before(start, "warns_ = warning != nullptr;", "terms_.AddBlock(*warning);"));
  UR_EXPECT_TRUE(wiring::Contains(
      sheet, "SetAccept(*next_, snapshot.launch ? launch_.toRead() : std::string(), ready);"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "if (isRead()) proceed();"));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "next_->set_sensitive("));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "\"compute_launch_device_limit\""));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "urnet::SidecarComputeErrorCreditFirst"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/bot/compute/PlanWords.cpp"),
                                  "\"compute_launch_credit_first\""));
}

// An Owner or Admin is always told why the notice came back, also where the device that started
// the computer anew has no name.
UR_TEST(SidecarMailIndexer_ADeviceWithoutANameIsToldOfToo) {
  const std::string shows =
      wiring::FunctionBody(wiring::ReadCode(kNotice), "void IndexerNotice::Show(");
  UR_EXPECT_TRUE(wiring::Contains(shows, "if (notice->restarted) {"));
  UR_EXPECT_TRUE(wiring::Before(shows, "notice->started_by_device.empty()",
                                "\"burner_indexer_restarted_unnamed\""));
  UR_EXPECT_TRUE(wiring::Before(shows, "\"burner_indexer_restarted\"",
                                "\"burner_indexer_restarted_unknown\""));
}

// A network with its own storage: what it needs is said to everybody, an Admin is sent to an
// Owner and to nobody else, and a page with no way to choose has no empty card.
UR_TEST(SidecarMailIndexer_ANetworkWithItsOwnStorageIsToldWhatItNeeds) {
  const std::string setup =
      wiring::FunctionBody(wiring::ReadCode("sidecar/burner/IndexerScreen.cpp"), "void DrawSetup(");
  UR_EXPECT_TRUE(wiring::Contains(setup, "ownStorage = !held_.computer_ask.empty();"));
  UR_EXPECT_TRUE(wiring::Contains(setup, "ownStorage_->set_visible(ownStorage);"));
  UR_EXPECT_TRUE(wiring::Contains(
      setup, "askOwner_->set_visible(held_.computer_ask == urnet::SidecarBurnerAskOwner);"));
  UR_EXPECT_TRUE(wiring::Contains(
      setup, "ask_->set_visible(!ownStorage && held_.ask == urnet::SidecarBurnerAskAdmin);"));
}
