// D4's progress words. Programs() supplies the measurement and its rounded
// estimate. Format those values as text without estimating progress locally.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "I18n.hpp"
#include "NetworkMenuPresentation.hpp"

namespace urnw::networkmenu {

inline std::string ProgramTimeLeft(int64_t seconds) {
  if (seconds >= 3600 && seconds % 3600 == 0) {
    const auto hours = seconds / 3600;
    return Format(TN_("bot_work_hours_left", "about {} h left", "about {} h left", hours), hours);
  }
  if (seconds >= 60 && seconds % 60 == 0) {
    const auto minutes = seconds / 60;
    return Format(TN_("bot_work_minutes_left", "about {} min left", "about {} min left", minutes), minutes);
  }
  return Format(T_("program_status_time_left", "about {} left"),
                Format(T_("bot_run_duration", "{} s"), seconds));
}

inline std::string ProgramProgress(const Program& row) {
  std::string line;
  const auto append = [&](const std::string& part) {
    if (!line.empty()) line += kSeparator;
    line += part;
  };
  if (row.progressKind == "steps" || row.progressKind == "count") {
    auto count = Format(T_("program_status_progress_count", "{0} of {1}"), row.finished, row.total);
    if (!row.unit.empty()) count = Format(T_("program_status_count_with_unit", "{0} {1}"), count, row.unit);
    append(count);
    if (row.failed > 0) append(Format(T_("program_status_failed_count", "{} failed"), row.failed));
    if (row.hasTimeLeft && row.ended.empty()) append(ProgramTimeLeft(row.timeLeftSeconds));
  } else if (row.progressKind == "open_ended") {
    append(Format(T_("program_status_open_steps", "{} open"), row.open));
    if (row.hasDone24h) append(Format(T_("program_status_recent_steps", "{0} done in {1} h"), row.done24h, 24));
  }
  if (row.ended == "done") append(T_("program_status_completed", "Done"));
  else if (row.ended == "failed") append(T_("program_status_failed", "Failed"));
  else if (row.ended == "stopped") append(T_("program_status_stopped", "Stopped"));
  else if (!row.ended.empty()) append(T_("program_status_ended", "Ended"));
  if (row.progressKind == "none") {
    // no plan: what the run did so far, after how it ended
    if (row.counts) {
      for (const auto& part : RunCountParts(*row.counts))
        append(Format(CountedText(part.key, part.one, part.other, part.count), part.count));
    }
    if (row.open > 0 && row.ended.empty()) {
      append(Format(TN_("program_status_agents_running", "{} agent running", "{} agents running", row.open),
                    row.open));
    }
  }
  if (line.empty()) {
    if (row.busy == "working") append(T_("program_status_working", "Working"));
    else if (row.busy == "waiting") append(T_("program_status_waiting", "Waiting"));
    else if (row.busy == "idle") append(T_("program_status_idle", "Idle"));
    else append(T_("program_status_offline", "Offline"));
  }
  if (row.needsYouCount > 0) {
    append(Format(T_("program_status_needs_you", "Needs you ({})"), row.needsYouCount));
  }
  return line;
}

}  // namespace urnw::networkmenu
