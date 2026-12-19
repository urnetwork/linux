// Compiled with the actual SdkHost methods SetterRegression.py extracts: the
// setters the window calls on the main loop, the command queue's RunCommand,
// the main loop's ReadOnMain and KeepOnMain, and the getters an edit starts
// from, over the real ConnectCommandQueue and a fake sdk. The fake device and
// local state record every write in one log; mutex_ tells when the main loop
// waits to take it; what the setters reach besides (the kill switch's leg 3,
// the provider reconcile, the statistics' poll) records in the log too.
//
// Each setter is called on the main loop once while a command holds mutex_
// (a barrier, not a sleep): it must answer. Then, with the commands still
// outstanding, the main loop's reads must answer what the edits wrote. Then
// the command ends: the writes must reach the device and the local state in
// the order the calls were made, and the editors' outcomes must come back.
// The 30 s bounds only end a run that does neither.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "ConnectCommandQueue.hpp"
#include "ExitLocationEdit.hpp"
#include "LocationFeed.hpp"
#include "MainRead.hpp"

// What the main loop waits on, told to the test's thread. Only the main
// loop's waits count, never the command worker's.
struct Watch {
  std::mutex lock;
  std::condition_variable changed;
  std::thread::id mainLoop;
  int mutexWaiting = 0;
  bool done = false;

  void Reset(std::thread::id thread) {
    std::lock_guard<std::mutex> guard(lock);
    mainLoop = thread;
    mutexWaiting = 0;
    done = false;
  }
  bool OnMainLoop() {
    std::lock_guard<std::mutex> guard(lock);
    return mainLoop == std::this_thread::get_id();
  }
  void Count(int delta) {
    {
      std::lock_guard<std::mutex> guard(lock);
      if (mainLoop != std::this_thread::get_id()) return;
      mutexWaiting += delta;
    }
    changed.notify_all();
  }
};
Watch watch;

// Every write that reached the fake device, local state or daemon, in order.
struct Log {
  std::mutex lock;
  std::vector<std::string> entries;
  void Add(std::string entry) {
    std::lock_guard<std::mutex> guard(lock);
    entries.push_back(std::move(entry));
  }
};
Log effects;

// The command worker's results, run on the test's thread as the main loop.
std::mutex postedLock;
std::deque<std::function<void()>> posted;
void PostToMain(std::function<void()> apply) {
  std::lock_guard<std::mutex> guard(postedLock);
  posted.push_back(std::move(apply));
}
void g_warning(const char*, ...) {}

namespace ctl {
enum class KillSwitchState { Off, Armed, Connected };
}
namespace provide {
enum class ExtenderSwitchSource { None, Device, Daemon };
}

namespace urnet {
using StringList = std::vector<std::string>;
struct PerformanceProfile {
  std::string window_type;
};
struct DnsResolverSettings {
  std::string preset;
};
struct TransportSettings {
  std::string mode;
};
struct ProvideShareLimits {
  int64_t max_bytes_per_second = 0;
  int64_t monthly_byte_count = 0;
};
struct BlockOverride {
  bool Block = false;
};
struct RouteOverride {
  bool Local = false;
  bool Pin = false;
};
struct BlockActionOverride {
  std::optional<std::string> OverrideId;
  StringList Hosts;
  std::optional<::urnet::BlockOverride> BlockOverride;
  std::optional<::urnet::RouteOverride> RouteOverride;
};
using BlockActionOverrideList = std::vector<BlockActionOverride>;
struct ConnectLocationId {
  std::optional<std::string> client_id;
  std::optional<std::string> location_id;
  std::optional<std::string> location_group_id;
  std::optional<bool> best_available;
};
struct ConnectLocation {
  std::optional<ConnectLocationId> connect_location_id;
  std::optional<std::string> name;
};
using ConnectLocationList = std::vector<ConnectLocation>;
// visibly synthetic ids, in the order minted
inline std::string newId() {
  static std::atomic<int> next{0};
  return "rule-" + std::to_string(++next);
}
inline bool canFavoriteLocation(const std::optional<ConnectLocation>& location) {
  return location && location->connect_location_id &&
         !location->connect_location_id->best_available.value_or(false);
}
inline bool canExcludeExitLocation(const std::optional<ConnectLocation>& location) {
  return location && location->connect_location_id && location->connect_location_id->location_id &&
         !location->connect_location_id->client_id;
}

std::string NameOf(const ConnectLocation& location) { return location.name.value_or("?"); }

// The device and the local state: what they hold, and every write in the log.
struct FakeStore {
  std::mutex lock;
  bool blocker = false;
  bool alwaysUseExtenders = false;
  std::string provideControlMode = "never";
  BlockActionOverrideList overrides;
  ConnectLocationList favorites;
  ConnectLocationList excluded;
};

class FakeDevice {
 public:
  explicit FakeDevice(std::shared_ptr<FakeStore> store) : store_(std::move(store)) {}
  void setPerformanceProfile(const std::optional<PerformanceProfile>& profile) const {
    effects.Add("device profile " + (profile ? profile->window_type : std::string("none")));
  }
  void setBlockerEnabled(bool on) const {
    Set(store_->blocker, on);
    effects.Add(std::string("device blocker ") + (on ? "on" : "off"));
  }
  bool getBlockerEnabled() const { return Get(store_->blocker); }
  void setAlwaysUseExtenders(bool on) const {
    Set(store_->alwaysUseExtenders, on);
    effects.Add(std::string("device always use extenders ") + (on ? "on" : "off"));
  }
  bool getAlwaysUseExtenders() const { return Get(store_->alwaysUseExtenders); }
  void setProvideControlMode(const std::string& mode) const {
    Set(store_->provideControlMode, mode);
    effects.Add("device provide mode " + mode);
  }
  std::string getProvideControlMode() const { return Get(store_->provideControlMode); }
  void setProvideShareMaxBytesPerSecond(int64_t limit) const {
    effects.Add("device share speed " + std::to_string(limit));
  }
  void setProvideShareMonthlyByteCount(int64_t limit) const {
    effects.Add("device share month " + std::to_string(limit));
  }
  void setProvideExtender(bool on) const {
    effects.Add(std::string("device provide extender ") + (on ? "on" : "off"));
  }
  void setMeasurementsEnabled(bool on) const {
    effects.Add(std::string("device measurements ") + (on ? "on" : "off"));
  }
  void setProvideExtenderPortMapping(bool on) const {
    effects.Add(std::string("device port mapping ") + (on ? "on" : "off"));
  }
  void refreshToken(int) const { effects.Add("device refresh token"); }
  std::optional<BlockActionOverrideList> getBlockActionOverrides() const { return Get(store_->overrides); }
  void setBlockActionOverrides(const std::optional<BlockActionOverrideList>& overrides) const {
    Set(store_->overrides, overrides.value_or(BlockActionOverrideList{}));
    std::string hosts;
    for (const auto& o : overrides.value_or(BlockActionOverrideList{})) {
      for (const auto& host : o.Hosts) hosts += " " + host;
    }
    effects.Add("device set overrides" + hosts);
  }
  void removeBlockActionOverride(const std::string& overrideId) const {
    std::lock_guard<std::mutex> guard(store_->lock);
    auto& overrides = store_->overrides;
    overrides.erase(std::remove_if(overrides.begin(), overrides.end(),
                                   [&](const BlockActionOverride& o) {
                                     return o.OverrideId && *o.OverrideId == overrideId;
                                   }),
                    overrides.end());
    effects.Add("device remove override " + overrideId);
  }

