// The GUI api's credential across a device teardown (SdkHost.cpp). Binding a
// DeviceRemote replaces the api's user jwt with the device's client jwt, and
// closing it (the SDK's Api.closeDeviceOwner) clears that and leaves none, so
// after a teardown that leaves the person signed in, the referral code, the preferences and the subscription
// balance went out unauthorized: a tester whose daemon restarted saw
// "Something went wrong." on Referrals and on product updates, and Data usage
// stuck on "Loading...". SdkHost needs the SDK, so this reads its source.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <algorithm>
#include <string>

#include "WiringSource.hpp"

using namespace urnw::testing::wiring;

namespace {

// `text` with every run of whitespace collapsed to one space.
std::string Squeezed(const std::string& text) {
  std::string out;
  for (const char c : text) {
    const bool space = c == ' ' || c == '\n' || c == '\t' || c == '\r';
    if (!space) {
      out += c;
    } else if (!out.empty() && out.back() != ' ') {
      out += ' ';
    }
  }
  return out;
}

}  // namespace

UR_TEST(ApiAuthorization_TheStoredUserJwtGoesBack) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string restore = FunctionBody(host, "void SdkHost::RestoreApiAuthorizationLocked()");
  UR_EXPECT_TRUE(!restore.empty());
  // the sdk reads what is stored, this device's client and an older version's sign-in, and
  // installs nothing where there is none (its RestoreApiAuthorization). Off the main loop at
  // once; the main loop hands the disk's read to the stored sign-in's reader.
  UR_EXPECT_TRUE(Before(restore, "if (!OnMainLoop()) {", "networkSpace_->restoreApiAuthorization();"));
  const std::string posted = restore.substr(std::min(restore.size(), restore.find("storedSignInReader_.Post(")));
  UR_EXPECT_TRUE(Before(posted, "std::scoped_lock lock(mutex_);", "networkSpace_->restoreApiAuthorization();"));
  // a sign-out, or a device that started meanwhile, has its own credential
  UR_EXPECT_TRUE(Before(posted, "if (epoch != signInEpoch_.load() || signedOut_.load() || device_ || "
                                "!networkSpace_) return;",
                        "networkSpace_->restoreApiAuthorization();"));
  UR_EXPECT_FALSE(Contains(restore, "setByJwt("));
}

// setByJwt drops the store the jwt is renewed in (the SDK's
// setLoginNetworkByJwtWithLock), and without a device nothing names it again,
// so a network change and a teardown that install a stored sign-in name it
// right after. A launch doesn't: a renewal the server refuses could report its
// sign-out before the window hears one (MainWindow's SetAuthInvalidHandler).
UR_TEST(ApiAuthorization_AStoredSignInIsRenewedWithoutADevice) {
  const std::string host = ReadCode("SdkHost.cpp");
  struct Site {
    const char* signature;
    const char* installed;
  };
  for (const Site& site : {Site{"bool SdkHost::ApplyNetworkServer(", "if (!stored.byJwt.empty())"},
                           Site{"void SdkHost::RestoreApiAuthorizationLocked()",
                                "networkSpace_->restoreApiAuthorization(); if (stored)"}}) {
    const std::string body = Squeezed(FunctionBody(host, site.signature));
    UR_EXPECT_TRUE_MSG(std::string(site.signature) + " names the store after the jwt",
                       Contains(body, std::string(site.installed) +
                                          " api_->setNetworkCredentialStore(*localState_);"));
  }
  UR_EXPECT_FALSE(Contains(FunctionBody(host, "bool SdkHost::Initialize("),
                           "setNetworkCredentialStore("));
}

// Every teardown that leaves the person signed in puts it back, right after.
UR_TEST(ApiAuthorization_EveryStaleOrFailedDeviceTeardownRestoresIt) {
  const std::string host = ReadCode("SdkHost.cpp");
  for (const char* signature : {"TunnelStartResult SdkHost::StartTunnelLocked(",
                                "TunnelStartResult SdkHost::BindRemoteDeviceLocked(",
                                "void SdkHost::ConnectBestAvailableNow()",
                                "void SdkHost::ReconcileProviderLocked(",
                                "void SdkHost::OnRpcBindDeadline()",
                                // Retry's held restart (owner rule 2026-12-16)
                                "void SdkHost::RestartHeld()"}) {
    const std::string body = Squeezed(FunctionBody(host, signature));
    UR_EXPECT_TRUE_MSG(std::string(signature) + " tears the device down",
                       Contains(body, "TeardownDeviceLocked();"));
    UR_EXPECT_TRUE_MSG(
        std::string(signature) + " restores the api's credential right after it",
        Contains(body, "TeardownDeviceLocked(); RestoreApiAuthorizationLocked();"));
  }
}

// Sign-out and quit do not: the api must leave them without a credential, and
// a network change or a fresh sign-in installs its own.
UR_TEST(ApiAuthorization_SignOutQuitAndNetworkChangeDoNotRestoreIt) {
  const std::string host = ReadCode("SdkHost.cpp");
  for (const char* signature : {"void SdkHost::LogoutNow()", "void SdkHost::Shutdown()",
                                "bool SdkHost::ApplyNetworkServer(",
                                "void SdkHost::RegisterNetworkClient("}) {
    UR_EXPECT_TRUE_MSG(
        std::string(signature) + " does not restore the credential",
        !Contains(FunctionBody(host, signature), "RestoreApiAuthorizationLocked();"));
  }
  // 6 since 2026-12-16: Retry's held restart (SdkHost::RestartHeld) is one more
  // teardown that leaves the person signed in.
  UR_EXPECT_EQ(std::size_t{6}, CountOf(host, "RestoreApiAuthorizationLocked();"));
}
