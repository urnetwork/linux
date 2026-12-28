// The kit's rules (sidecar/KitRules.hpp) against the vectors every app shares:
// tests/fixtures/kit-vectors.json is a copy of Android's
// app/app/src/test/resources/kit/kit-vectors.json, changed there first.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "WiringSource.hpp"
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

// ---- the screens take the kit's measures -----------------------------------------
// mmm's DESIGNSTYLE.md, "Type, spacing and shape", "Buttons" and "Surfaces": every sidecar
// stylesheet and every margin, gap and colour of its widgets is read. What has a reason to
// stand elsewhere is named here with it. That the roles' colours are the guide's is
// ThemePaletteTest's.

namespace {

namespace wiring = urnw::testing::wiring;

struct Style {
  const char* size;  // in points, 0.75 to the pixel
  const char* line;
};
// title, heading, figure, body, detail, caption, code, button
constexpr Style kType[] = {{"11.25pt", "15pt"}, {"15pt", "21pt"}, {"24pt", "24pt"},
                           {"10.5pt", "15pt"},  {"9pt", "12pt"},  {"8.25pt", "12pt"},
                           {"9.75pt", "15pt"}, {"18pt", "18pt"}};

// An exception: in a file, the rules whose selector holds `selector` (or, of widgets, the
// lines that hold it), for one property ("" for all of them).
struct Exception {
  const char* file;
  const char* selector;
  const char* property;
  const char* reason;
};
const Exception kExceptions[] = {
    {"bot/files/DocumentParts.cpp", ".ur-doc-h", "font-size", "a document's own headings"},
    {"bot/files/DocumentParts.cpp", ".ur-doc-quote", "min-width", "a document's quote rule"},
    {"bot/BotParts.cpp", ".ur-bot-day.large", "font-size",
     "seven columns: for a text size over 1.5 alone, where it is 16 px at least"},
    {"bot/BotParts.cpp", ".ur-bot-day.larger", "font-size",
     "seven columns: for a text size over 2 alone, where it is 14 px at least"},
    {"bot/BotParts.cpp", ".ur-bot-narrow button.ur-bot-pill", "padding",
     "the pill's border is taken off"},
    {"burner/BurnerParts.cpp", ".ur-bn-sender", "color", "sender circles, as Android's"},
    {"burner/BurnerParts.cpp", ".ur-bn-sender", "background-color", "sender circles, as Android's"},
    {"burner/BurnerParts.cpp", ".ur-bn-sender", "min-", "a sender circle, under an avatar's 40"},
    {"burner/BurnerParts.cpp", ".ur-bn-mailacts", "padding", "16, the circle's 36 and 12"},
    {"burner/BurnerParts.cpp", ".ur-bn-quote", "min-width", "the rule beside a quoted message"},
    {"bot/programs/PlanScreen.cpp", "button.ur-bot-cell", "padding",
     "1 a side: the 2 between a progress bar's segments"},
    {"Kit.cpp", ".ur-sc-field scrollbar", "min-height", "a scroll handle, not a control"},
    {"Kit.cpp", ".ur-sc-badge", "min-width", "8 and its padding: a circle for one digit"},
    // widgets
    {"bot/compute/ComputeScreen.cpp", "SpendChart()", "", "the 2 between a chart's bars"},
    {"KitControls.cpp", "kSegmentGap", "", "the 2 between a progress bar's segments"},
    {"bot/files/GridPart.cpp", "kEdge", "", "a table's cell, as drawn"},
    {"account/AccountParts.cpp", "set_source_rgb", "", "a QR code, black on white in both themes"},
    {"bot/compute/PlanSheet.cpp", "set_source_rgb", "", "a QR code, black on white in both themes"},
    {"bot/files/PdfPart.cpp", "", "colour", "a document's paper, ink and pens"},
    {"bot/files/PicturePart.cpp", "", "colour", "what a person draws on a picture"},
    {"bot/files/DocumentPreviews.cpp", "", "colour", "sample pens"},
};

bool Excepted(const std::string& file, const std::string& selector, const std::string& property) {
  for (const Exception& e : kExceptions) {
    if (file == e.file && selector.find(e.selector) != std::string::npos &&
        property.rfind(e.property, 0) == 0) {
      return true;
    }
  }
  return false;
}

std::string Trimmed(const std::string& text) {
  const size_t from = text.find_first_not_of(" \n\t");
  if (from == std::string::npos) return {};
  return text.substr(from, text.find_last_not_of(" \n\t") - from + 1);
}

std::vector<std::string> Split(const std::string& text, char by) {
  std::vector<std::string> parts;
  size_t from = 0;
  for (size_t i = 0; i <= text.size(); ++i) {
    if (i < text.size() && text[i] != by) continue;
    const std::string part = Trimmed(text.substr(from, i - from));
    if (!part.empty()) parts.push_back(part);
    from = i + 1;
  }
  return parts;
}

bool OnScale(int value) {
  for (const int space : {0, 4, 8, 12, 16, 24, 32}) {
    if (std::abs(value) == space) return true;
  }
  return false;
}

// Whether a colour is written out, in place of a role.
bool NamesAColour(const std::string& text) {
  if (text.find("rgb(") != std::string::npos || text.find("rgba(") != std::string::npos) return true;
  for (size_t at = text.find('#'); at != std::string::npos; at = text.find('#', at + 1)) {
    size_t digits = 0;
    while (at + 1 + digits < text.size() &&
           std::isxdigit(static_cast<unsigned char>(text[at + 1 + digits])) != 0) {
      ++digits;
    }
    if (digits == 6 || digits == 8) return true;
  }
  return false;
}

// What a stylesheet's declaration says that the kit does not.
std::string Stray(const std::string& property, const std::string& value, bool bordered) {
  const auto oneOf = [&](std::initializer_list<const char*> allowed) {
    return std::any_of(allowed.begin(), allowed.end(),
                       [&](const char* one) { return value == one; });
  };
  if (NamesAColour(value)) return "a colour that is no role";
  if (property == "border-radius") {
    // 0 is a square corner: a row in its card, a bar's inner ends
    for (const std::string& corner : Split(value, ' ')) {
      if (corner != "0" && corner != "8px" && corner != "12px" && corner != "999px") {
        return "a radius that is not 8, 12 or full";
      }
    }
  }
  if (property.rfind("padding", 0) == 0 || property.rfind("margin", 0) == 0) {
    for (const std::string& side : Split(value, ' ')) {
      const int size = std::atoi(side.c_str());
      // 6pt is 8 px that grows with the text; a border's width comes off its padding
      if (side == "6pt" || OnScale(size) || (bordered && OnScale(size + 1))) continue;
      return "a space that is not 4, 8, 12, 16, 24 or 32";
    }
  }
  if (property == "min-height" || property == "min-width") {
    if (!oneOf({"0", "1px", "2px", "8px", "12px", "16px", "32px", "36px", "40px", "48px"}) &&
        !(bordered && oneOf({"30px", "34px"}))) {
      return "a height that is no part's";
    }
  }
  if (property == "font-family" &&
      !oneOf({"\"PP Neue Montreal\"", "monospace", "\"ABC Gravity Extended\"",
              "\"ABC Gravity Extra Condensed\"", "\"PP NeueBit\""})) {
    return "a face that is not the kit's";
  }
  return {};
}

struct CssRule {
  std::string selector;
  std::map<std::string, std::string> declarations;
};

// The rules of every stylesheet in a source.
std::vector<CssRule> RulesOf(const std::string& source) {
  std::vector<CssRule> rules;
  for (size_t at = source.find("R\"CSS("); at != std::string::npos;
       at = source.find("R\"CSS(", at + 1)) {
    const size_t from = at + 6;
    const std::string css =
        wiring::BlankComments(source.substr(from, source.find(")CSS\"", from) - from));
    size_t after = 0;
    for (size_t open = css.find('{'); open != std::string::npos; open = css.find('{', after)) {
      const size_t close = css.find('}', open);
      if (close == std::string::npos) break;
      CssRule rule;
      rule.selector = Trimmed(css.substr(after, open - after));
      for (const std::string& line : Split(css.substr(open + 1, close - open - 1), ';')) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        rule.declarations[Trimmed(line.substr(0, colon))] = Trimmed(line.substr(colon + 1));
      }
      rules.push_back(rule);
      after = close + 1;
    }
  }
  return rules;
}

