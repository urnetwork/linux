// The Advanced row, its editor and the profile behind them in the app (owner,
// 2026-12-07; sdk b01066b9). The surfaces need GTK and the SDK, so this reads
// their sources with the comments blanked (WiringSource.hpp); the words and
// figures are pure and run in AdvancedPresentationTest.cpp.
//
// The contracts: the row sits under the provider controls and opens the
// editor, its chips are the sdk's summary; the profile is the sdk's build of
// the options and the advanced settings, built again at every change of them,
// and Fixed IP reads back by the sdk's rule, with no window size of the app's
// own; the editor writes through SdkHost only, gates turning an exit type on
// behind Pro with the upgrade flow, and opens the speed check while it shows;
// the chooser picks a backup by the sdk's rule without connecting; and the
// provider sheet keeps no removal list of its own (support inbox 10222).
//
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

// Each needle occurs after the one before it.
bool InOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// The row: under the two provider switches, before the ad blocker, opening
// the editor; its chips from the sdk's summary in the catalog's words.
UR_TEST(AdvancedWiring_TheRowOpensTheEditorAndShowsTheSummary) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(InOrder(page, {"fixedIpToggle_ = addToggleRow(", "anonToggle_ = addToggleRow(",
                                "advancedRow_ = Gtk::make_managed<Gtk::Button>();",
                                "if (on_open_advanced) on_open_advanced();",
                                "moreOptionsHost_->append(*advancedRow_);",
                                "blockerToggle_ = addToggleRow("}));
  const std::string refresh = wiring::FunctionBody(page, "void ConnectPage::RefreshAdvancedRow() {");
  UR_EXPECT_TRUE(InOrder(refresh, {"panel = host_.AdvancedPanel();", "advanced::ChipFor(summary)",
                                   "T_(\"advanced_chip_providers\", \"{0}–{1} providers\")",
                                   "TN_(\"widget_provider_count\", \"{} provider\", \"{} providers\"",
                                   "T_(\"advanced_chip_residential_only\", \"Residential only\")",
                                   "T_(\"advanced_unique_ip\", \"Unique IP\")",
                                   "T_(\"advanced_chip_carrier\", \"Carrier: {}\")",
                                   "TN_(\"advanced_chip_excluded_locations\",",
                                   "T_(\"advanced_fixed_ip_backup\", \"Fixed IP backup\")",
                                   "T_(\"advanced_chip_nearby_locations_off\", \"Nearby locations off\")",
                                   "T_(\"advanced_chip_post_quantum_off\", \"Post-quantum off\")",
                                   "advancedChips_->set_visible(",
                                   "advancedStatus_->set_visible(placeEmpty);"}));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(window, "connectPage_->on_open_advanced = [this] { OpenAdvanced(); };"));
}

// The profile: the sdk builds it from the options and the advanced settings,
// it is saved and applied on the command queue, and it is built again at
// every change of the advanced settings, whatever the queue holds. Fixed IP
// reads back by the sdk's rule.
UR_TEST(AdvancedWiring_TheProfileIsTheSdksBuild) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  const std::string push = wiring::FunctionBody(page, "void ConnectPage::PushPerformanceProfile() {");
  UR_EXPECT_TRUE(wiring::Contains(push, "host_.SetConnectOptions(windowType,"));
  UR_EXPECT_FALSE(wiring::Contains(push, "window_size"));
  UR_EXPECT_FALSE(wiring::Contains(push, "SetPerformanceProfile("));
  const std::string seed = wiring::FunctionBody(page, "void ConnectPage::SeedConnectControls() {");
  UR_EXPECT_TRUE(wiring::Contains(seed, "SdkHost::IsFixedIpProfile(profile)"));
  UR_EXPECT_FALSE(wiring::Contains(seed, "window_size_min"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::OnHostEvent(DrawerEvent event) {"),
                         {"case DrawerEvent::AdvancedSettings:",
                          "if (controlsSeeded_) PushPerformanceProfile();", "case DrawerEvent::AdvancedPanel:",
                          "RefreshAdvancedRow();"}));
  // never from the options' construction defaults
  UR_EXPECT_TRUE(wiring::Contains(seed, "controlsSeeded_ = host_.PerformanceProfileRead();"));

  const std::string host = wiring::ReadCode("SdkHost.cpp");
  // A sign-out's wipe tells the advanced settings' listeners: the leaving
  // account's options are never saved over it. And only the last build asked
  // for answers the main loop's reads, so a build saved while a later one
  // waits never shows the options as they no longer stand.
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::SetConnectOptions("),
                         {"const uint64_t generation = ++connectOptionsGeneration_;", "RunCommand(",
                          "if (!localState_ || signedOut_.load()) return;",
                          "localState_->saveConnectOptionsPerformanceProfile(windowType, fixedIp, allowDirect);",
                          "if (device_) device_->setPerformanceProfile(profile);",
                          "if (*built && generation == connectOptionsGeneration_) {",
                          "KeepOnMain<std::optional<urnet::PerformanceProfile>>(\"GetPerformanceProfile\""}));
  // every drawer surface's switch names the editor's events (the build's
  // -Werror=switch)
  for (const char* file : {"ConnectPage.cpp", "EarningsPage.cpp"}) {
    const std::string events = wiring::ReadCode(file);
    for (const char* event : {"case DrawerEvent::AdvancedSettings:", "case DrawerEvent::AdvancedPanel:"}) {
      UR_EXPECT_TRUE_MSG(event, wiring::Contains(events, event));
    }
  }
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "bool SdkHost::IsFixedIpProfile("),
                                  "urnet::isFixedIpPerformanceProfile(profile)"));
  // the advanced settings' listener follows the local state wherever it is replaced
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::AdoptAppearanceLocalStateLocked() {"),
                         {"advancedSub_.reset();", "localState_->addAdvancedProviderSettingsChangeListener(",
                          "EmitDrawerEvent(DrawerEvent::AdvancedSettings);"}));

  // the window builds it again before it would hold the event for a busy queue
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(InOrder(window, {"if (event == DrawerEvent::AdvancedSettings) {",
                                  "connectPage_->OnHostEvent(event);", "return;",
                                  "if (host_.CommandsBusy()) {", "drawerEventsOwed_ = true;"}));
}

