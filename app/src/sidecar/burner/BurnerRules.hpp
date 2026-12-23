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
inline constexpr const char* kRecords = "B21";
inline constexpr const char* kCleanup = "B23";  // "spam" for the senders of Spam
inline constexpr const char* kBlocked = "B25";
inline constexpr const char* kBlockSender = "B26";          // a message's id
inline constexpr const char* kChangeSender = "B25-change";  // a decision's key, its choice
inline constexpr const char* kCompose = "compose";          // the address it goes out from
inline constexpr const char* kReply = "reply";              // a message's id
inline constexpr const char* kForward = "forward";
inline constexpr const char* kKept = "kept";  // its key in the Outbox
inline constexpr const char* kOutbox = "outbox";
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

// "a, b, +3": the names there is room for and how many more.
inline std::string NamesText(const std::vector<std::string>& names, int64_t more) {
  std::string text;
  for (const std::string& name : names) {
    if (name.empty()) continue;
    text += (text.empty() ? "" : ", ") + name;
  }
  if (more > 0 && !text.empty()) text += ", +" + std::to_string(more);
  return text;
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
  return {{"burner_create_refused", "Couldn’t create the address."}, Say::Danger};
}

// Whether an indexer receives the mail (SidecarMailIndexer*).
inline Words IndexerWords(const std::string& indexer) {
  if (indexer == "standing") return {"burner_indexer_standing", "Indexer set up"};
  if (indexer == "none") return {"burner_indexer_not_set_up", "No mail indexer is set up"};
  if (indexer == "loading") return {"burner_indexer", "Indexer"};
  return {"burner_indexer_unknown", "Couldn’t check for an indexer"};
}

// A message in the Outbox (SidecarMailOutbox*). A state the app does not know may have
// gone, and never reads as one that did not.
inline Line OutboxState(const std::string& state) {
  if (state == "not_sent") return {{"burner_not_sent", "Not sent"}, Say::Danger};
  if (state == "problem")
    return {{"burner_state_problem", "Not delivered everywhere"}, Say::Danger};
  if (state == "waiting")
    return {{"burner_waiting", "Waiting for approval on another device"}, Say::Caution};
  if (state == "on_approval")
    return {{"waiting_for_approval", "Waiting for approval"}, Say::Caution};
  if (state == "draft") return {{"burner_state_draft", "Draft"}};
  if (state == "sending") return {{"burner_state_sending", "Sending"}};
  if (state == "on_way") return {{"burner_state_on_way", "On its way"}};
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
  if (act == "flag") return {"burner_flag", "Flag"};
  if (act == "unflag") return {"burner_unflag", "Remove flag"};
  return {"burner_mark_unread", "Mark as unread"};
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
