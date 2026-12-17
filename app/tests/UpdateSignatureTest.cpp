// The updater's signed-SHA256SUMS decision (src/UpdateSignature.hpp): the
// sdk's CheckReleaseSignatures (connect/releasesig, tested in Go) decides
// with its built-in keys and policy, and this maps its answer to the update.
// A stand-in answers here, so the test needs neither the sdk nor libcrypto.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include "ReleaseSelection.hpp"
#include "UpdateSignature.hpp"

#include <optional>
#include <string>
#include <vector>

namespace {

using namespace urnw::update;

const std::string kAsset = "URnetwork-2026.12.4-1112000000-x86_64.AppImage";
const std::string kHexA = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
const std::string kHexB = "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210";

struct Seen {
  std::vector<std::string> args;
};

SdkSignatureCheck Stand(SdkSignatureAnswer answer, Seen* seen = nullptr) {
  return [answer, seen](const std::string& version, const std::string& fileName,
                        const std::optional<std::string>& sums, const std::optional<std::string>& sig,
                        const std::optional<std::string>& sigs) {
    if (seen) {
      seen->args = {version, fileName, sums.value_or("(none)"), sig.value_or("(none)"), sigs.value_or("(none)")};
    }
    return answer;
  };
}

}  // namespace

UR_TEST(updateSignatureTheSdkVouchesForTheFile) {
  Seen seen;
  const SignatureCheck check =
      CheckReleaseSignatures(Stand({false, {}, kHexA, "ed25519 good, ml-dsa-87 good"}, &seen), "v2026.12.4-1112000000",
                             kAsset, std::string("sums"), std::string("sig"), std::string("sigs"),
                             "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF");
  UR_EXPECT_TRUE(check.verdict == SignatureVerdict::Verified);
  UR_EXPECT_TRUE(check.log == "ed25519 good, ml-dsa-87 good");
  // the version without the v, the file's name, and all three files
  UR_EXPECT_TRUE(seen.args == std::vector<std::string>({"2026.12.4-1112000000", kAsset, "sums", "sig", "sigs"}));
}

UR_TEST(updateSignatureAMissingFileReachesTheSdkAsMissing) {
  Seen seen;
  CheckReleaseSignatures(Stand({false, {}, kHexA, ""}, &seen), "2026.12.4-1112000000", kAsset, std::string("sums"),
                         std::string("sig"), std::nullopt, kHexA);
  UR_EXPECT_TRUE(seen.args.size() == 5 && seen.args[4] == "(none)");
}

UR_TEST(updateSignatureUnsignedProceedsWhenTheSdkAllows) {
  const SignatureCheck check = CheckReleaseSignatures(Stand({false, {}, "", "not signed"}), "v2026.12.4-1112000000",
                                                      kAsset, std::nullopt, std::nullopt, std::nullopt, kHexA);
  UR_EXPECT_TRUE(check.verdict == SignatureVerdict::Unsigned);
}

UR_TEST(updateSignatureTheSdksRefusalRefusesWithItsReason) {
  const SignatureCheck check = CheckReleaseSignatures(
      Stand({true, "both signatures are demanded: ed25519 good, ml-dsa-87 missing", {}, {}}),
      "v2026.12.4-1112000000", kAsset, std::string("sums"), std::string("sig"), std::nullopt, kHexA);
  UR_EXPECT_TRUE(check.verdict == SignatureVerdict::Refused);
  UR_EXPECT_TRUE(check.reason.find("ml-dsa-87 missing") != std::string::npos);
}

UR_TEST(updateSignatureAFileTheListDoesNotVouchForIsRefused) {
  const SignatureCheck check = CheckReleaseSignatures(Stand({false, {}, kHexA, ""}), "v2026.12.4-1112000000", kAsset,
                                                      std::string("sums"), std::string("sig"), std::string("sigs"), kHexB);
  UR_EXPECT_TRUE(check.verdict == SignatureVerdict::Refused);
  // and an empty hash never matches
  UR_EXPECT_TRUE(CheckReleaseSignatures(Stand({false, {}, kHexA, ""}), "v2026.12.4-1112000000", kAsset,
                                        std::string("sums"), std::string("sig"), std::string("sigs"), "")
                     .verdict == SignatureVerdict::Refused);
}

UR_TEST(updateSignatureSelectionCarriesTheSignedFiles) {
  const std::string tag = "v2026.11.25-123456789";
  Release rel;
  rel.tag = tag;
  const std::string name = AssetNameFor(InstallKind::AppImage, VersionFromTag(tag), "amd64");
  rel.assets.push_back({name, FeedAssetUrl(tag, name), "sha256:" + kHexA});
  const std::int64_t now = CodeUnixSeconds(123456789) + 60;

  Selection unsigned_ = SelectRelease({rel}, 1, InstallKind::AppImage, "amd64", now);
  UR_EXPECT_TRUE(unsigned_.code != 0);
  UR_EXPECT_FALSE(unsigned_.sumsAttached || unsigned_.sigAttached || unsigned_.sigsAttached);

  rel.assets.push_back({"SHA256SUMS", FeedAssetUrl(tag, "SHA256SUMS"), ""});
  rel.assets.push_back({"SHA256SUMS.sig", FeedAssetUrl(tag, "SHA256SUMS.sig"), ""});
  rel.assets.push_back({"SHA256SUMS.sigs", FeedAssetUrl(tag, "SHA256SUMS.sigs"), ""});
  Selection s = SelectRelease({rel}, 1, InstallKind::AppImage, "amd64", now);
  UR_EXPECT_TRUE(s.sumsAttached && s.sigAttached && s.sigsAttached);
  UR_EXPECT_TRUE(s.sumsUrl == FeedAssetUrl(tag, "SHA256SUMS"));
  UR_EXPECT_TRUE(s.sigUrl == FeedAssetUrl(tag, "SHA256SUMS.sig"));
  UR_EXPECT_TRUE(s.sigsUrl == FeedAssetUrl(tag, "SHA256SUMS.sigs"));

  // a file hosted elsewhere still counts as listed, with no URL: refused at apply
  rel.assets.back().url = "https://example.com/SHA256SUMS.sigs";
  s = SelectRelease({rel}, 1, InstallKind::AppImage, "amd64", now);
  UR_EXPECT_TRUE(s.sigsAttached);
  UR_EXPECT_TRUE(s.sigsUrl.empty());
}