// The editor draws one controller of the sdk's (connect CODESTYLE, SDK; the
// AdvancedSettingsViewController, sdk 9f44b02a): every host call the sheet
// makes is the controller's open and close, its snapshot, or one of its
// actions; it reads nothing else, and the app's own copies are gone: the
// presentation's rules (the indicator, the tone, the button, the empty list,
// the backup row, the units), the host's glue for the separate sources (the
// settings' reads and writes, the summary, the exit filter's status and its
// listener, the carrier fetch, the speed check's controller), and the
// stepper's clamp.
UR_TEST(AdvancedWiring_TheEditorReadsOnlyTheController) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  size_t calls = 0;
  for (size_t at = sheet.find("host_."); at != std::string::npos; at = sheet.find("host_.", at + 1)) {
    const std::string call = sheet.substr(at, sheet.find('(', at) - at);
    UR_EXPECT_TRUE_MSG(call, call == "host_.AdvancedPanel" || call == "host_.AdvancedPanelAction");
    ++calls;
  }
  UR_EXPECT_TRUE(calls >= 12);
  // its actions
  for (const char* action : {"vc.stepMinProviders(delta);", "vc.stepMaxProviders(delta);",
                             "vc.setResidentialOnly(on);", "vc.setUniqueIp(on);",
                             "vc.requestNewAddress();", "vc.setCarrier(id, carrierName);", "vc.reloadCarriers();",
                             "vc.setCarriersWanted(true);", "vc.setCarriersWanted(false);",
                             "vc.setFixedIpBackup(location);", "vc.resetToDefaults();",
                             "vc.testConnectedProviders();", "vc.stopTest();", "vc.removeSlowProviders();",
                             "vc.removeProvider(clientId);"}) {
    UR_EXPECT_TRUE_MSG(action, wiring::Contains(sheet, action));
  }
  // its snapshot, drawn whole at each change
  // its GetSnapshot, drawn whole at once as it opens and at each change; one
  // the controller has not read its sources into (Loaded false) draws
  // nothing, the form greyed until it lands
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::Refresh() {"),
                         {"const urnet::AdvancedSettingsSnapshot snapshot = host_.AdvancedPanel();",
                          "if (!snapshot.Loaded) {", "form_->set_sensitive(false);", "return;",
                          "snapshot_ = snapshot;", "form_->set_sensitive(true);", "ApplySettings();",
                          "ApplyNewAddress();", "ApplyStatus();", "ApplySpeedCheck();", "ShowCarriers();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::Open() {"), {"Refresh();", "present();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::BuildUi() {"),
                         {"form->set_sensitive(false);", "form_ = form;"}));
  // nothing of its own
  for (const char* gone : {"GetPerformanceProfile", "IsFixedIpProfile", "SelectedLocation", "FindProviderCarriers",
                           "CurrentAdvancedSettings", "host_.AdvancedSummary", "ExitFilterStatus()", "CurrentSpeedCheck",
                           "std::clamp", "SpeedRowViewFor", "SpeedCheckViewFor", "BackupRowEnabled",
                           "SpeedRowStateFor", "ShowsSlow", "advanced::LatencyMs", "advanced::SpeedMbps",
                           "PlaceLabel", "ProviderSpeedResult"}) {
    UR_EXPECT_TRUE_MSG(std::string("the sheet still has ") + gone, !wiring::Contains(sheet, gone));
  }
  const std::string presentation = wiring::ReadCode("AdvancedPresentation.hpp");
  for (const char* gone : {"SpeedRowViewFor", "SpeedCheckViewFor", "BackupRowEnabled", "SpeedRowStateFor",
                           "ShowsSlow", "LatencyMs", "SpeedMbps", "SpeedIndicator", "SpeedLineTone",
                           "SpeedTestAction", "SpeedCheckEmpty", "SpeedRowView "}) {
    UR_EXPECT_TRUE_MSG(std::string("the presentation still has ") + gone, !wiring::Contains(presentation, gone));
  }
  const std::string host = wiring::ReadCode("SdkHost.cpp") + wiring::ReadCode("SdkHost.hpp");
  for (const char* gone : {"CurrentAdvancedSettings", "SdkHost::ExitFilterStatus", "FindProviderCarriers",
                           "CurrentSpeedCheck", "SetSpeedCheckShown", "openProviderSpeedCheckViewController",
                           "ProviderSpeedCheckViewController", "addExitFilterStatusChangeListener",
                           "localState_->setMinProviders", "localState_->setMaxProviders",
                           "localState_->setResidentialOnly", "localState_->setUniqueIp",
                           "localState_->setCarrier", "localState_->setFixedIpBackup",
                           "localState_->resetAdvancedToDefaults", "DrawerEvent::SpeedCheck",
                           "DrawerEvent::ExitFilterStatus", "SetAdvancedPanelShown", "AdvancedSummary",
                           "getAdvancedSummary"}) {
    UR_EXPECT_TRUE_MSG(std::string("the host still has ") + gone, !wiring::Contains(host, gone));
  }
  // the host opens it from the device with the presentation (the connect
  // options' row and its editor draw it; it asks the api for nothing until
  // the picker wants the carriers), hears AdvancedSettingsChanged, reads its
  // snapshot for the main loop, queues its actions behind the commands, and
  // closes it with the presentation
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::OpenAdvancedPanelLocked() {"),
                         {"if (advancedPanelVc_ || (!device_ && (!api_ || !localState_))) return;",
                          "device_ ? device_->openAdvancedSettingsViewController()", "advancedPanelVc_->addListener(",
                          "EmitDrawerEvent(DrawerEvent::AdvancedPanel);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::CloseAdvancedPanelLocked() {"),
                         {"advancedPanelSub_.reset();", "advancedPanelVc_->close();", "advancedPanelVc_.reset();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "urnet::AdvancedSettingsSnapshot SdkHost::AdvancedPanel() {"),
                         {"ReadOnMain<urnet::AdvancedSettingsSnapshot>(", "advancedPanelVc_->getSnapshot()"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::AdvancedPanelAction("),
                         {"RunCommand(ConnectCommandQueue::Kind::Device,", "std::scoped_lock lock(mutex_);",
                          "if (advancedPanelVc_) action(*advancedPanelVc_);"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::SubscribeDrawer() {"),
                                  "OpenAdvancedPanelLocked();"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::ClosePresentationLocked() {"),
                                  "CloseAdvancedPanelLocked();"));
  UR_EXPECT_TRUE(wiring::Contains(host, "  OpenAdvancedPanelLocked();"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "bool SdkHost::CanBeFixedIpBackup("),
                                  "urnet::canBeFixedIpBackup(location)"));
  // the window: the controller's event, a device coming or going and the
  // commands settling draw it again; the backup chooser reads and writes it
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(InOrder(window, {"(event == DrawerEvent::AdvancedPanel || event == DrawerEvent::DeviceLifecycle)) {",
                                  "advancedSheet_->Refresh();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(window, "void MainWindow::OpenAdvanced() {"),
                         {"Locations().OpenToPickBackup(", "advancedSheet_->FixedIpBackup()",
                          "advancedSheet_->SetFixedIpBackup(location);"}));
  UR_EXPECT_EQ(2u, wiring::CountOf(window, "advancedSheet_->Refresh();"));
}

// New address stands under Unique IP, before the exit filter's line. The sheet
// shows it only while Unique IP is on, and asks the sdk whether it can be
// pressed and what the line under it says; every line has its own words.
UR_TEST(AdvancedWiring_NewAddressIsTheControllers) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::BuildUi() {"),
                         {"uniqueIp_ = MakeSwitchRow(", "T_(\"advanced_new_address\", \"New address\")",
                          "newAddressButton_->add_css_class(\"ur-pane-secondary\");",
                          "vc.requestNewAddress();", "newAddress_->append(*newAddressNote_);",
                          "newAddress_->set_visible(false);", "card->append(*newAddress_);",
                          "card->append(*statusLine_);"}));
  const std::string apply = wiring::FunctionBody(sheet, "void AdvancedSheet::ApplyNewAddress() {");
  UR_EXPECT_TRUE(InOrder(apply, {"newAddress_->set_visible(snapshot_.UniqueIp);",
                                 "newAddressButton_->set_sensitive(snapshot_.NewAddressEnabled);",
                                 "advanced::NewAddressNoteFor(snapshot_.NewAddressNote)",
                                 "newAddressNote_->set_text(text);",
                                 "if (advanced::NewAddressWasRefused(note)) {"}));
  for (const char* key : {"advanced_new_address_not_connected", "advanced_new_address_changing",
                          "advanced_new_address_changed", "advanced_new_address_rate_limited",
                          "advanced_new_address_no_supply", "advanced_new_address_unconfirmed",
                          "advanced_new_address_failed"}) {
    UR_EXPECT_TRUE_MSG(key, wiring::Contains(apply, std::string("T_(\"") + key + "\""));
  }
  // the line keeps its room, so the rows below never move as it changes
  UR_EXPECT_TRUE(wiring::Contains(sheet, ".ur-advanced-new-address-note { min-height: 32px; }"));
}

// With no device the panel is the space's saved settings' (sdk
// Api.OpenAdvancedSettingsViewController), so the row and the editor work
// before a connect: open from the space's first read on, closed as a device is
// made and as the space changes, open again once the device is gone, and kept
// through a window that hides.
UR_TEST(AdvancedWiring_ThePanelOpensWithNoDevice) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::OpenAdvancedPanelLocked() {"),
                         {"advancedPanelStored_ = !device_;", "api_->openAdvancedSettingsViewController(*localState_);",
                          "if (advancedPanelStored_) EmitDrawerEvent(DrawerEvent::AdvancedPanel);"}));
  UR_EXPECT_TRUE(InOrder(host, {"OpenStoredSplitTunnelLocked();", "OpenAdvancedPanelLocked();",
                                "CloseAdvancedPanelLocked();", "localState_ = asyncLocalState_->getLocalState();",
                                "OpenAdvancedPanelLocked();",
                                "if (advancedPanelStored_) CloseAdvancedPanelLocked();",
                                "device_ = urnet::newDeviceRemoteWithDefaults("}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::ClosePresentationLocked() {"),
                                  "if (!advancedPanelStored_) CloseAdvancedPanelLocked();"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::TeardownDeviceLocked() {"),
                         {"device_.reset();", "OpenAdvancedPanelLocked();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::Shutdown() {"),
                         {"TeardownDeviceLocked();", "CloseAdvancedPanelLocked();"}));
}

// Nearby locations is the editor's switch in every mode, before post-quantum
// encryption, with its note: the snapshot's value, on by default in the sdk,
// and the controller's action. The host keeps no value of its own.
UR_TEST(AdvancedWiring_NearbyLocationsIsTheEditorsSwitch) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::BuildUi() {"),
                         {"T_(\"advanced_fixed_ip_backup\", \"Fixed IP backup\")",
                          "nearbyLocations_ = MakeSwitchRow(",
                          "T_(\"use_nearby_locations\", \"Use nearby locations\")",
                          "T_(\"use_nearby_locations_note\",", "if (syncing_) return;",
                          "vc.setUseNearbyLocations(on);",
                          "T_(\"advanced_no_location_supply\", \"No provider is available here right now.\")",
                          "nearbyStatus_->set_visible(false);", "postQuantum_ = MakeSwitchRow("}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplyStatus() {"),
                         {"nearbyStatus_->set_visible(line == advanced::StatusLine::NoLocationSupply);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplySettings() {"),
                         {"syncing_ = true;",
                          "nearbyLocations_->set_active(snapshot_.UseNearbyLocations);",
                          "syncing_ = false;"}));
  const std::string host = wiring::ReadCode("SdkHost.cpp") + wiring::ReadCode("SdkHost.hpp");
  UR_EXPECT_FALSE(wiring::Contains(host, "UseNearbyLocations"));
}

// Post-quantum encryption is the editor's last row, a switch of the sdk's
// controller wherever its snapshot has the row, and no longer one of the
// drawer's. The notice's "Turn off post-quantum" writes the same setting, and
// the AdvancedSettings event it tells builds the profile again.
UR_TEST(AdvancedWiring_PostQuantumIsTheEditorsSwitch) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::BuildUi() {"),
                         {"T_(\"advanced_fixed_ip_backup\", \"Fixed IP backup\")",
                          "postQuantum_ = MakeSwitchRow(", "T_(\"post_quantum_encryption\", \"Post Quantum Encryption\")",
                          "if (syncing_) return;", "vc.setPostQuantumEncryption(on);",
                          "T_(\"advanced_reset_defaults\", \"Reset to defaults\")"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplySettings() {"),
                         {"syncing_ = true;", "postQuantum_->set_active(snapshot_.PostQuantumEncryption);",
                          "set_visible(snapshot_.PostQuantumEncryptionAvailable);", "syncing_ = false;"}));

  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_FALSE(wiring::Contains(page, "T_(\"post_quantum_encryption\""));
  UR_EXPECT_FALSE(wiring::Contains(page, "pqeToggle_"));
  UR_EXPECT_TRUE(InOrder(page, {"T_(\"post_quantum_no_exits_turn_off\", \"Turn off post-quantum\")",
                                "turnOff->signal_clicked().connect([this] { host_.TurnOffPostQuantum(); });"}));
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::TurnOffPostQuantum() {"),
                         {"RunCommand(", "if (!localState_ || signedOut_.load()) return;",
                          "localState_->setPostQuantumEncryption(false);"}));
  // built and saved in one step of the sdk's, never a built profile saved
  // after it, over a change made meanwhile
  UR_EXPECT_FALSE(wiring::Contains(host, "localState_->buildPerformanceProfile("));
  UR_EXPECT_FALSE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::SetConnectOptions("),
                                   "localState_->setPerformanceProfile("));
}

// The connect options' Advanced row draws the chips of the Advanced panel's
// controller (sdk 654649d9: its first snapshot carries the stored chips, and
// it asks the api for nothing while the picker does not want carriers), drawn
// again at each of its changes only when they change; the local state's
// summary read is gone.
UR_TEST(AdvancedWiring_TheRowDrawsTheControllersChips) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::RefreshAdvancedRow() {"),
                         {"panel = host_.AdvancedPanel();",
                          "panel.Chips.value_or(urnet::AdvancedSummaryItemList{})",
                          "advanced::StatusLineFor(panel.ExitFilterStatus)",
                          "nlohmann::json(chips).dump()",
                          "if (advancedChipsDrawn_ && chipsSig == advancedChipsSig_) return;",
                          "advanced::ChipFor(summary)"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::OnHostEvent(DrawerEvent event) {"),
                         {"case DrawerEvent::AdvancedPanel:", "RefreshAdvancedRow();"}));
  UR_EXPECT_FALSE(wiring::Contains(page, "AdvancedSummary("));
}

// The exit type is Pro: turning a switch on without Pro puts it back as the
// snapshot has it and opens the upgrade flow, and calls nothing; off is
// always the user's. The status line is the snapshot's exit filter status,
// with Get Pro for the residential gate.
UR_TEST(AdvancedWiring_TheExitTypeIsPro) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(
      wiring::FunctionBody(sheet, "void AdvancedSheet::OnExitTypeToggled(Gtk::Switch& source, bool residential) {"),
      {"if (syncing_) return;", "if (on && !(is_pro && is_pro())) {",
       "source.set_active(residential ? snapshot_.ResidentialOnly : snapshot_.UniqueIp);",
       "if (on_upgrade) on_upgrade(!residential);", "return;",
       "vc.setResidentialOnly(on);", "vc.setUniqueIp(on);"}));
  // the status line's Get Pro is the residential gate's: no unique_exit
  UR_EXPECT_TRUE(wiring::Contains(sheet, "if (on_upgrade) on_upgrade(false);"));
  UR_EXPECT_EQ(2u, wiring::CountOf(sheet, "on_upgrade("));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplyStatus() {"),
                         {"advanced::StatusLineFor(snapshot_.ExitFilterStatus)",
                          "\"advanced_residential_requires_pro\"",
                          "\"advanced_no_residential_supply\"", "\"advanced_carrier_note\"",
                          "\"advanced_no_unique_supply\"", "\"advanced_unique_rate_limited\"",
                          "statusGetPro_->set_visible(advanced::OffersGetPro(line));"}));
  // which rows pick, and why one is greyed, are the sdk's (sdk 654649d9:
  // CarrierEnabled, FixedIpBackupEnabled and their AdvancedRowReason*): the
  // note under the greyed carrier row, and the backup row's one note (its
  // reason while greyed, Unique IP's or "Works with Fixed IP on.", else what
  // the backup is for), in the app's words; the app's own Unique IP rule and
  // its reading of the Fixed IP switch are gone
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplyRowReasons() {"),
                         {"if (reason == urnet::AdvancedRowReasonUniqueIp) {",
                          "T_(\"advanced_unused_with_unique_ip\", \"Not used while Unique IP is on.\")",
                          "if (reason == urnet::AdvancedRowReasonFixedIpOff) {",
                          "T_(\"advanced_works_with_fixed_ip_on\", \"Works with Fixed IP on.\")",
                          "carrierRow_->set_sensitive(snapshot_.CarrierEnabled);",
                          "reasonText(snapshot_.CarrierReason)",
                          "carrierReason_->set_visible(!snapshot_.CarrierEnabled && !text.empty());",
                          "backupRow_->set_sensitive(snapshot_.FixedIpBackupEnabled);",
                          "reasonText(snapshot_.FixedIpBackupReason)",
                          "!snapshot_.FixedIpBackupEnabled && !reason.empty()",
                          "T_(\"advanced_fixed_ip_backup_note\","}));
  UR_EXPECT_EQ(1u, wiring::CountOf(sheet, "T_(\"advanced_unused_with_unique_ip\", \"Not used while Unique IP is on.\")"));
  for (const char* gone : {"!snapshot_.UniqueIp", "FixedIpBackupAvailable", "ApplyUniqueIpRows", "carrierUnused_",
                           "backupUnused_", "BackupRowEnabled", "fixedIp_"}) {
    UR_EXPECT_TRUE_MSG(gone, !wiring::Contains(sheet, gone));
  }
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplySettings() {"),
                         {"snapshot_.MinProviders, snapshot_.MinProvidersLowerBound",
                          "snapshot_.MaxProviders, snapshot_.MaxProvidersLowerBound",
                          "residential_->set_active(snapshot_.ResidentialOnly);",
                          "uniqueIp_->set_active(snapshot_.UniqueIp);", "ApplyRowReasons();",
                          "snapshot_.CarrierName", "PlaceName(*snapshot_.FixedIpBackup)",
                          "snapshot_.Chips.value_or("}));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(window, "void MainWindow::OpenAdvanced() {"),
                         {"advancedSheet_->is_pro = [this] { return balance_.IsPro(); };",
                          "advancedSheet_->on_upgrade = [this](bool uniqueExit) {",
                          "OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_FEATURE_GATE,",
                          "uniqueExit ? URNET_PAYWALL_FEATURE_UNIQUE_EXIT : \"\");",
                          "settingsPage_->ShowExcludedExitLocationsSheet(advancedSheet_.get());",
                          "Locations().OpenToPickBackup(", "advancedSheet_->SetFixedIpBackup(location);",
                          "advancedSheet_->Open();"}));
}