 private:
  template <typename T>
  T Get(const T& field) const {
    std::lock_guard<std::mutex> guard(store_->lock);
    return field;
  }
  template <typename T, typename U>
  void Set(T& field, U value) const {
    std::lock_guard<std::mutex> guard(store_->lock);
    field = std::move(value);
  }
  std::shared_ptr<FakeStore> store_;
};

class FakeLocalState {
 public:
  explicit FakeLocalState(std::shared_ptr<FakeStore> store) : store_(std::move(store)) {}
  void setPerformanceProfile(const std::optional<PerformanceProfile>& profile) const {
    effects.Add("local profile " + (profile ? profile->window_type : std::string("none")));
  }
  void setBlockerEnabled(bool on) const { effects.Add(std::string("local blocker ") + (on ? "on" : "off")); }
  bool getBlockerEnabled() const { return false; }
  void setAlwaysUseExtenders(bool on) const {
    effects.Add(std::string("local always use extenders ") + (on ? "on" : "off"));
  }
  bool getAlwaysUseExtenders() const { return false; }
  void setProvideControlMode(const std::string& mode) const { effects.Add("local provide mode " + mode); }
  std::string getProvideControlMode() const { return "never"; }
  std::optional<BlockActionOverrideList> getBlockActionOverrides() const { return std::nullopt; }
  void setBlockActionOverrides(const std::optional<BlockActionOverrideList>&) const {
    effects.Add("local set overrides");
  }
  void addFavoriteLocation(const ConnectLocation& location) const {
    Add(store_->favorites, location);
    effects.Add("local favorite " + NameOf(location));
  }
  void removeFavoriteLocation(const ConnectLocation& location) const {
    Remove(store_->favorites, location);
    effects.Add("local unfavorite " + NameOf(location));
  }
  std::optional<ConnectLocationList> getFavoriteLocations() const { return List(store_->favorites); }
  void addExcludedExitLocation(const ConnectLocation& location) const {
    Add(store_->excluded, location);
    effects.Add("local exclude " + NameOf(location));
  }
  void removeExcludedExitLocation(const ConnectLocation& location) const {
    Remove(store_->excluded, location);
    effects.Add("local include " + NameOf(location));
  }
  std::optional<ConnectLocationList> getExcludedExitLocations() const { return List(store_->excluded); }

