// What Burner's screens work out for themselves, and it is only how to draw: the
// parts of a route's argument, the rows of a card that change between two
// snapshots, the day a row of mail stands under, and which words go with an id of
// the sdk's. What is shown, allowed or refused is its controller's to say.
//
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/ListWindow.hpp"
#include "sidecar/StateWords.hpp"

namespace urnw::sidecar::burner {

// ---- places ----------------------------------------------------------------------

// Burner's screens, by their DESIGN-UI.md ids, and by a name of their own where the
// design gives none.
namespace place {
inline constexpr const char* kAllInboxes = "B3";
inline constexpr const char* kInbox = "B4";     // address, and a group's repo
inline constexpr const char* kSearch = "B5";    // address, category, repo
inline constexpr const char* kCategory = "B6";  // label, and "add" for a new login
inline constexpr const char* kNewCategory = "B8";
inline constexpr const char* kIndexer = "B10";
inline constexpr const char* kMessage = "B12";        // the message's id
inline constexpr const char* kCategoryInbox = "B14";  // label
inline constexpr const char* kNewGroup = "B15";
inline constexpr const char* kGroup = "B16";      // address
inline constexpr const char* kMailTools = "B18";  // address, and a group's repo
inline constexpr const char* kRules = "B18-rules";
inline constexpr const char* kSpam = "B18-spam";
inline constexpr const char* kForwarding = "B18-forwarding";
inline constexpr const char* kRecords = "B21";
inline constexpr const char* kBrowsers = "browsers";
inline constexpr const char* kCleanup = "B23";  // "spam" for the senders of Spam
inline constexpr const char* kBlocked = "B25";  // the filter it opens on
inline constexpr const char* kBlockSender = "B26";          // a message's id
inline constexpr const char* kChangeSender = "B25-change";  // a decision's key, its choice
inline constexpr const char* kCompose = "compose";          // the address it goes out from
inline constexpr const char* kReply = "reply";              // a message's id
inline constexpr const char* kForward = "forward";
inline constexpr const char* kFromLink = "from-link";  // a message's id, its link's number
inline constexpr const char* kKept = "kept";           // its key in the Outbox
inline constexpr const char* kOutbox = "outbox";
inline constexpr const char* kQuickLogin = "quick-login";
inline constexpr const char* kPasskey = "passkey";  // a login's key
}  // namespace place

// The parts of a route's one argument, a line each. None of them has a line break:
// they are addresses, labels, ids and keys.
inline std::string JoinParts(const std::vector<std::string>& parts) {
  std::string argument;
  for (size_t i = 0; i < parts.size(); ++i) argument += (i ? "\n" : "") + parts[i];
  while (!argument.empty() && argument.back() == '\n') argument.pop_back();
  return argument;
}

// The part at `index`, "" where the argument has none.
inline std::string PartOf(const std::string& argument, size_t index) {
  size_t from = 0;
  for (; index > 0; --index) {
    const size_t end = argument.find('\n', from);
    if (end == std::string::npos) return {};
    from = end + 1;
  }
  return argument.substr(from, argument.find('\n', from) - from);
}

// ---- text of others ----------------------------------------------------------------

// Which way the letters of a text read. A code or a phone number has none, and in an app
// or a mail read from the right its groups would change places: "418 302" as "302 418".
struct Letters {
  bool left = false;
  bool right = false;   // or digits of a script that writes them from the right
  bool digits = false;  // 0 to 9
};
inline Letters LettersOf(const std::string& text) {
  Letters found;
  for (size_t i = 0; i < text.size();) {
    const auto lead = static_cast<unsigned char>(text[i]);
    const size_t length = lead < 0xC0 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
    char32_t letter = length == 1 ? lead : lead & (0x7Fu >> length);
    for (size_t k = 1; k < length && i + k < text.size(); ++k) {
      letter = letter << 6 | (static_cast<unsigned char>(text[i + k]) & 0x3Fu);
    }
    i += length;
    const auto within = [letter](char32_t first, char32_t last) {
      return first <= letter && letter <= last;
    };
    if (letter < 0x80) {
      found.digits = found.digits || within('0', '9');
      found.left = found.left || within('a', 'z') || within('A', 'Z');
    } else if (within(0x590, 0x8FF) || within(0xFB1D, 0xFDFF) || within(0xFE70, 0xFEFE) ||
               within(0x10800, 0x10FFF) || within(0x1E800, 0x1EFFF)) {
      found.right = true;
    } else if (letter < 0xC0 || letter == 0xD7 || letter == 0xF7 || within(0x300, 0x36F) ||
               within(0x2000, 0x2BFF) || within(0x3000, 0x3020) || within(0xFE00, 0xFE0F) ||
               within(0x1F000, 0x1FAFF)) {
      // marks, spaces, currencies and pictures say nothing of a side
    } else {
      found.left = true;
    }
  }
  return found;
}
inline bool OnlyDigits(const std::string& text) {
  const Letters letters = LettersOf(text);
  return letters.digits && !letters.left && !letters.right;
}

// What somebody wrote, for a label of its own that nobody can select from: digits alone
// read from the left there too.
inline std::string TheirText(const std::string& words) {
  const std::string shown = SanitizeExternalDisplayText(words);
  return OnlyDigits(shown) ? "\u2066" + shown + "\u2069" : shown;
}

// The lines of a text that is written in parts, in labels one under the other: those of
// digits alone apart from the rest, since a label reads from one side.
struct TextRun {
  bool digits = false;
  std::vector<std::pair<size_t, std::string>> pieces;  // of which part, and its words
};
inline std::vector<TextRun> RunsOf(const std::vector<std::string>& parts) {
  std::vector<TextRun> lines(1);
  for (size_t part = 0; part < parts.size(); ++part) {
    for (size_t from = 0;;) {
      const size_t end = parts[part].find('\n', from);
      const std::string words = parts[part].substr(from, end - from);
      if (!words.empty()) lines.back().pieces.push_back({part, words});
      if (end == std::string::npos) break;
      lines.emplace_back();
      from = end + 1;
    }
  }
  std::vector<TextRun> runs;
  for (TextRun& line : lines) {
    std::string words;
    for (const auto& piece : line.pieces) words += piece.second;
    const Letters letters = LettersOf(words);
    line.digits = letters.digits && !letters.left && !letters.right;
    const bool says = letters.digits || letters.left || letters.right;
    // a blank line stays with what is over it
    if (runs.empty() || (says && line.digits != runs.back().digits)) {
      runs.push_back(std::move(line));
      continue;
    }
    TextRun& run = runs.back();
    if (run.pieces.empty()) {
      run.pieces.push_back({0, "\n"});
    } else {
      run.pieces.back().second += "\n";
    }
    run.pieces.insert(run.pieces.end(), line.pieces.begin(), line.pieces.end());
  }
  return runs;
}

// Words that somebody wrote, which may read the other way: they move nothing around them,
// and stay one line.
inline std::string WrittenText(const std::string& words) {
  std::string shown = SanitizeExternalDisplayText(words);
  std::replace_if(shown.begin(), shown.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
  return shown.empty() ? shown : "\u2068" + shown + "\u2069";
}

// Lines in one label, all from the side the app reads from, whichever way each reads.
inline std::string LinesText(const std::vector<std::string>& lines, bool rightToLeft) {
  std::string text;
  for (const std::string& line : lines) {
    if (line.empty()) continue;
    text += (text.empty() ? "" : "\n") + std::string(rightToLeft ? "\u200f" : "\u200e") + line;
  }
  return text;
}

// An address, a domain or a code: read left to right in every language, and it
// moves nothing around it. One longer than its line goes on after the @ or before a
// dot, never at a hyphen, so that no part looks like all of it. For drawing alone: what
// is copied is the address itself.
inline std::string AddressText(const std::string& address) {
  const std::string shown = SanitizeExternalDisplayText(address);
  if (shown.empty()) return shown;
  constexpr const char* kMayBreak = "\u200B";
  constexpr const char* kNoBreak = "\u2060";
  std::string text = "\u2066";
  for (size_t i = 0; i < shown.size(); ++i) {
    const char letter = shown[i];
    const bool last = i + 1 == shown.size();
    if (letter == '.' && i > 0) text += kMayBreak;
    text += letter;
    if (last || letter == '.') continue;
    if (letter == '@' && i > 0) {
      text += kMayBreak;
    } else if (letter == '-' || letter == '/' || letter == '+') {
      text += kNoBreak;
    }
  }
  return text + "\u2069";
}

// What an inbox is called: the name it was given, or its address.
inline std::string CalledText(const std::string& name) {
  return name.find('@') == std::string::npos ? InSentence(name) : AddressText(name);
}

// "a, b, +3": the names there is room for and how many more.
inline std::string NamesText(const std::vector<std::string>& names, int64_t more) {
  const std::string comma = OwnZero().empty() ? ", " : "\u060C ";
  std::string text;
  for (const std::string& name : names) {
    if (name.empty()) continue;
    text += (text.empty() ? "" : comma) + name;
  }
  if (more > 0 && !text.empty()) text += comma + "+" + InOwnDigits(std::to_string(more));
  return text;
}

// The network's own domains in a sentence, and how many more than there is room for.
inline std::string DomainsText(const std::vector<std::string>& domains) {
  constexpr size_t kNamed = 8;
  std::vector<std::string> names;
  for (const std::string& domain : domains) {
    if (names.size() < kNamed) names.push_back(AddressText(domain));
  }
  return NamesText(names, static_cast<int64_t>(domains.size() - names.size()));
}

// What a login is called: its site, else who signs in with it, else its address.
inline std::string LoginTitle(const std::string& name, const std::string& username,
                              const std::string& address) {
  const std::string site = TheirText(name);
  if (!site.empty()) return site;
  return AddressText(username.empty() ? address : username);
}

// ---- a card's rows between two snapshots ---------------------------------------------

// One step from the rows on a card to those of the next snapshot.
struct RowStep {
  enum class Kind { Remove, Insert };
  Kind kind = Kind::Remove;
  size_t at = 0;  // where, as the steps before it left the card
  std::string key;

  bool operator==(const RowStep& other) const {
    return kind == other.kind && at == other.at && key == other.key;
  }
};

// The steps that leave every row that stays where it is, so the focus and an open
// menu stay with it. A row that moved among the others is taken out and put in again.
inline std::vector<RowStep> RowSteps(std::vector<std::string> held,
                                     const std::vector<std::string>& next) {
  std::vector<RowStep> steps;
  const std::set<std::string> stays(next.begin(), next.end());
  for (size_t i = held.size(); i-- > 0;) {
    if (stays.count(held[i])) continue;
    steps.push_back({RowStep::Kind::Remove, i, held[i]});
    held.erase(held.begin() + static_cast<std::ptrdiff_t>(i));
  }
  for (size_t i = 0; i < next.size(); ++i) {
    if (i < held.size() && held[i] == next[i]) continue;
    for (size_t from = i; from < held.size(); ++from) {
      if (held[from] != next[i]) continue;
      steps.push_back({RowStep::Kind::Remove, from, next[i]});
      held.erase(held.begin() + static_cast<std::ptrdiff_t>(from));
      break;
    }
    steps.push_back({RowStep::Kind::Insert, i, next[i]});
    held.insert(held.begin() + static_cast<std::ptrdiff_t>(i), next[i]);
  }
  return steps;
}

// The rows of a controller's list, after each of its snapshots. Every snapshot has to
// reach it once: its list is what changed since the one before.
template <typename RowT>
class HeldRows {
 public:
  template <typename List, typename Rows>
  void Take(const std::optional<List>& list, const std::optional<Rows>& rows) {
    if (!list) return;
    using Edits = std::decay_t<decltype(*list->edits)>;
    const std::vector<RowT> added =
        rows ? std::vector<RowT>(rows->begin(), rows->end()) : std::vector<RowT>{};
    const auto splices =
        RowSplices(rows_.size(), list->reset, list->edits ? *list->edits : Edits{}, added.size());
    end_ = ListEndOf(list->has_older, list->older);
    if (!splices) return;
    for (const RowSplice& splice : *splices) {
      const auto at = rows_.begin() + static_cast<std::ptrdiff_t>(splice.start);
      const auto gap = rows_.erase(at, at + static_cast<std::ptrdiff_t>(splice.removed));
      const auto from = added.begin() + static_cast<std::ptrdiff_t>(splice.from);
      rows_.insert(gap, from, from + static_cast<std::ptrdiff_t>(splice.added));
    }
  }
  void Clear() {
    rows_.clear();
    end_ = ListEnd::None;
  }

  const std::vector<RowT>& rows() const { return rows_; }
  bool empty() const { return rows_.empty(); }
  // what lies past the last of them
  ListEnd end() const { return end_; }

 private:
  std::vector<RowT> rows_;
  ListEnd end_ = ListEnd::None;
};

// ---- the time on a row of mail ---------------------------------------------------------

// The calendar day of a moment in this machine's zone, counted from a fixed one.
inline int64_t LocalDay(int64_t millis) {
  const std::time_t seconds = static_cast<std::time_t>(millis / 1000 - (millis % 1000 < 0 ? 1 : 0));
  std::tm at{};
  if (!localtime_r(&seconds, &at)) return 0;
  at.tm_hour = at.tm_min = at.tm_sec = 0;
  return static_cast<int64_t>(timegm(&at)) / (24 * 60 * 60);
}

// What a row says of when its mail came. The heading it stands under, "" for none, says
// the day of today's and yesterday's. A week is today and the six days before it, by the
// calendar and not by the hour, and a clock ahead reads as today.
enum class MailTimeForm { Time, Weekday, Date };
inline MailTimeForm MailTimeFormOf(int64_t millis, int64_t nowMillis, std::string_view heading) {
  if (heading == "today" || heading == "yesterday") return MailTimeForm::Time;
  if (heading == "week") return MailTimeForm::Weekday;
  if (!heading.empty()) return MailTimeForm::Date;
  const int64_t days = LocalDay(nowMillis) - LocalDay(millis);
  if (days <= 0) return MailTimeForm::Time;
  return days < 7 ? MailTimeForm::Weekday : MailTimeForm::Date;
}

// ---- the days of a list of mail --------------------------------------------------------

// Whose day each row of a list stands under. A row's widget is given its own mark: the
// day, and whether it is the first of it and so shows the day's name. Only the marks
// that changed are given again.
class DayMarks {
 public:
  struct Edit {
    std::string key;
    std::string text;
    bool append = false;
    bool drop = false;
  };

  // `keys` are the rows from the first, `days` a day and how many rows are in it, in the
  // same order.
  std::vector<Edit> Take(const std::vector<std::string>& keys,
                         const std::vector<std::pair<std::string, int64_t>>& days, bool reset) {
    if (reset) marks_.clear();
    std::map<std::string, std::string> next;
    std::vector<Edit> edits;
    size_t row = 0;
    for (const auto& [day, count] : days) {
      for (int64_t i = 0; i < count && row < keys.size(); ++i, ++row) {
        std::string mark = (i == 0 ? "1" : "0") + day;
        const auto held = marks_.find(keys[row]);
        if (held == marks_.end() || held->second != mark) edits.push_back({keys[row], mark});
        next[keys[row]] = std::move(mark);
      }
    }
    for (const auto& [key, mark] : marks_) {
      if (!next.count(key)) edits.push_back({key, {}, false, true});
    }
    marks_ = std::move(next);
    return edits;
  }

  static bool IsFirst(std::string_view mark) { return !mark.empty() && mark.front() == '1'; }
  static std::string DayOf(std::string_view mark) {
    return mark.empty() ? std::string() : std::string(mark.substr(1));
  }

 private:
  std::map<std::string, std::string> marks_;
};

// ---- words ---------------------------------------------------------------------------

// How a word is coloured, as the kit's tones.
enum class Say { Quiet, Good, Caution, Danger };

struct Line {
  Words words{nullptr, nullptr};
  Say say = Say::Quiet;

  explicit operator bool() const { return words.key != nullptr; }
};

// What is known of a name typed for an address (SidecarAddressCheck*); none for nothing.
inline Line AddressCheck(const std::string& check) {
  if (check.empty()) return {};
  if (check == "checking") return {{"burner_check_checking", "Checking…"}};
  if (check == "available") return {{"available", "Available"}, Say::Good};
  if (check == "taken") return {{"burner_check_taken", "That address is taken."}, Say::Danger};
  if (check == "reserved")
    return {{"burner_check_reserved", "That name is reserved. Choose another."}, Say::Danger};
  if (check == "invalid")
    return {{"burner_check_invalid",
             "Use letters a to z, numbers, dots, dashes and underscores. Start with a letter "
             "or a number."},
            Say::Danger};
  if (check == "failed")
    return {{"burner_check_failed", "Couldn’t check that name."}, Say::Caution};
  return {{"burner_check_not_available", "That name can’t be used."}, Say::Danger};
}

// What the last try to make an address came to (SidecarAddressResult*), by the refusal's
// id where it was refused.
inline Line AddressResult(const std::string& result, const std::string& errorId) {
  if (result.empty()) return {};
  if (result == "waiting")
    return {{"burner_waiting", "Waiting for approval on another device"}, Say::Caution};
  if (result == "on_approval")
    return {{"burner_approval_creates", "Approving creates this address."}, Say::Caution};
  if (result != "refused")
    return {{"burner_create_unreadable",
             "Couldn’t tell if the address was created. Check your inboxes."},
            Say::Caution};
  if (errorId == "MAIL_INVALID")
    return {{"burner_check_invalid",
             "Use letters a to z, numbers, dots, dashes and underscores. Start with a letter "
             "or a number."},
            Say::Danger};
  if (errorId == "MAIL_NO_MAILBOX")
    return {{"burner_create_no_mailbox", "You don’t have a mailbox on this network yet."},
            Say::Danger};
  if (errorId == "MAIL_UNAVAILABLE")
    return {{"burner_unavailable", "Mail isn’t available right now."}, Say::Danger};
  if (errorId == "MAIL_NOT_ALLOWED")
    return {{"burner_create_not_allowed", "Your network’s policy doesn’t allow this address."},
            Say::Danger};
  return {{"burner_create_refused", "Couldn’t create the address."}, Say::Danger};
}

// Why `ur` did not unlock a login's secret for the person (SidecarUnlock*), in the place of
// what they asked for. None for any other refusal: the ones that the person knows, such as
// Cancel, never come to a screen.
// The words for a task that was refused (SidecarMailTaskRefused), by its id, where the page
// has none of its own for that id. A change that was refused is not mail that can't be
// reached. Who refused it isn't said: the id doesn't tell.
inline Words ChangeRefusalWords(const std::string& errorId) {
  if (errorId == "MAIL_REFUSED") return {"storage_act_refused", "That change didn’t go through."};
  return {"burner_unavailable", "Mail isn’t available right now."};
}

// Why there is no mail: it never was turned on, or an Owner or Admin turned it off for the
// whole network.
inline Words MailOffWords(bool turnedOff) {
  if (turnedOff)
    return {"burner_mail_turned_off", "An Owner or Admin turned off mail for this network."};
  return {"burner_mail_off", "Mail isn’t on for this network yet"};
}
// And what turns it on, for who may.
inline Words TurnOnMailWords(bool turnedOff) {
  if (turnedOff) return {"burner_mail_turn_on_again", "Turn on mail again"};
  return {"burner_records_enable", "Turn on mail"};
}

// What turning it off for the whole network does, before a person says yes to it. What is
// left to do for the network's own domains comes after.
inline constexpr Words kTurnOffNetworkWords[] = {
    {"burner_mail_turn_off_network_note",
     "Mail to all its addresses is refused from then on, and codes sent to them don’t arrive. "
     "You may not get into accounts that send codes to these addresses. Your addresses and "
     "saved mail stay, and work again when you turn it on."},
    {"burner_mail_turn_off_network_waiting",
     "Messages that haven’t gone out yet stay in each person’s Outbox, where they can take them "
     "back."},
};

inline Words UnlockWords(const std::string& errorId) {
  if (errorId == "UNLOCK_CHANGED")
    return {"unlock_changed",
            "This login changed while you were asked to unlock, so nothing was shown. Try again."};
  if (errorId == "UNLOCK_OTHER_ASKED")
    return {"unlock_other_asked",
            "Another program on this computer asked for a saved login at the same moment, so "
            "nothing was shown. Try again."};
  if (errorId == "UNLOCK_STILL_OPEN")
    return {"unlock_still_open",
            "An earlier unlock prompt is still on the screen. Close it, then try again."};
  if (errorId == "UNLOCK_TOO_MANY")
    return {"unlock_too_many",
            "Too many unlock prompts in a short time. Wait a few minutes, then try again."};
  if (errorId == "UNLOCK_KEYS_LOST_OTHER")
    return {"unlock_keys_lost_other",
            "Passwords can't be shown while another network on this computer has lost its keys. "
            "Open or start it new first."};
  if (errorId == "UNLOCK_NO_DISPLAY")
    return {"unlock_no_display",
            "There is no screen here to ask you to unlock on. Sign in at the computer itself, then "
            "try again."};
  if (errorId == "UNLOCK_NO_AGENT")
    return {"unlock_no_agent",
            "Nothing on this desktop can ask for your password. In a terminal, run ur burner "
            "password with the login’s name."};
  if (errorId == "UNLOCK_NOT_SET_UP")
    return {"unlock_not_set_up",
            "Your account on this computer has no password to unlock with. Set one in the system’s "
            "settings, then try again."};
  if (errorId == "UNLOCK_NOT_INSTALLED")
    return {"unlock_not_installed",
            "Showing this needs the URnetwork package for your system. It installs the part that "
            "asks for your password."};
  if (errorId == "UNLOCK_NEVER_ASKS")
    return {"unlock_never_asks",
            "This computer is set to allow this without asking you, so nothing was shown. Its "
            "administrator can change that."};
  if (errorId == "UNLOCK_UNSUPPORTED")
    return {"unlock_unsupported",
            "URnetwork can’t ask for an unlock on this computer, so it can’t show this here."};
  if (errorId == "UNLOCK_FAILED")
    return {"unlock_failed", "The system’s unlock prompt failed, so nothing was shown. Try again."};
  return {};
}

// Whether an indexer receives the mail (SidecarMailIndexer*).
inline Words IndexerWords(const std::string& indexer) {
  if (indexer == "standing") return {"burner_indexer_standing", "Indexer set up"};
  if (indexer == "none") return {"burner_indexer_not_set_up", "No mail indexer is set up"};
  if (indexer == "loading") return {"burner_indexer", "Indexer"};
  return {"burner_indexer_unknown", "Couldn’t check for an indexer"};
}

// When a rented computer receives the network's mail: nothing to say, now, or from a time that
// is still to come. One whose time has passed without a word of it is said to do neither.
enum class Receives { Unsaid, Now, Later };
inline Receives ReceivesOf(bool receiving, int64_t fromMillis, int64_t nowMillis) {
  if (receiving) return Receives::Now;
  return fromMillis > nowMillis ? Receives::Later : Receives::Unsaid;
}

// A message in the Outbox (SidecarMailOutbox*). A state the app does not know may have
// gone, and never reads as one that did not.
inline Line OutboxState(const std::string& state) {
  if (state == "not_sent") return {{"burner_not_sent", "Not sent"}, Say::Danger};
  if (state == "problem")
    return {{"burner_state_problem", "Not delivered everywhere"}, Say::Danger};
  // it may have arrived: never said to have failed
  if (state == "unconfirmed") return {{"burner_state_unconfirmed", "Unconfirmed"}, Say::Caution};
  if (state == "waiting")
    return {{"burner_waiting", "Waiting for approval on another device"}, Say::Caution};
  if (state == "on_approval")
    return {{"waiting_for_approval", "Waiting for approval"}, Say::Caution};
  if (state == "draft") return {{"burner_state_draft", "Draft"}};
  if (state == "sending") return {{"burner_state_sending", "Sending"}};
  if (state == "on_way") return {{"burner_state_on_way", "On its way"}};
  if (state == "cancelled") return {{"burner_state_cancelled", "Canceled"}};
  if (state == "sent") return {{"burner_state_sent", "Sent"}, Say::Good};
  return {{"burner_state_maybe_sent", "May have been sent"}, Say::Caution};
}

// The folders of a list of mail (SidecarMailFolder*), in the order they stand.
inline constexpr const char* kFolders[] = {"inbox", "sent", "spam", "archive", "trash"};

inline Words FolderWords(const std::string& folder) {
  if (folder == "sent") return {"burner_folder_sent", "Sent"};
  if (folder == "spam") return {"burner_folder_spam", "Spam"};
  if (folder == "archive") return {"burner_folder_archive", "Archive"};
  if (folder == "trash") return {"burner_folder_trash", "Trash"};
  return {"burner_folder_inbox", "Inbox"};
}

// Why messages stay in Trash longer than their 30 days (SidecarMailTrash*), and what helps;
// none while they are erased in time. The device is this one, or one `elsewhere`, whose name
// stands in the words where it `isNamed`.
inline Words TrashWords(const std::string& state, bool elsewhere, bool isNamed) {
  if (state.empty()) return {nullptr, nullptr};
  if (state == "clock") {
    if (!elsewhere)
      return {"burner_trash_clock",
              "Messages stay in Trash longer than 30 days: this device’s clock is ahead. Set it "
              "to the right time."};
    if (!isNamed)
      return {"burner_trash_clock_other",
              "Messages stay in Trash longer than 30 days: your other device’s clock is ahead. "
              "Set it to the right time there."};
    return {"burner_trash_clock_device",
            "Messages stay in Trash longer than 30 days: the clock of {} is ahead. Set it to the "
            "right time there."};
  }
  if (state == "offline") {
    if (!elsewhere)
      return {"burner_trash_offline",
              "Messages stay in Trash longer than 30 days: this device hasn’t reached us. Connect "
              "it to the internet."};
    if (!isNamed)
      return {"burner_trash_offline_other",
              "Messages stay in Trash longer than 30 days: your other device hasn’t reached us. "
              "Connect it to the internet."};
    return {"burner_trash_offline_device",
            "Messages stay in Trash longer than 30 days: {} hasn’t reached us. Connect it to the "
            "internet."};
  }
  if (state == "busy")
    return {"burner_trash_busy",
            "Some messages stay in Trash longer than 30 days. They’re erased bit by bit. You "
            "don’t have to do anything."};
  if (state == "queued")
    return {"burner_trash_queued",
            "Messages stay in Trash longer than 30 days: a change to your mail isn’t saved yet. "
            "Go online with all your devices."};
  if (state == "unreadable")
    return {"burner_trash_unreadable",
            "Messages stay in Trash longer than 30 days: part of your mail can’t be read. Update "
            "the app on all your devices."};
  return {"burner_trash_failed",
          "Messages stay in Trash longer than 30 days: erasing them failed. The app tries again "
          "every few minutes."};
}

// The receiver's word on a message (SidecarMailLabel*); none for one the app does not know.
inline Line LabelWords(const std::string& label) {
  if (label == "validated") return {{"burner_label_validated", "Validated"}};
  if (label == "member") return {{"burner_label_member", "Member"}};
  if (label == "opportunistic")
    return {{"burner_label_opportunistic", "Opportunistic"}, Say::Caution};
  return {};
}

// What became of a change to a message; none where it shows on the message itself.
inline Line NoticeWords(const std::string& state, const std::string& change, bool undoes) {
  if (state == "failed") {
    return undoes ? Line{{"burner_undo_failed", "Couldn’t undo that."}}
                  : Line{{"burner_change_failed", "Couldn’t change the message."}};
  }
  if (state == "waiting") return {{"burner_waiting", "Waiting for approval on another device"}};
  if (change == "archive") return {{"burner_done_archived", "Archived"}};
  if (change == "to_inbox") return {{"burner_done_inbox", "Moved to Inbox"}};
  if (change == "trash") return {{"burner_done_trash", "Moved to Trash"}};
  if (change == "put_back") return {{"burner_done_put_back", "Put back"}};
  if (change == "spam") return {{"burner_done_spam", "Marked as spam"}};
  if (change == "not_spam") return {{"burner_done_not_spam", "Marked as not spam"}};
  return {};
}

// What became of a report of spam (SidecarMailReport*), {} for nothing.
inline Words ReportWords(const std::string& state) {
  if (state == "sending") return {"burner_spam_report_sending", "Reporting…"};
  if (state == "sent") return {"burner_spam_reported", "Reported to URnetwork"};
  if (state == "waiting")
    return {"burner_spam_report_waiting",
            "This report waits for your approval. Approve it, then choose Report spam again."};
  if (state == "failed")
    return {"burner_spam_report_failed", "The report didn’t go out. Try again."};
  if (state == "refused")
    return {"burner_spam_report_refused", "This message can’t be reported."};
  if (state == "nobody")
    return {"burner_spam_report_nobody",
            "There’s nobody to report this message to. Mail tools shows who your reports tell."};
  return {nullptr, nullptr};
}

// What a thing done to a message is called (SidecarMailAct*, SidecarMailChange*).
inline Words ActWords(const std::string& act) {
  if (act == "reply") return {"burner_reply", "Reply"};
  if (act == "forward") return {"burner_forward", "Forward"};
  if (act == "archive") return {"burner_archive", "Archive"};
  if (act == "to_inbox") return {"burner_move_inbox", "Move to Inbox"};
  if (act == "trash") return {"delete", "Delete"};
  if (act == "put_back") return {"burner_put_back", "Put back"};
  if (act == "not_spam") return {"burner_not_spam", "Not spam"};
  if (act == "spam") return {"burner_mark_spam", "Mark as spam"};
  if (act == "report") return {"burner_spam_report_yes", "Report spam"};
  if (act == "flag") return {"burner_flag", "Flag"};
  if (act == "unflag") return {"burner_unflag", "Remove flag"};
  return {"burner_mark_unread", "Mark as unread"};
}

// What the page leaves out of a message as it was sent (SidecarMailLeftOut*), in one line.
inline Words LeftOutWords(const std::string& leftOut) {
  if (leftOut == "text")
    return {"burner_left_out_text",
            "This is only the message’s text. This device can’t show it as it was sent."};
  if (leftOut == "end")
    return {"burner_left_out_end", "This message is longer than this device can show."};
  if (leftOut == "parts")
    return {"burner_left_out_parts", "Some parts of this message can’t be shown here."};
  return {nullptr, nullptr};
}

// The pictures of a message that are on the web (SidecarMailWebPictures*): what is said over
// it, and what the person can do. Nothing asks for them until they do.
struct WebPictures {
  Words words{nullptr, nullptr};
  Words act{nullptr, nullptr};
};
inline WebPictures WebPictureWords(const std::string& state) {
  if (state == "offered" || state == "loading")
    return {{"burner_load_images_note",
             "Loading images from the web tells the sender that you opened this message, and "
             "when."},
            {"burner_load_images", "Load images"}};
  if (state == "failed")
    return {{"burner_load_images_failed", "Some images couldn’t be loaded."}, {"retry", "Retry"}};
  if (state == "off")
    return {{"burner_load_images_off", "This device can’t load images from the web."}, {}};
  return {};
}

// A file that isn't what its name says: whether both kinds have a name to tell them by.
inline bool NamesBothKinds(const std::string& format, const std::string& nameFormat) {
  return !format.empty() && !nameFormat.empty() && format != nameFormat;
}

// What is written in the form when the person leaves it: on this device, or while the app is
// open alone.
inline Words KeepsWords(bool kept) {
  if (kept)
    return {"burner_keeps_draft_saved",
            "If you leave, this waits in the Outbox until you send or discard it."};
  return {"burner_keeps_draft", "If you leave, this waits in the Outbox while the app is open."};
}

// What became of Unsubscribe (SidecarMailUnsubscribe*); none while it is only offered.
inline Words UnsubscribeWords(const std::string& state, const std::string& errorId) {
  if (state.empty() || state == "offered" || state == "sending") return {nullptr, nullptr};
  if (state == "sent") return {"burner_cleanup_sent", "Unsubscribe request sent"};
  if (state == "queued") return {"burner_cleanup_wait", "Request pending"};
  if (state == "waiting") return {"burner_waiting", "Waiting for approval on another device"};
  if (state == "refused") return {"burner_cleanup_refused", "The list refused the request"};
  if (state == "unknown") return {"burner_cleanup_timeout", "No confirmation from the list"};
  if (errorId == "MAIL_UNSUBSCRIBE_SIGNATURE") return {"burner_spam_sender", "Sender check failed"};
  if (errorId == "MAIL_UNSUBSCRIBE_EGRESS")
    return {"burner_cleanup_delivery", "Couldn’t deliver the unsubscribe request"};
  return {"burner_cleanup_unsafe", "Can’t unsubscribe safely from this message"};
}

}  // namespace urnw::sidecar::burner
