// The kit's rules (sidecar/KitRules.hpp) against the vectors every app shares:
// tests/fixtures/kit-vectors.json is a copy of Android's
// app/app/src/test/resources/kit/kit-vectors.json, changed there first.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "sidecar/KitRules.hpp"

using namespace urnw::sidecar;
using nlohmann::json;

namespace {

const json& Vectors() {
  static const json vectors = [] {
    std::ifstream file(std::string(UR_SRC_DIR) + "/../tests/fixtures/kit-vectors.json");
    return json::parse(file);
  }();
  return vectors;
}

bool Near(double a, double b) { return std::abs(a - b) < 0.00001; }

std::string FormName(ProgressBar::Form form) {
  switch (form) {
    case ProgressBar::Form::Segments:
      return "segments";
    case ProgressBar::Form::Filled:
      return "filled";
    case ProgressBar::Form::Indefinite:
      break;
  }
  return "indefinite";
}

void CheckProgress(const json& c, const ProgressBar& bar, const char* failedKey) {
  UR_EXPECT_TRUE_MSG(c.dump(), FormName(bar.form) == c.at("form"));
  UR_EXPECT_TRUE_MSG(c.dump(), bar.parts.empty() == c.at("share").is_null());
  if (!c.at("share").is_null()) {
    UR_EXPECT_TRUE_MSG(c.dump(), Near(bar.Share().filled, c.at("share").get<double>()));
  }
  if (c.contains(failedKey)) {
    UR_EXPECT_TRUE_MSG(c.dump(), Near(bar.Share().failed, c.at(failedKey).get<double>()));
  }
}

Block BlockNamed(const std::string& name) {
  return name == "title"  ? Block::Title
         : name == "card" ? Block::Card
         : name == "note" ? Block::Note
                          : Block::Other;
}

}  // namespace

// A rule added to the shared file is either run here or left out on purpose:
// "shown" is decided in the sdk, and a row's corners are the stylesheet's.
UR_TEST(EveryKindOfSharedVectorIsKnown) {
  const std::set<std::string> known = {
      "about",       "tiers",  "open_groups", "shown",          "place",          "gap",   "split",
      "title_lines", "choice", "actions",     "progress_steps", "progress_count", "strip", "facts",
      "money"};
  for (const auto& [name, cases] : Vectors().items()) {
    UR_EXPECT_TRUE_MSG(name, known.count(name) == 1);
    UR_EXPECT_TRUE_MSG(name, !cases.empty());
  }
}

UR_TEST(AListsFormComesFromItsCount) {
  const std::map<std::string, Tier> tiers = {{"empty", Tier::Empty},
                                             {"small", Tier::Small},
                                             {"medium", Tier::Medium},
                                             {"large", Tier::Large}};
  for (const json& c : Vectors().at("tiers")) {
    UR_EXPECT_TRUE_MSG(c.dump(), TierOf(c.at("count")) == tiers.at(c.at("tier")));
  }
}

UR_TEST(ANarrowPaneOpensTheGroupsThatWait) {
  for (const json& c : Vectors().at("open_groups")) {
    std::vector<GroupInfo> groups;
    for (const json& g : c.at("groups")) {
      groups.push_back({g.at("key"), g.at("count"), g.value("urgent", false),
                        g.value("selected", false)});
    }
    const Tier tier = TierOf(c.at("total"));
    const bool wide = c.at("wide");
    UR_EXPECT_TRUE_MSG(c.dump(), OpenGroups(groups, tier, wide,
                                            c.at("chosen").get<std::map<std::string, bool>>()) ==
                                     c.at("open").get<std::set<std::string>>());
    UR_EXPECT_TRUE_MSG(c.dump(), GroupsFold(tier, wide) == c.at("folds").get<bool>());
  }
}

UR_TEST(ASectionStandsApartAndATitleKeepsToItsCard) {
  const std::map<std::string, int> gaps = {
      {"none", 0}, {"tight", kGapTight}, {"block", kGapBlock}, {"section", kGapSection}};
  for (const json& c : Vectors().at("gap")) {
    std::optional<Block> previous;
    if (!c.at("previous").is_null()) previous = BlockNamed(c.at("previous"));
    UR_EXPECT_EQ(GapBefore(previous, BlockNamed(c.at("next"))), gaps.at(c.at("gap")));
  }
}

