// Words the storage pages share. The ids are the sdk's (sidecar_storage*.go).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"

namespace urnw::sidecar::storage {

inline std::string Size(int64_t byteCount) { return StoredSize(byteCount); }

// A size inside a sentence: "1.2 GB" stays one thing in a right-to-left one.
inline std::string SizeInSentence(int64_t byteCount) { return InSentence(Size(byteCount)); }

// What an act that did not simply succeed says, "" for nothing. The storage page,
// its pairings and its moves share the ids.
inline std::string NoticeText(const std::string& noticeId, const std::string& text) {
  if (noticeId.empty()) return {};
  if (noticeId == "refused")
    return text.empty() ? T_("storage_act_refused", "That change didn't go through.") : text;
  return T_("storage_act_check", "No answer came for that change. Check what’s shown here.");
}

}  // namespace urnw::sidecar::storage