std::map<std::string, std::string> SidecarSources() {
  std::map<std::string, std::string> sources;
  const std::filesystem::path root = std::string(UR_SRC_DIR) + "/sidecar";
  for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
    const std::string extension = entry.path().extension().string();
    if (extension != ".cpp" && extension != ".hpp") continue;
    const std::string name = std::filesystem::relative(entry.path(), root).generic_string();
    sources[name] = wiring::ReadRaw("sidecar/" + name);
  }
  return sources;
}

// The numbers written in a call that spaces or sizes, where nothing is worked out.
std::vector<int> Numbers(const std::string& arguments) {
  std::vector<int> numbers;
  if (arguments.find_first_of("+*/-") != std::string::npos) return numbers;
  const auto word = [](char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
  };
  for (size_t i = 0; i < arguments.size(); ++i) {
    if (std::isdigit(static_cast<unsigned char>(arguments[i])) == 0) continue;
    if (i > 0 && word(arguments[i - 1])) continue;
    numbers.push_back(std::atoi(arguments.c_str() + i));
    while (i + 1 < arguments.size() && word(arguments[i + 1])) ++i;
  }
  return numbers;
}

// The margins, gaps, symbolic icons and colours a source gives its widgets.
std::vector<std::string> StrayWidgets(const std::string& file, const std::string& source) {
  std::vector<std::string> strays;
  // the stylesheets are read as rules
  std::string outside = source;
  for (size_t at = outside.find("R\"CSS("); at != std::string::npos; at = outside.find("R\"CSS(")) {
    outside.erase(at, outside.find(")CSS\"", at) + 5 - at);
  }
  for (const std::string& line : Split(wiring::BlankComments(outside), '\n')) {
    const auto stray = [&](const char* property) {
      if (!Excepted(file, line, property)) strays.push_back(file + ": " + line);
    };
    for (const std::string call :
         {"set_margin(", "set_margin_top(", "set_margin_bottom(", "set_margin_start(",
          "set_margin_end(", "set_spacing(", "set_row_spacing(", "set_column_spacing(",
          "set_top_margin(", "set_bottom_margin(", "set_left_margin(", "set_right_margin(",
          "set_pixel_size(", "Orientation::VERTICAL,", "Orientation::HORIZONTAL,"}) {
      const size_t at = line.find(call);
      if (at == std::string::npos) continue;
      const size_t from = at + call.size();
      size_t to = from;
      for (int depth = 0; to < line.size(); ++to) {
        if (line[to] == '(' || line[to] == '{') ++depth;
        if ((line[to] == ')' || line[to] == '}') && depth-- == 0) break;
      }
      for (const int number : Numbers(line.substr(from, to - from))) {
        const bool icon = call == "set_pixel_size(";
        if (icon ? number == 16 || number == 24 : OnScale(number)) continue;
        stray("size");
      }
    }
    // a named measure is one of them too
    const size_t equals = line.find(" = ");
    if (line.rfind("constexpr int k", 0) == 0 && equals != std::string::npos) {
      const std::string name = line.substr(0, equals);
      for (const char* kind : {"Gap", "Margin", "Inset", "Side", "FieldEdge", "ColumnEdge", "kEdge"}) {
        if (name.find(kind) == std::string::npos) continue;
        for (const int number : Numbers(line.substr(equals + 3, line.find(';') - equals - 3))) {
          if (!OnScale(number)) stray("size");
        }
      }
    }
    const size_t drawn = line.find("set_source_rgb");
    const bool written =
        drawn != std::string::npos &&
        std::isdigit(static_cast<unsigned char>(line[std::min(line.size() - 1, line.find('(', drawn) + 1)]));
    if (written || (line.find('"') != std::string::npos && NamesAColour(line))) stray("colour");
  }
  return strays;
}

}  // namespace

