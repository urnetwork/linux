// The rows that a page of the Bot's programs holds of one of the sdk's lists
// (sidecar/bot/programs/HeldRows.hpp), the steps of its file and link (ArchiveStep.hpp), and
// what stands by a report's scores (TemplateScores.hpp).
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/bot/programs/ArchiveStep.hpp"
#include "sidecar/bot/programs/HeldRows.hpp"
#include "sidecar/bot/programs/TemplateScores.hpp"

using namespace urnw::sidecar;
using namespace urnw::sidecar::bot;
namespace wiring = urnw::testing::wiring;

namespace {

struct Edit {
  int64_t start = 0;
  int64_t removed = 0;
  int64_t added = 0;
};
struct List {
  bool reset = false;
  std::optional<std::vector<Edit>> edits;
  bool has_older = false;
  std::string older;
};
struct Value {
  std::string key;
  int version = 0;
};
using Rows = std::vector<Value>;

std::string Keys(const HeldRows<Value>& held) {
  std::string keys;
  for (const Value& row : held.rows()) keys += row.key + std::to_string(row.version) + " ";
  return keys;
}

std::optional<List> Of(std::vector<Edit> edits, bool reset = false) {
  List list;
  list.reset = reset;
  list.edits = std::move(edits);
  return list;
}

}  // namespace

UR_TEST(HeldRowsTakeASnapshotsEditsInOrder) {
  HeldRows<Value> held;
  UR_EXPECT_TRUE(held.Show(Of({{0, 0, 3}}, true), std::optional<Rows>({{"a", 1}, {"b", 1}, {"c", 1}})));
  UR_EXPECT_TRUE(Keys(held) == "a1 b1 c1 ");
  // one goes, one changes and one comes after it
  UR_EXPECT_TRUE(held.Show(Of({{0, 1, 0}, {0, 1, 2}}), std::optional<Rows>({{"b", 2}, {"d", 1}})));
  UR_EXPECT_TRUE(Keys(held) == "b2 d1 c1 ");
  UR_EXPECT_TRUE(held.Find("d") && held.Find("d")->version == 1);
  UR_EXPECT_TRUE(!held.Find("a"));
}

UR_TEST(HeldRowsStartAgainOnAReset) {
  HeldRows<Value> held;
  held.Show(Of({{0, 0, 2}}, true), std::optional<Rows>({{"a", 1}, {"b", 1}}));
  UR_EXPECT_TRUE(held.Show(Of({{0, 0, 1}}, true), std::optional<Rows>({{"z", 1}})));
  UR_EXPECT_TRUE(Keys(held) == "z1 ");
  // a list of none has neither edits nor rows
  UR_EXPECT_TRUE(held.Show(Of({}, true), std::optional<Rows>()));
  UR_EXPECT_TRUE(held.rows().empty());
}

UR_TEST(HeldRowsStayAsTheyAreWhereEditsDoNotFit) {
  HeldRows<Value> held;
  held.Show(Of({{0, 0, 2}}, true), std::optional<Rows>({{"a", 1}, {"b", 1}}));
  UR_EXPECT_TRUE(!held.Show(Of({{5, 1, 0}}), std::optional<Rows>()));
  UR_EXPECT_TRUE(Keys(held) == "a1 b1 ");
  // a snapshot whose list was read before
  UR_EXPECT_TRUE(held.Show(std::optional<List>(), std::optional<Rows>()));
  UR_EXPECT_TRUE(Keys(held) == "a1 b1 ");
}

// ---- a program's file and its link -------------------------------------------------

UR_TEST(ArchiveOfTheWholeProgramStandsUnderItsChoices) {
  ArchiveState state;
  UR_EXPECT_TRUE(state.step() == ArchiveStep::Choices);
  state.contents = true;
  UR_EXPECT_TRUE(state.step() == ArchiveStep::Choices);
  UR_EXPECT_TRUE(state.leaves());
  // once it was sent, what it was asked with stands and the choices are gone
  state.sent = true;
  UR_EXPECT_TRUE(state.step() == ArchiveStep::Contents);
  UR_EXPECT_TRUE(state.leaves());
}

UR_TEST(ArchiveOfASmallerProgramTakesEachStepInTurn) {
  ArchiveState state;
  state.forGoal = true;
  UR_EXPECT_TRUE(state.step() == ArchiveStep::Choices);
  UR_EXPECT_TRUE(state.leaves());
  state.editorTerms = true;
  UR_EXPECT_TRUE(state.step() == ArchiveStep::Editor);
  UR_EXPECT_TRUE(!state.leaves());
  state.proposal = true;
  UR_EXPECT_TRUE(state.step() == ArchiveStep::Proposal);
  state.contents = true;
  UR_EXPECT_TRUE(state.step() == ArchiveStep::Contents);
  UR_EXPECT_TRUE(!state.leaves());
  state.done = true;
  UR_EXPECT_TRUE(state.leaves());
}