// The Fixed IP backup section in every mode (owner 2026-12-08): built with
// the editor and never hidden; the backup or None from the snapshot, and one
// note under the row that follows the sdk's reason, Unique IP's first.
UR_TEST(AdvancedWiring_TheBackupSectionShowsInEveryMode) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(sheet, {"MakeSection(*form, T_(\"advanced_fixed_ip_backup\", \"Fixed IP backup\"))",
                                 "backupRow_ = MakeOpenRow(*card, T_(\"advanced_backup_exit\", \"Backup exit\"), backupValue_);",
                                 "backupNote_ = MakeFooterLine({});",
                                 "card->append(*backupNote_);"}));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "backupRow_->set_visible("));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "backupSection"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplySettings() {"),
                         {"ApplyRowReasons();", "PlaceName(*snapshot_.FixedIpBackup)", "T_(\"none\", \"None\")"}));
}

// The carriers are the controller's, asked for only while the picker shows
// (SetCarriersWanted, sdk 654649d9: at once, and again with each move of the
// connect location; nothing at the controller's open): Any, then the
// snapshot's carriers with their provider counts; while they are asked for,
// "Loading..."; when the ask failed, "Something went wrong." with Try again
// (ReloadCarriers); a pick is the controller's SetCarrier.
UR_TEST(AdvancedWiring_TheCarriersAreTheControllers) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::OpenCarrierPicker() {"),
                         {"vc.setCarriersWanted(true);", "ShowCarriers();", "carrierPopover_->popup();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::BuildUi() {"),
                         {"carrierPopover_->signal_closed().connect([this] {", "vc.setCarriersWanted(false);"}));
  const std::string show = wiring::FunctionBody(sheet, "void AdvancedSheet::ShowCarriers() {");
  UR_EXPECT_TRUE(InOrder(show, {"vc.setCarrier(id, carrierName);", "T_(\"advanced_carrier_any\", \"Any\")",
                                "if (snapshot_.CarriersLoading) {", "T_(\"loading\", \"Loading...\")",
                                "if (snapshot_.CarriersFailed) {",
                                "T_(\"something_went_wrong\", \"Something went wrong.\")",
                                "T_(\"try_again\", \"Try again\")", "vc.reloadCarriers();",
                                "snapshot_.Carriers.value_or(", "carrier.ProviderCount",
                                "carrier.CarrierId, carrier.Name"}));
}

