// Words the storage pages share. The ids are the sdk's (sidecar_storage*.go).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

inline std::string Size(int64_t byteCount) { return StoredSize(byteCount); }

// A size inside a sentence: "1.2 GB" stays one thing in a right-to-left one.
inline std::string SizeInSentence(int64_t byteCount) { return InSentence(Size(byteCount)); }

// A day and its time, "" for none.
inline std::string MomentText(int64_t atMillis) {
  return atMillis <= 0 ? std::string() : InOwnDigits(LocalDateTime(atMillis / 1000));
}

// What an act that did not simply succeed says, "" for nothing. The storage page,
// its pairings and its moves share the ids.
inline std::string OtherHolderKeptText() {
  return T_("storage_other_holder_kept",
            "Nothing changed. URnetwork’s servers know another device as the one with your "
            "network’s storage. Open URnetwork on that device.");
}

// What a disk didn't give any more, wherever a count of it isn't 0; the number isn't shown.
inline std::string LeftOutText() {
  return T_("storage_left_out",
            "Part of your storage can’t be read any more where it was kept, so it’s missing "
            "here.");
}

inline std::string NoticeText(const std::string& noticeId, const std::string& text) {
  // the dialog and the banner that set the password window up say this one
  if (noticeId.empty() || noticeId == urnet::SidecarStorageNoticeNoUnlock) return {};
  if (noticeId == urnet::SidecarStorageNoticeOtherHolder) return OtherHolderKeptText();
  if (noticeId == "refused")
    return text.empty() ? T_("storage_act_refused", "That change didn’t go through.") : text;
  return T_("storage_act_check", "No answer came for that change. Check what’s shown here.");
}

}  // namespace urnw::sidecar::storage