UR_TEST(TheSidecarsStylesheetsTakeTheKitsMeasures) {
  int rules = 0;
  for (const auto& [file, source] : SidecarSources()) {
    for (const CssRule& rule : RulesOf(source)) {
      ++rules;
      const auto& said = rule.declarations;
      const bool bordered = said.count("border") == 1 && said.at("border").rfind("1px", 0) == 0;
      const std::string where = file + " " + rule.selector + ": ";
      for (const auto& [property, value] : said) {
        const std::string stray = Stray(property, value, bordered);
        if (stray.empty() || Excepted(file, rule.selector, property)) continue;
        // a chosen segment lies 4 inside a track of 8 (DESIGNSTYLE "Round corners")
        if (rule.selector == ".ur-sc-segments > button" && property == "border-radius" && value == "4px") continue;
        UR_FAIL(where + property + ": " + value + " is " + stray);
      }
      // the button's face is for a primary's and a secondary's words only
      if (said.count("font-family") == 1 && said.at("font-family") == "\"PP NeueBit\"") {
        for (const std::string& one : Split(rule.selector, ',')) {
          UR_EXPECT_TRUE_MSG(where + "PP NeueBit off a primary or secondary button",
                             one.find(".primary") != std::string::npos ||
                                 one.find(".secondary") != std::string::npos ||
                                 one.find(".response-area button") != std::string::npos);
        }
      }
      if (said.count("font-size") == 0 || Excepted(file, rule.selector, "font-size")) continue;
      const std::string size = said.at("font-size");
      const std::string line = said.count("line-height") == 1 ? said.at("line-height") : "";
      // a calendar's cells take their line from their size
      if (rule.selector == "calendar.ur-bot-day" && size == "10.5pt") continue;
      UR_EXPECT_TRUE_MSG(where + size + " on " + line + " is no type style",
                         std::any_of(std::begin(kType), std::end(kType), [&](const Style& style) {
                           return size == style.size && line == style.line;
                         }));
    }
  }
  UR_EXPECT_TRUE(rules > 100);
}

