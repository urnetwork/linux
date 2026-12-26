// What earlier sign-ins left on this computer (owner decision 1471): when the sign-in page
// offers to erase it, and that nothing but the person's yes erases.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <cstdint>
#include <string>
#include <vector>

#include "sidecar/account/LeftDataFlow.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::account::LeftDataFlow;
using Phase = LeftDataFlow::Phase;

struct Page {
  std::vector<uint64_t> looks;
  std::vector<uint64_t> erases;
  int erased = 0;
  LeftDataFlow flow{{[this](uint64_t call) { looks.push_back(call); },
                     [this](uint64_t call) { erases.push_back(call); }, [] {},
                     [this] { ++erased; }}};

  // as after a sign-out: the page comes, and something is left
  void Offered() {
    flow.SetSignedOut(true);
    flow.Look();
    flow.OnLeft(looks.back(), true, {1000, 2000});
  }
};

}  // namespace

UR_TEST(SidecarLeftData_NothingLeftShowsNothing) {
  Page page;
  page.flow.Look();
  UR_EXPECT_TRUE(page.looks.empty());  // somebody is signed in
  page.flow.SetSignedOut(true);
  page.flow.Look();
  page.flow.OnLeft(page.looks.back(), false, {});
  UR_EXPECT_TRUE(page.flow.phase() == Phase::None);
  page.flow.Ask();
  page.flow.Erase();
  UR_EXPECT_TRUE(page.flow.phase() == Phase::None && page.erases.empty());
}

UR_TEST(SidecarLeftData_OnlyTheYesErasesAndCancelLeavesAll) {
  Page page;
  page.Offered();
  page.flow.Erase();  // nothing was asked yet
  UR_EXPECT_TRUE(page.erases.empty());
  page.flow.Ask();
  page.flow.Cancel();
  UR_EXPECT_TRUE(page.flow.phase() == Phase::Offer && page.erases.empty());
  page.flow.Ask();
  page.flow.Erase();
  page.flow.Erase();  // the second press of the same yes
  page.flow.Cancel();  // it can't be left while it runs
  UR_EXPECT_TRUE(page.flow.phase() == Phase::Erasing && page.erases.size() == 1);
  page.flow.OnErased(page.erases.back(), true, false);
  UR_EXPECT_TRUE(page.flow.phase() == Phase::Done && page.erased == 1);
  page.flow.Cancel();
  UR_EXPECT_TRUE(page.flow.phase() == Phase::None);
}

UR_TEST(SidecarLeftData_AFailureStaysOpenAndGoesOnWithTheRest) {
  Page page;
  page.Offered();
  page.flow.Ask();
  page.flow.Erase();
  page.flow.OnErased(page.erases.back(), false, false);
  UR_EXPECT_TRUE(page.flow.phase() == Phase::Failed && page.erased == 0);
  page.flow.Erase();
  UR_EXPECT_TRUE(page.flow.phase() == Phase::Erasing && page.erases.size() == 2);
  // the first call's answer, once more, is not the second's
  page.flow.OnErased(page.erases.front(), true, false);
  UR_EXPECT_TRUE(page.flow.phase() == Phase::Erasing && page.erased == 0);
}

UR_TEST(SidecarLeftData_ASignInWhileItAsksErasesNothing) {
  Page page;
  page.Offered();
  page.flow.Ask();
  page.flow.SetSignedOut(false);
  UR_EXPECT_TRUE(page.flow.phase() == Phase::None);
  page.flow.Erase();
  UR_EXPECT_TRUE(page.erases.empty());

  // the core's own word for it: the question closes, and what is left is asked again
  Page busy;
  busy.Offered();
  busy.flow.Ask();
  busy.flow.Erase();
  busy.flow.OnErased(busy.erases.back(), false, true);
  UR_EXPECT_TRUE(busy.flow.phase() == Phase::None && busy.erased == 0);
  UR_EXPECT_EQ(size_t{2}, busy.looks.size());
}

UR_TEST(SidecarLeftData_AnAnswerOfAnotherSignInSaysNothing) {
  Page page;
  page.flow.SetSignedOut(true);
  page.flow.Look();
  const uint64_t before = page.looks.back();
  page.flow.SetSignedOut(false);
  page.flow.SetSignedOut(true);
  page.flow.OnLeft(before, true, {1, 1});
  UR_EXPECT_TRUE(page.flow.phase() == Phase::None);
}

// The erase is called in one place, by the flow's yes; the sign-out never asks for it. Neither
// a size nor a name goes into a log.
UR_TEST(SidecarLeftData_IsErasedInOnePlace) {
  const std::string code = wiring::ReadCode("sidecar/account/LeftData.cpp");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, "eraseLeftData("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, "flow_.Erase()"));
  UR_EXPECT_FALSE(wiring::Contains(code, "g_message"));
  UR_EXPECT_FALSE(wiring::Contains(code, "g_warning"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_FALSE(wiring::Contains(window, "eraseLeftData"));
  const std::string auth = wiring::FunctionBody(window, "void MainWindow::ApplyAuthState(");
  UR_EXPECT_TRUE(wiring::Before(auth, "leftData_->SetSignedOut(!loggedIn);", "leftData_->Look();"));
}
