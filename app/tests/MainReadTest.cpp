// No read the GTK main loop makes waits on SdkHost's mutex_ while a command
// holds it across an rpc (MainRead.hpp). The policy is pure and read here;
// the call sites are read from the sources: every public getter that takes
// mutex_ answers through SdkHost::ReadOnMain, IsLoggedIn takes no lock at all,
// a synchronous save keeps what it saved for the reads before the queue
// settles, and the Developer page's bridge holds the lock while it uses the
// device. Before, each of those getters took mutex_ with scoped_lock on
// whatever thread called it, so the window waited for a held command: the
// Settings, Account, Network and Developer pages, the location chooser, the
// editors' Open, IsLoggedIn, the balance recovery's selection and the Pro
// upgrade's provide mode.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "MainRead.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using urnw::main_read::Source;
using urnw::main_read::SourceFor;

// The getters that take mutex_, every one through ReadOnMain now.
// SelectedProviderClientId takes no lock at all
// (tests/ProviderSheetRegression.py), and ParseByJwt and StoredByJwt answer
// the stored sign-in published off the main loop (MainReadWiring_
// NoMainLoopReadOfTheStoredSignIn, tests/StoredSignInRegression.py).
const std::vector<std::string>& MainReadGetters() {
  static const std::vector<std::string> names = {
      "CurrentNetworkServer", "GetVlessSettings", "GetControlDohUrls", "HasPendingWalletAuth",
      "HasPendingSsoAuth", "LastTunnelError", "RpcHostPort", "CurrentConnectReading",
      "ProviderStatusNow", "SelectedLocation", "ConnectedLocation", "GetPerformanceProfile",
      "GetBlockerEnabled", "GetRouteLocal", "CurrentKillSwitch", "CurrentKillSwitchStatus",
      "GetDnsResolverSettings", "GetDnsResolverStatus", "GetDnsBlockedCount", "DnsLookups",
      "DnsLookupsPendingCount", "ThroughputPoints", "ThroughputWindowSeconds",
      "ClientTransportDistribution", "ProviderTransportDistribution", "ProviderThroughputPoints",
      "ExtenderThroughputPoints", "HasProviderStats", "DeviceHasProviderStats",
      "GetTransportSettings", "GetProviderTransportSettings", "GetTransportStatus",
      "GetProviderTransportStatus", "BlockActions", "BlockStatsSnapshot", "BlockActionOverrides",
      "ClientId", "ContractRows", "ContractsPendingCount", "GetLocationsSnapshot",
      "ConnectedProvidePeers", "ConnectedPeerCount",
      "ProviderIdentityRows", "ConnectedProviderLocations",
      "GetExtenderStatus", "GetExtenderProvideStatus", "ProviderExtenderProvideStatus",
      "GetProvideExtender", "MeasurementsSwitchWritable", "GetMeasurementsEnabled",
      "PortMappingSwitchWritable", "GetProvideExtenderPortMapping",
      "GetExtenderSettings", "GetPrivateExtender", "GetProvideControlMode", "ProvideEnabled"};
  return names;
}

}  // namespace

UR_TEST(MainRead_OffTheMainLoopAReadWaitsForTheLock) {
  for (const bool busy : {false, true}) {
    for (const bool lockFree : {false, true}) {
      UR_EXPECT_TRUE(SourceFor(/*onMainLoop=*/false, busy, lockFree) == Source::Locked);
    }
  }
}

UR_TEST(MainRead_OnTheMainLoopAReadNeverWaits) {
  // commands outstanding: a command may hold the lock, and an edit queued
  // from the main loop may not have applied, so its kept value answers
  UR_EXPECT_TRUE(SourceFor(true, /*commandsBusy=*/true, /*lockFree=*/true) == Source::Snapshot);
  UR_EXPECT_TRUE(SourceFor(true, /*commandsBusy=*/true, /*lockFree=*/false) == Source::Snapshot);
  // the lock taken (a worker, a listener thread's read): no wait either
  UR_EXPECT_TRUE(SourceFor(true, /*commandsBusy=*/false, /*lockFree=*/false) == Source::Snapshot);
  // idle and free: a fresh read, which is kept
  UR_EXPECT_TRUE(SourceFor(true, /*commandsBusy=*/false, /*lockFree=*/true) == Source::Locked);
}