UR_TEST(ALongValueGoesUnderItsLabel) {
  for (const json& c : Vectors().at("split")) {
    UR_EXPECT_TRUE_MSG(c.dump(), EndGoesUnder(c.at("start"), c.at("end"), c.at("gap"),
                                              c.at("width")) == (c.at("split") == "under"));
  }
  for (const json& c : Vectors().at("title_lines")) {
    UR_EXPECT_EQ(TitleLines(c.at("font_scale")), c.at("lines").get<int>());
  }
}

UR_TEST(AChoiceIsSegmentsOnlyWhereEveryLabelFits) {
  for (const json& c : Vectors().at("choice")) {
    UR_EXPECT_TRUE_MSG(c.dump(), ChoiceFits(c.at("widths").get<std::vector<double>>(),
                                            c.at("width")) == c.at("fits").get<bool>());
  }
  for (const json& c : Vectors().at("actions")) {
    UR_EXPECT_EQ(ActionsShown(c.at("count").get<size_t>()), c.at("shown").get<size_t>());
  }
}

UR_TEST(APlanFillsAStepAtATimeAndACountWithWhatFinished) {
  for (const json& c : Vectors().at("progress_steps")) {
    std::vector<ProgressPart> parts;
    for (const json& part : c.at("parts")) parts.push_back({part.at(0), part.at(1)});
    CheckProgress(c, ProgressOfSteps(parts), "failed");
  }
  for (const json& c : Vectors().at("progress_count")) {
    CheckProgress(c, ProgressOfCount(c.at("done"), c.at("failed"), c.at("total")), "failed_share");
  }
}

UR_TEST(AStripKeepsTheSmallestStateInSight) {
  for (const json& c : Vectors().at("strip")) {
    const std::vector<double> shares = StripShares(c.at("counts").get<std::vector<int64_t>>());
    const auto expected = c.at("shares").get<std::vector<double>>();
    UR_EXPECT_EQ(shares.size(), expected.size());
    for (size_t i = 0; i < shares.size() && i < expected.size(); ++i) {
      UR_EXPECT_TRUE_MSG(c.dump(), Near(shares[i], expected[i]));
    }
  }
}

UR_TEST(ASupportingLineJoinsItsFacts) {
  for (const json& c : Vectors().at("facts")) {
    std::vector<std::string> facts;
    for (const json& fact : c.at("facts")) {
      facts.push_back(fact.is_null() ? "" : fact.get<std::string>());
    }
    UR_EXPECT_TRUE_MSG(c.dump(), JoinFacts(facts) ==
                                     (c.at("text").is_null() ? "" : c.at("text").get<std::string>()));
  }
}

UR_TEST(ASupportingLineReadsInTheAppsDirection) {
  ReadsFromRight() = true;
  const std::string line = JoinFacts({"12.4 GB", "", "nas"});
  const std::string none = JoinFacts({"", " "});
  ReadsFromRight() = false;
  UR_EXPECT_TRUE(line == "\u200F\u206812.4 GB\u2069 · \u2068nas\u2069");
  UR_EXPECT_TRUE(none.empty());
}

UR_TEST(ASentenceAmongFactsHasNoFullStop) {
  UR_EXPECT_TRUE(JoinFacts({WithoutFullStop("Sends mail."), "nas"}) == "Sends mail · nas");
  UR_EXPECT_TRUE(WithoutFullStop("\u904B\u884C\u3002") == "\u904B\u884C");
  UR_EXPECT_TRUE(WithoutFullStop("\u091A\u0932\u093E\u0964") == "\u091A\u0932\u093E");
  // what ends in another way stays, and so does a stop inside it
  UR_EXPECT_TRUE(WithoutFullStop("On ur.io") == "On ur.io");
  UR_EXPECT_TRUE(WithoutFullStop("") == "");
}

