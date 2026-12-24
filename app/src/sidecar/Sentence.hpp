// The sentences of the sidecar's screens: a line of the catalog with its values in place, in
// the app's direction and with one kind of digits. Apart from KitRules.hpp, whose rules
// need no GLib.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <type_traits>
#include <utility>

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"

namespace urnw::sidecar {

// A value of a sentence: a number in the language's own digits, any text as it is.
template <typename T>
inline std::string ValueText(T&& value) {
  if constexpr (std::is_arithmetic<typename std::decay<T>::type>::value) {
    return InOwnDigits(urnw::ToText(value));
  } else {
    return urnw::ToText(std::forward<T>(value));
  }
}

// A sentence of the catalog with its values in place. Every sidecar screen that fills
// one in gets this one, not the one of I18n.hpp. What is copied, saved, put into a field or
// sent takes urnw::Format, or the direction mark goes with it (SidecarPlainTextTest).
template <typename... Args>
inline std::string Format(const char* fmt, Args&&... args) {
  return InAppDirection(FormatArgs(fmt, {ValueText(std::forward<Args>(args))...}));
}

}  // namespace urnw::sidecar