UR_TEST(LinkIsForNobodyKnownUntilTheReviewSaysWhom) {
  UR_EXPECT_TRUE(LinkForOf("team") == LinkFor::Team);
  UR_EXPECT_TRUE(LinkForOf("anyone") == LinkFor::AnyAccount);
  UR_EXPECT_TRUE(LinkForOf("") == LinkFor::Unsaid);
  // a word of a later version is no team
  UR_EXPECT_TRUE(LinkForOf("members") == LinkFor::Unsaid);
}

// No link is made before the page has said who can open it; a file has no such page.
UR_TEST(NoLinkLeavesBeforeThePageSaysWhomItIsFor) {
  UR_EXPECT_TRUE(!MayLeave(true, LinkFor::Unsaid));
  UR_EXPECT_TRUE(MayLeave(true, LinkFor::Team));
  UR_EXPECT_TRUE(MayLeave(true, LinkFor::AnyAccount));
  UR_EXPECT_TRUE(MayLeave(false, LinkFor::Unsaid));
}

// Whom a link is for is asked while the network leaves a choice and nothing was sent.
UR_TEST(WhomALinkIsForIsAskedOnlyWhereThereIsAChoice) {
  UR_EXPECT_TRUE(PicksAudience(true, false, 2));
  UR_EXPECT_TRUE(!PicksAudience(true, false, 1));
  // none: the review named somebody that this version doesn't know
  UR_EXPECT_TRUE(!PicksAudience(true, false, 0));
  UR_EXPECT_TRUE(!PicksAudience(true, true, 2));
  UR_EXPECT_TRUE(!PicksAudience(false, false, 2));
}

// What the page says of a link is what was reviewed: the pick is read by the choice alone.
UR_TEST(TheSharePageNeverSpeaksOfALinkByThePick) {
  const std::string page = wiring::ReadCode("sidecar/bot/programs/ArchiveScreen.cpp");
  const std::string pick =
      wiring::FunctionBody(page, "void ArchiveScreen::DrawAudience(");
  UR_EXPECT_TRUE(wiring::Contains(pick, "Set(shown.audience)"));
  UR_EXPECT_TRUE(wiring::CountOf(page, "shown.audience)") ==
                 wiring::CountOf(pick, "shown.audience)"));
  UR_EXPECT_TRUE(wiring::CountOf(page, "shown_->audience)") ==
                 wiring::CountOf(pick, "shown_->audience)"));
}

// The page needs the app, so its source is read: the button is off by that rule, and its
// press asks it again before the link is made.
UR_TEST(TheSharePageAsksWhomItsLinkIsForTwice) {
  const std::string page = wiring::ReadCode("sidecar/bot/programs/ArchiveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(page, "void ArchiveScreen::DrawFoot("),
      "if (review && !MayLeave(shares_, AudienceOf(shown))) review->can_act = false;"));
  UR_EXPECT_TRUE(wiring::Before(page, "!MayLeave(shares_, AudienceOf(*shown_))) return;",
                                "c.share(version)"));
  UR_EXPECT_TRUE(wiring::CountOf(page, "c.share(") == 1);
}

// A skill's text is its whole file, so no score of its report is named by it.
UR_TEST(EachScoreOfASkillIsNamedByItsPlace) {
  const char* const keys[] = {"templates_without_skill", "templates_with_skill",
                              "templates_skill_reworded", "templates_skill_reworded"};
  for (size_t at = 0; at < 4; ++at) {
    const Words words = ScoreWords(/*skill=*/true, at);
    UR_EXPECT_TRUE(words.key && std::string(words.key) == keys[at]);
    UR_EXPECT_TRUE(words.english && *words.english);
  }
  // a rule is a sentence or two, and says itself what was measured
  UR_EXPECT_TRUE(ScoreWords(false, 0).key == std::string("templates_without_rule"));
  for (size_t at = 1; at < 4; ++at) UR_EXPECT_TRUE(!ScoreWords(false, at).key);

  // the page asks that rule first, and shows a text only where it has no words
  const std::string page = wiring::ReadCode("sidecar/bot/programs/TemplateResultsScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      page, "words.key ? T_(words.key, words.english) : Shown(score.text)"));
  UR_EXPECT_TRUE(wiring::CountOf(page, "score.text") == 1);
}