UR_TEST(ASentenceThatBeginsWithANameReadsInTheAppsDirection) {
  const std::string arabic = InSentence("\u0645\u062D\u0645\u062F");
  // read from the left, only a name read from the right would turn the sentence
  UR_EXPECT_TRUE(InAppDirection(InSentence("nas") + " is offline") == "\u2068nas\u2069 is offline");
  UR_EXPECT_TRUE(InAppDirection(arabic + " is offline") == "\u200E" + arabic + " is offline");
  UR_EXPECT_TRUE(InAppDirection("On " + arabic) == "On " + arabic);
  UR_EXPECT_TRUE(JoinFacts({arabic, "9 min. ago"}) == "\u200E" + arabic + " · 9 min. ago");
  UR_EXPECT_TRUE(!StartsFromRight("12,4 · \u00C9t\u00E9 \u0645"));
  UR_EXPECT_TRUE(StartsFromRight("12.4 · \u05D0 a"));
  UR_EXPECT_TRUE(!StartsFromRight(""));
  ReadsFromRight() = true;
  const std::string size =
      InAppDirection(InSentence("12.4 GB") + " \u0645\u062E\u0632\u0651\u0646\u0629");
  const std::string empty = InAppDirection("");
  ReadsFromRight() = false;
  UR_EXPECT_TRUE(size.rfind("\u200F\u206812.4 GB\u2069 ", 0) == 0);
  UR_EXPECT_TRUE(empty.empty());
}

UR_TEST(AValueInASentenceKeepsItsOwnDirection) {
  UR_EXPECT_TRUE(InSentence("1.20 GiB") == "\u20681.20 GiB\u2069");
  UR_EXPECT_TRUE(InSentence("") == "");
  // a name that carries an override of its own can't turn the sentence around
  UR_EXPECT_TRUE(InSentence("nas\u202Egnp") == "\u2068nasgnp\u2069");
}

UR_TEST(APageWritesItsNumbersInOneKindOfDigits) {
  OwnZero() = "\u06F0";
  const std::string count = CountText(1290);
  const std::string date = InOwnDigits("1404/10/02, 9:05");
  const std::string facts = JoinFacts({"Mail", CountText(1)});
  OwnZero() = "";
  UR_EXPECT_TRUE(count == "\u06F1\u06F2\u06F9\u06F0");
  UR_EXPECT_TRUE(date == "\u06F1\u06F4\u06F0\u06F4/\u06F1\u06F0/\u06F0\u06F2, \u06F9:\u06F0\u06F5");
  // a middle dot beside these digits reads as their zero
  UR_EXPECT_TRUE(facts == "Mail\u060C \u06F1");
  UR_EXPECT_TRUE(CountText(1290) == "1290");
  UR_EXPECT_TRUE(JoinFacts({"Mail", CountText(1)}) == "Mail · 1");
}

UR_TEST(AMonthAndItsYearStandInTheLanguagesOrder) {
  const auto written = [](const char* locale) { return std::string(MonthPattern(locale)); };
  UR_EXPECT_TRUE(written("en_US.UTF-8") == "%OB %Y");
  UR_EXPECT_TRUE(written("C") == "%OB %Y");
  UR_EXPECT_TRUE(written("") == "%OB %Y");
  UR_EXPECT_TRUE(written("ja_JP.UTF-8") == "%Y年%-m月");
  UR_EXPECT_TRUE(written("es_MX.UTF-8") == "%OB de %Y");
}

UR_TEST(ASmallAmountIsNeverShownAsNothing) {
  const std::map<std::string, Money> forms = {
      {"balance", Money::Balance}, {"price", Money::Price}, {"exact", Money::Exact}};
  for (const json& c : Vectors().at("money")) {
    UR_EXPECT_TRUE_MSG(c.dump(), FormatMoney(c.at("nano_usd"), forms.at(c.at("form"))) ==
                                     c.at("text").get<std::string>());
  }
  const MoneyShape german{",", ".", false, true};
  UR_EXPECT_TRUE(FormatMoney(1'234'567'890'000, Money::Balance, german) == "1.234,57\u00a0$");
  UR_EXPECT_TRUE(FormatMoney(INT64_MIN, Money::Balance) == "-$9,223,372,036.85");
}