UR_TEST(MainReadWiring_EveryLockedGetterAnswersThroughReadOnMain) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  for (const std::string& name : MainReadGetters()) {
    const size_t at = host.find("SdkHost::" + name + "() {");
    UR_EXPECT_TRUE_MSG(name, at != std::string::npos);
    if (at == std::string::npos) continue;
    const std::string body = wiring::FunctionBody(host, host.substr(at, name.size() + 13));
    UR_EXPECT_TRUE_MSG(name, wiring::Contains(body, "return ReadOnMain<"));
    UR_EXPECT_TRUE_MSG(name, wiring::Contains(body, "(\"" + name + "\", [&]()"));
    UR_EXPECT_FALSE(wiring::Before(body, "std::scoped_lock lock(mutex_);", "ReadOnMain<"));
  }
  // the read: off the main loop under the lock, on it by the pure policy,
  // with a try_lock and never a wait
  const std::string read = wiring::FunctionBody(host, "T SdkHost::ReadOnMain(const char* key,");
  UR_EXPECT_TRUE(wiring::Before(read, "if (!OnMainLoop()) {", "std::scoped_lock lock(mutex_);"));
  UR_EXPECT_TRUE(wiring::Before(read, "lock.try_lock()", "main_read::SourceFor("));
  UR_EXPECT_EQ(1, int(wiring::CountOf(read, "scoped_lock")));
}

UR_TEST(MainReadWiring_IsLoggedInTakesNoLock) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::string loggedIn = wiring::FunctionBody(host, "bool SdkHost::IsLoggedIn() {");
  UR_EXPECT_FALSE(wiring::Contains(loggedIn, "mutex_"));
  UR_EXPECT_TRUE(wiring::Contains(loggedIn, "return !signedOut_.load() && hasClientJwt_.load();"));
  // the mirror follows every place the stored client jwt changes
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "bool SdkHost::Initialize("),
      "hasClientJwt_.store(!launch.byClientJwt.empty());"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "bool SdkHost::ApplyNetworkServer("),
                                  "hasClientJwt_.store(loggedIn);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::FinishNetworkClientRegistration("),
                                  "hasClientJwt_.store(true);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::LogoutNow() {"),
                                  "hasClientJwt_.store(false);"));
}