UR_TEST(TheSidecarsWidgetsTakeTheKitsSpacesAndColours) {
  for (const auto& [file, source] : SidecarSources()) {
    for (const std::string& stray : StrayWidgets(file, source)) UR_FAIL(stray);
    // the shipped screens' type classes are in pixels, which don't grow with the text
    for (const char* shipped : {"\"ur-caption\"", "\"ur-body\"", "\"ur-value\"", "\"ur-row-title\"",
                                "\"ur-row-note\"", "\"ur-quiet-link\"", "\"ur-step-heading\"",
                                "\"dim-label\""}) {
      UR_EXPECT_TRUE_MSG(file + " takes " + shipped + ", not the kit's part",
                         !wiring::Contains(wiring::BlankComments(source), shipped));
    }
  }
}

// The kit's own values, against the guide's tables.
UR_TEST(TheKitHoldsTheGuidesValues) {
  std::map<std::string, std::map<std::string, std::string>> kit;
  for (const CssRule& rule : RulesOf(wiring::ReadRaw("sidecar/Kit.cpp"))) {
    for (const auto& [property, value] : rule.declarations) kit[rule.selector][property] = value;
  }
  struct Value {
    const char* selector;
    const char* property;
    const char* value;
  };
  for (const Value& v : {
           // type
           Value{".ur-sc-title", "font-size", "11.25pt"},
           Value{".ur-sc-title", "font-weight", "bold"},
           Value{".ur-sc-heading", "font-family", "\"ABC Gravity Extended\""},
           Value{".ur-sc-heading", "font-size", "15pt"},
           Value{".ur-sc-heading", "font-weight", "400"},
           Value{".ur-sc-figure", "font-size", "24pt"},
           Value{".ur-sc-body", "font-size", "10.5pt"},
           Value{".ur-sc-detail", "font-size", "9pt"},
           Value{".ur-sc-caption", "font-size", "8.25pt"},
           Value{".ur-sc-code", "font-size", "9.75pt"},
           // heights and corners
           Value{".ur-sc-bar", "min-height", "40px"},
           Value{".ur-sc-row", "min-height", "32px"},
           Value{".ur-sc-row", "padding", "8px 16px"},
           Value{"list.ur-sc-group", "border-radius", "12px"},
           Value{"list.ur-sc-group > row", "border-radius", "0"},
           Value{"list.ur-sc-group > row:first-child", "border-radius", "12px 12px 0 0"},
           Value{"list.ur-sc-group > row:last-child", "border-radius", "0 0 12px 12px"},
           Value{".ur-sc-chip", "border-radius", "8px"},
           Value{".ur-sc-field", "border-radius", "8px"},
           Value{"entry.ur-sc-search", "border-radius", "999px"},
           // the three button weights
           Value{"button.ur-sc-button", "min-height", "36px"},
           Value{"button.ur-sc-button", "border-radius", "12px"},
           Value{"button.ur-sc-button", "font-size", "10.5pt"},
           Value{"button.ur-sc-button", "font-weight", "400"},
           Value{"button.ur-sc-button.primary", "background-color", "$blue"},
           Value{"button.ur-sc-button.primary", "color", "$onFill"},
           Value{"button.ur-sc-button.primary.danger", "background-color", "$danger"},
           Value{"button.ur-sc-button.secondary", "background-color", "transparent"},
           Value{"button.ur-sc-button.secondary", "border", "1px solid $controlLine"},
           Value{"button.ur-sc-button.secondary", "min-height", "34px"},
           Value{"button.ur-sc-button.text", "color", "$blueText"},
           Value{"button.ur-sc-button.text", "border", "none"},
           Value{"button.ur-sc-button:disabled", "opacity", "0.38"},
           // surfaces
           Value{".ur-sc-bar", "background-color", "$rail"},
           Value{".ur-sc-sheet", "background-color", "$raised"},
           Value{"list.ur-sc-group", "background-color", "$card"},
           Value{".ur-sc-sheet list.ur-sc-group", "background-color", "$sheetCard"},
       }) {
    UR_EXPECT_TRUE_MSG(std::string(v.selector) + " " + v.property + " is not " + v.value,
                       kit[v.selector][v.property] == v.value);
  }
  auto& words = kit["button.ur-sc-button.primary, button.ur-sc-button.primary label,\n"
                    "button.ur-sc-button.secondary, button.ur-sc-button.secondary label"];
  UR_EXPECT_TRUE(words["font-family"] == "\"PP NeueBit\"");
  UR_EXPECT_TRUE(words["font-size"] == "18pt");
  UR_EXPECT_TRUE(words["line-height"] == "18pt");
  UR_EXPECT_TRUE(words["font-weight"] == "bold");
  UR_EXPECT_EQ(kGapTight, 8);
  UR_EXPECT_EQ(kGapBlock, 16);
  UR_EXPECT_EQ(kGapSection, 24);
}

