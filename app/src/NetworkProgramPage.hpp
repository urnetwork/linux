// The program list and one program read directly from Programs(). A tray
// row carries only an identity into these reads. The full list has no menu cap.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

#include "NetworkMenuProgress.hpp"

namespace urnw::networkpage {

struct ProgramItem {
  std::string section;
  nlohmann::json program;
};

// The same program can be in several sections. Keep its earliest position,
// and include the rest of the library after the app's recent programs.
inline std::vector<ProgramItem> ProgramsOf(const nlohmann::json& list) {
  std::set<std::string> seen;
  std::vector<ProgramItem> result;
  for (const auto section : {"running", "scheduled", "favorites", "recent", "all"}) {
    if (!list.at(section).is_array()) throw std::invalid_argument("missing program list");
    for (const auto& program : list.at(section)) {
      const auto id = program.at("id").get<std::string>();
      if (id.empty()) throw std::invalid_argument("missing program id");
      if (seen.insert(id).second) result.push_back({section, program});
    }
  }
  return result;
}

inline std::string SectionTitle(const std::string& section) {
  if (section == "running") return T_("programs_section_running", "Running");
  if (section == "scheduled") return T_("programs_section_scheduled", "Scheduled");
  if (section == "favorites") return T_("programs_section_favorites", "Favorites");
  if (section == "recent") return T_("programs_section_recent", "Recent");
  return T_("programs_section_other", "Other programs");
}

inline std::string Place(const nlohmann::json& location) {
  const auto kind = location.value("kind", "");
  if (kind == "this_device") return T_("programs_place_this_device", "This device");
  if (kind == "enclave") return T_("programs_place_enclave", "Enclave");
  return location.value("name", T_("programs_place_device", "Another device"));
}

inline std::string MaybeText(const nlohmann::json& source, const char* field) {
  const auto value = source.find(field);
  return value != source.end() && value->is_string() ? value->get<std::string>() : std::string();
}

// What the status says its run did so far. None where it says nothing, or counts in a way
// that this version doesn't know.
inline std::optional<RunCounts> CountsOf(const nlohmann::json& status) {
  const auto found = status.find("counts");
  if (found == status.end() || !found->is_object() || found->value("v", 0) != 1) return std::nullopt;
  RunCounts counts;
  counts.toolCalls = found->value("tool_calls", int64_t{0});
  counts.approvalsWaiting = found->value("approvals_waiting", int64_t{0});
  counts.approvalsGiven = found->value("approvals_given", int64_t{0});
  counts.approvalsRefused = found->value("approvals_refused", int64_t{0});
  const auto files = found->find("files");
  counts.hasFiles = files != found->end() && files->is_object();
  if (counts.hasFiles) {
    counts.filesRead = files->value("read", int64_t{0});
    counts.filesWritten = files->value("written", int64_t{0});
    counts.filesOpen = files->value("open", int64_t{0});
  }
  return counts;
}

// Both the app and the tray word a status as the sdk's menu does. The app
// reads its current goal and what the agents are doing as well.
inline networkmenu::Program ProgramOf(const std::string& id, const nlohmann::json& status) {
  if (id.empty() || status.value("program", "") != id || status.value("v", 0) != 1) {
    throw std::invalid_argument("unexpected program status");
  }
  networkmenu::Program row;
  row.id = id;
  row.busy = status.value("busy", "");
  row.needsYouCount = status.value("needs_you", 0);
  if (!status.contains("progress") || !status.at("progress").is_object()) return row;
  const auto& progress = status.at("progress");
  row.progressKind = progress.value("kind", "");
  row.failed = progress.value("failed", int64_t{0});
  row.finished = row.failed + progress.value("done", int64_t{0}) + progress.value("skipped", int64_t{0});
  row.total = progress.value("total", int64_t{0});
  row.open = progress.value("open", int64_t{0});
  row.unit = MaybeText(progress, "unit");
  row.ended = MaybeText(progress, "ended");
  row.hasDone24h = progress.contains("done_24h") && progress.at("done_24h").is_number_integer();
  if (row.hasDone24h) row.done24h = progress.at("done_24h").get<int64_t>();
  row.hasTimeLeft = progress.contains("time_left_s") && progress.at("time_left_s").is_number_integer();
  if (row.hasTimeLeft) row.timeLeftSeconds = progress.at("time_left_s").get<int64_t>();
  row.counts = CountsOf(status);
  return row;
}

}  // namespace urnw::networkpage