// The live list (owner 2026-12-07: "we need to see a list of all the
// providers, and status updates in real time as the checks are running ...
// a remove icon next to each result"): a row for every provider the snapshot
// lists, in its order, each kept and drawn again in place at every change
// (never rebuilt, so nothing moves and the keyboard focus stays), named as
// the sdk names it; a remove icon where the sdk says it applies, reachable
// by keyboard and named advanced_remove_provider; in place of the list,
// connect first or finding providers, as the snapshot has it; Remove slow
// providers on the snapshot's word.
UR_TEST(AdvancedWiring_TheSpeedCheckIsALiveList) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  const std::string apply = wiring::FunctionBody(sheet, "void AdvancedSheet::ApplySpeedCheck() {");
  UR_EXPECT_FALSE(wiring::Contains(apply, "RemoveAllChildren("));
  UR_EXPECT_TRUE(InOrder(apply, {
      "speedTestStops_ = snapshot_.SpeedButton == urnet::ProviderSpeedButtonStop;",
      "T_(\"advanced_speed_stop\", \"Stop testing\")", "\"advanced_test_providers\"",
      "testButton_->set_sensitive(snapshot_.SpeedButton != urnet::ProviderSpeedButtonDisabled);",
      "snapshot_.SpeedRows.value_or(urnet::AdvancedSpeedRowList{})",
      "for (size_t index = 0; index < rows.size(); ++index) {",
      "result.ClientId.value_or(std::string())",
      "speedRows_->reorder_child_after(*row.root, *previous);",
      "speedRows_->insert_child_after(*row.root, *previous);",
      "ApplySpeedRow(row, result);",
      "if (gone.root) speedRows_->remove(*gone.root);",
      "if (!snapshot_.SpeedConnected) {",
      "T_(\"advanced_speed_connect_first\", \"Connect to test your providers.\")",
      "} else if (rows.empty()) {",
      "T_(\"conn_finding_providers\", \"Finding providers…\")",
      "speedRows_->set_visible(empty.empty());",
      "removeSlow_->set_sensitive(snapshot_.SpeedHasSlowProviders);"}));
  const std::string row = wiring::FunctionBody(
      sheet, "void AdvancedSheet::ApplySpeedRow(SpeedRow& row, const urnet::AdvancedSpeedRow& result) {");
  UR_EXPECT_TRUE(InOrder(row, {
      "result.Place.empty()", "T_(\"provider_location_unknown\", \"Location unknown\")",
      "SanitizeExternalDisplayText(result.Place)",
      "Format(T_(\"dns_lookup_latency\", \"{} ms\"), result.LatencyMillis)",
      // a test that could measure no more: the provider may be faster
      "words.speed = result.SpeedAtLeast ? Format(T_(\"advanced_speed_at_least\", \"{} Mbps or more\"), result.SpeedMbps)",
      ": Format(T_(\"provide_share_speed_mbps\", \"{} Mbps\"), result.SpeedMbps);",
      "T_(\"advanced_speed_no_answer\", \"No answer\")",
      "row.remove->set_visible(result.Removable && !row.clientId.empty());",
      "kit::SetAccessibleLabel(*row.remove,", "T_(\"advanced_remove_provider\", \"Remove provider\")"}));
  // a slow provider says so in words, as the sdk judged it, and a legacy one
  // that its speed test is not supported (owner, 2026-12-09)
  UR_EXPECT_TRUE(InOrder(row, {"words.slow = T_(\"advanced_speed_slow\", \"Slow\");",
                               "words.notSupported = T_(\"advanced_speed_not_supported\", \"Speed test not supported\");",
                               "facts.slow = result.Slow;", "facts.legacy = result.Legacy;",
                               "row.metrics->set_text(advanced::SpeedMetricsLine(facts, words));"}));
  // its one remove of the slow and the legacy providers (owner, 2026-12-09:
  // "Call it remove slow and legacy providers")
  UR_EXPECT_TRUE(wiring::Contains(
      sheet, "T_(\"advanced_remove_slow_legacy_providers\", \"Remove slow and legacy providers\")"));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "advanced_remove_slow_providers"));
  const std::string make = wiring::FunctionBody(
      sheet, "AdvancedSheet::SpeedRow AdvancedSheet::MakeSpeedRow(const std::string& key,");
  UR_EXPECT_TRUE(InOrder(make, {"row.remove = Gtk::make_managed<Gtk::Button>();",
                                "row.remove->set_focusable(true);",
                                "T_(\"advanced_remove_provider\", \"Remove provider\")",
                                "row.remove->set_visible(false);", "RemoveSpeedRow(clientId);"}));
  // a remove moves the keyboard on before its row goes
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::RemoveSpeedRow(const std::string& clientId) {"),
                         {"focus->grab_focus();", "at->root->set_visible(false);", "vc.removeProvider(clientId);"}));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "advanced_speed_check_empty"));
}

