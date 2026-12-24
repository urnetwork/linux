// Sidecar's Format puts an invisible direction mark before a sentence in Arabic, Persian and
// Hebrew, and its numbers are in the page's own digits. That is for the screen. What is copied,
// saved, put into a field or given to the sdk is made with urnw::Format, or the mark goes with
// it. This reads every source under src/sidecar for text that goes the wrong way: straight from
// the helper, or by a variable of the same block. It doesn't follow a member or a function.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

namespace {

using urnw::testing::wiring::BlankComments;
using urnw::testing::wiring::ReadRaw;

constexpr size_t kNone = std::string::npos;

// What makes text for the screen.
const std::vector<std::string> kDressed = {
    "Format",  "InSentence", "JoinFacts", "InAppDirection", "InOwnDigits", "CountText",
    "AgoText", "DayText",    "MonthText", "TimeText",       "MoneyText",   "StoredSize"};
// Where text leaves it, by the end of the call's name.
const std::vector<std::string> kLeaves = {"CopyText",
                                          "set_initial_name",
                                          "set_current_name",
                                          "g_file_set_contents",
                                          "g_file_set_contents_full",
                                          "replace_contents",
                                          "get_buffer()->set_text",
                                          "composer_.SetText",
                                          "composer().SetText",
                                          "SetDraft"};

bool IsName(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; }

bool EndsWith(const std::string& code, size_t end, const std::string& tail) {
  return end >= tail.size() && code.compare(end - tail.size(), tail.size(), tail) == 0;
}

// The code with its comments and the insides of its strings blank, at the same places.
std::string Bare(const std::string& text) {
  std::string code = BlankComments(text);
  for (size_t i = 0; i < code.size(); ++i) {
    const char quote = code[i];
    if (quote != '"' && (quote != '\'' || (i > 0 && IsName(code[i - 1])))) continue;
    size_t end = i + 1;
    if (quote == '"' && i > 0 && code[i - 1] == 'R') {
      const size_t open = std::min(code.find('(', i), code.size() - 1);
      end = std::min(code.find(")" + code.substr(i + 1, open - i - 1) + "\"", open), code.size());
      end = std::min(code.find('"', end), code.size());
    } else {
      while (end < code.size() && code[end] != quote && code[end] != '\n')
        end += code[end] == '\\' ? 2 : 1;
    }
    for (size_t at = i + 1; at < std::min(end, code.size()); ++at) {
      if (code[at] != '\n') code[at] = ' ';
    }
    i = end;
  }
  return code;
}

// The first of `ends` from `at` on that is in no bracket opened after it.
size_t EndOf(const std::string& code, size_t at, const std::string& ends) {
  int depth = 0;
  for (; at < code.size(); ++at) {
    if (depth == 0 && ends.find(code[at]) != kNone) return at;
    if (code[at] == '(' || code[at] == '[' || code[at] == '{') ++depth;
    if (code[at] == ')' || code[at] == ']' || code[at] == '}') --depth;
    if (depth < 0) return at;
  }
  return code.size();
}

size_t SkipSpace(const std::string& code, size_t at) {
  while (at < code.size() && std::isspace(static_cast<unsigned char>(code[at])) != 0) ++at;
  return at;
}

std::string NameAt(const std::string& code, size_t at) {
  size_t end = at;
  while (end < code.size() && IsName(code[end])) ++end;
  return code.substr(at, end - at);
}

size_t FindName(const std::string& code, const std::string& name, size_t from) {
  for (size_t at = code.find(name, from); at != kNone; at = code.find(name, at + 1)) {
    if ((at == 0 || !IsName(code[at - 1])) &&
        (at + name.size() >= code.size() || !IsName(code[at + name.size()])))
      return at;
  }
  return kNone;
}

// Whether text for the screen is made here: urnw::Format's is not.
bool Dresses(const std::string& part) {
  for (const std::string& name : kDressed) {
    for (size_t at = FindName(part, name, 0); at != kNone; at = FindName(part, name, at + 1)) {
      if (part.compare(at + name.size(), 1, "(") != 0) continue;
      const char before = at == 0 ? ' ' : part[at - 1];
      if (EndsWith(part, at, "sidecar::") || (before != ':' && before != '.' && before != '>'))
        return true;
    }
  }
  return false;
}

// A variable with such text, from its statement to the end of its block.
struct Kept {
  std::string name;
  size_t from = 0;
  size_t to = 0;
};

std::vector<Kept> KeptIn(const std::string& code) {
  std::vector<Kept> kept;
  for (const std::string type : {"string", "ustring", "auto"}) {
    for (size_t at = FindName(code, type, 0); at != kNone; at = FindName(code, type, at + 1)) {
      const size_t start = SkipSpace(code, at + type.size());
      const std::string name = NameAt(code, start);
      const size_t value = SkipSpace(code, start + name.size());
      if (name.empty() || value >= code.size() || (code[value] != '=' && code[value] != '{'))
        continue;
      const size_t end = EndOf(code, value, ";");
      if (Dresses(code.substr(value, end - value)))
        kept.push_back({name, end, EndOf(code, end, "")});
    }
  }
  return kept;
}

// The places where text for the screen leaves it, each as "line N".
std::vector<std::string> Leaving(const std::string& source) {
  const std::string code = Bare(source);
  const std::vector<Kept> kept = KeptIn(code);
  std::vector<std::string> found;
  const auto check = [&](size_t from, size_t to) {
    const std::string part = code.substr(from, to - from);
    const bool leaves =
        Dresses(part) || std::any_of(kept.begin(), kept.end(), [&](const Kept& each) {
          return from >= each.from && from < each.to && FindName(part, each.name, 0) != kNone;
        });
    if (!leaves) return;
    const auto above = std::count(code.begin(), code.begin() + static_cast<long>(from), '\n');
    const std::string line = "line " + std::to_string(above + 1);
    if (found.empty() || found.back() != line) found.push_back(line);
  };
  for (size_t at = code.find('('); at != kNone; at = code.find('(', at + 1)) {
    const bool leaves = std::any_of(kLeaves.begin(), kLeaves.end(), [&](const std::string& name) {
      return EndsWith(code, at, name) && (at == name.size() || !IsName(code[at - name.size() - 1]));
    });
    if (leaves) check(at + 1, EndOf(code, at + 1, ")"));
  }
  // [captures](const Controller& c) { c.send(words); }
  for (size_t at = code.find("](const "); at != kNone; at = code.find("](const ", at + 1)) {
    const size_t close = EndOf(code, at + 2, ")");
    size_t start = close;
    while (start > at && IsName(code[start - 1])) --start;
    const std::string name = code.substr(start, close - start);
    const size_t open = code.find_first_of("{;", close);
    if (name.empty() || code[start - 1] != ' ' || !EndsWith(code, start - 1, "&") ||
        open == kNone || code[open] != '{')
      continue;
    const size_t end = EndOf(code, open + 1, "");
    bool calls = false;
    for (size_t use = FindName(code, name, open); use < end; use = FindName(code, name, use + 1)) {
      size_t method = use + name.size();
      if (code.compare(method, 1, ".") != 0) continue;
      method += 1 + NameAt(code, method + 1).size();
      if (code.compare(method, 1, "(") != 0) continue;
      calls = true;
      check(method + 1, EndOf(code, method + 1, ")"));
    }
    const size_t captures = code.rfind('[', at);
    if (calls && captures != kNone) check(captures + 1, at);
  }
  return found;
}

}  // namespace

