// SPDX-License-Identifier: MPL-2.0
#include <algorithm>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/RecordErase.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

constexpr const char* kPage = "record-erase";
constexpr const char* kSession = "session/";
constexpr const char* kMessage = "message/";
constexpr const char* kTeam = "team/";

unsigned long Many(int64_t count) {
  return static_cast<unsigned long>(std::max<int64_t>(0, count));
}

}  // namespace

Route RecordEraseRoute() { return {kPage}; }
Route RecordEraseSessionRoute(const std::string& run) { return {kPage, kSession + run}; }
Route RecordEraseMessageRoute(const std::string& run, const std::string& entries) {
  return {kPage, kMessage + run + "/" + entries};
}
Route RecordEraseTeamRoute(const std::string& log, const std::string& entry) {
  return {kPage, kTeam + log + "/" + entry};
}

RecordEraseAsked RecordEraseAskedOf(const Route& route) {
  using What = RecordEraseAsked::What;
  const std::string& argument = route.argument;
  const auto after = [&argument](const std::string& start) {
    return argument.rfind(start, 0) == 0 ? argument.substr(start.size()) : std::string();
  };
  if (const std::string run = after(kSession); !run.empty()) return {What::Session, run, {}};
  for (const auto& [start, what] :
       {std::pair{kMessage, What::Message}, std::pair{kTeam, What::TeamEntry}}) {
    const std::string rest = after(start);
    const size_t slash = rest.find('/');
    // a part of what was pointed at isn't it
    if (slash == std::string::npos || slash + 1 == rest.size()) continue;
    return {what, rest.substr(0, slash), rest.substr(slash + 1)};
  }
  return {};
}

std::string RecordEraseErrorWords(const std::string& id) {
  if (id == urnet::SidecarRecordEraseErrorOffline)
    return T_("record_erase_error_offline", "Your record can’t be reached.");
  if (id == urnet::SidecarRecordEraseErrorNotAdmin)
    return T_("record_erase_error_not_admin", "Only an admin of this record can erase from it.");
  if (id == urnet::SidecarRecordEraseErrorNotConfirmed)
    return T_("record_erase_error_not_confirmed", "Your confirmation is missing.");
  if (id == urnet::SidecarRecordEraseErrorMissing)
    return T_("record_erase_error_missing", "Nothing in your record has this ID.");
  if (id == urnet::SidecarRecordEraseErrorGone)
    return T_("record_erase_error_gone", "This is erased already.");
  if (id == urnet::SidecarRecordEraseErrorForever)
    return T_("record_erase_error_forever", "This entry stays as long as the record itself.");
  if (id == urnet::SidecarRecordEraseErrorTooLarge)
    return T_("record_erase_error_too_large", "This is too much at once. Erase a part of it.");
  if (id == urnet::SidecarRecordEraseErrorIndex)
    return T_("record_erase_error_index_unavailable",
              "The search index can’t be reached, and the words have to go there too.");
  if (const std::string read = ReadErrorLine(id, {}); !read.empty()) return read;
  return T_("record_erase_error_failed", "Something went wrong.");
}

std::string RecordEraseGoesWords(const std::string& id, int64_t count) {
  const auto line = [count](const char* words) { return Format(words, CountText(count)); };
  if (id == urnet::SidecarRecordEraseGoesMessages)
    return line(TN_("record_erase_goes_messages", "{} message", "{} messages", Many(count)));
  if (id == urnet::SidecarRecordEraseGoesFiles)
    return line(TN_("record_erase_goes_files", "{} file or long output",
                    "{} files and long outputs", Many(count)));
  if (id == urnet::SidecarRecordEraseGoesTools)
    return line(TN_("record_erase_goes_tools", "{} tool call", "{} tool calls", Many(count)));
  if (id == urnet::SidecarRecordEraseGoesModels)
    return line(TN_("record_erase_goes_models", "{} model call", "{} model calls", Many(count)));
  if (id == urnet::SidecarRecordEraseGoesOther)
    return line(TN_("record_erase_goes_other", "{} other entry", "{} other entries", Many(count)));
  return {};
}

std::string RecordEraseStaysWords(const std::string& id, int64_t count) {
  const auto line = [count](const char* words) { return Format(words, CountText(count)); };
  if (id == urnet::SidecarRecordEraseStaysRest)
    return T_("record_erase_stays_rest", "The rest of the session");
  if (id == urnet::SidecarRecordEraseStaysRuns)
    return line(TN_("record_erase_stays_runs",
                    "{} session that goes on from this one, without its beginning",
                    "{} sessions that go on from this one, without their beginning", Many(count)));
  if (id == urnet::SidecarRecordEraseStaysHelpers)
    return line(TN_("record_erase_stays_helpers", "{} session of a helper",
                    "{} sessions of helpers", Many(count)));
  if (id == urnet::SidecarRecordEraseStaysShared)
    return line(TN_("record_erase_stays_shared",
                    "{} message elsewhere, without a part that it shares with this",
                    "{} messages elsewhere, without a part that they share with this",
                    Many(count)));
  if (id == urnet::SidecarRecordEraseStaysCalls)
    return line(TN_("record_erase_stays_calls",
                    "{} model call, without what the model was given",
                    "{} model calls, without what the model was given", Many(count)));
  if (id == urnet::SidecarRecordEraseStaysSearch)
    return line(TN_("record_erase_stays_search",
                    "The session’s name beside {} other entry in the search index",
                    "The session’s name beside {} other entries in the search index",
                    Many(count)));
  if (id == urnet::SidecarRecordEraseStaysOpen)
    return T_("record_erase_stays_open",
              "What this session writes from now on, because it’s open");
  if (id == urnet::SidecarRecordEraseStaysUnsent)
    return T_("record_erase_stays_unsent", "What this device hasn’t sent to the record");
  if (id == urnet::SidecarRecordEraseStaysTeam)
    return T_("record_erase_stays_team", "What your Team’s record says about it");
  if (id == urnet::SidecarRecordEraseStaysAuthor)
    return T_("record_erase_stays_author", "What its author’s own record holds");
  if (id == urnet::SidecarRecordEraseStaysMemory)
    return T_("record_erase_stays_memory", "What your Bot remembered from it, which Memory lists");
  if (id == urnet::SidecarRecordEraseStaysWords)
    return T_("record_erase_stays_words", "The same words in other messages and files");
  if (id == urnet::SidecarRecordEraseStaysCopies)
    return T_("record_erase_stays_copies", "Exports, backups and other copies");
  if (id == urnet::SidecarRecordEraseStaysFacts)
    return T_("record_erase_stays_facts",
              "That there was something here, when, and on which device");
  return {};
}

}  // namespace urnw::sidecar::settings