 private:
  void Add(ConnectLocationList& list, const ConnectLocation& location) const {
    std::lock_guard<std::mutex> guard(store_->lock);
    list = urnw::exit_location_edit::Edited(list, location, true, true, 64);
  }
  void Remove(ConnectLocationList& list, const ConnectLocation& location) const {
    std::lock_guard<std::mutex> guard(store_->lock);
    list = urnw::exit_location_edit::Edited(list, location, false, true, 64);
  }
  ConnectLocationList List(const ConnectLocationList& list) const {
    std::lock_guard<std::mutex> guard(store_->lock);
    return list;
  }
  std::shared_ptr<FakeStore> store_;
};

// The view controllers the setters reach: each call in the log.
struct FakeController {
  std::string name;
  void setAtTop(bool atTop) const { effects.Add(name + " at top " + (atTop ? "yes" : "no")); }
  void setQuery(const std::string& query) const { effects.Add(name + " filter " + query); }
  void start() const { effects.Add(name + " start"); }
  void stop() const { effects.Add(name + " stop"); }
  void excludedExitLocationsChanged() const { effects.Add(name + " excluded changed"); }
};

// The network space's saves: each write in the log.
struct VlessSettings {
  std::string address;
};
struct NetExtender {
  std::string ip;
};
class FakeNetworkSpace {
 public:
  std::optional<std::string> setVlessSettings(const VlessSettings& settings) const {
    effects.Add("space vless " + settings.address);
    return std::string();
  }
  std::optional<VlessSettings> getVlessSettings() const { return VlessSettings{"stored-vless"}; }
  std::optional<std::string> setControlDohUrls(const StringList& urls) const {
    effects.Add("space doh " + (urls.empty() ? std::string("none") : urls.front()));
    return std::string();
  }
  std::optional<StringList> getControlDohUrls() const { return StringList{"https://192.0.2.1/dns-query"}; }
  std::string setIngressCountryCode(const std::string& countryCode) const {
    effects.Add("space region " + countryCode);
    return countryCode;
  }
  std::optional<NetExtender> getPrivateExtender() const { return NetExtender{"198.51.100.7"}; }
};
struct ExtenderSettings {
  std::string dnsName;
};
struct ExtenderShareResult {
  std::string Text;
};
struct ExtenderShareDecodeResult {
  bool Ok = false;
};
struct ExtenderImportResult {
  bool Ok = false;
  int64_t ImportedCount = 0;
};
class FakeExtenderController {
 public:
  std::optional<ExtenderSettings> setSettings(const std::string& dnsName, const std::string&,
                                              const StringList&) const {
    effects.Add("extender settings " + dnsName);
    return ExtenderSettings{dnsName};
  }
  std::optional<ExtenderShareResult> buildShare(bool) const { return ExtenderShareResult{"share-text"}; }
  std::optional<ExtenderShareDecodeResult> decodeShare(const std::string&) const {
    return ExtenderShareDecodeResult{true};
  }
  std::optional<ExtenderImportResult> importShare(const std::string& text, bool) const {
    effects.Add("extender import " + text);
    return ExtenderImportResult{true, 3};
  }
};
using ExtenderViewController = FakeExtenderController;
// the Api's kept account sign-in notice
class FakeApi {
 public:
  bool hasAccountSignInNotice() const { return true; }
  std::string getAccountSignInRequiredCause() const { return "cause-kept"; }
};

// The daemon's control channel (the extender switches with no device).
struct FakeControl {
  bool SetProvideExtender(bool, std::string*) { return true; }
  bool SetMeasurementsEnabled(bool, std::string*) { return true; }
  bool SetProvideExtenderPortMapping(bool, std::string*) { return true; }
};
}  // namespace urnet

namespace urnw {

// mutex_ as a command holds it: a std::mutex, as ReadOnMain's try_lock needs,
// that tells when the main loop waits to take it.
struct SessionMutex : std::mutex {
  void lock() {
    if (try_lock()) return;
    watch.Count(1);
    std::mutex::lock();
    watch.Count(-1);
  }
};

// The negative control's lock: mutex_ taken first again in each setter, once
// per thread, since one setter calls another (AddHostBlockRule).
struct ControlLock {
  static thread_local int depth;
  SessionMutex& mutex;
  explicit ControlLock(SessionMutex& m) : mutex(m) {
    if (depth++ == 0) mutex.lock();
  }
  ~ControlLock() {
    if (--depth == 0) mutex.unlock();
  }
};
thread_local int ControlLock::depth = 0;

struct ConnectReading {};
enum class DrawerEvent {
  RouteLocal, ProviderStatus, Overrides, ExtenderProvideStatus, DnsLookups, Locations, Peers
};
namespace auth_logout {
struct Report {
  std::string cause;
};
}  // namespace auth_logout
// the sign-in a report is heard in (AuthLogout.hpp)
struct FakeTracker {
  auth_logout::Report Hear(std::string cause) const { return auth_logout::Report{std::move(cause)}; }
};
struct KillSwitchStatus {
  bool requested = false;
  ctl::KillSwitchState installed = ctl::KillSwitchState::Off;
  bool installed_known = false;
  bool in_force = false;
  bool connecting = false;
  std::string detail;
  bool pending = false;
};

class SdkHost {
 public:
  using KillSwitchDone = std::function<void(KillSwitchStatus)>;
  using DnsSettingsWriteDone =
      std::function<void(bool written, std::optional<urnet::DnsResolverSettings> current)>;
  using TransportSettingsWriteDone =
      std::function<void(bool written, std::optional<urnet::TransportSettings> current)>;

