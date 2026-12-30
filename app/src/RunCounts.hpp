// What a run did so far, in plain numbers that its Harness counts, as the parts of one line
// (DESIGN-UI.md "What a run did"): shown where a run reports no plan, in the app and in the
// desktop menu. They are no progress. Free of gettext, so that its rules are tested alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <vector>

namespace urnw {

// The sdk's SidecarWorkCounts in plain values.
struct RunCounts {
  // the files of the run could be counted
  bool hasFiles = false;
  int64_t filesRead = 0;
  int64_t filesWritten = 0;
  int64_t filesOpen = 0;
  int64_t toolCalls = 0;
  int64_t approvalsWaiting = 0;
  int64_t approvalsGiven = 0;
  int64_t approvalsRefused = 0;
};

template <class SdkCounts>
RunCounts RunCountsOf(const SdkCounts& counts) {
  return {counts.has_files,         counts.files_read,      counts.files_written,
          counts.files_open,        counts.tool_calls,      counts.approvals_waiting,
          counts.approvals_given,   counts.approvals_refused};
}

// One part of the line: a counted text's key with its two English forms (CountedText).
struct RunCountPart {
  const char* key;
  const char* one;
  const char* other;
  int64_t count = 0;
};

// The parts in their order: files read, written and open now, tool calls, approvals waiting.
// A count of zero is left out, and so are files that nobody could count. The first count of
// files says that it counts files, and a later one leaves that out. `page`: the run's own
// page, which adds the approvals that were given and refused.
inline std::vector<RunCountPart> RunCountParts(const RunCounts& counts, bool page = false) {
  std::vector<RunCountPart> parts;
  const auto add = [&parts](RunCountPart part, int64_t count) {
    if (count <= 0) return;
    part.count = count;
    parts.push_back(part);
  };
  if (counts.hasFiles) {
    add({"run_counts_files_read", "{} file read", "{} files read"}, counts.filesRead);
    if (parts.empty()) {
      add({"run_counts_files_written", "{} file written", "{} files written"},
          counts.filesWritten);
    } else {
      add({"run_counts_written", "{} written", "{} written"}, counts.filesWritten);
    }
    if (parts.empty()) {
      add({"run_counts_files_open", "{} file open now", "{} files open now"}, counts.filesOpen);
    } else {
      add({"run_counts_open", "{} open now", "{} open now"}, counts.filesOpen);
    }
  }
  add({"run_counts_tool_calls", "{} tool call", "{} tool calls"}, counts.toolCalls);
  add({"run_counts_approvals_waiting", "{} approval waiting", "{} approvals waiting"},
      counts.approvalsWaiting);
  if (page) {
    add({"run_counts_approvals_given", "{} approval given", "{} approvals given"},
        counts.approvalsGiven);
    add({"run_counts_approvals_refused", "{} approval refused", "{} approvals refused"},
        counts.approvalsRefused);
  }
  return parts;
}

}  // namespace urnw
