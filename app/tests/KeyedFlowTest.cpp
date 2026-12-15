// The progress of a keyed api call (KeyedFlow.hpp), on a manual clock: the
// sdk's operation (up to 60 s) is a keyed call's only cut-off (owner decision
// 8, 2026-12-15), so the flow's one timer says the call is still working and
// settles nothing; the answer is taken whenever it comes, once; no second
// keyed call begins while one is out; only a session change drops an answer.
// The flow used to give the call up at 20 s, say it failed, and drop its real
// answer, though the sdk's operation was still running.
//
// KeyedFlowWiring reads the Account and Earnings pages: every function that
// makes a keyed call runs it behind a keyed::Flow, never the plain calls'
// 20 s give-up (kApiTimeoutMs, AccountFlow, BeginFlow).
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "KeyedFlow.hpp"
#include "WiringSource.hpp"

namespace keyed = urnw::keyed;

namespace {

// The timers the flow armed, in order; the test fires them.
struct Clock {
  std::vector<std::pair<int, std::function<void()>>> armed;
  keyed::Schedule Schedule() {
    return [this](int delayMs, std::function<void()> fire) {
      armed.emplace_back(delayMs, std::move(fire));
    };
  }
  void FireAll() {
    for (size_t i = 0; i < armed.size(); ++i) armed[i].second();
  }
};

}  // namespace

// The one timer is the slow notice, at about 10 s, under the plain calls'
// 20 s; it says the call is still working and settles nothing.
UR_TEST(KeyedFlow_TheSlowNoticeSettlesNothing) {
  Clock clock;
  keyed::Flow flow{clock.Schedule()};
  int slow = 0;
  const uint32_t token = flow.Begin([&] { ++slow; });
  UR_EXPECT_TRUE(token != 0);
  UR_EXPECT_EQ(1u, clock.armed.size());
  UR_EXPECT_EQ(10000, clock.armed[0].first);
  UR_EXPECT_TRUE(flow.Running() && !flow.Slow());
  clock.FireAll();
  UR_EXPECT_EQ(1, slow);
  UR_EXPECT_TRUE(flow.Running());
  UR_EXPECT_TRUE(flow.Slow());
}

// The answer after the notice, at the 30 s mark or at the sdk's 60 s, is taken
// once.
UR_TEST(KeyedFlow_AnAnswerAfterTheNoticeSettlesOnce) {
  Clock clock;
  keyed::Flow flow{clock.Schedule()};
  const uint32_t token = flow.Begin([] {});
  clock.FireAll();
  UR_EXPECT_TRUE(flow.Settle(token));
  UR_EXPECT_FALSE(flow.Running() || flow.Slow());
  UR_EXPECT_FALSE(flow.Settle(token));
}

// A second keyed call while the first runs would be a second operation under
// a new key: nothing begins, and the first one's answer is still taken.
UR_TEST(KeyedFlow_NoSecondKeyedCallWhileOneIsOut) {
  Clock clock;
  keyed::Flow flow{clock.Schedule()};
  const uint32_t first = flow.Begin([] {});
  UR_EXPECT_EQ(0u, flow.Begin([] {}));
  UR_EXPECT_EQ(1u, clock.armed.size());
  UR_EXPECT_TRUE(flow.Settle(first));
  // ...and once it answered, the next one begins
  const uint32_t next = flow.Begin([] {});
  UR_EXPECT_TRUE(next != 0 && next != first);
}

// Only a session change drops an answer: it belongs to the account that left.
UR_TEST(KeyedFlow_AbandonDropsTheAnswerOfASessionThatLeft) {
  Clock clock;
  keyed::Flow flow{clock.Schedule()};
  int slow = 0;
  const uint32_t token = flow.Begin([&] { ++slow; });
  flow.Abandon();
  UR_EXPECT_FALSE(flow.Running());
  clock.FireAll();
  UR_EXPECT_EQ(0, slow);
  UR_EXPECT_FALSE(flow.Settle(token));
}

// A notice for a call that answered, or for a flow that is gone, does nothing.
UR_TEST(KeyedFlow_ALateTimerDoesNothing) {
  Clock clock;
  int slow = 0;
  {
    keyed::Flow flow{clock.Schedule()};
    const uint32_t token = flow.Begin([&] { ++slow; });
    UR_EXPECT_TRUE(flow.Settle(token));
    clock.FireAll();
    UR_EXPECT_FALSE(flow.Slow());
    flow.Begin([&] { ++slow; });
  }
  clock.armed[1].second();
  UR_EXPECT_EQ(0, slow);
}