  void SetPerformanceProfile(const std::optional<urnet::PerformanceProfile>& profile);
  void SetBlockerEnabled(bool enabled);
  void SetAlwaysUseExtenders(bool on);
  void SetKillSwitch(bool on, KillSwitchDone done = {});
  void SetDnsResolverSettings(const urnet::DnsResolverSettings& settings);
#ifdef UR_SETTERS_QUEUED
  void SetDnsResolverSettingsIf(
      std::function<bool(const std::optional<urnet::DnsResolverSettings>&)> stillShown,
      const urnet::DnsResolverSettings& settings, DnsSettingsWriteDone done);
  void SetTransportSettingsIf(
      bool provider,
      std::function<bool(const std::optional<urnet::TransportSettings>&)> stillShown,
      const urnet::TransportSettings& settings, TransportSettingsWriteDone done);
  void SetFavoriteLocation(const urnet::ConnectLocation& location, bool favorite);
  void SetExcludedExitLocation(const urnet::ConnectLocation& location, bool excluded);
  void EditBlockActionOverrides(const std::function<void(urnet::BlockActionOverrideList&)>& edit);
#else
  bool SetDnsResolverSettingsIf(
      const std::function<bool(const std::optional<urnet::DnsResolverSettings>&)>& stillShown,
      const urnet::DnsResolverSettings& settings,
      std::optional<urnet::DnsResolverSettings>* current);
  bool SetTransportSettingsIf(
      bool provider,
      const std::function<bool(const std::optional<urnet::TransportSettings>&)>& stillShown,
      const urnet::TransportSettings& settings, std::optional<urnet::TransportSettings>* current);
  bool SetFavoriteLocation(const urnet::ConnectLocation& location, bool favorite);
  bool SetExcludedExitLocation(const urnet::ConnectLocation& location, bool excluded);
#endif
  void SetTransportSettings(const urnet::TransportSettings& settings);
  void SetProviderTransportSettings(const urnet::TransportSettings& settings);
  void SetProvideControlMode(const std::string& mode);
  void SetProvideShareLimits(std::optional<int64_t> maxBytesPerSecond,
                             std::optional<int64_t> monthlyByteCount);
  std::optional<urnet::ProvideShareLimits> GetProvideShareLimits() {
    return urnet::ProvideShareLimits{};
  }
  void SetProvideExtender(bool on);
  void SetMeasurementsEnabled(bool on);
  void SetProvideExtenderPortMapping(bool on);
  void SetProvideExtenderLocked(bool on);
  void SetMeasurementsEnabledLocked(bool on);
  void SetProvideExtenderPortMappingLocked(bool on);
  void RefreshJwt();
  void AddBlockActionOverride(const urnet::BlockActionOverride& override_);
  std::string AddHostBlockRule(const urnet::StringList& hosts, bool block);
  std::string AddHostRouteRule(const urnet::StringList& hosts, bool local);
  void SetBlockActionOverrideHosts(const std::string& overrideId, const urnet::StringList& hosts);
  void RemoveBlockActionOverride(const std::string& overrideId);
  void SetContractsAtTop(bool atTop);
  void SetDnsLookupsAtTop(bool atTop);
  void FilterLocations(const std::string& query);
  void SetProviderStatusPolling(bool polling);
  void SetProviderExtenderPolling(bool polling);
#ifdef UR_SPACE_SAVES_QUEUED
  using VlessSaveDone = std::function<void(std::optional<std::string> answer,
                                           std::optional<urnet::VlessSettings> stored)>;
  void SetVlessSettings(const urnet::VlessSettings& settings, VlessSaveDone done);
  using ControlDohSaveDone = std::function<void(std::optional<std::string> answer,
                                                std::optional<std::vector<std::string>> stored)>;
  void SetControlDohUrls(const std::vector<std::string>& urls, ControlDohSaveDone done);
  using ExtenderSettingsSaveDone = std::function<void(std::optional<urnet::ExtenderSettings> applied)>;
  void SetExtenderSettings(const std::string& dnsName, const std::string& gossipUrl,
                           const std::vector<std::string>& hosts, ExtenderSettingsSaveDone done);
  using ExtenderImportDone = std::function<void(std::optional<urnet::ExtenderImportResult> result)>;
  void ImportExtenderShare(const std::string& text, bool useSettings, ExtenderImportDone done);
  void SetPrivateExtender(const std::string& ip, const std::string& secret,
                          std::function<void(bool saved)> done);
  bool SetPrivateExtenderLocked(const std::string& ip, const std::string&) {
    effects.Add("private extender " + ip);
    return true;
  }
  std::shared_ptr<urnet::FakeExtenderController> ExtenderController();
#else
  std::optional<std::string> SetVlessSettings(const urnet::VlessSettings& settings);
  std::optional<std::string> SetControlDohUrls(const std::vector<std::string>& urls);
  std::optional<urnet::ExtenderSettings> SetExtenderSettings(const std::string& dnsName,
                                                             const std::string& gossipUrl,
                                                             const std::vector<std::string>& hosts);
  std::optional<urnet::ExtenderImportResult> ImportExtenderShare(const std::string& text,
                                                                 bool useSettings);
#endif
  std::string SetIngressCountryCode(const std::string& countryCode);
  static std::vector<std::string> IngressCountryCodes() { return {"cn", "ir"}; }
  std::optional<urnet::ExtenderShareResult> BuildExtenderShare(bool includeSettings);
  std::optional<urnet::ExtenderShareDecodeResult> DecodeExtenderShare(const std::string& text);
  void ReportKeptAccountSignInNotice();
  void ReconcileProviderAfterSpaceChange(const char* reason) {
    effects.Add(std::string("reconcile after ") + reason);
  }

  std::optional<urnet::BlockActionOverrideList> BlockActionOverrides();
  std::vector<urnet::ConnectLocation> FavoriteLocations();
  std::vector<urnet::ConnectLocation> ExcludedExitLocations();
  bool GetBlockerEnabled();
  bool GetAlwaysUseExtenders();
  std::string GetProvideControlMode();
  bool CommandsBusy() const { return commands_.Busy(); }
  bool AuthEpochCurrent(uint64_t epoch) const { return signInEpoch_.load() == epoch; }

  bool RunCommand(ConnectCommandQueue::Kind kind, std::function<void()> work,
                  std::function<void()> apply = nullptr);
  template <typename T>
  T ReadOnMain(const char* key, const std::function<T()>& readLocked);
  template <typename T>
  void KeepOnMain(const char* key, T value);
  static bool OnMainLoop() { return watch.OnMainLoop(); }
  ConnectReading ReadConnectReading() { return ConnectReading{}; }

