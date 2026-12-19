// A D1 click carries no operation. T35 displays one verified review,
// and every confirm applies only the exact revision the person inspected.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

#include "NetworkMenuPresentation.hpp"

namespace urnw::networkpage {

using ThreadData = nlohmann::json;

// T35 size tiers mirror the other personal review surfaces.
struct ThreadViewSettings {
  int compactWidth = 0;
  size_t foldAfter = 0;
  size_t searchAfter = 0;
};

inline ThreadViewSettings DefaultThreadViewSettings() {
  ThreadViewSettings out;
  out.compactWidth = 600;
  out.foldAfter = 12;
  out.searchAfter = 100;
  return out;
}

// The T35 list never receives raw ids from a menu or a deep link.
inline bool ThreadHex(const std::string& id, size_t bytes) {
  return id.size() == bytes * 2 &&
         id.find_first_not_of("0123456789abcdef") == std::string::npos &&
         id.find_first_not_of('0') != std::string::npos;
}

inline void RequireThread(bool valid) {
  if (!valid) throw std::invalid_argument("incomplete thread review");
}

// The SDK validates the counts and cursor for the enrolled network. Refuse
// an unsupported group or malformed identifier before creating any button.
inline networkmenu::Snapshot ThreadSnapshot(const ThreadData& data) {
  using std::string;
  networkmenu::Snapshot result;
  RequireThread(!data.at("cursor").get<string>().empty() && data.at("groups").is_array());
  result.threadsState = "ready";
  result.threadQuestions = data.at("questions").get<int64_t>();
  result.threadWork = data.at("work").get<int64_t>();
  result.threadProblems = data.at("problems").get<int64_t>();
  result.threadAmber = data.at("amber").get<bool>();
  std::set<string> ids;
  int64_t questions = 0, work = 0, problems = 0;
  bool amber = false;
  for (const auto& group : data.at("groups")) {
    const auto kind = group.at("kind").get<string>();
    RequireThread(kind == "waiting" || kind == "repository" || kind == "backlog" ||
                  kind == "others" || kind == "closed" || kind == "dropped");
    RequireThread(group.at("rows").is_array() && !group.at("rows").empty() &&
                  !group.at("name").get<string>().empty());
    for (const auto& row : group.at("rows")) {
      const auto id = row.at("id").get<string>();
      RequireThread(ThreadHex(id, 16) && ids.insert(id).second &&
                    ThreadHex(row.at("revision").get<string>(), 16) && row.at("title").is_string());
      const auto state = row.at("state").get<string>();
      const bool closed = state == "finished" || state == "dropped";
      RequireThread((state == "finished") == (kind == "closed") &&
                    (state == "dropped") == (kind == "dropped"));
      if (closed) continue;
      RequireThread(state == "open" || state == "finishing" || state == "gone unmerged");
      if (row.at("kind") == "question") ++questions;
      else if (row.at("kind") == "work") ++work;
      else if (row.at("kind") == "problem") ++problems;
      else RequireThread(false);
      if (row.value("amber", false)) {
        RequireThread(kind != "others" && row.at("waitsOn") == "person");
        amber = true;
      }
    }
  }
  RequireThread(amber == result.threadAmber && questions == result.threadQuestions &&
                work == result.threadWork && problems == result.threadProblems);
  return result;
}

// Sensitive questions and drafts belong exclusively to their own editors.
inline bool ThreadCanReview(const ThreadData& row) {
  return !row.value("unverified", false) && row.value("what", "") != "redacted" &&
         row.value("what", "") != "editor draft" && row.at("state") != "finished" &&
         row.at("state") != "finishing";
}

// The displayed item is immutable. A missing revision or incomplete sheet is
// never permission. The daemon independently reconstructs the action on use.
inline bool ThreadCanConfirm(const ThreadData& preview, const std::string& revision) {
  if (!ThreadHex(preview.value("digest", ""), 32) || !preview.value("need", "").empty() ||
      !preview.value("blocked", "").empty() || preview.at("title").get<std::string>().empty()) {
    return false;
  }
  if (!revision.empty() && preview.value("revision", "") != revision) return false;
  if (preview.contains("members")) {
    if (!preview.at("members").is_array() || preview.at("members").empty()) return false;
    for (const auto& member : preview.at("members")) {
      if (!member.value("blocked", "").empty() || !member.value("need", "").empty()) return false;
    }
  }
  return true;
}

}  // namespace urnw::networkpage
