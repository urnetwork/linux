// urnetworkd --check-release: checks a downloaded file against a release's
// signed SHA256SUMS with the sdk's rule (connect/releasesig), for
// install.sh --update, which cannot check ML-DSA-87 itself. The installed
// daemon was checked when it was installed; the new tarball is checked by it.
// The same interface as the provider program's `provider check-release`:
//
//   urnetworkd --check-release --probe        prints "check-release 1"
//   urnetworkd --check-release --release=V --name=FILE_NAME --file=PATH
//       --sums=PATH [--sig=PATH] [--sigs=PATH]
//
// Exit 0: the file is the one the signed list names. 3: the release is not
// signed, and the sdk's policy lets that through on the digest alone (the
// script warns). 10: refused, don't use the file.
//
// Pure: the sdk's check, file reading and hashing are passed in, so
// tests/CheckReleaseTest.cpp runs it with stand-ins.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "UpdateSignature.hpp"

namespace urnw::daemon {

inline constexpr int kCheckReleaseOk = 0;
inline constexpr int kCheckReleaseUnsigned = 3;
inline constexpr int kCheckReleaseRefused = 10;
inline constexpr const char* kCheckReleaseProbeAnswer = "check-release 1";

struct CheckReleaseIo {
  update::SdkSignatureCheck sdk;
  // the file's bytes, at most `cap`; nullopt when it cannot be read or is larger
  std::function<std::optional<std::string>(const std::string& path, std::uint64_t cap)> readFile;
  // the file's SHA-256, lowercase hex; "" when it cannot be read
  std::function<std::string(const std::string& path)> sha256File;
};

// `args`: the arguments after --check-release. `out` and `err` get what to
// print on stdout and stderr.
inline int RunCheckRelease(const std::vector<std::string>& args, const CheckReleaseIo& io, std::string& out,
                           std::string& err) {
  std::map<std::string, std::string> flags;
  bool probe = false;
  for (const std::string& arg : args) {
    if (arg == "--probe") {
      probe = true;
      continue;
    }
    const auto eq = arg.find('=');
    const std::string key = arg.substr(0, eq);
    if (eq == std::string::npos ||
        (key != "--release" && key != "--name" && key != "--file" && key != "--sums" && key != "--sig" &&
         key != "--sigs") ||
        flags.count(key)) {
      err = "check-release: unknown or repeated argument " + arg + "\n";
      return kCheckReleaseRefused;
    }
    flags[key] = arg.substr(eq + 1);
  }
  if (probe) {
    out = std::string(kCheckReleaseProbeAnswer) + "\n";
    return kCheckReleaseOk;
  }
  for (const char* required : {"--release", "--name", "--file", "--sums"}) {
    if (flags[required].empty()) {
      err = std::string("check-release: ") + required + " is needed\n";
      return kCheckReleaseRefused;
    }
  }
  // a path left out, or empty: the release does not have that file
  const auto read = [&](const char* flag, std::uint64_t cap, std::optional<std::string>& into) {
    const std::string& path = flags[flag];
    if (path.empty()) return true;
    into = io.readFile(path, cap);
    if (!into) err = std::string("check-release: cannot read ") + flag + " " + path + "\n";
    return into.has_value();
  };
  std::optional<std::string> sums;
  std::optional<std::string> sig;
  std::optional<std::string> sigs;
  if (!read("--sums", update::kMaxSumsBytes, sums) || !read("--sig", update::kMaxSigBytes, sig) ||
      !read("--sigs", update::kMaxSigsBytes, sigs)) {
    return kCheckReleaseRefused;
  }
  const update::SignatureCheck check = update::CheckReleaseSignatures(
      io.sdk, flags["--release"], flags["--name"], sums, sig, sigs, io.sha256File(flags["--file"]));
  if (!check.log.empty()) err += check.log + "\n";
  switch (check.verdict) {
    case update::SignatureVerdict::Verified:
      out = flags["--name"] + " matches the signed SHA256SUMS of release " + flags["--release"] + "\n";
      return kCheckReleaseOk;
    case update::SignatureVerdict::Unsigned:
      err += "check-release: release " + flags["--release"] + " is not signed; only its digest counts\n";
      return kCheckReleaseUnsigned;
    case update::SignatureVerdict::Refused:
      break;
  }
  err += "check-release: " + check.reason + "; don't use it\n";
  return kCheckReleaseRefused;
}

}  // namespace urnw::daemon
