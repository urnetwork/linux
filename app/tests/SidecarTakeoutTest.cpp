// The readable copy of everything (ST21): only the person's press picks a folder and begins,
// the page says that the copy isn't sealed before the button, and saved logins are off each time
// it opens. The page needs GTK and the SDK, so it is read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/storage/TakeoutRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::storage;

std::string Page() { return wiring::ReadCode("sidecar/storage/TakeoutScreen.cpp"); }

}  // namespace

UR_TEST(SidecarTakeout_EachStateHasItsFace) {
  for (const char* state : {"idle", "counting", "ready"})
    UR_EXPECT_TRUE(TakeoutFaceOf(state) == TakeoutFace::Ask);
  for (const char* state : {"running", "waiting"})
    UR_EXPECT_TRUE(TakeoutFaceOf(state) == TakeoutFace::Running);
  UR_EXPECT_TRUE(TakeoutFaceOf("stopped") == TakeoutFace::Stopped);
  UR_EXPECT_TRUE(TakeoutFaceOf("done") == TakeoutFace::Done);
  // one of a later core's offers nothing
  for (const char* state : {"", "of_a_later_core"})
    UR_EXPECT_TRUE(TakeoutFaceOf(state) == TakeoutFace::Unknown);
}

UR_TEST(SidecarTakeout_BeginsForTheFolderThatWasPicked) {
  TakeoutPicked now;
  // the snapshot is of another folder, or still looks at this one
  now.canBegin = true;
  UR_EXPECT_TRUE(TakeoutStartOf(now) == TakeoutStart::Wait);
  now.isPlace = now.isReading = true;
  UR_EXPECT_TRUE(TakeoutStartOf(now) == TakeoutStart::Wait);
  now.isReading = false;
  UR_EXPECT_TRUE(TakeoutStartOf(now) == TakeoutStart::Begin);
  // no room there: the page says so, and nothing begins later
  now.canBegin = false;
  UR_EXPECT_TRUE(TakeoutStartOf(now) == TakeoutStart::Stop);
  now.canBegin = now.hasError = true;
  UR_EXPECT_TRUE(TakeoutStartOf(now) == TakeoutStart::Stop);
}

UR_TEST(SidecarTakeout_OnlyThePressBegins) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.begin("));
  // the second is for whoever sees, over the typed word, that it is the wrong folder
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(page, "c.choosePlace("));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(page, "c.goOn("));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void BeginWithPicked("),
                                "if (!picked_) return;", "c.begin(word)"));
  // it is picked in the button's own press, and given up as the page leaves the screen. A
  // computer that asks for a word asks once the folder is there: the next press is for that one
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(page, "picked_ = Picked{"));
  UR_EXPECT_TRUE(wiring::Contains(page, "return !now_.asks_word.empty() && !now_.place.empty() && now_.can_begin;"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void DrawFoot("), "\"takeout_begin\"",
                                "picked_ = Picked{"));
  UR_EXPECT_TRUE(wiring::Contains(page, "signal_unmap().connect([this] { picked_.reset(); });"));
  // no route names a folder or begins
  UR_EXPECT_TRUE(!wiring::Contains(page, "route().argument"));
  UR_EXPECT_TRUE(!wiring::Contains(page, "context.route"));
}

// A folder without a path here is said until the person's next act, whatever that is: it
// never stands before what the core says of that act.
UR_TEST(SidecarTakeout_TheFoldersErrorEndsWithTheNextAct) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void Press("), "noPath_ = false;",
                                "Act(std::move(act));"));
  const std::string foot = wiring::FunctionBody(page, "void DrawFoot(");
  UR_EXPECT_FALSE(wiring::Contains(foot, " Act("));
  UR_EXPECT_TRUE(wiring::Before(foot, "noPath_ = noPath_ && picks;", "ErrorText(noPath_"));
}

// Where the app says that a plan isn't paid, the way to one's own things stands beside it.
UR_TEST(SidecarTakeout_AnUnpaidPlanLeadsToIt) {
  const std::string move = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(move, "open(Route{kTakeout})"));
  UR_EXPECT_TRUE(wiring::Before(move, "takeOut_->set_visible(move &&",
                                "SidecarStorageMoveWaitsForPayment);"));
}