// The sdk's LocalState reads the stored sign-in under its auth lock, which
// every write holds through its sync to disk (factury crash/ios ROOT-CAUSES
// I2). Every read of it in SdkHost is the stored sign-in's one read
// (ReadStoredSignIn), which runs off the main loop but at the launch, or the
// start's, on the command queue's worker; the main loop's reads answer what
// that read published. Before, ParseByJwt and StoredByJwt read it on the main
// loop, and so did the health poll's provider reconcile, the log upload's
// request, a teardown's restore of the Api's token and the device list's.
UR_TEST(MainReadWiring_NoMainLoopReadOfTheStoredSignIn) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::string reader =
      wiring::FunctionBody(host, "SdkHost::StoredSignIn SdkHost::ReadStoredSignIn(");
  const std::string start = wiring::FunctionBody(host, "TunnelStartResult SdkHost::StartTunnelLocked(");
  UR_EXPECT_FALSE(reader.empty());
  UR_EXPECT_FALSE(start.empty());
  for (const std::string read : {"getAuthStateSnapshot()", "getByJwt()", "parseByJwt()",
                                 "parseByClientJwt()", "getByClientJwt()", "getInstanceId()"}) {
    // the start's two reads, on the worker
    const size_t startReads = wiring::CountOf(start, read);
    UR_EXPECT_TRUE_MSG(read, wiring::CountOf(reader, read) + startReads == wiring::CountOf(host, read));
  }
  UR_EXPECT_EQ(1, int(wiring::CountOf(start, "getByClientJwt()")));
  UR_EXPECT_EQ(1, int(wiring::CountOf(start, "getInstanceId()")));
  // the main loop answers what a read off it published
  for (const char* signature : {"std::optional<urnet::ByJwt> SdkHost::ParseByJwt() {",
                                "std::string SdkHost::StoredByJwt() {"}) {
    const std::string body = wiring::FunctionBody(host, signature);
    UR_EXPECT_TRUE_MSG(signature,
                       wiring::Before(body, "if (OnMainLoop()) return PublishedStoredSignIn().", "ReadStoredSignInNow()"));
    UR_EXPECT_FALSE(wiring::Contains(body, "ReadOnMain<"));
  }
  const std::string locked = wiring::FunctionBody(host, "SdkHost::StoredSignIn SdkHost::StoredSignInLocked() {");
  UR_EXPECT_TRUE(wiring::Before(locked, "if (OnMainLoop()) return PublishedStoredSignIn();", "return ReadStoredSignInNow();"));
  // ...which the code under mutex_ that the main loop runs takes
  for (const char* signature : {"void SdkHost::ReconcileProviderLocked(",
                                "bool SdkHost::RequestLogUpload("}) {
    UR_EXPECT_TRUE_MSG(signature, wiring::Contains(wiring::FunctionBody(host, signature),
                                                   "StoredSignInLocked()"));
  }
  // the restore of the Api's credential reads the disk in the sdk: off the main loop, or on
  // the reader; the device list reads none
  UR_EXPECT_TRUE(wiring::Before(
      wiring::FunctionBody(host, "void SdkHost::RestoreApiAuthorizationLocked() {"),
      "if (!OnMainLoop()) {", "storedSignInReader_.Post("));
  UR_EXPECT_FALSE(wiring::Contains(
      wiring::FunctionBody(host, "bool SdkHost::OpenManageDevicesOnApiLocked(bool forSignIn) {"),
      "StoredSignIn"));
  // who is signed in, also where only this device's client is stored
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "std::string SdkHost::StoredClaimsJwt() {"),
      "OnMainLoop() ? PublishedStoredSignIn() : ReadStoredSignInNow();"));
  // published where the stored sign-in changes: a sign-in's two writes, the
  // sign-out (held at once, its wipe read on the worker), a replaced space
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(host, "void SdkHost::RegisterNetworkClient("),
                                "localState_->setByJwt(byJwt);", "ReadStoredSignInNow();"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(host, "void SdkHost::FinishNetworkClientRegistration("),
                                "*publishedEpoch = signInEpoch_.fetch_add(1) + 1;",
                                "if (published) ReadStoredSignInNow();"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(host, "void SdkHost::Logout() {"),
                                "signInEpoch_.fetch_add(1)", "HoldStoredSignIn();"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(host, "void SdkHost::LogoutNow() {"),
                                "localState_->logout();", "ReadStoredSignInNow("));
  // ...as the wipe's read, which ends the hold (comments are blanked)
  const std::string logoutNow = wiring::FunctionBody(host, "void SdkHost::LogoutNow() {");
  const size_t wipe = logoutNow.find("ReadStoredSignInNow(");
  UR_EXPECT_TRUE(wipe != std::string::npos &&
                 wiring::Contains(logoutNow.substr(wipe, logoutNow.find(';', wipe) - wipe), "true)"));
  for (const char* signature : {"bool SdkHost::Initialize(", "bool SdkHost::ApplyNetworkServer("}) {
    UR_EXPECT_TRUE_MSG(signature, wiring::Before(wiring::FunctionBody(host, signature),
                                                 "localState_ = asyncLocalState_->getLocalState();",
                                                 "AdoptStoredSignInLocalStateLocked();"));
  }
  // the listeners are told once their read published
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(host, "TunnelStartResult SdkHost::BindRemoteDeviceLocked("),
                                "ReadStoredSignInOffMain([this] {", "if (onJwtRefreshed_) onJwtRefreshed_();"));
  // the account's credential went or came: the reader publishes it, and the window draws after
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(wiring::ReadCode("SdkHost.hpp"),
                           "void ReadStoredSignInAgain(std::function<void()> then) {"),
      "ReadStoredSignInOffMain(std::move(then));"));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(window, "void MainWindow::ApplySignInSaid() {"),
      "host_.ReadStoredSignInAgain([this] { PostToMain([this] { RefreshAccountSignIn(); }); });"));
  // that the server ended the sign-in is the sidecar host's to follow
  UR_EXPECT_FALSE(wiring::Contains(host, "AccountSignInRequired"));
  UR_EXPECT_FALSE(wiring::Contains(host, "AccountSignInNotice("));
  // and the notice's dismissal, a write under the same lock, is a step of the sdk's host, which
  // it queues: the api's own, which writes at once, is called nowhere
  const std::string shell = wiring::ReadCode("sidecar/Host.cpp");
  UR_EXPECT_TRUE(
      wiring::Contains(wiring::FunctionBody(shell, "void Host::DismissAccountNotice() {"),
                       "if (desktop()) desktop()->dismissAccountNotice();"));
  UR_EXPECT_TRUE(wiring::Contains(window, "sidecar_->DismissAccountNotice();"));
  for (const std::string* code : {&host, &window, &shell})
    UR_EXPECT_FALSE(wiring::Contains(*code, "dismissAccountSignInNotice("));
  const std::string sdk = wiring::ReadSdk("sidecar_desktop_host_sign_out.go");
  if (!sdk.empty()) {
    UR_EXPECT_TRUE(wiring::Before(
        wiring::FunctionBody(sdk, "func (self *SidecarDesktopHost) DismissAccountNotice()"),
        "self.do(func() {", "self.api.DismissAccountSignInNotice()"));
  }
}

