// What Burner's previews are written with (BurnerPreviews.cpp, PagePreviews.cpp): a
// developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <cstdint>
#include <ctime>
#include <string>

#include "sidecar/Area.hpp"

namespace urnw::sidecar::burner {

inline constexpr const char* kContent = R"("read":{"state":"content","stale":"none"})";

// The longest name an address can have, 64 letters, and a long ending.
inline constexpr const char* kLongName =
    "the-people-of-the-old-harbour-workshop-and-anybody-who-visits-it";
inline constexpr const char* kLongEnding = "@a-long-network-name-of-a-company.ur.xyz";

// A list of so many rows, each of them new, and more after them where `older` says so.
inline std::string List(int added, bool older = false) {
  const std::string count = std::to_string(added);
  return R"({"count":)" + count + R"(,"total_count":)" + count + R"(,"reset":true,"has_older":)" +
         (older ? "true" : "false") +
         R"(,"older":"idle","newer":"idle","edits":[{"start":0,"removed":0,"added":)" + count +
         "}]}";
}

// So many minutes ago, in milliseconds.
inline std::string Ago(int64_t minutes) {
  return std::to_string((static_cast<int64_t>(std::time(nullptr)) - minutes * 60) * 1000);
}

// The pages that open beside Burner's home, `home` being what stands there.
void AddPagePreviews(Areas& areas, const Areas::Factory& home);

}  // namespace urnw::sidecar::burner

#endif