UR_TEST(SidecarTakeout_LoginsAreOffEachTimeThePageOpens) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Before(page, "c.setLogins(false);", "c.measure();"));
  // the switch shows the snapshot, and its warning stands there whether or not it is on
  UR_EXPECT_TRUE(wiring::Contains(page, "row.SetSwitch(now_.logins,"));
  UR_EXPECT_TRUE(wiring::Contains(page, "row.SetNote(T_(\"takeout_logins_warning\","));
  UR_EXPECT_TRUE(wiring::Contains(page, "logins_.Show(now_.can_logins ?"));
}

UR_TEST(SidecarTakeout_SaysWhatItIsBeforeTheButton) {
  const std::string page = Page();
  const std::string made = page.substr(0, page.find("void Draw(const Snapshot*"));
  UR_EXPECT_TRUE(wiring::Before(made, "\"takeout_about\"", "ask_.AddCard(parts_);"));
  UR_EXPECT_TRUE(wiring::Before(made, "ask_.AddCard(parts_);", "\"takeout_left_title\""));
  UR_EXPECT_TRUE(wiring::Before(made, "\"takeout_left_title\"", "ask_.AddCard(logins_);"));
  // what a copy made now goes without, where it can't be missed
  UR_EXPECT_TRUE(wiring::Before(made, "ask_.AddCard(parts_);", "\"takeout_missing_now\""));
  UR_EXPECT_TRUE(wiring::Before(made, "ask_.AddCard(missingNow_);", "\"takeout_left_title\""));
  UR_EXPECT_TRUE(wiring::Before(made, "ask_.AddCard(logins_);", "\"takeout_plain\""));
  // in the tone of a warning, and folded by nothing
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "\"takeout_plain\""));
  UR_EXPECT_TRUE(wiring::Contains(made, "MakeAttention("));
}

// A copy that goes without something of the person's is called ready nowhere: somebody may
// delete the account after it.
UR_TEST(SidecarTakeout_ACopyThatIsNotWholeIsNotCalledReady) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "missesNow_->set_visible(now_.missing_count > 0);"));
  const std::string done = wiring::FunctionBody(page, "void DrawDone(");
  UR_EXPECT_TRUE(wiring::Contains(done, "const bool misses = now_.missing_count > 0;"));
  UR_EXPECT_TRUE(wiring::Contains(done, "missesDone_->set_visible(misses);"));
  UR_EXPECT_TRUE(wiring::Contains(done, "doneTitle_->set_visible(!misses);"));
  // those beyond the list are said too
  UR_EXPECT_TRUE(wiring::Contains(done, "\"takeout_missing_more\""));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(page, "T_(\"takeout_done\""));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "std::string TakeoutLine("),
                                "if (now->missing_count > 0) return UnreadText(",
                                "\"takeout_done\""));
}

// The deletion of the account takes the personal network. Signed in to a Team, a copy made
// here would be the Team's, so no button leads to it.
UR_TEST(SidecarTakeout_ATeamsCopyIsNotOfferedForThePersonsOwn) {
  const std::string account = wiring::ReadCode("AccountPage.cpp");
  UR_EXPECT_TRUE(
      wiring::Contains(account, "takeOut_->set_visible(takesOut && !snapshot.other_network);"));
  UR_EXPECT_TRUE(
      wiring::Contains(account, "takeOutThere_->set_visible(takesOut && snapshot.other_network);"));
  UR_EXPECT_TRUE(wiring::Contains(account, "failed.other_network = true;"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(account, "takeOut_->set_visible(takesOut"));
}

// What it is called there tells what somebody keeps.
UR_TEST(SidecarTakeout_NoFolderGoesIntoALog) {
  const std::string page = Page();
  for (const char* tells : {"g_message(", "g_warning(", "g_info(", "g_debug(", "set_markup("})
    UR_EXPECT_TRUE(!wiring::Contains(page, tells));
}

UR_TEST(SidecarTakeout_TheWaysToIt) {
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(storage, "keys.push_back(\"takeout\");"));
  // its row only shows how it stands
  for (const char* acts : {"c.begin(", ".goOn(", ".measure(", ".choosePlace("})
    UR_EXPECT_TRUE(!wiring::Contains(storage, acts));
  const std::string account = wiring::ReadCode("AccountPage.cpp");
  UR_EXPECT_TRUE(wiring::Contains(account, "\"takeout_before_delete\""));
  UR_EXPECT_TRUE(wiring::Contains(account, "\"delete_account_take_out_first\""));
  const std::string team = wiring::ReadCode("sidecar/account/TeamDelete.cpp");
  // it leads away from the deletion, which is given up
  UR_EXPECT_TRUE(wiring::Before(team, "\"takeout_before_delete\"", "acts_.takeOut();"));
}
