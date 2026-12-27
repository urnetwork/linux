// What the row of a rented computer's internet access says under its name, by the ids of the
// controller's snapshot (decision 1577). The way that the computer has now is the row's
// value, and the one that was chosen is never told as that. GTK-free:
// tests/SidecarEnclaveInternetTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::sidecar::account {

enum class InternetWay { Unknown, Exits, Exit, None, Direct };
inline InternetWay InternetWayOf(const std::string& mode) {
  if (mode == "auto") return InternetWay::Exits;
  if (mode == "exit") return InternetWay::Exit;
  if (mode == "none") return InternetWay::None;
  if (mode == "direct") return InternetWay::Direct;
  return InternetWay::Unknown;
}

// How it stands, and why that isn't what was chosen.
enum class InternetNote { None, Unavailable, Unasked, Changing, Unread, NotApplied };
inline InternetNote InternetNoteOf(const std::string& state, const std::string& reason,
                                   const std::string& chosen) {
  const bool known = InternetWayOf(chosen) != InternetWay::Unknown;
  if (state == "unavailable") return InternetNote::Unavailable;
  // two of the sentences have the chosen way in them
  if (state == "unasked") return known ? InternetNote::Unasked : InternetNote::Unavailable;
  if (reason == "changing") return known ? InternetNote::Changing : InternetNote::None;
  if (reason == "unread") return InternetNote::Unread;
  if (reason == "not_applied") return InternetNote::NotApplied;
  return InternetNote::None;
}

// Why a way can't be chosen now. One that is off for a reason this app doesn't know can't be
// chosen either.
enum class InternetWhyNot { None, Policy, AfterInput, Unasked, Unavailable };
inline InternetWhyNot InternetWhyNotOf(bool available, const std::string& why) {
  if (available) return InternetWhyNot::None;
  if (why == "policy") return InternetWhyNot::Policy;
  if (why == "after_input") return InternetWhyNot::AfterInput;
  if (why == "unasked") return InternetWhyNot::Unasked;
  return InternetWhyNot::Unavailable;
}

// What follows from the way that was asked for.
enum class InternetWarning { None, TookInput, ProviderSees };
inline InternetWarning InternetWarningOf(const std::string& warning) {
  if (warning == "took_input") return InternetWarning::TookInput;
  if (warning == "provider_sees") return InternetWarning::ProviderSees;
  return InternetWarning::None;
}

}  // namespace urnw::sidecar::account
