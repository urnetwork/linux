// How the kit lays things out, apart from how it draws them: plain functions of a
// count, a width or a font size. Every app gives the same answers for the same
// inputs, held to one file of vectors, Android's kit-vectors.json, which
// tests/SidecarKitTest.cpp runs from its copy in tests/fixtures. What a screen
// shows and allows is its Go controller's to decide, never a rule here.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "DisplayText.hpp"

namespace urnw::sidecar {

// A sheet that gives a key, a code or a link that nothing shows again. Until it was
// copied only its visible button closes it: an Escape or a click outside would lose it
// for good (DESIGNSTYLE "Dialogs close with a click outside or Escape" names this
// exception).
struct GivenOnce {
  bool gives = false;
  bool taken = false;
  bool mayDismiss() const { return !gives || taken; }
};

// What the rules are held to.
struct KitSettings {
  // the most a list, a graph or a count shows whole on every window
  int64_t smallCount = 12;
  // the most it shows grouped; past it, a summary with filters, search and pages
  int64_t mediumCount = 100;
  // the most steps a progress bar draws apart, one segment each
  size_t segmentCount = 12;
  // the text scale from which a title may take a second line
  double largeFontScale = 1.3;
  // the most of a row's width its end takes before it goes under the title
  double endShare = 0.4;
  // the actions in view on a row or a card; the rest go in its menu
  size_t actionCount = 2;
};

// ---- size tiers --------------------------------------------------------------

enum class Tier { Empty, Small, Medium, Large };

// The form of a list of `count` things: what the person may see, across pages,
// before a search or a filter.
inline Tier TierOf(int64_t count, const KitSettings& settings = {}) {
  if (count <= 0) return Tier::Empty;
  if (count <= settings.smallCount) return Tier::Small;
  if (count <= settings.mediumCount) return Tier::Medium;
  return Tier::Large;
}

// What the folding of a list needs to know of one of its groups.
struct GroupInfo {
  std::string key;  // stable while the group's rows change
  int64_t count = 0;
  bool urgent = false;    // something in it waits on the person or failed
  bool selected = false;  // it holds the row whose detail is open
};

// Whether a group's name opens and closes it: only in a narrow pane, and only
// past the small tier.
inline bool GroupsFold(Tier tier, bool wide) {
  return !wide && (tier == Tier::Medium || tier == Tier::Large);
}

// The keys of the groups whose rows show; the others show their name and count.
// What the person opened or closed (`chosen`) wins over all but the group with
// the open row, so a smaller window never hides what the person reads.
inline std::set<std::string> OpenGroups(const std::vector<GroupInfo>& groups, Tier tier, bool wide,
                                        const std::map<std::string, bool>& chosen = {}) {
  const GroupInfo* first = nullptr;
  for (const GroupInfo& group : groups) {
    if (group.count <= 0) continue;
    if (!first || (group.urgent && !first->urgent)) first = &group;
  }
  std::set<std::string> open;
  for (const GroupInfo& group : groups) {
    if (group.count <= 0) continue;
    const auto choice = chosen.find(group.key);
    if (group.selected || !GroupsFold(tier, wide) ||
        (choice != chosen.end() ? choice->second : group.urgent || &group == first)) {
      open.insert(group.key);
    }
  }
  return open;
}

// The share of a strip each count takes, in order, summing to 1. A state with
// anything in it keeps at least `least`, so one failure among thousands shows.
inline std::vector<double> StripShares(const std::vector<int64_t>& counts, double least = 0.02) {
  double total = 0;
  for (const int64_t count : counts) total += static_cast<double>(std::max<int64_t>(count, 0));
  std::vector<double> shares(counts.size(), 0);
  if (total <= 0) return shares;
  double sum = 0;
  for (size_t i = 0; i < counts.size(); ++i) {
    if (counts[i] <= 0) continue;
    shares[i] = std::max(static_cast<double>(counts[i]) / total, least);
    sum += shares[i];
  }
  for (double& share : shares) share /= sum;
  return shares;
}

// ---- a page's column -----------------------------------------------------------

enum class Block { Title, Card, Note, Other };

// The space between two blocks of a page, in pixels.
inline constexpr int kGapTight = 8;
inline constexpr int kGapBlock = 16;
inline constexpr int kGapSection = 24;

// The space above `next`: a section stands apart, its title and a note keep to
// their card.
inline int GapBefore(std::optional<Block> previous, Block next) {
  if (!previous) return 0;
  if (next == Block::Title) return kGapSection;
  if (*previous == Block::Title || next == Block::Note) return kGapTight;
  return kGapBlock;
}

// Whether a row's end stands beside its start or goes whole under it. Widths in
// one unit, measured unwrapped.
inline bool EndGoesUnder(double start, double end, double gap, double width,
                         const KitSettings& settings = {}) {
  return start + gap + end > width && end > width * settings.endShare;
}

inline int TitleLines(double fontScale, const KitSettings& settings = {}) {
  return settings.largeFontScale <= fontScale ? 2 : 1;
}

// Whether a choice of options fits one row of equal segments; else it is a list.
inline bool ChoiceFits(const std::vector<double>& optionWidths, double width) {
  if (optionWidths.empty()) return false;
  const double widest = *std::max_element(optionWidths.begin(), optionWidths.end());
  return widest * static_cast<double>(optionWidths.size()) <= width;
}

// How many of `count` actions show, in their order; the rest are in a menu.
inline size_t ActionsShown(size_t count, const KitSettings& settings = {}) {
  return std::min(count, settings.actionCount);
}

// ---- progress ------------------------------------------------------------------

// One step's part of a bar: how much is filled, and how much of that failed.
struct ProgressPart {
  double filled = 0;
  double failed = 0;
};

struct ProgressBar {
  enum class Form {
    Segments,    // one for each step of a short plan
    Filled,      // one bar for a count, or for a plan too long for segments
    Indefinite,  // open-ended work: still stripes
  };
  Form form = Form::Indefinite;
  std::vector<ProgressPart> parts;  // one for Filled, none for Indefinite

