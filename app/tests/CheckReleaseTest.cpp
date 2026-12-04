// urnetworkd --check-release (src/daemon/CheckRelease.hpp), with stand-ins
// for the sdk's check, the files and their hashes. install.sh --update asks
// the installed daemon this; packaging/tarball-update.test.sh tests that side.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include "daemon/CheckRelease.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace urnw;

const std::string kName = "urnetwork-daemon-2026.12.4-1112000000-amd64.install.tar.gz";
const std::string kHex = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

struct Stand {
  update::SdkSignatureAnswer answer{false, {}, kHex, "ed25519 good, ml-dsa-87 good"};
  std::map<std::string, std::string> files{{"/t/SHA256SUMS", "sums"}, {"/t/SHA256SUMS.sig", "sig"},
                                           {"/t/SHA256SUMS.sigs", "sigs"}};
  std::string fileHex = kHex;
  std::vector<std::string> seen;

  daemon::CheckReleaseIo Io() {
    daemon::CheckReleaseIo io;
    io.sdk = [this](const std::string& version, const std::string& fileName, const std::optional<std::string>& sums,
                    const std::optional<std::string>& sig, const std::optional<std::string>& sigs) {
      seen = {version, fileName, sums.value_or("(none)"), sig.value_or("(none)"), sigs.value_or("(none)")};
      return answer;
    };
    io.readFile = [this](const std::string& path, std::uint64_t cap) -> std::optional<std::string> {
      const auto it = files.find(path);
      if (it == files.end() || it->second.size() > cap) return std::nullopt;
      return it->second;
    };
    io.sha256File = [this](const std::string&) { return fileHex; };
    return io;
  }
};

const std::vector<std::string> kArgs = {"--release=2026.12.4-1112000000", "--name=" + kName, "--file=/t/download",
                                        "--sums=/t/SHA256SUMS", "--sig=/t/SHA256SUMS.sig", "--sigs=/t/SHA256SUMS.sigs"};

int Run(Stand& stand, const std::vector<std::string>& args, std::string* out = nullptr, std::string* err = nullptr) {
  std::string o;
  std::string e;
  const int rc = daemon::RunCheckRelease(args, stand.Io(), o, e);
  if (out) *out = o;
  if (err) *err = e;
  return rc;
}

}  // namespace

UR_TEST(checkReleaseProbeAnswersExactly) {
  Stand stand;
  std::string out;
  UR_EXPECT_TRUE(Run(stand, {"--probe"}, &out) == 0);
  UR_EXPECT_TRUE(out == "check-release 1\n");
}

UR_TEST(checkReleaseVouchedFileIsOk) {
  Stand stand;
  UR_EXPECT_TRUE(Run(stand, kArgs) == daemon::kCheckReleaseOk);
  UR_EXPECT_TRUE(stand.seen ==
                 std::vector<std::string>({"2026.12.4-1112000000", kName, "sums", "sig", "sigs"}));
}

UR_TEST(checkReleaseUnsignedIsThree) {
  Stand stand;
  stand.answer = {false, {}, "", "not signed"};
  UR_EXPECT_TRUE(Run(stand, kArgs) == daemon::kCheckReleaseUnsigned);
}

UR_TEST(checkReleaseRefusals) {
  Stand refusedBySdk;
  refusedBySdk.answer = {true, "both signatures are demanded: ed25519 good, ml-dsa-87 missing", {}, {}};
  std::string err;
  UR_EXPECT_TRUE(Run(refusedBySdk, kArgs, nullptr, &err) == daemon::kCheckReleaseRefused);
  UR_EXPECT_TRUE(err.find("ml-dsa-87 missing") != std::string::npos);

  Stand otherBytes;
  otherBytes.fileHex = std::string(64, 'f');
  UR_EXPECT_TRUE(Run(otherBytes, kArgs) == daemon::kCheckReleaseRefused);

  Stand unreadable;
  unreadable.files.erase("/t/SHA256SUMS.sigs");
  UR_EXPECT_TRUE(Run(unreadable, kArgs) == daemon::kCheckReleaseRefused);

  Stand tooBig;
  tooBig.files["/t/SHA256SUMS.sig"] = std::string(8192, 'x');
  UR_EXPECT_TRUE(Run(tooBig, kArgs) == daemon::kCheckReleaseRefused);

  Stand missingName;
  UR_EXPECT_TRUE(Run(missingName, {"--release=2026.12.4-1112000000", "--file=/t/download", "--sums=/t/SHA256SUMS"}) ==
                 daemon::kCheckReleaseRefused);

  Stand unknownFlag;
  std::vector<std::string> args = kArgs;
  args.push_back("--key=/etc/passwd");
  UR_EXPECT_TRUE(Run(unknownFlag, args) == daemon::kCheckReleaseRefused);
}

UR_TEST(checkReleaseAFileLeftOutReachesTheSdkAsMissing) {
  Stand stand;
  UR_EXPECT_TRUE(Run(stand, {"--release=2026.12.4-1112000000", "--name=" + kName, "--file=/t/download",
                             "--sums=/t/SHA256SUMS", "--sig=/t/SHA256SUMS.sig"}) == daemon::kCheckReleaseOk);
  UR_EXPECT_TRUE(stand.seen.size() == 5 && stand.seen[4] == "(none)");
}
