// The demand area under the provider plots is the sdk's (owner, 2026-12-08:
// "Fix now, through the SDK"): the Earnings page reads what it shows, and
// whether "Why?" follows, from ProviderDemandViewFor over the controller's
// readings (the rule of the controller's GetDemandView, which holds as well
// for the readings the daemon's controller sends while disconnected), and the
// presentation draws that with no rule of its own. Each app ran its own copy,
// and they disagreed on a poll with no status for this device: this app and
// android said unavailable, apple hid the chart and windows the row. Read from
// EarningsPage.cpp and ProviderStatusPresentation.hpp with their comments
// blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(ProviderDemandView_ThePollCarriesTheSdksView) {
  const std::string poll =
      FunctionBody(ReadCode("EarningsPage.cpp"),
                   "providerstatus::Poll ProviderStatusPollOf(const SdkHost::ProviderStatusSnapshot& snapshot) {");
  UR_EXPECT_TRUE(!poll.empty());
  UR_EXPECT_TRUE(Contains(poll, "urnet::providerDemandViewFor("));
  UR_EXPECT_TRUE(
      Contains(poll, "snapshot.loaded, !snapshot.lastFetchError.empty(), snapshot.status)"));
  for (const std::string& area :
       {std::string("urnet::ProviderDemandAreaLoading"), std::string("urnet::ProviderDemandAreaEmpty"),
        std::string("urnet::ProviderDemandAreaBars")}) {
    UR_EXPECT_TRUE_MSG(area, Contains(poll, area));
  }
  UR_EXPECT_TRUE(Contains(poll, "poll.demandShowsWhy = demand->ShowsWhy;"));
}

UR_TEST(ProviderDemandView_ThePresentationHasNoRuleOfItsOwn) {
  const std::string view = FunctionBody(ReadCode("ProviderStatusPresentation.hpp"),
                                        "inline StatusView StatusViewFor(const Poll& poll) {");
  UR_EXPECT_TRUE(!view.empty());
  UR_EXPECT_TRUE(Contains(view, "view.chart = poll.demandChart;"));
  UR_EXPECT_TRUE(Contains(view, "view.showWhy = poll.demandShowsWhy;"));
  // the copy of the rule read the status's parts itself
  for (const std::string& part :
       {std::string("poll.loaded"), std::string("poll.lastFetchError"), std::string("poll.hasStatus"),
        std::string("poll.hasAppearances"), std::string("HistogramFor(")}) {
    UR_EXPECT_TRUE_MSG(part, !Contains(view, part));
  }
}
