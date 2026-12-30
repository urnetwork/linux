// The screens from before the sidecar, held to mmm/DESIGNSTYLE.md: their
// stylesheets and their spacing take the guide's sizes, weights, corners,
// spaces and colour roles (SidecarKitTest holds the sidecar's own). A stray
// value fails anywhere in src/; what stays outside is named here with why.
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

// every source beside the sidecar's own folders
std::vector<std::string> OlderSources() {
  std::vector<std::string> names;
  for (const auto& entry : std::filesystem::directory_iterator(UR_SRC_DIR)) {
    const std::string ext = entry.path().extension().string();
    if (entry.is_regular_file() && (ext == ".cpp" || ext == ".hpp")) {
      names.push_back(entry.path().filename().string());
    }
  }
  return names;
}

struct Rule {
  std::string selector;
  std::string property;
  std::string value;
  bool outlined = false;  // the rule draws a border
};

std::string Squeeze(const std::string& text) {
  std::string out;
  for (const char c : text) {
    if (std::isspace(static_cast<unsigned char>(c))) {
      if (!out.empty() && out.back() != ' ') out += ' ';
    } else {
      out += c;
    }
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

// the declarations of every raw string that reads as a stylesheet
std::vector<Rule> Declarations(const std::string& source) {
  std::vector<Rule> rules;
  for (size_t at = source.find("R\""); at != std::string::npos; at = source.find("R\"", at + 2)) {
    const size_t open = source.find('(', at);
    if (open == std::string::npos) break;
    const std::string close = ")" + source.substr(at + 2, open - at - 2) + "\"";
    const size_t end = source.find(close, open);
    if (end == std::string::npos) break;
    std::string css = source.substr(open + 1, end - open - 1);
    for (size_t c = css.find("/*"); c != std::string::npos; c = css.find("/*")) {
      const size_t stop = css.find("*/", c + 2);
      css.erase(c, stop == std::string::npos ? std::string::npos : stop + 2 - c);
    }
    for (size_t brace = css.find('{'), from = 0; brace != std::string::npos; brace = css.find('{', from)) {
      const size_t shut = css.find('}', brace);
      if (shut == std::string::npos) break;
      const std::string selector = Squeeze(css.substr(from, brace - from));
      const std::string body = css.substr(brace + 1, shut - brace - 1);
      const bool outlined = std::regex_search(Squeeze(body), std::regex("border: [12]px"));
      std::istringstream declarations(body);
      for (std::string one; std::getline(declarations, one, ';');) {
        const size_t colon = one.find(':');
        if (colon == std::string::npos) continue;
        rules.push_back({selector, Squeeze(one.substr(0, colon)), Squeeze(one.substr(colon + 1)), outlined});
      }
      from = shut + 1;
    }
    at = end;
  }
  return rules;
}

const std::set<int> kSpaces = {0, 4, 8, 12, 16, 24, 32};

// why a declaration may stand outside, or empty
bool Excepted(const std::string& file, const Rule& rule) {
  // the referral panel and its celebration keep their own golds
  if (file == "ReferralPanel.cpp" && rule.value.find('#') != std::string::npos) return true;
  // another brand's surface stays white with black words in both schemes
  if (rule.selector.find("ur-sso-btn") != std::string::npos && rule.value.find('#') != std::string::npos) return true;
  // the two status dots are marks drawn as a glyph, not words
  if (rule.selector.rfind(".ur-key-dot-", 0) == 0 && rule.property == "font-size") return true;
  // DESIGNSTYLE "Controls" gives these measures: a check box's corner of 4, the slider's thumb
  // of 16 centred on its track of 4, the ring of 16 that stands in a switch of 20
  if (rule.selector == "checkbutton > check" && rule.value == "4px") return true;
  if (rule.selector == "scale > trough > slider" && rule.value == "-6px") return true;
  if (rule.selector.find("switch.ur-busy > slider") != std::string::npos && rule.value == "2px") return true;
  return false;
}

std::string Stray(const Rule& rule) {
  const std::string& property = rule.property;
  const std::string& value = rule.value;
  static const std::regex colour("#[0-9a-fA-F]{3,8}\\b|rgba?\\(");
  if (std::regex_search(value, colour)) return "a colour that is no role";
  if (property == "font-size") {
    static const std::set<std::string> sizes = {"8.25pt", "9pt", "9.75pt", "10.5pt",
                                                "11.25pt", "15pt", "18pt", "24pt"};
    if (sizes.count(value) == 0) return "a size that is not the guide's, in points";
  }
  if (property == "font-weight" && value != "400" && value != "normal" && value != "bold") {
    return "a weight that is not Regular or Bold";
  }
  if (property == "border-radius") {
    // 0 is a square corner; a chosen segment lies 4 inside a track of 8
    if (value == "4px" && rule.selector == ".linked > button") return "";
    std::istringstream corners(value);
    for (std::string corner; corners >> corner;) {
      if (corner != "0" && corner != "8px" && corner != "12px" && corner != "999px") {
        return "a radius that is not 8, 12 or full";
      }
    }
  }
  if (property.rfind("padding", 0) == 0 || property.rfind("margin", 0) == 0) {
    static const std::regex length("(\\d+)px");
    for (std::sregex_iterator it(value.begin(), value.end(), length), none; it != none; ++it) {
      const int px = std::stoi((*it)[1]);
      // 3 is 4 and 15 is 16 less an outline's own width
      if (kSpaces.count(px) == 0 && !(rule.outlined && kSpaces.count(px + 1) == 1)) return "a space outside the guide's";
    }
  }
  return "";
}

}  // namespace

UR_TEST(TheOlderScreensStylesheetsTakeTheGuidesValues) {
  int declarations = 0;
  for (const std::string& file : OlderSources()) {
    for (const Rule& rule : Declarations(wiring::ReadRaw(file))) {
      ++declarations;
      const std::string stray = Stray(rule);
      if (stray.empty() || Excepted(file, rule)) continue;
      UR_FAIL(file + " " + rule.selector + ": " + rule.property + ": " + rule.value + " is " + stray);
    }
  }
  UR_EXPECT_TRUE(declarations > 500);
}

UR_TEST(TheOlderScreensSpacingTakesTheGuidesSpaces) {
  // margins and spacings written as numbers, and the named inner measures
  static const std::regex call(
      "(?:set_margin(?:_[a-z]+)?|set_(?:row_|column_)?spacing)\\((\\d+)\\)|Gtk::Orientation::[A-Z]+, (\\d+)\\)");
  static const std::regex named(
      "constexpr (?:int|double) (k\\w*(?:Gap|Pad|Inset|Spacing)\\w*) *= *(\\d+(?:\\.\\d+)?);");
  int seen = 0;
  for (const std::string& file : OlderSources()) {
    const std::string code = wiring::ReadCode(file);
    for (std::sregex_iterator it(code.begin(), code.end(), call), none; it != none; ++it) {
      ++seen;
      const int px = std::stoi((*it)[1].matched ? (*it)[1] : (*it)[2]);
      if (kSpaces.count(px) == 0) UR_FAIL(file + ": " + it->str() + " is a space outside the guide's");
    }
    for (std::sregex_iterator it(code.begin(), code.end(), named), none; it != none; ++it) {
      const double px = std::stod((*it)[2]);
      // 2 is the gap between a bar's segments; 36 an icon and its gap
      if (kSpaces.count(static_cast<int>(px)) == 0 && px != 2 && px != 36) {
        UR_FAIL(file + ": " + (*it)[1].str() + " = " + (*it)[2].str() + " is a space outside the guide's");
      }
    }
  }
  UR_EXPECT_TRUE(seen > 300);
}
