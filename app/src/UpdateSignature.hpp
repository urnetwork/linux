// UpdateSignature -- the updater's second check: the release's signed
// SHA256SUMS, on top of GitHub's per-asset digest (ReleaseSelection.hpp).
//
// A release carries
//   SHA256SUMS       lines of `<64 hex>  <asset name>`
//   SHA256SUMS.sig   the Ed25519 signature of SHA256SUMS (older apps read it)
//   SHA256SUMS.sigs  every signature of SHA256SUMS: Ed25519 and ML-DSA-87
// The sdk's CheckReleaseSignatures (connect/releasesig) checks them with the
// keys and the policy built into the sdk: the same rule as the provider
// program and the macOS app, so what is demanded, and what is only logged, is
// decided there. CheckReleaseSignatures below maps its answer to the update:
// the download must have the hash the signed list gives it.
//
// Pure: the sdk's check is passed in (UpdateChecker.cpp passes the real one),
// so tests/UpdateSignatureTest.cpp runs this with a stand-in.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace urnw::update {

inline constexpr const char* kSumsAssetName = "SHA256SUMS";
inline constexpr const char* kSumsSigAssetName = "SHA256SUMS.sig";
inline constexpr const char* kSumsSigsAssetName = "SHA256SUMS.sigs";

// All three are small; anything larger is not ours.
inline constexpr std::uint64_t kMaxSumsBytes = 1ull * 1024 * 1024;
inline constexpr std::uint64_t kMaxSigBytes = 4ull * 1024;
inline constexpr std::uint64_t kMaxSigsBytes = 64ull * 1024;

// What the sdk's check answered.
struct SdkSignatureAnswer {
  bool refused = false;  // do not install; `reason` says why
  std::string reason;
  std::string sha256;  // the signed line's hash; empty for an unsigned release the policy lets through
  std::string log;     // lines for the log
};

// The sdk's check: (release version, file name, SHA256SUMS, .sig, .sigs;
// nullopt for a file the release does not have).
using SdkSignatureCheck = std::function<SdkSignatureAnswer(
    const std::string& version, const std::string& fileName, const std::optional<std::string>& sums,
    const std::optional<std::string>& sig, const std::optional<std::string>& sigs)>;

enum class SignatureVerdict {
  Verified,  // signed, and the file's line matches
  Unsigned,  // not signed, and the sdk's policy lets it through: warn, proceed
  Refused,   // do not install; `reason` says why
};

struct SignatureCheck {
  SignatureVerdict verdict = SignatureVerdict::Refused;
  std::string reason;
  std::string log;  // the sdk's log lines
};

// `tag`: the release's tag (its version, without the v, is in every file
// name). `actualHex`: the downloaded file's SHA-256, any case.
inline SignatureCheck CheckReleaseSignatures(const SdkSignatureCheck& sdk, std::string_view tag,
                                             std::string_view assetName, const std::optional<std::string>& sums,
                                             const std::optional<std::string>& sig,
                                             const std::optional<std::string>& sigs, std::string_view actualHex) {
  if (!tag.empty() && tag.front() == 'v') tag.remove_prefix(1);
  const SdkSignatureAnswer answer = sdk(std::string(tag), std::string(assetName), sums, sig, sigs);
  if (answer.refused) {
    return {SignatureVerdict::Refused, "the release signatures do not check: " + answer.reason, answer.log};
  }
  if (answer.sha256.empty()) {
    return {SignatureVerdict::Unsigned, "the release is not signed", answer.log};
  }
  std::string actual(actualHex);
  for (char& c : actual) {
    if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
  }
  if (actual.empty() || actual != answer.sha256) {
    return {SignatureVerdict::Refused, "the download does not match its signed SHA256SUMS line (expected " + answer.sha256 + ")",
            answer.log};
  }
  return {SignatureVerdict::Verified, {}, answer.log};
}

}  // namespace urnw::update