UR_TEST(KeyedFlowWiring_EveryKeyedCallRunsBehindAKeyedFlow) {
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string account = ReadCode("AccountPage.cpp");
  const std::string earnings = ReadCode("EarningsPage.cpp");
  struct Site {
    const std::string* code;
    const char* signature;
    const char* call;
  };
  const Site sites[] = {
      {&account, "  void Create() {", ".authCodeCreate("},
      {&account, "  void SendCodes() {", ".authEmailChange"},
      {&account, "  void Confirm() {", ".authEmailChangeConfirm"},
      {&account, "void AccountPage::OpenUpdatePayment() {", ".authCodeCreate("},
      {&account, "void AccountPage::SendPasswordReset() {", "SendPasswordResetLink("},
      {&earnings, "void EarningsPage::SendWalletDisconnectCode() {", ".snWalletDisconnectCode("},
      {&earnings, "void EarningsPage::DisconnectWallet(const std::string& code) {",
       ".snWalletDisconnect"},
  };
  for (const Site& site : sites) {
    const std::string body = FunctionBody(*site.code, site.signature);
    UR_EXPECT_TRUE_MSG(site.signature, Contains(body, site.call));
    UR_EXPECT_TRUE_MSG(site.signature, Contains(body, "low_.Begin("));
    UR_EXPECT_TRUE_MSG(site.signature, !Contains(body, "kApiTimeoutMs"));
    UR_EXPECT_TRUE_MSG(site.signature, !Contains(body, "BeginFlow("));
  }
  const std::string accountHeader = ReadCode("AccountPage.hpp");
  UR_EXPECT_TRUE(Contains(accountHeader, "keyed::Flow resetFlow_"));
  UR_EXPECT_TRUE(Contains(accountHeader, "keyed::Flow updatePaymentFlow_"));
  UR_EXPECT_TRUE(Contains(ReadCode("EarningsPage.hpp"), "keyed::Flow walletDisconnectFlow_"));
  // the auth code and email change sheets' flows
  UR_EXPECT_EQ(2u, urnw::testing::wiring::CountOf(account, "keyed::Flow flow_{MainLoopSchedule()};"));
}

// Navigating away cancels no keyed call (owner decision 8): a page's load
// keeps it out, its action busy and its answer's guard, and only the end of
// the session drops it. A load used to abandon the reset link, the auth code
// for Manage subscription, the wallet disconnect and Claim now, enable their
// action again, and drop the answer, so a second press was a second
// operation while the first still ran.
UR_TEST(KeyedFlowWiring_ALoadKeepsAKeyedCall) {
  using urnw::testing::wiring::Before;
  using urnw::testing::wiring::Contains;
  using urnw::testing::wiring::FunctionBody;
  using urnw::testing::wiring::ReadCode;
  const std::string account = ReadCode("AccountPage.cpp");
  // the comment naming the argument is blanked: read the call without spaces
  std::string accountLoad;
  for (const char c : FunctionBody(account, "void AccountPage::Load() {")) {
    if (c != ' ' && c != '\n') accountLoad += c;
  }
  UR_EXPECT_TRUE(Contains(accountLoad, "ReleaseInFlight(false);"));
  const std::string release = FunctionBody(account, "void AccountPage::ReleaseInFlight(bool sessionEnded) {");
  UR_EXPECT_TRUE(Before(release, "if (sessionEnded) {", "resetFlow_.Abandon();"));
  UR_EXPECT_TRUE(Before(release, "if (sessionEnded) {", "updatePaymentFlow_.Abandon();"));
  UR_EXPECT_TRUE(Contains(release, "sendingReset_ = resetFlow_.Running();"));
  for (const char* signature : {"void AccountPage::OpenUpdatePayment() {", "void AccountPage::SendPasswordReset() {"}) {
    UR_EXPECT_TRUE_MSG(signature, Contains(FunctionBody(account, signature), "auto epoch = keyedEpoch_;"));
  }
  const std::string earnings = ReadCode("EarningsPage.cpp");
  for (const char* signature : {"void EarningsPage::SendWalletDisconnectCode() {",
                                "void EarningsPage::DisconnectWallet(const std::string& code) {",
                                "void EarningsPage::StartClaimNow() {"}) {
    UR_EXPECT_TRUE_MSG(signature, Contains(FunctionBody(earnings, signature), "auto epoch = keyedEpoch_;"));
  }
  const std::string load = FunctionBody(earnings, "void EarningsPage::Load() {");
  UR_EXPECT_FALSE(Contains(load, "claimingNow_ = false;"));
  UR_EXPECT_FALSE(Contains(load, "keyedEpoch_"));
  UR_EXPECT_TRUE(Contains(FunctionBody(earnings, "void EarningsPage::ResetForSignOut() {"), "++*keyedEpoch_;"));
}
