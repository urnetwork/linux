// What the pages of the person's own provider keys (A7 to A9) decide by themselves, which is
// little: the controller says what may be done and what comes next. Free of GTK and of the
// sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace urnw::sidecar::bot {

// How many of a key's notices ask for the person, and not only tell of something.
inline int64_t AsksOfPerson(const std::vector<std::string>& notices) {
  return std::count_if(notices.begin(), notices.end(), [](const std::string& notice) {
    return notice == "type_again" || notice == "refused" || notice == "choices" ||
           notice == "former";
  });
}

// What makes a step's sheet another one: its fields and what is typed in them stay while this
// does. A text that the person says yes to is a new one with every change of it.
inline std::string KeyStepPage(const std::string& kind, const std::string& act,
                               const std::string& provider, const std::string& text) {
  const bool read = kind == "terms" || kind == "warning";
  return kind + "\n" + act + "\n" + provider + "\n" + (read ? text : std::string());
}

// While a key is on its way to the person's devices, the act runs to its answer.
inline bool KeyStepHeld(std::string_view kind) { return kind == "saving"; }

// A provider that gives no list of its models: they are added by name.
inline bool AddsModelsByName(std::string_view listState) {
  return listState == "none" || listState == "unread";
}

// Whether a chosen model's price is the person's to enter: nobody else says it, or they did.
inline bool TakesPrice(bool chosen, bool known, bool persons) {
  return chosen && (!known || persons);
}

// Whether there is anything but space in `text`, which is never copied for it.
inline bool HasText(const char* text) {
  for (; text && *text; ++text) {
    if (static_cast<unsigned char>(*text) > ' ') return true;
  }
  return false;
}

}  // namespace urnw::sidecar::bot