// The speed row as one component (owner 2026-12-08): line 1 the place, line 2
// both figures in secondary text and tabular figures, then one indicator in a
// 20 px box that is always there, then the remove icon. What a row draws is
// the sdk's (AdvancedSpeedRow): the indicator (the ring at
// IndicatorProgress, the spinner, spinning only while it shows, or a dash),
// the line's tone (normal the secondary text, faint, warning the danger tone:
// "No answer" now draws in it, as the sdk says), and the app's words; the
// row is a group named by the place and its figures or state.
UR_TEST(AdvancedWiring_TheSpeedRowIsOneComponent) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(wiring::Contains(sheet, ".ur-speed-metrics { font-size: 10.5pt; line-height: 15pt; font-feature-settings: \"tnum\"; }"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, ".ur-speed-progress { color: $blue; min-width: 20px; min-height: 20px; }"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "constexpr int kSpeedIndicatorPx = 20;"));
  const std::string make = wiring::FunctionBody(
      sheet, "AdvancedSheet::SpeedRow AdvancedSheet::MakeSpeedRow(const std::string& key,");
  UR_EXPECT_TRUE(InOrder(make, {
      "GTK_TYPE_BOX, \"orientation\", GTK_ORIENTATION_HORIZONTAL, \"spacing\", 12, \"accessible-role\",",
      "GTK_ACCESSIBLE_ROLE_GROUP, nullptr",
      "lines->append(*row.place);", "row.metrics->add_css_class(\"ur-speed-metrics\");",
      "lines->append(*row.metrics);", "row.root->append(*lines);",
      "indicator->set_size_request(kSpeedIndicatorPx, kSpeedIndicatorPx);",
      "row.queued = Gtk::make_managed<Gtk::Spinner>();",
      "kit::SetAccessibleLabel(*row.queued, T_(\"advanced_speed_waiting\", \"Waiting\"));",
      "row.ring = Gtk::make_managed<ProgressRing>(kSpeedIndicatorPx);",
      "row.dash = Gtk::make_managed<Gtk::Label>(T_(\"adv_na\", \"—\"));", "indicator->append(*row.dash);",
      "row.root->append(*indicator);", "row.root->append(*row.remove);"}));
  const std::string row = wiring::FunctionBody(
      sheet, "void AdvancedSheet::ApplySpeedRow(SpeedRow& row, const urnet::AdvancedSpeedRow& result) {");
  UR_EXPECT_TRUE(InOrder(row, {
      "const bool ring = result.Indicator == urnet::ProviderSpeedIndicatorRing;",
      "const bool spinner = result.Indicator == urnet::ProviderSpeedIndicatorSpinner;",
      "result.State == urnet::ProviderSpeedStateTestingSpeed",
      "facts.noAnswer = result.State == urnet::ProviderSpeedStateNoAnswer;",
      "row.metrics->set_text(advanced::SpeedMetricsLine(facts, words));",
      "tone(\"ur-label-faint\", result.Tone == urnet::ProviderSpeedToneFaint);",
      "tone(\"ur-danger-text\", result.Tone == urnet::ProviderSpeedToneWarning);",
      "row.queued->set_visible(spinner);", "row.queued->set_spinning(spinner);",
      "row.ring->SetProgress(result.IndicatorProgress,",
      "advanced::SpeedRingName(testing, result.IndicatorProgress)", "row.ring->set_visible(ring);",
      "row.dash->set_visible(result.Indicator == urnet::ProviderSpeedIndicatorDash);",
      "kit::SetAccessibleLabel(*row.root, advanced::SpeedRowName(name, facts, words));"}));

  // the ring (ProgressRing.cpp): a progress bar to assistive tech, drawn
  // again at a scheme switch, its name and progress written only when they
  // change; the track all the way round, then the arc from twelve o'clock
  // clockwise as far as the progress, each in its palette entry read at the
  // draw
  const std::string ring = wiring::ReadCode("ProgressRing.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(ring, "ProgressRing::ProgressRing(int sizePx)"),
                         {"g_object_set(gobj(), \"accessible-role\", GTK_ACCESSIBLE_ROLE_PROGRESS_BAR, nullptr);",
                          "theme::OnSchemeChanged(sigc::track_obj([this] { queue_draw(); }, *this));"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(ring, "void ProgressRing::SetProgress(double fraction, const Glib::ustring& name)"),
                         {"advanced::SpeedRingFraction(fraction)", "queue_draw();",
                          "kit::SetAccessibleLabel(*this, name_);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(ring, "void ProgressRing::snapshot_vfunc("),
                         {"const Rgba track = kUrProgressTrack;", "const Rgba arc = kUrProgressArc;",
                          "cr->arc(cx, cy, radius, 0, 2 * G_PI);",
                          "cr->set_source_rgba(track.r, track.g, track.b, track.a);", "cr->stroke();",
                          "if (fraction_ <= 0) return;", "const double start = -G_PI / 2;",
                          "cr->arc(cx, cy, radius, start, start + 2 * G_PI * fraction_);",
                          "cr->set_source_rgba(arc.r, arc.g, arc.b, arc.a);", "cr->stroke();"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(ring, "void ProgressRing::measure_vfunc("),
                                  "minimum = natural = size_;"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadRaw("../meson.build"), "'src/ProgressRing.cpp',"));
}

// Stop testing (owner 2026-12-08): the button is the sdk's (SpeedButton):
// Test, Stop testing while a test runs (a click is the controller's StopTest),
// or Test off with nothing to test. One button, its place, size and
// secondary style kept.
UR_TEST(AdvancedWiring_TheTestButtonStopsARunningTest) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(sheet, {"testButton_ = Gtk::make_managed<Gtk::Button>(",
                                 "testButton_->add_css_class(\"ur-pane-secondary\");",
                                 "testButton_->signal_clicked().connect([this] {",
                                 "const bool stops = speedTestStops_;", "if (stops) {", "vc.stopTest();",
                                 "} else {", "vc.testConnectedProviders();", "card->append(*testButton_);"}));
  const std::string apply = wiring::FunctionBody(sheet, "void AdvancedSheet::ApplySpeedCheck() {");
  UR_EXPECT_TRUE(InOrder(apply, {"speedTestStops_ = snapshot_.SpeedButton == urnet::ProviderSpeedButtonStop;",
                                 "testButton_->set_label(speedTestStops_",
                                 "T_(\"advanced_speed_stop\", \"Stop testing\")",
                                 "T_(\"advanced_test_providers\",",
                                 "testButton_->set_sensitive(snapshot_.SpeedButton != urnet::ProviderSpeedButtonDisabled);"}));
  UR_EXPECT_EQ(1u, wiring::CountOf(sheet, "testButton_ = Gtk::make_managed<Gtk::Button>("));
  UR_EXPECT_FALSE(wiring::Contains(apply, "testButton_->add_css_class("));
}

