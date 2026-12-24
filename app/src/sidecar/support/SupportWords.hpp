// The words for the ids of the sdk's Support controller (sidecar_support_view_controller.go).
// Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "sidecar/Kit.hpp"

namespace urnw::sidecar::support {

// An item's number as support writes it.
inline std::string Number(const std::string& entry) { return "#" + entry; }
// "" for a status this build has no words for.
std::string StatusWords(const std::string& status, const std::string& fixedVersion = {});
Tone StatusTone(const std::string& status);
// How a message that isn't the person's own came, "" for theirs.
std::string SenderWords(const std::string& sender);
// Why support takes no messages, "" where nobody closed it: it is not open yet.
std::string ClosedWords(const std::string& reason);
// Why the message wasn't sent. "" for none.
std::string RefusalWords(const std::string& refusal);
// Today, Yesterday, else the date.
std::string DayWords(int64_t atMillis);

}  // namespace urnw::sidecar::support
