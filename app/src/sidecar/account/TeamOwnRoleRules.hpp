// What the pages of a Team's own roles (TM5, TM6) decide by themselves. GTK-free:
// tests/SidecarTeamOwnRoleTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace urnw::sidecar::account {

// One switch of the rights' page, a right or a person: what is signed, what the person chose,
// and what keeps them from choosing.
struct OwnRoleChoice {
  bool on = false;
  bool chosen = false;
  std::string reason;
};

// What keeps all of them from being changed, "" where it isn't the same for each. It is said
// once over them, and not under every one.
inline std::string CommonReason(const std::vector<OwnRoleChoice>& choices) {
  if (choices.size() < 2) return {};
  const std::string& first = choices.front().reason;
  const bool same = std::all_of(choices.begin(), choices.end(), [&first](const OwnRoleChoice& c) {
    return c.reason == first;
  });
  return same ? first : std::string();
}

// Whether something was chosen that nobody signed yet, which goes with the page.
inline bool HasChosen(const std::vector<OwnRoleChoice>& choices) {
  return std::any_of(choices.begin(), choices.end(),
                     [](const OwnRoleChoice& c) { return c.on != c.chosen; });
}

// The people that a page shows of all, by what is searched in their addresses. Those whose
// switch the person moved stand in it whatever is searched: a review names them too.
struct ShownPeople {
  std::vector<size_t> rows;
  size_t matching = 0;  // of all, so also those past the last row
};
inline ShownPeople PeopleShown(const std::vector<std::string>& lowerEmails,
                               const std::vector<OwnRoleChoice>& choices,
                               const std::string& lowerQuery, size_t most) {
  ShownPeople shown;
  for (size_t i = 0; i < lowerEmails.size(); i++) {
    const bool moved = i < choices.size() && choices[i].on != choices[i].chosen;
    const bool matches =
        lowerQuery.empty() || lowerEmails[i].find(lowerQuery) != std::string::npos;
    if (!matches && !moved) continue;
    shown.matching++;
    if (shown.rows.size() < most || moved) shown.rows.push_back(i);
  }
  return shown;
}

}  // namespace urnw::sidecar::account