// A sheet that gives a secret once waits for its copy before Escape or a click outside
// closes it; the five that do are named here.
UR_TEST(SidecarSheetsHoldWhatTheyGiveOnce) {
  urnw::sidecar::GivenOnce once;
  UR_EXPECT_TRUE(once.mayDismiss());
  once.gives = true;
  UR_EXPECT_FALSE(once.mayDismiss());
  once.taken = true;
  UR_EXPECT_TRUE(once.mayDismiss());

  namespace wiring = urnw::testing::wiring;
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::ReadCode("sidecar/KitControls.cpp"),
      "CloseOnDismiss(*this, {[this] { close(); }, [this] { return once_.mayDismiss(); }});"));
  // the Team's key, the webhook's key, the sync token, the share code, the file link:
  // each sheet says it gives once, and lets go only where the clipboard took it
  for (const auto& [file, sheet] : std::vector<std::pair<const char*, const char*>>{
           {"sidecar/account/TeamAccessScreen.cpp", "form_.sheet()"},
           {"sidecar/account/TeamAuditScreen.cpp", "change_.sheet()"},
           {"sidecar/account/TeamSignInScreen.cpp", "sync_.sheet()"},
           {"sidecar/account/NetworkSharesScreen.cpp", "invite_.sheet()"},
           {"sidecar/account/FileLinks.cpp", "make_->sheet()"}}) {
    const std::string code = wiring::ReadCode(file);
    const std::string gives =
        std::string(file).find("FileLinks") != std::string::npos ? "sheet_" : sheet;
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, gives + ".SetGivesOnce();"));
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(code, std::string(sheet) + ".Taken();"));
  }
  // and a page that says a thing is shown once is one of them
  for (const auto& entry : std::filesystem::recursive_directory_iterator(
           std::string(UR_SRC_DIR) + "/sidecar")) {
    if (entry.path().extension() != ".cpp") continue;
    const std::string file = "sidecar/" + std::filesystem::relative(
                                              entry.path(), std::string(UR_SRC_DIR) + "/sidecar")
                                              .string();
    const std::string code = wiring::ReadCode(file);
    if (wiring::Contains(code, "\"team_secret_once\""))
      UR_EXPECT_TRUE_MSG(file, wiring::Contains(code, ".SetGivesOnce();"));
  }
}
