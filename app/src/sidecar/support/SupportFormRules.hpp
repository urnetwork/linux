// When Support's form stands in the composer's place (S20), and what it says of the last
// press. Free of GTK and of the sdk's header, so the unit tests reach it.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <string_view>

namespace urnw::sidecar::support {

// Whose field is at the page's foot. The form's while the host names a reason why this
// computer's Sidecar can't start; it names none while there is one. A conversation that has
// lost its Sidecar takes nothing.
enum class Field { None, Conversation, Form };
inline Field FieldFor(bool conversationTakes, const std::string& helpReason, bool formIsThere) {
  if (!helpReason.empty()) return formIsThere ? Field::Form : Field::None;
  return conversationTakes ? Field::Conversation : Field::None;
}

// The one line over the form.
enum class FormSays { Nothing, Unknown, Offline, Failed, Sent };
inline FormSays WhatFormSays(std::string_view state, std::string_view error, bool offline) {
  // it may have arrived, which counts for more than that nothing can be sent now
  if (error == "unknown") return FormSays::Unknown;
  if (offline) return FormSays::Offline;
  if (!error.empty()) return FormSays::Failed;
  return state == "sent" ? FormSays::Sent : FormSays::Nothing;
}

}  // namespace urnw::sidecar::support
