// UpdateSignatureSdk -- the sdk's release-signature check (connect/releasesig,
// urnet::checkReleaseSignatures), shaped for update::CheckReleaseSignatures
// (UpdateSignature.hpp). The AppImage updater (UpdateChecker.cpp) and
// urnetworkd --check-release (daemon/CheckRelease.hpp) both use it, so both
// check with the keys and the policy built into the sdk.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <exception>
#include <optional>
#include <string>

#include <urnetwork_sdk.hpp>

#include "UpdateSignature.hpp"

namespace urnw::update {

// A file the release does not have goes to the sdk as no bytes at all. The
// sdk's error is the reason to refuse.
inline SdkSignatureAnswer SdkCheckReleaseSignatures(const std::string& version, const std::string& fileName,
                                                    const std::optional<std::string>& sums,
                                                    const std::optional<std::string>& sig,
                                                    const std::optional<std::string>& sigs) {
  const auto bytes = [](const std::optional<std::string>& file) {
    return file && !file->empty() ? reinterpret_cast<const uint8_t*>(file->data()) : nullptr;
  };
  const auto size = [](const std::optional<std::string>& file) {
    return file ? static_cast<int32_t>(file->size()) : 0;
  };
  try {
    const auto checked = urnet::checkReleaseSignatures(version, fileName, bytes(sums), size(sums), bytes(sig),
                                                       size(sig), bytes(sigs), size(sigs));
    if (!checked) return {true, "the sdk gave no answer", {}, {}};
    return {false, {}, checked->Sha256, checked->Log};
  } catch (const std::exception& e) {
    return {true, e.what(), {}, {}};
  }
}

}  // namespace urnw::update