// Fixed IP in Auto (owner 2026-12-08: "Allow it in Auto"; sdk 1a47a783): the
// connect options' Fixed IP switch is on whenever the sdk's CanUseFixedIp
// says the selected window type can keep one exit (auto, quality, speed and
// unset all can), at build, at seeding and at a mode change, and the profile
// carries it wherever it can; no mode check of the app's own turns it off or
// off-limits in Auto any more. Interim until the sdk's
// AdvancedSettingsViewController says it.
UR_TEST(AdvancedWiring_FixedIpFollowsTheSdkInEveryMode) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(host, "bool SdkHost::CanUseFixedIp(const std::string& windowType) {"),
      "return urnet::canUseFixedIp(windowType);"));
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  // at build and at seeding
  UR_EXPECT_EQ(2u, wiring::CountOf(page, "fixedIpToggle_->set_sensitive(SdkHost::CanUseFixedIp(SelectedWindowType()));"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::SeedConnectControls() {"),
                         {"fixedIpToggle_->set_active(SdkHost::IsFixedIpProfile(profile));",
                          "fixedIpToggle_->set_sensitive(SdkHost::CanUseFixedIp(SelectedWindowType()));"}));
  // at a mode change: off quietly only where the sdk says it cannot be on
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::OnConnectionModeChanged() {"),
                         {"const bool canFix = SdkHost::CanUseFixedIp(SelectedWindowType());",
                          "if (!canFix && fixedIpToggle_ && fixedIpToggle_->get_active()) {",
                          "fixedIpToggle_->set_active(false);",
                          "if (fixedIpToggle_) fixedIpToggle_->set_sensitive(canFix);",
                          "PushPerformanceProfile();"}));
  // and the profile carries it wherever it can, Auto included
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::PushPerformanceProfile() {"),
                         {"const std::string windowType = SelectedWindowType();",
                          "host_.SetConnectOptions(windowType, SdkHost::CanUseFixedIp(windowType) && "
                          "fixedIpToggle_->get_active(),"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "std::string ConnectPage::SelectedWindowType() const {"),
                         {"return urnet::WindowTypeQuality;", "return urnet::WindowTypeSpeed;",
                          "return urnet::WindowTypeAuto;"}));
  // no mode check of the app's own is left
  for (const char* gone : {"set_sensitive(!autoMode)", "!autoMode && fixedIpToggle_",
                           "set_sensitive(!modeAuto_->get_active())", "fixedIpToggle_->set_sensitive(false)"}) {
    UR_EXPECT_TRUE_MSG(gone, !wiring::Contains(page, gone));
  }
}

