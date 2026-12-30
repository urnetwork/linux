// A log as it leaves the app, to a file or the clipboard: masked as android's and
// apple's exports are (the sdk's upload mask).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <exception>
#include <optional>
#include <string>
#include <string_view>

#include <glib.h>
#include <urnetwork_sdk.hpp>

#include "LogText.hpp"

namespace urnw {

// `log`, a whole log, masked, or nothing when the mask fails: then nothing is saved.
inline std::optional<std::string> LogToSave(std::string_view log) {
  try {
    return logtext::MaskedLog(log, [](const std::string& text) { return urnet::maskLogText(text); });
  } catch (const std::exception& e) {
    g_warning("log: urnet::maskLogText threw: %s", e.what());
    return std::nullopt;
  }
}

}  // namespace urnw
