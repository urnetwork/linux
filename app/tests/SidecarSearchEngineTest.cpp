// Who a web search goes to: what each choice says, and that a search which went on to a second
// company is told of always. The pages need GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/bot/compute/SearchPrice.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::sidecar::bot::NanoUsdOf;

}  // namespace

UR_TEST(SidecarSearchEngine_ThePriceIsNeverRoundedOrMadeUp) {
  UR_EXPECT_TRUE(NanoUsdOf("0.005") == 5'000'000);
  UR_EXPECT_TRUE(NanoUsdOf("1") == 1'000'000'000);
  UR_EXPECT_TRUE(NanoUsdOf("0.0000000010") == 1);
  for (const char* unknown :
       {"", ".", ".5", "5.", "0,005", "-1", "1e3", "0.0000000001", "$1", "1234567"})
    UR_EXPECT_TRUE_MSG(unknown, !NanoUsdOf(unknown));
}

UR_TEST(SidecarSearchEngine_WhoReadASearchIsAlwaysSaid) {
  const std::string row = wiring::ReadCode("sidecar/bot/ThreadRow.cpp");
  const std::string shows = wiring::FunctionBody(row, "void ShowSearch(");
  UR_EXPECT_TRUE(wiring::Contains(shows, "ValuesOf(search.passed_over)"));
  // before the results, which wait for a disclosure
  UR_EXPECT_TRUE(wiring::Before(shows, "SearchPassedWords(passed, search.provider_name)",
                                "if (!disclosure && !TierPill(search.tier_id)) return;"));
  // a reason of a later core has words too
  const std::string words = wiring::FunctionBody(
      wiring::ReadCode("sidecar/bot/compute/ModelWords.cpp"), "std::string SearchPassedWords(");
  UR_EXPECT_TRUE(wiring::Before(words, "SidecarThreadSearchPassedClosed",
                                "\"thread_search_passed_unavailable\""));
}

UR_TEST(SidecarSearchEngine_OneThatIsOffCantBeChosen) {
  const std::string draws = wiring::FunctionBody(
      wiring::ReadCode("sidecar/bot/compute/ModelSettingsScreen.cpp"),
      "void ModelSettingsScreen::DrawSearch(");
  UR_EXPECT_TRUE(wiring::Contains(
      draws, "row.set_sensitive(snapshot.can_change && engine.state_id.empty());"));
  // and which tier to turn on is said by its name, not that the company isn't offered
  const std::string note = wiring::FunctionBody(
      wiring::ReadCode("sidecar/bot/compute/ModelWords.cpp"), "std::string SearchEngineNote(");
  UR_EXPECT_TRUE(wiring::Before(note, "TierPill(row.tier_id)", "InSentence(tier->text)"));
  UR_EXPECT_TRUE(wiring::Before(note, "SidecarModelSearchEngineTierOff",
                                "\"models_search_engine_tier_off\""));
  UR_EXPECT_TRUE(wiring::Before(note, "\"models_search_engine_tier_off\"",
                                "\"models_search_engine_not_offered\""));
  // no row with an older service
  UR_EXPECT_TRUE(wiring::Contains(draws, "searchTitle_->set_visible(!engines.empty());"));
}