// The setters the main loop calls take mutex_ only inside the work they queue
// (SdkHost.hpp, the editors' writes), or on a worker of their own (the
// extender reset): a command holds mutex_ across its rpc to the daemon, and
// each of these waited for it on the main loop before
// (tests/SetterRegression.py). A setter that writes through another takes no
// lock of its own.
UR_TEST(MainReadWiring_NoSetterTakesTheLockOnTheMainLoop) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const char* setters[] = {
      "void SdkHost::SetPerformanceProfile(", "void SdkHost::SetBlockerEnabled(",
      "void SdkHost::SetAlwaysUseExtenders(", "void SdkHost::SetKillSwitch(",
      "void SdkHost::SetDnsResolverSettings(", "void SdkHost::SetDnsResolverSettingsIf(",
      "void SdkHost::SetTransportSettingsIf(", "void SdkHost::SetTransportSettings(",
      "void SdkHost::SetProviderTransportSettings(", "void SdkHost::SetProvideControlMode(",
      "void SdkHost::SetProvideShareLimits(", "void SdkHost::SetProvideExtender(",
      "void SdkHost::SetMeasurementsEnabled(", "void SdkHost::SetProvideExtenderPortMapping(",
      "void SdkHost::RefreshJwt(", "void SdkHost::AddBlockActionOverride(",
      "void SdkHost::RemoveBlockActionOverride(",
      // the split tunnel's writes: the rules screen's, the inspector's quick
      // actions, an app row's mode, the installed apps and the availability
      // (sdk SplitRulesViewController, AppSplitViewController)
      "void SdkHost::SplitRulesAction(", "void SdkHost::RunSplitQuickAction(",
      "void SdkHost::SetSplitAppMode(", "void SdkHost::SetInstalledApps(",
      "void SdkHost::SetAppSplitAvailability(",
      "void SdkHost::SetFavoriteLocation(", "void SdkHost::SetExcludedExitLocation(",
      "void SdkHost::SetContractsAtTop(", "void SdkHost::SetDnsLookupsAtTop(",
      "void SdkHost::FilterLocations(", "void SdkHost::SetProviderStatusPolling(",
      "void SdkHost::SetProviderExtenderPolling(",
      "void SdkHost::ReconcileProviderAfterSpaceChange(", "bool SdkHost::ApplyNetworkServer(",
      "void SdkHost::SetVlessSettings(", "void SdkHost::SetControlDohUrls(",
      "std::string SdkHost::SetIngressCountryCode(", "void SdkHost::SetExtenderSettings(",
      "void SdkHost::ImportExtenderShare(", "void SdkHost::SetPrivateExtender(",
      "bool SdkHost::ResetExtenders(",
      "std::optional<urnet::ExtenderShareResult> SdkHost::BuildExtenderShare(",
      "std::optional<urnet::ExtenderShareDecodeResult> SdkHost::DecodeExtenderShare(",
      // the Appearance setting's write (owner 2026-12-07)
      "void SdkHost::SetAppearance(",
      // the connect options' profile build, and every action of the Advanced
      // panel's controller (sdk AdvancedSettingsViewController: the editor's
      // writes, the carriers wanted, the speed check and a row's remove icon)
      "void SdkHost::SetConnectOptions(", "void SdkHost::TurnOffPostQuantum(",
      "void SdkHost::AdvancedPanelAction("};
  for (const char* signature : setters) {
    const std::string body = wiring::FunctionBody(host, signature);
    UR_EXPECT_TRUE_MSG(signature, !body.empty());
    const size_t lock = body.find("mutex_");
    if (lock == std::string::npos) continue;
    const size_t queued = std::min(body.find("RunCommand("), body.find("std::thread("));
    UR_EXPECT_TRUE_MSG(signature, queued != std::string::npos && queued < lock);
  }
  // the settled queue's handler, on the main loop, takes no mutex_ either
  const std::string constructor = wiring::FunctionBody(host, "SdkHost::SdkHost()");
  UR_EXPECT_FALSE(wiring::Contains(constructor, "mutex_"));
  // and the provider statistics' tick runs its poll on its own worker
  const std::string schedule =
      wiring::FunctionBody(host, "void SdkHost::ScheduleProviderStatsPollLocked(bool readNow) {");
  UR_EXPECT_TRUE(wiring::Before(schedule, "self->providerStatsPoller_.Post([self] {",
                                "std::scoped_lock pollLock(self->mutex_);"));
}