  // what the setters reach besides the device and the local state, recorded
  void EmitDrawerEvent(DrawerEvent) {}
  void ApplyRouteLocalLocked(bool routeLocal) {
    effects.Add(std::string("route local ") + (routeLocal ? "on" : "off"));
  }
  struct KillSwitchRequest {
    bool apply = false;
    bool wanted = false;
    KillSwitchDone done;
  };
  void EnqueueKillSwitch(KillSwitchRequest request) {
    effects.Add(std::string("kill switch leg 3 ") + (request.wanted ? "on" : "off"));
  }
  std::optional<urnet::DnsResolverSettings> GetDnsResolverSettingsLocked() { return dns_; }
  std::optional<urnet::DnsResolverSettings> SetDnsResolverSettingsLocked(
      const urnet::DnsResolverSettings& settings) {
    dns_ = settings;
    effects.Add("dns " + settings.preset);
    return settings;
  }
  std::optional<urnet::TransportSettings> GetTransportSettingsLocked() { return transport_; }
  std::optional<urnet::TransportSettings> GetProviderTransportSettingsLocked() {
    return providerTransport_;
  }
  void SetTransportSettingsLocked(const urnet::TransportSettings& settings) {
    transport_ = settings;
    effects.Add("transport " + settings.mode);
  }
  void SetProviderTransportSettingsLocked(const urnet::TransportSettings& settings) {
    providerTransport_ = settings;
    effects.Add("provider transport " + settings.mode);
  }
  void CloseProviderStatusLocked() { effects.Add("provider status closed"); }
  void OpenProviderStatusLocked(const std::string&) { effects.Add("provider status opened"); }
  void ReconcileProviderLocked(const char* reason, bool, bool) {
    effects.Add(std::string("reconcile ") + reason);
  }
  bool AddBlockActionOverrideLocked(const urnet::BlockActionOverride& override_) {
    device_->setBlockActionOverrides([&] {
      urnet::BlockActionOverrideList overrides =
          device_->getBlockActionOverrides().value_or(urnet::BlockActionOverrideList{});
      overrides.push_back(override_);
      return overrides;
    }());
    return true;
  }
  provide::ExtenderSwitchSource ExtenderSwitchSourceLocked() const {
    return provide::ExtenderSwitchSource::Device;
  }
  provide::ExtenderSwitchSource MeasurementsSwitchSourceLocked() const {
    return provide::ExtenderSwitchSource::Device;
  }
  provide::ExtenderSwitchSource PortMappingSwitchSourceLocked() const {
    return provide::ExtenderSwitchSource::Device;
  }
  void PollDaemonProviderStatsLocked() { effects.Add("provider stats poll"); }
  void ScheduleProviderStatsPollLocked(bool readNow) {
    effects.Add(std::string("provider stats poll ") + (readNow ? "armed" : "disarmed"));
  }
  void RunWantedLocationFilterLocked();
  void ReportDnsLookupsAtTopLocked();

  SessionMutex mutex_;
  std::optional<urnet::FakeDevice> device_;
  std::optional<urnet::FakeLocalState> localState_;
  std::optional<urnet::FakeController> connectVc_;
  std::optional<urnet::FakeController> peerVc_;
  std::optional<urnet::FakeController> providerStatusVc_;
  std::optional<urnet::FakeController> clientContractDetailsVc_;
  std::optional<urnet::FakeController> dnsLookupVc_;
  std::optional<urnet::FakeController> locationsVc_;
  urnet::FakeControl control_;
  std::optional<urnet::FakeNetworkSpace> networkSpace_;
  std::shared_ptr<urnet::FakeExtenderController> extenderVc_;
  std::mutex extenderMutex_;
  std::optional<urnet::FakeApi> api_;
  FakeTracker authLogouts_;
  std::function<void(auth_logout::Report)> onAccountSignInRequired_;
  KillSwitchStatus killSwitchStatus_;
  std::atomic<int> killSwitchWritesPending_{0};
  std::optional<urnet::DnsResolverSettings> dns_;
  std::optional<urnet::TransportSettings> transport_;
  std::optional<urnet::TransportSettings> providerTransport_;
  std::atomic<bool> dnsLookupsAtTop_{true};
  std::atomic<bool> dnsLookupsAtTopOwed_{false};
  std::mutex locationsQueryMutex_;
  std::string wantedLocationQuery_;
  bool locationsQueryDirty_ = false;
  std::atomic<bool> locationsFilterOwed_{false};
  bool providerStatusPolling_ = false;
  bool providerExtenderPolling_ = false;
  main_read::Snapshots mainReads_;
  std::atomic<uint64_t> signInEpoch_{0};
  ConnectReading lastCommandReading_;
  uint64_t lastCommandReadingEpoch_ = 0;
  ConnectCommandQueue commands_{[](ConnectCommandQueue::Apply apply) { PostToMain(std::move(apply)); }};
};

// @ACTUAL_METHODS@

}  // namespace urnw

using urnw::SdkHost;