  // the filled and the failed share of the whole bar
  ProgressPart Share() const {
    ProgressPart sum;
    for (const ProgressPart& part : parts) {
      sum.filled += part.filled;
      sum.failed += part.failed;
    }
    if (!parts.empty()) {
      sum.filled /= static_cast<double>(parts.size());
      sum.failed /= static_cast<double>(parts.size());
    }
    return sum;
  }
};

inline ProgressPart CleanPart(ProgressPart part) {
  const double filled = std::isfinite(part.filled) ? std::clamp(part.filled, 0.0, 1.0) : 0;
  const double failed = std::isfinite(part.failed) ? std::clamp(part.failed, 0.0, filled) : 0;
  return {filled, failed};
}

// The bar of a plan, each step counting as one.
inline ProgressBar ProgressOfSteps(std::vector<ProgressPart> parts,
                                   const KitSettings& settings = {}) {
  if (parts.empty()) return {};
  for (ProgressPart& part : parts) part = CleanPart(part);
  ProgressBar bar{ProgressBar::Form::Segments, std::move(parts)};
  if (bar.parts.size() <= settings.segmentCount) return bar;
  return {ProgressBar::Form::Filled, {bar.Share()}};
}

// The bar of a count: finished work is done and failed. No total is no bar to fill.
inline ProgressBar ProgressOfCount(int64_t done, int64_t failed, int64_t total) {
  if (total <= 0) return {};
  const double all = static_cast<double>(total);
  return {ProgressBar::Form::Filled,
          {CleanPart({(static_cast<double>(done) + static_cast<double>(failed)) / all,
                      static_cast<double>(failed) / all})}};
}

// ---- words ---------------------------------------------------------------------

// Whether the app's language is read from the right. The shell says so once.
inline bool& ReadsFromRight() {
  static bool fromRight = false;
  return fromRight;
}

// The zero of the digits that the person's language writes its numbers with, "" for
// Latin digits. The shell says so once.
inline std::string& OwnZero() {
  static std::string zero;
  return zero;
}

// A number the app writes, in those digits, so that a page has one kind. Never an id, an
// address or a code: a person compares or types those as they are.
inline std::string InOwnDigits(const std::string& number) {
  const std::string& zero = OwnZero();
  if (zero.empty()) return number;
  std::string own;
  for (const char digit : number) {
    if (digit < '0' || '9' < digit) {
      own += digit;
    } else {
      own += zero;
      own.back() = static_cast<char>(own.back() + (digit - '0'));
    }
  }
  return own;
}

// How a month and its year are written, for g_date_time_format, by the locale the
// month's name comes from. The C library has no form for the two.
inline const char* MonthPattern(const std::string& locale) {
  const std::string language = locale.substr(0, 2);
  if (language == "es" || language == "pt") return "%OB de %Y";
  if (language == "ja" || language == "zh") return "%Y年%-m月";
  if (language == "ko") return "%Y년 %-m월";
  if (language == "ru") return "%OB %Y г.";
  if (language == "uk") return "%OB %Y р.";
  if (language == "vi") return "%OB năm %Y";
  return "%OB %Y";
}

inline std::string CountText(int64_t count) { return InOwnDigits(std::to_string(count)); }

// Whether the first letter of a text is of a script read from the right.
inline bool StartsFromRight(const std::string& text) {
  for (size_t i = 0; i < text.size();) {
    const unsigned char lead = static_cast<unsigned char>(text[i]);
    const size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
    uint32_t letter = length == 1 ? lead : lead & (0x7Fu >> length);
    for (size_t k = 1; k < length && i + k < text.size(); ++k)
      letter = letter << 6 | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
    i += length;
    if (letter < 0xC0 ? std::isalpha(static_cast<int>(letter < 0x80 ? letter : 0)) != 0
                      : letter < 0x2000 || 0x2C00 <= letter) {
      return (0x590 <= letter && letter < 0x900) || (0xFB1D <= letter && letter < 0xFE00) ||
             (0xFE70 <= letter && letter < 0xFF00) || (0x10800 <= letter && letter < 0x11000) ||
             (0x1E800 <= letter && letter < 0x1F000);
    }
  }
  return false;
}

// The app's own sentence, read in the app's direction whichever letters it begins with.
// GTK takes the direction from the first letter, even from a name or a size inside
// InSentence, and would turn the whole sentence around it.
inline std::string InAppDirection(const std::string& sentence) {
  if (sentence.empty()) return sentence;
  if (ReadsFromRight()) return "\u200F" + sentence;
  return StartsFromRight(sentence) ? "\u200E" + sentence : sentence;
}

// A sentence that is one fact of several in a line has no full stop there.
inline std::string WithoutFullStop(std::string sentence) {
  for (const std::string_view stop : {".", "\u3002", "\u0964"}) {
    if (sentence.size() < stop.size()) continue;
    if (sentence.compare(sentence.size() - stop.size(), stop.size(), stop) != 0) continue;
    sentence.resize(sentence.size() - stop.size());
    break;
  }
  return sentence;
}

// The facts of a row's one supporting line, the blank ones left out:
// "This device · 9 min. ago". Empty for none. The line is the app's own sentence. Read
// from the right, each fact is on its own, or a Latin name takes the time beside it. Beside
// digits whose zero is a dot itself, a comma stands between them: "1 · 2" read as 102.
inline std::string JoinFacts(const std::vector<std::string>& facts) {
  const bool fromRight = ReadsFromRight();
  std::string line;
  for (const std::string& fact : facts) {
    if (fact.find_first_not_of(" \t") == std::string::npos) continue;
    if (!line.empty()) line += OwnZero().empty() ? " · " : "\u060C ";
    line += fromRight ? "\u2068" + fact + "\u2069" : fact;
  }
  return InAppDirection(line);
}

// A value inside a sentence (a name, a size, a code), read in its own direction:
// "1.20 GiB" keeps its order in a right-to-left sentence, and a name from another
// person or machine reorders nothing around it.
inline std::string InSentence(const std::string& value) {
  const std::string shown = SanitizeExternalDisplayText(value);
  return shown.empty() ? shown : "\u2068" + shown + "\u2069";
}

// How exact an amount of money is.
enum class Money {
  Balance,  // to the cent, and never a small amount as zero: "< $0.01"
  Price,    // to the cent, to four places under one
  Exact,    // what an approval or a receipt charges: every digit there is
};

// How a locale writes an amount of dollars.
struct MoneyShape {
  std::string decimal = ".";
  std::string group = ",";
  bool symbolFirst = true;
  bool spaced = false;
};

// USD from billionths of a dollar, rounded half up.
inline std::string FormatMoney(int64_t nanoUsd, Money form, const MoneyShape& shape = {}) {
  constexpr int kDigits = 9;
  const bool negative = nanoUsd < 0;
  const uint64_t amount = negative ? 0 - static_cast<uint64_t>(nanoUsd) : static_cast<uint64_t>(nanoUsd);
  int places = 2;
  if (form == Money::Price && amount < 10'000'000) places = 4;  // under a cent
  if (form == Money::Exact) places = kDigits;
  uint64_t unit = 1;
  for (int i = places; i < kDigits; ++i) unit *= 10;
  uint64_t rounded = (amount + unit / 2) / unit;  // in units of the last place
  const bool tooSmall = amount != 0 && rounded == 0;
  if (tooSmall) rounded = 1;
  uint64_t scale = 1;
  for (int i = 0; i < places; ++i) scale *= 10;
  std::string fraction = std::to_string(rounded % scale);
  fraction.insert(0, static_cast<size_t>(places) - fraction.size(), '0');
  while (fraction.size() > 2 && fraction.back() == '0') fraction.pop_back();
  std::string whole = std::to_string(rounded / scale);
  for (size_t at = whole.size(); at > 3;) whole.insert(at -= 3, shape.group);
  const std::string number = whole + shape.decimal + fraction;
  const std::string space = shape.spaced ? "\u00a0" : "";
  const std::string text = (negative ? "-" : "") + (shape.symbolFirst ? "$" + space + number
                                                                      : number + space + "$");
  if (!tooSmall) return text;
  return (negative ? "> " : "< ") + text;
}

// The size of what is stored, in the units its caps are set in: 1 GB is a billion
// bytes. One decimal under a hundred, and none that is zero.
inline std::string FormatStoredSize(int64_t byteCount, const std::string& decimal = ".") {
  static constexpr const char* kUnits[] = {"B", "kB", "MB", "GB", "TB"};
  const int64_t count = byteCount < 0 ? 0 : byteCount;
  size_t unit = 0;
  int64_t scale = 1;
  // what would round to a thousand of a unit is one of the next
  while (unit + 1 < std::size(kUnits) && count >= scale * 1000 - scale / 2) {
    scale *= 1000;
    ++unit;
  }
  const std::string name = std::string("\u00a0") + kUnits[unit];
  const int64_t whole = (count + scale / 2) / scale;
  if (unit == 0 || count >= scale * 100 - scale / 20) return std::to_string(whole) + name;
  const int64_t tenth = scale / 10;
  const int64_t tenths = (count + tenth / 2) / tenth;
  std::string text = std::to_string(tenths / 10);
  if (tenths % 10 != 0) text += decimal + std::to_string(tenths % 10);
  return text + name;
}

}  // namespace urnw::sidecar
