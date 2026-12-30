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

// Why a template gets no plan for its repository stands under the repository, once, with at most
// one button; a reason that this version has no sentence for leaves the review's own line.
UR_TEST(ARepositoryWithoutAPlanSaysWhyUnderItself) {
  const std::string words = wiring::ReadCode("sidecar/bot/programs/ProgramWords.cpp");
  const std::string says =
      wiring::FunctionBody(words, "std::string RepositoryProblemWords(");
  for (const char* id : {"Connect", "TwoConnections", "Models", "Write", "Read", "Host", "Renamed",
                         "Enclave", "Empty", "Large", "Name", "Browser"}) {
    UR_EXPECT_TRUE(wiring::CountOf(says, "id == urnet::SidecarTemplateRepository" +
                                             std::string(id) + ")") == 1);
  }
  UR_EXPECT_TRUE(wiring::CountOf(says, "T_(\"templates_repository_") == 12);
  // the names are somebody else's text
  UR_EXPECT_TRUE(wiring::CountOf(says, "problem.name") ==
                 wiring::CountOf(says, "Within(problem.name)"));
  UR_EXPECT_TRUE(wiring::CountOf(says, "problem.other") ==
                 wiring::CountOf(says, "Within(problem.other)"));
  UR_EXPECT_TRUE(wiring::Contains(says, "return {};"));

  const std::string page = wiring::ReadCode("sidecar/bot/programs/TemplatesScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      page, "if (review && !RepositoryWhy(*snapshot).empty()) review->problem.clear();"));
  UR_EXPECT_TRUE(wiring::Before(page, "review->problem.clear();", "foot_.Show(review"));
  // the form is there while the page of the button is open over it
  UR_EXPECT_TRUE(
      wiring::Contains(wiring::FunctionBody(page, "void TemplatesScreen::DrawRepositoryWhy("),
                       "context().open(to)"));
}

// The core knows one of the person's own repositories by its id alone: it is picked by its
// name, and the id is on no page.
UR_TEST(ATemplateTakesOneOfThePersonsOwnRepositoriesByItsName) {
  const std::string page = wiring::ReadCode("sidecar/bot/programs/TemplatesScreen.cpp");
  const std::string form = wiring::FunctionBody(page, "void TemplatesScreen::DrawForm(");
  UR_EXPECT_TRUE(wiring::Contains(form, "ownRepository_.Show(installing ?"));
  UR_EXPECT_TRUE(wiring::Contains(form, "row.OnPress([this] { PickRepository(); });"));
  // a list that is open follows the read
  UR_EXPECT_TRUE(wiring::Contains(form, "repositories_->Show(form);"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "void TemplatesScreen::PickRepository("),
                                "repository_->Clear();", "c.setRepository(key);"));
  UR_EXPECT_TRUE(wiring::Contains(
      page, "plan.repository_name.empty() ? plan.repository : plan.repository_name"));
  for (const char* of : {"form", "plan"}) {
    const std::string path = std::string(of) + ".repository";
    UR_EXPECT_TRUE_MSG(path, wiring::Contains(page, path + "_name.empty()"));
  }
  const std::string sheet =
      wiring::FunctionBody(wiring::ReadCode("sidecar/bot/programs/FormParts.cpp"),
                           "void RepositorySheet::Show(");
  UR_EXPECT_TRUE(wiring::Contains(sheet, "row.SetTitle(Shown(repositories[index].name));"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "[this, key = repositories[index].key]"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "acts_.picked(key);"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "\"templates_repository_pick_none\""));
}

// The button leads to who may write to that one repository, and to the list where the
// repository isn't known or isn't there.
UR_TEST(StorageOpensAtTheRepositoryThatAPageNames) {
  const std::string routes = wiring::ReadCode("sidecar/storage/Storage.hpp");
  UR_EXPECT_TRUE(wiring::Contains(
      routes, "key.empty() ? Route{\"ST3\"} : Route{\"ST3\", kOneRepository + key}"));
  const std::string page = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  const std::string opens = wiring::FunctionBody(page, "void OpenWanted(");
  UR_EXPECT_TRUE(
      wiring::Before(opens, "urnet::SidecarReadLoading) return;", "std::exchange(wanted_"));
  UR_EXPECT_TRUE(wiring::Contains(opens, "if (cameToIt_) page_ = Page::Repository;"));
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

// What a removed device turned off says so, and a text is kept only after the question.
UR_TEST(SidecarPrograms_WhatARemovedDeviceTurnedOffSaysSo) {
  namespace wiring = urnw::testing::wiring;
  const std::string page = wiring::ReadCode("sidecar/bot/programs/ProgramPage.cpp");
  const std::string ask = wiring::FunctionBody(page, "void ProgramPage::AskKeep(");
  UR_EXPECT_TRUE(wiring::Before(ask, "Confirm(screen_.over,", "c.keepText(version);"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.keepText("));
  for (const char* key :
       {"programs_not_checked_title", "programs_not_checked_body", "programs_text_saved",
        "programs_text_not_checked", "programs_keep_title", "programs_keep_body",
        "programs_keep_plan", "programs_keep_failed", "programs_not_checked_elsewhere",
        "programs_schedule_off_removed", "programs_share_off_removed"})
    UR_EXPECT_TRUE(wiring::Contains(page, std::string("\"") + key + "\""));
  const std::string words = wiring::ReadCode("sidecar/bot/programs/ProgramWords.cpp");
  UR_EXPECT_TRUE(wiring::Contains(words, "\"programs_not_checked\""));
  UR_EXPECT_TRUE(wiring::Contains(words, "\"programs_removed_device\""));
}

// The task files that can't be read are named with every plan that teaches.
UR_TEST(SidecarTemplates_TaskFilesThatCantBeReadAreNamed) {
  const std::string teach = wiring::FunctionBody(
      wiring::ReadCode("sidecar/bot/programs/TemplatesScreen.cpp"), "void TemplatesScreen::MakeTeach(");
  UR_EXPECT_TRUE(wiring::Before(teach, "\"templates_teach_tasks\"", "\"templates_teach_unread\""));
  UR_EXPECT_TRUE(wiring::Before(teach, "\"templates_teach_unread\"", "if (teach.run_count == 0)"));
  UR_EXPECT_TRUE(wiring::Contains(teach, "name = Shown(name);"));
  UR_EXPECT_TRUE(wiring::Contains(teach, "\"templates_teach_unread_how\""));
}