namespace {

int failures = 0;

struct Call {
  const char* name;
  std::function<void(SdkHost&)> make;
};

// Makes the call on a new main loop and reports whether it answered or waits
// on mutex_; release ends the hold once the call settled.
bool Answers(SdkHost& host, const Call& call, const std::function<void()>& release) {
  std::promise<std::thread::id> started;
  std::promise<void> go;
  std::thread mainLoop([&] {
    started.set_value(std::this_thread::get_id());
    go.get_future().wait();
    call.make(host);
    {
      std::lock_guard<std::mutex> guard(watch.lock);
      watch.done = true;
    }
    watch.changed.notify_all();
  });
  watch.Reset(started.get_future().get());
  go.set_value();
  bool passed = false;
  {
    std::unique_lock<std::mutex> guard(watch.lock);
    const bool settled = watch.changed.wait_for(guard, std::chrono::seconds(30), [&] {
      return watch.done || 0 < watch.mutexWaiting;
    });
    if (!settled) {
      std::printf("%s: neither answered nor waited while a command holds mutex_ in 30 s\n",
                  call.name);
    } else if (!watch.done) {
      std::printf("%s: waits on mutex_ while a command holds mutex_\n", call.name);
    } else {
      std::printf("%s: answered while a command holds mutex_\n", call.name);
      passed = true;
    }
  }
  release();
  mainLoop.join();
  watch.Reset(std::thread::id());
  return passed;
}

// Runs `read` on a new main loop.
template <typename T>
T OnMain(SdkHost& host, const std::function<T(SdkHost&)>& read) {
  std::promise<std::thread::id> started;
  std::promise<void> go;
  T value{};
  std::thread mainLoop([&] {
    started.set_value(std::this_thread::get_id());
    go.get_future().wait();
    value = read(host);
  });
  watch.Reset(started.get_future().get());
  go.set_value();
  mainLoop.join();
  watch.Reset(std::thread::id());
  return value;
}

// Every command queued so far has run and its result applied, on this thread
// as the main loop; results that queue more commands are drained too.
void Drain(SdkHost& host) {
  for (int round = 0; round < 8; ++round) {
    std::promise<void> ran;
    host.commands_.Enqueue(urnw::ConnectCommandQueue::Kind::Device, [&ran] {
      ran.set_value();
      return urnw::ConnectCommandQueue::Apply();
    });
    if (ran.get_future().wait_for(std::chrono::seconds(30)) != std::future_status::ready) {
      std::printf("the command queue never drained\n");
      ++failures;
      return;
    }
    bool more = false;
    for (;;) {
      std::function<void()> apply;
      {
        std::lock_guard<std::mutex> guard(postedLock);
        if (posted.empty()) break;
        apply = std::move(posted.front());
        posted.pop_front();
      }
      watch.Reset(std::this_thread::get_id());
      if (apply) apply();
      watch.Reset(std::thread::id());
      more = true;
    }
    if (!more || !host.CommandsBusy()) return;
  }
}

urnet::ConnectLocation Place(const std::string& name) {
  urnet::ConnectLocation location;
  urnet::ConnectLocationId id;
  id.location_id = "location-" + name;
  location.connect_location_id = id;
  location.name = name;
  return location;
}

bool Holds(const std::vector<urnet::ConnectLocation>& list, const std::string& name) {
  return std::any_of(list.begin(), list.end(),
                     [&](const urnet::ConnectLocation& l) { return l.name == name; });
}

}  // namespace

