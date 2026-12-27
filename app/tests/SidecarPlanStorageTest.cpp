// The storage that a plan includes without credit (TM2, T63): it is said before anybody pays,
// every size comes from the service, and none is said where the service says none.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

constexpr const char* kTeam = "sidecar/account/TeamPlanScreen.cpp";
constexpr const char* kWords = "sidecar/bot/compute/PlanWords.cpp";
constexpr const char* kSheet = "sidecar/bot/compute/PlanSheet.cpp";

}  // namespace

UR_TEST(SidecarPlanStorage_SaysNothingWhereTheServiceSaysNone) {
  const std::string words = wiring::ReadCode(kWords);
  UR_EXPECT_TRUE(wiring::Contains(words, "if (plan.storage_byte_count <= 0) return {};"));
  UR_EXPECT_TRUE(wiring::Contains(words, "if (byteCount <= 0) return {};"));
  const std::string team = wiring::ReadCode(kTeam);
  UR_EXPECT_TRUE(wiring::Contains(team, "return byteCount > 0 ? Format(T_(\"team_storage_included\""));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(team, "if (change.storage_byte_count > 0)"));
}

UR_TEST(SidecarPlanStorage_IsSaidBeforeSeatsArePaidForOrRemoved) {
  const std::string team = wiring::ReadCode(kTeam);
  const size_t ask = team.find("void AskChange(");
  UR_EXPECT_TRUE(ask != std::string::npos);
  const size_t fewer = team.find("team_seats_stay", ask);
  const size_t less = team.find("team_seats_storage_less", ask);
  const size_t more = team.find("say(Included(change.storage_byte_count))", ask);
  UR_EXPECT_TRUE(fewer != std::string::npos && less != std::string::npos &&
                 more != std::string::npos);
  UR_EXPECT_TRUE(fewer < less && less < more);
  // where a Team is bought
  UR_EXPECT_TRUE(wiring::Contains(team, "bot::SeatStorageWords(now.seat_storage_byte_count)"));
}

UR_TEST(SidecarPlanStorage_IsSaidOfEveryPlanAndWhatIsMoreOnce) {
  const std::string sheet = wiring::ReadCode(kSheet);
  UR_EXPECT_TRUE(wiring::Contains(sheet, "PlanStorageWords(*pro)"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "PlanStorageWords(*team)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(sheet, "StorageBeyondWords()"));
}

// Who bills, and so what may be bought or turned on here, follows how the build reached the
// person, in every controller that sells. No setting has a word in it.
UR_TEST(SidecarPlanBuild_IsTheBuildsOwn) {
  for (const char* file :
       {kTeam, "sidecar/bot/compute/Plans.cpp", "sidecar/bot/compute/ComputeScreen.cpp"}) {
    const std::string source = wiring::ReadCode(file);
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(source, ".setBuild("));
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(source, ".setBuild(UrDistribution(), false)"));
  }
}

UR_TEST(SidecarPlanWords_OfAPauseAndOfAPlanBilledElsewhere) {
  const auto says = [](const std::string& source, const std::string& id, const std::string& key) {
    const size_t at = source.find(id + ")");
    return at != std::string::npos &&
           source.find("T_(\"" + key + "\"", at) < source.find("if (", at);
  };
  UR_EXPECT_TRUE(says(wiring::ReadCode(kWords), "SidecarComputeErrorHold", "compute_hold_refused"));
  const std::string team = wiring::ReadCode(kTeam);
  UR_EXPECT_TRUE(says(team, "SidecarTeamReasonElsewhere", "compute_plan_change_there"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(team, "sold on ur.io"));
}

// A payment that failed is not first learned on the Billing page: the Team's own page says it
// in the row that leads there, from the plan's own controller, and only once that has read it.
UR_TEST(SidecarTeamPlan_AFailedPaymentStandsBeforeBillingIsOpened) {
  const std::string page = wiring::ReadCode("sidecar/account/TeamScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "OpensPlan(context), [this](const Plan* plan)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "state.id == urnet::SidecarTeamRowBilling && note.empty()"));
  const std::string words = wiring::FunctionBody(page, "std::string BillingWords(");
  UR_EXPECT_TRUE(wiring::Before(words, "planRead_->read->state != urnet::SidecarReadContent",
                                "\"team_plan_payment_due\""));
  UR_EXPECT_TRUE(wiring::Before(words, "planRead_->payment_due", "\"team_plan_payment_due\""));
}