// The chooser picks a backup without connecting: each row's click returns
// after the pick, the rows are the ones the sdk lets be a backup, and None
// takes the best available row's place.
UR_TEST(AdvancedWiring_TheChooserPicksABackup) {
  const std::string sheet = wiring::ReadCode("LocationsSheet.cpp");
  UR_EXPECT_EQ(3u, wiring::CountOf(sheet, "if (Picked("));
  UR_EXPECT_EQ(3u, wiring::CountOf(sheet, "host_.ConnectFromRow("));
  for (size_t at = sheet.find("if (Picked("); at != std::string::npos;
       at = sheet.find("if (Picked(", at + 1)) {
    UR_EXPECT_TRUE(wiring::Before(sheet.substr(at), ") return;", "host_.ConnectFromRow("));
  }
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(sheet, "bool LocationsSheet::Shows("),
                                  "SdkHost::CanBeFixedIpBackup(location)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(sheet, "Gtk::Button* LocationsSheet::MakeBestAvailableRow(bool selected) {"),
                                  "T_(\"none\", \"None\")"));
  // the connect chooser opens as it did
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void LocationsSheet::Open() {"),
                         {"pick_ = nullptr;", "host_.FilterLocations(currentQuery_);", "Refresh();"}));
}

// The sdk keeps a removed provider out of the list until the window reports it
// gone (support inbox 10222): the provider sheet keeps no removal list.
UR_TEST(AdvancedWiring_TheProviderSheetKeepsNoRemovalList) {
  const std::string sheet = wiring::ReadCode("ProviderLocationsSheet.cpp");
  UR_EXPECT_FALSE(wiring::Contains(sheet, "pendingRemovals_"));
  UR_EXPECT_FALSE(wiring::Contains(wiring::ReadCode("ProviderLocationsSheet.hpp"), "pendingRemovals_"));
  const std::string remove =
      wiring::FunctionBody(sheet, "void ProviderLocationsSheet::RemoveProvider(const std::string& clientId) {");
  UR_EXPECT_TRUE(wiring::Contains(remove, "host_.RemoveConnectedProvider(clientId);"));
  UR_EXPECT_FALSE(wiring::Contains(remove, "rows_.erase("));
}