int main() {
  auto store = std::make_shared<urnet::FakeStore>();
  {
    SdkHost host;
    host.device_.emplace(store);
    host.localState_.emplace(store);
    host.connectVc_.emplace(urnet::FakeController{"connect"});
    host.peerVc_.emplace(urnet::FakeController{"peers"});
    host.clientContractDetailsVc_.emplace(urnet::FakeController{"contracts"});
    host.dnsLookupVc_.emplace(urnet::FakeController{"dns lookups"});
    host.locationsVc_.emplace(urnet::FakeController{"locations"});
    host.providerStatusVc_.emplace(urnet::FakeController{"provider status"});
    host.networkSpace_.emplace();
    host.extenderVc_ = std::make_shared<urnet::FakeExtenderController>();
    host.api_.emplace();
    std::string reported;
    host.onAccountSignInRequired_ = [&](urnw::auth_logout::Report report) { reported = report.cause; };

    bool dnsWritten = false;
    bool transportWritten = false;
    bool vlessSaved = false;
    bool dohSaved = false;
    bool extenderSaved = false;
    bool imported = false;
    bool privateSaved = false;
    bool shareAnswered = false;
    std::string region;
    std::string ruleId;
    urnet::DnsResolverSettings pick;
    pick.preset = "preset-picked";
    urnet::TransportSettings mode;
    mode.mode = "mode-picked";
    urnet::TransportSettings providerMode;
    providerMode.mode = "provider-mode-picked";

    // the window's calls, in the order a user makes them
    const std::vector<Call> calls = {
        {"SetPerformanceProfile",
         [](SdkHost& h) {
           urnet::PerformanceProfile profile;
           profile.window_type = "quality";
           h.SetPerformanceProfile(profile);
         }},
        {"SetBlockerEnabled", [](SdkHost& h) { h.SetBlockerEnabled(true); }},
        {"SetAlwaysUseExtenders", [](SdkHost& h) { h.SetAlwaysUseExtenders(true); }},
        {"SetKillSwitch", [](SdkHost& h) { h.SetKillSwitch(true); }},
        {"SetDnsResolverSettings", [](SdkHost& h) {
           urnet::DnsResolverSettings settings;
           settings.preset = "preset-direct";
           h.SetDnsResolverSettings(settings);
         }},
        {"SetDnsResolverSettingsIf", [&](SdkHost& h) {
#ifdef UR_SETTERS_QUEUED
           h.SetDnsResolverSettingsIf(
               [](const std::optional<urnet::DnsResolverSettings>&) { return true; }, pick,
               [&](bool written, std::optional<urnet::DnsResolverSettings> current) {
                 dnsWritten = written && current && current->preset == "preset-picked";
               });
#else
           std::optional<urnet::DnsResolverSettings> current;
           dnsWritten = h.SetDnsResolverSettingsIf(
               [](const std::optional<urnet::DnsResolverSettings>&) { return true; }, pick, &current);
#endif
         }},
        {"SetTransportSettingsIf", [&](SdkHost& h) {
#ifdef UR_SETTERS_QUEUED
           h.SetTransportSettingsIf(
               false, [](const std::optional<urnet::TransportSettings>&) { return true; }, mode,
               [&](bool written, std::optional<urnet::TransportSettings> current) {
                 transportWritten = written && current && current->mode == "mode-picked";
               });
#else
           std::optional<urnet::TransportSettings> current;
           transportWritten = h.SetTransportSettingsIf(
               false, [](const std::optional<urnet::TransportSettings>&) { return true; }, mode,
               &current);
#endif
         }},
        {"SetTransportSettings", [](SdkHost& h) {
           urnet::TransportSettings settings;
           settings.mode = "mode-direct";
           h.SetTransportSettings(settings);
         }},
        {"SetProviderTransportSettings",
         [&](SdkHost& h) { h.SetProviderTransportSettings(providerMode); }},
        {"SetProvideControlMode", [](SdkHost& h) { h.SetProvideControlMode("always"); }},
        {"SetProvideShareLimits", [](SdkHost& h) {
           h.SetProvideShareLimits(1000, std::nullopt);
         }},
        {"SetProvideExtender", [](SdkHost& h) { h.SetProvideExtender(false); }},
        {"SetMeasurementsEnabled", [](SdkHost& h) { h.SetMeasurementsEnabled(false); }},
        {"SetProvideExtenderPortMapping", [](SdkHost& h) { h.SetProvideExtenderPortMapping(true); }},
        {"RefreshJwt", [](SdkHost& h) { h.RefreshJwt(); }},
        {"AddBlockActionOverride", [](SdkHost& h) {
           urnet::BlockActionOverride override_;
           override_.OverrideId = "rule-split";
           override_.Hosts = {"split.example"};
           h.AddBlockActionOverride(override_);
         }},
        {"AddHostBlockRule",
         [&](SdkHost& h) { ruleId = h.AddHostBlockRule({"blocked.example"}, true); }},
        {"AddHostRouteRule", [](SdkHost& h) { h.AddHostRouteRule({"local.example"}, true); }},
        {"SetBlockActionOverrideHosts",
         [](SdkHost& h) { h.SetBlockActionOverrideHosts("rule-split", {"split2.example"}); }},
        {"RemoveBlockActionOverride", [&](SdkHost& h) { h.RemoveBlockActionOverride(ruleId); }},
        {"SetFavoriteLocation", [](SdkHost& h) { h.SetFavoriteLocation(Place("north"), true); }},
        {"SetExcludedExitLocation", [](SdkHost& h) { h.SetExcludedExitLocation(Place("south"), true); }},
        {"SetContractsAtTop", [](SdkHost& h) { h.SetContractsAtTop(false); }},
        {"SetDnsLookupsAtTop", [](SdkHost& h) { h.SetDnsLookupsAtTop(false); }},
        {"FilterLocations", [](SdkHost& h) { h.FilterLocations("west"); }},
        {"SetProviderStatusPolling", [](SdkHost& h) { h.SetProviderStatusPolling(true); }},
        {"SetProviderExtenderPolling", [](SdkHost& h) { h.SetProviderExtenderPolling(true); }},
        // the network space's and the extender section's saves
        {"SetVlessSettings", [&](SdkHost& h) {
#ifdef UR_SPACE_SAVES_QUEUED
           h.SetVlessSettings(urnet::VlessSettings{"vless.example"},
                              [&](std::optional<std::string> answer,
                                  std::optional<urnet::VlessSettings> stored) {
                                vlessSaved = answer && answer->empty() && stored &&
                                             stored->address == "stored-vless";
                              });
#else
           const auto answer = h.SetVlessSettings(urnet::VlessSettings{"vless.example"});
           vlessSaved = answer && answer->empty();
#endif
         }},
        {"SetControlDohUrls", [&](SdkHost& h) {
#ifdef UR_SPACE_SAVES_QUEUED
           h.SetControlDohUrls({"https://192.0.2.1/dns-query"},
                               [&](std::optional<std::string> answer,
                                   std::optional<std::vector<std::string>> stored) {
                                 dohSaved = answer && answer->empty() && stored && stored->size() == 1;
                               });
#else
           const auto answer = h.SetControlDohUrls({"https://192.0.2.1/dns-query"});
           dohSaved = answer && answer->empty();
#endif
         }},
        {"SetIngressCountryCode", [&](SdkHost& h) { region = h.SetIngressCountryCode("cn"); }},
        {"SetExtenderSettings", [&](SdkHost& h) {
#ifdef UR_SPACE_SAVES_QUEUED
           h.SetExtenderSettings("extender.example", "", {},
                                 [&](std::optional<urnet::ExtenderSettings> applied) {
                                   extenderSaved = applied && applied->dnsName == "extender.example";
                                 });
#else
           extenderSaved = h.SetExtenderSettings("extender.example", "", {}).has_value();
#endif
         }},
        {"BuildExtenderShare",
         [&](SdkHost& h) { shareAnswered = h.BuildExtenderShare(true).has_value(); }},
        {"DecodeExtenderShare", [&](SdkHost& h) {
           shareAnswered = shareAnswered && h.DecodeExtenderShare("share-code").has_value();
         }},
        {"ImportExtenderShare", [&](SdkHost& h) {
#ifdef UR_SPACE_SAVES_QUEUED
           h.ImportExtenderShare("share-code", false,
                                 [&](std::optional<urnet::ExtenderImportResult> result) {
                                   imported = result && result->Ok && result->ImportedCount == 3;
                                 });
#else
           const auto result = h.ImportExtenderShare("share-code", false);
           imported = result && result->Ok;
#endif
         }},
#ifdef UR_SPACE_SAVES_QUEUED
        {"SetPrivateExtender", [&](SdkHost& h) {
           h.SetPrivateExtender("198.51.100.7", "secret-example",
                                [&](bool saved) { privateSaved = saved; });
         }},
#endif
        {"ReportKeptAccountSignInNotice", [](SdkHost& h) { h.ReportKeptAccountSignInNotice(); }},
    };
    for (const Call& call : calls) {
      std::promise<void> held;
      std::promise<void> release;
      std::thread command([&] {
        host.mutex_.std::mutex::lock();
        held.set_value();
        release.get_future().wait();
        host.mutex_.std::mutex::unlock();
      });
      held.get_future().wait();
      if (!Answers(host, call, [&] { release.set_value(); })) ++failures;
      command.join();
    }

    // With the commands still outstanding (their results not applied), the
    // main loop's reads answer what the edits wrote.
    if (host.CommandsBusy()) {
      const auto check = [&](bool ok, const char* what) {
        if (ok) return;
        std::printf("before the queue settles, the main loop reads %s\n", what);
        ++failures;
      };
      check(OnMain<bool>(host, [](SdkHost& h) { return h.GetBlockerEnabled(); }),
            "the blocker off after it was turned on");
      check(OnMain<bool>(host, [](SdkHost& h) { return h.GetAlwaysUseExtenders(); }),
            "always use extenders off after it was turned on");
      check(OnMain<std::string>(host, [](SdkHost& h) { return h.GetProvideControlMode(); }) ==
                "always",
            "the provide mode as it was");
      check(Holds(OnMain<std::vector<urnet::ConnectLocation>>(
                      host, [](SdkHost& h) { return h.FavoriteLocations(); }),
                  "north"),
            "the favorites without the one just kept");
      check(Holds(OnMain<std::vector<urnet::ConnectLocation>>(
                      host, [](SdkHost& h) { return h.ExcludedExitLocations(); }),
                  "south"),
            "the excluded exit locations without the one just excluded");
      const auto overrides = OnMain<std::optional<urnet::BlockActionOverrideList>>(
          host, [](SdkHost& h) { return h.BlockActionOverrides(); });
      std::string hosts;
      for (const auto& o : overrides.value_or(urnet::BlockActionOverrideList{})) {
        for (const auto& name : o.Hosts) hosts += " " + name;
      }
      check(hosts == " split2.example local.example",
            ("the split rules as" + hosts + ", not as edited").c_str());
    }

    Drain(host);
#ifndef UR_SPACE_SAVES_QUEUED
    privateSaved = true;  // the code before took it on the main loop, untested here
#endif
    const auto expect = [&](bool ok, const char* what) {
      if (ok) return;
      std::printf("%s\n", what);
      ++failures;
    };
    expect(vlessSaved, "the VLESS save did not come back saved with what was stored");
    expect(dohSaved, "the DoH servers' save did not come back saved with what was stored");
    expect(region == "cn", "the connection region did not answer what it stores");
    expect(extenderSaved, "the extender settings' save did not come back with what the sdk took");
    expect(shareAnswered, "the share's build or decode did not answer");
    expect(imported, "the extender import did not come back with its result");
    expect(privateSaved, "the private extender's save did not come back saved");
    expect(reported == "cause-kept", "the kept account sign-in notice was not reported");
    if (!dnsWritten) {
      std::printf("the dns editor's write did not come back written with the settings\n");
      ++failures;
    }
    if (!transportWritten) {
      std::printf("the transport editor's write did not come back written with the policy\n");
      ++failures;
    }
  }

  // the writes, in the order the calls were made
  const std::vector<std::string> want = {
      "local profile quality", "device profile quality", "device blocker on",
      "device always use extenders on", "route local off", "kill switch leg 3 on",
      "dns preset-direct", "dns preset-picked", "transport mode-picked", "transport mode-direct",
      "provider transport provider-mode-picked", "device provide mode always",
      "local provide mode always", "reconcile provide mode changed", "device share speed 1000",
      "device provide extender off", "device measurements off", "device port mapping on",
      "device refresh token", "device set overrides split.example",
      "device set overrides split.example blocked.example",
      "device set overrides split.example blocked.example local.example",
      "device set overrides split2.example blocked.example local.example",
      "device remove override rule-1", "local favorite north", "local exclude south",
      "contracts at top no", "dns lookups at top no", "locations filter west",
      "provider stats poll armed", "provider status start", "provider stats poll armed",
      "space vless vless.example", "reconcile after VLESS settings saved",
      "space doh https://192.0.2.1/dns-query", "reconcile after DoH servers saved",
      "space region cn", "extender settings extender.example", "extender import share-code",
#ifdef UR_SPACE_SAVES_QUEUED
      "private extender 198.51.100.7",
#endif
      "connect excluded changed"};
  std::lock_guard<std::mutex> guard(effects.lock);
  if (effects.entries != want) {
    std::printf("the writes did not reach the device and the local state in the order made:\n");
    const size_t count = std::max(want.size(), effects.entries.size());
    for (size_t i = 0; i < count; ++i) {
      const std::string got = i < effects.entries.size() ? effects.entries[i] : "(none)";
      const std::string expected = i < want.size() ? want[i] : "(none)";
      std::printf("  %s %s%s\n", got == expected ? " " : "!", got.c_str(),
                  got == expected ? "" : (" (wanted " + expected + ")").c_str());
    }
    ++failures;
  }
  return failures == 0 ? 0 : 1;
}
