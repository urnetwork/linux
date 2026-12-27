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
using urnw::sidecar::account::LeftHere;
using urnw::sidecar::account::LeftNetwork;
using Phase = LeftDataFlow::Phase;

struct Page {
  std::vector<uint64_t> looks;
  std::vector<uint64_t> erases;
  std::vector<std::string> erased_ids;  // of the last call
  std::vector<std::string> stayed;  // the networks left out of it
  int erased = 0;
  LeftDataFlow flow{{[this](uint64_t call) { looks.push_back(call); },
                     [this](uint64_t call, std::vector<std::string> ids) {
                       erases.push_back(call);
                       erased_ids = std::move(ids);
                     },
                     [] {},
                     [this](const std::vector<std::string>& left) {
                       ++erased;
                       stayed = left;
                     }}};

  // as after a sign-out: the page comes, and something is left
  void Offered() {
    flow.SetSignedOut(true);
    flow.Look();
    flow.OnLeft(looks.back(), true, Two());
  }

  static LeftHere Two() {
    LeftNetwork first;
    first.id = "a/1";
    first.networkId = "1";
    LeftNetwork second;
    second.id = "a/2";
    return {{first, second}};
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
  UR_EXPECT_TRUE(page.erased_ids == (std::vector<std::string>{"a/1", "a/2"}));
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
  page.flow.OnLeft(before, true, Page::Two());
  UR_EXPECT_TRUE(page.flow.phase() == Phase::None);
}

// Nobody loses a second network by an answer about the first (decision 1471): one that is left
// out isn't named to the erase, its button is asked for again, and without any nothing goes.
UR_TEST(SidecarLeftData_ANetworkLeftOutStays) {
  Page page;
  page.Offered();
  page.flow.Ask();
  page.flow.Choose("a/1", false);
  page.flow.Choose("a/2", false);
  page.flow.Erase();
  UR_EXPECT_TRUE(!page.flow.hasChosen() && page.erases.empty());
  page.flow.Choose("a/2", true);
  page.flow.Erase();
  page.flow.Choose("a/1", true);  // not while it runs
  UR_EXPECT_TRUE(page.erased_ids == std::vector<std::string>{"a/2"});
  UR_EXPECT_FALSE(page.flow.left().networks[0].chosen);
  page.flow.OnErased(page.erases.back(), true, false);
  // so what the app keeps of that network stays too
  UR_EXPECT_TRUE(page.stayed == std::vector<std::string>{"1"});
  const size_t looks = page.looks.size();
  page.flow.Cancel();
  UR_EXPECT_EQ(looks + 1, page.looks.size());

  // a question that is opened anew has all of them again
  Page again;
  again.Offered();
  again.flow.Ask();
  again.flow.Choose("a/1", false);
  again.flow.Cancel();
  again.flow.Ask();
  UR_EXPECT_TRUE(again.flow.left().networks[0].chosen);

  // what has no name to give the erase isn't offered
  Page unnamed;
  unnamed.flow.SetSignedOut(true);
  unnamed.flow.Look();
  unnamed.flow.OnLeft(unnamed.looks.back(), true, {});
  UR_EXPECT_TRUE(unnamed.flow.phase() == Phase::None);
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
