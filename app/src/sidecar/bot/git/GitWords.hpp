// The words of git outside URnetwork (T78 to T84) for the sdk's ids: why something was
// refused or doesn't open, what the last act came to, and what a key is called. An id of a
// newer sdk has the words of a failure.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Why, by a SidecarGitRefused* id; "" for none. `host` is named where it shows another key
// than the one that was confirmed, with the key it shows.
std::string GitRefusalWords(const std::string& refusal, const std::string& host = {},
                            const std::optional<urnet::SidecarGitFingerprint>& shown = {});
// What the last act came to; "" for nothing, and where another part of the page says it.
std::string GitNoticeWords(const urnet::SidecarGitSnapshot& snapshot);
// What the person calls a key, else its kind.
std::string GitKeyName(const urnet::SidecarGitKey& key);
// What the person needs to know of a key before its facts; "" for nothing.
std::string GitKeyLine(const urnet::SidecarGitKey& key);
// A key's kind and its fingerprint, whole.
std::string GitFingerprintText(const urnet::SidecarGitFingerprint& fingerprint);
// Whose key a host has, and since when.
std::string GitHostLine(const urnet::SidecarGitHost& host);

}  // namespace urnw::sidecar::bot