UR_TEST(SidecarTextForTheScreenStaysOnIt) {
  const std::filesystem::path root = std::filesystem::path(UR_SRC_DIR) / "sidecar";
  size_t sources = 0;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
    const std::string kind = entry.path().extension().string();
    if (kind != ".cpp" && kind != ".hpp") continue;
    ++sources;
    const std::string file = std::filesystem::relative(entry.path(), UR_SRC_DIR).string();
    for (const std::string& line : Leaving(ReadRaw(file))) {
      UR_EXPECT_TRUE_MSG(file + " " + line + ": make this text with urnw::Format", false);
    }
  }
  UR_EXPECT_TRUE(sources > 50);
}

UR_TEST(SidecarTextForTheScreenIsFoundWhereItLeaves) {
  for (const std::string wrong : {
           R"(CopyText(*this, Format(T_("a", "On {}"), day));)",
           R"(void F() { const std::string line = quoted ? "x" : Format(T_("a", "{}:"), who);
                Act([line](const Compose& compose) { compose.setQuoteLine(line); }); })",
           R"(void F() { const std::string note =
                Format(T_("a", "Old password (till {}:"), day);
                act_([note](const Category& category) { category.rotatePassword(note); }); })",
           R"(Act([](const Controller& c) { c.send(JoinFacts({a, b})); });)",
           R"(Act([said = sidecar::Format(T_("a", "{}"), who)](const auto& c) { c.send(said); });)",
           R"(text_.get_buffer()->set_text(InSentence(name));)",
           R"(foot_->composer().SetText(Format(T_("a", "@{}"), name));)",
       }) {
    UR_EXPECT_TRUE_MSG(wrong, Leaving(wrong).size() == 1);
  }
  for (const std::string right : {
           R"(CopyText(*this, urnw::Format(T_("a", "On {}"), day));)",
           R"(Act([text](const Controller& c) { c.send(text); }); note_->set_text(Format(a, b));)",
           R"(void F() { { const std::string text = Format(a, b); note_->set_text(text); }
                Act([text = typed()](const Controller& c) { c.send(text); }); })",
           R"(rows_.Show([](Row& row) { row.SetTitle(Format(a, b)); });)",
           R"(// CopyText(*this, Format(a, b));)",
           R"(CopyText(*this, "Format(a) b");)",
       }) {
    UR_EXPECT_TRUE_MSG(right, Leaving(right).empty());
  }
}