UR_TEST(MainReadWiring_ASynchronousSaveKeepsWhatItSaved) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::pair<const char*, const char*> saves[] = {
      {"void SdkHost::SetVlessSettings(", "(\"GetVlessSettings\","},
      {"void SdkHost::SetControlDohUrls(", "\"GetControlDohUrls\","},
      {"void SdkHost::SetExtenderSettings(", "(\"GetExtenderSettings\","},
      {"void SdkHost::SetPrivateExtender(", "(\"GetPrivateExtender\","},
      // the DNS sheet's saves: what the device took, so a pick shows at once
      {"void SdkHost::SetDnsResolverSettingsIf(", "(\"GetDnsResolverSettings\","}};
  for (const auto& [signature, key] : saves) {
    const std::string body = wiring::FunctionBody(host, signature);
    UR_EXPECT_TRUE_MSG(signature, wiring::Before(body, "KeepOnMain<", key));
  }
}

UR_TEST(MainReadWiring_TheDeveloperBridgeHoldsTheLockOverTheDevice) {
  const std::string page = wiring::ReadCode("DeveloperPage.cpp");
  UR_EXPECT_FALSE(wiring::Contains(page, "host_.device()"));
  UR_EXPECT_FALSE(wiring::Contains(page, "host_.hasDevice()"));
  UR_EXPECT_EQ(2, int(wiring::CountOf(page, "host_.LockedDevice(deviceLock)")));
  // a block's lock ends before the snapshot takes it again
  UR_EXPECT_TRUE(wiring::Before(
      wiring::FunctionBody(page, "void DeveloperPage::ResetMeasurements() {"),
      "if (std::unique_lock<std::mutex> deviceLock;", "const Snapshot snap = ReadSnapshot();"));
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(wiring::Before(
      wiring::FunctionBody(host, "urnet::DeviceRemote* SdkHost::LockedDevice(std::unique_lock<std::mutex>& lock) {"),
      "lock = std::unique_lock<std::mutex>(mutex_);", "return &*device_;"));
}


UR_TEST(MainReadSnapshots_AccountChangeRetiresEveryOldValueWhileBusy) {
  urnw::main_read::Snapshots snapshots;
  snapshots.Keep("dns", 7, std::string("account-a-resolver"));
  snapshots.Keep("traffic", 7, 123);
  UR_EXPECT_TRUE(snapshots.Get<std::string>("dns", 7) == "account-a-resolver");
  // A new sign-in or network space has not completed its first worker read.
  UR_EXPECT_TRUE(snapshots.Get<std::string>("dns", 8).empty());
  UR_EXPECT_EQ(0, snapshots.Get<int>("traffic", 8));
  snapshots.Keep("dns", 8, std::string("account-b-resolver"));
  UR_EXPECT_TRUE(snapshots.Get<std::string>("dns", 8) == "account-b-resolver");
  UR_EXPECT_EQ(0, snapshots.Get<int>("traffic", 8));
}

UR_TEST(MainReadSnapshots_FirstWriteAfterAccountChangeRetiresOtherKeys) {
  urnw::main_read::Snapshots snapshots;
  snapshots.Keep("dns", 7, std::string("account-a-resolver"));
  snapshots.Keep("traffic", 7, 123);
  snapshots.Keep("dns", 8, std::string("account-b-resolver"));
  UR_EXPECT_EQ(0, snapshots.Get<int>("traffic", 8));
  UR_EXPECT_TRUE(snapshots.Get<std::string>("dns", 8) == "account-b-resolver");
}

UR_TEST(MainReadWiring_AuthTransitionsRetireMirrors) {
  const auto host = wiring::ReadCode("SdkHost.cpp");
  for (const auto* signature : {"bool SdkHost::ApplyNetworkServer(",
                               "void SdkHost::FinishNetworkClientRegistration(",
                               "void SdkHost::Logout() {"}) {
    UR_EXPECT_TRUE_MSG(signature, wiring::Contains(wiring::FunctionBody(host, signature),
                                                  "signInEpoch_.fetch_add(1)"));
  }
  const auto read = wiring::FunctionBody(host, "T SdkHost::ReadOnMain(const char* key,");
  UR_EXPECT_TRUE(wiring::Contains(read, "mainReads_.Get<T>(key, epoch)"));
  UR_EXPECT_TRUE(wiring::Contains(read, "mainReads_.Keep<T>(key, epoch, value)"));
}

UR_TEST(MainReadSnapshots_RetiredGenerationCannotReplaceNewValues) {
  urnw::main_read::Snapshots snapshots;
  snapshots.Keep("dns", 8, std::string("account-b-resolver"));
  snapshots.Keep("dns", 7, std::string("account-a-resolver"));
  UR_EXPECT_TRUE(snapshots.Get<std::string>("dns", 7).empty());
  UR_EXPECT_TRUE(snapshots.Get<std::string>("dns", 8) == "account-b-resolver");
}
