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

// The row: under the three provider switches, before the ad blocker, opening
// the editor; its chips from the sdk's summary in the catalog's words.
UR_TEST(AdvancedWiring_TheRowOpensTheEditorAndShowsTheSummary) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(InOrder(page, {"fixedIpToggle_ = addToggleRow(", "anonToggle_ = addToggleRow(",
                                "pqeToggle_ = addToggleRow(", "advancedRow_ = Gtk::make_managed<Gtk::Button>();",
                                "if (on_open_advanced) on_open_advanced();",
                                "moreOptionsHost_->append(*advancedRow_);",
                                "blockerToggle_ = addToggleRow("}));
  const std::string refresh = wiring::FunctionBody(page, "void ConnectPage::RefreshAdvancedRow() {");
  UR_EXPECT_TRUE(InOrder(refresh, {"host_.AdvancedSummary()", "advanced::ChipFor(summary)",
                                   "T_(\"advanced_chip_providers\", \"{0}–{1} providers\")",
                                   "TN_(\"widget_provider_count\", \"{} provider\", \"{} providers\"",
                                   "T_(\"advanced_chip_residential_only\", \"Residential only\")",
                                   "T_(\"advanced_unique_ip\", \"Unique IP\")",
                                   "T_(\"advanced_chip_carrier\", \"Carrier: {}\")",
                                   "TN_(\"advanced_chip_excluded_locations\",",
                                   "T_(\"advanced_fixed_ip_backup\", \"Fixed IP backup\")",
                                   "advancedChips_->set_visible("}));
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
                          "if (controlsSeeded_) PushPerformanceProfile();", "RefreshAdvancedRow();"}));
  // never from the options' construction defaults
  UR_EXPECT_TRUE(wiring::Contains(seed, "controlsSeeded_ = true;"));

  const std::string host = wiring::ReadCode("SdkHost.cpp");
  // A sign-out's wipe tells the advanced settings' listeners: the leaving
  // account's options are never saved over it. And only the last build asked
  // for answers the main loop's reads, so a build saved while a later one
  // waits never shows the options as they no longer stand.
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::SetConnectOptions("),
                         {"const uint64_t generation = ++connectOptionsGeneration_;", "RunCommand(",
                          "if (!localState_ || signedOut_.load()) return;",
                          "localState_->buildPerformanceProfile(windowType, fixedIp,",
                          "localState_->setPerformanceProfile(profile);",
                          "if (device_) device_->setPerformanceProfile(profile);",
                          "if (*built && generation == connectOptionsGeneration_) {",
                          "KeepOnMain<std::optional<urnet::PerformanceProfile>>(\"GetPerformanceProfile\""}));
  // every drawer surface's switch names the editor's events (the build's
  // -Werror=switch)
  for (const char* file : {"ConnectPage.cpp", "EarningsPage.cpp"}) {
    const std::string events = wiring::ReadCode(file);
    for (const char* event : {"case DrawerEvent::AdvancedSettings:", "case DrawerEvent::ExitFilterStatus:",
                              "case DrawerEvent::SpeedCheck:"}) {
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

// Every setting is written through the sdk's local state, inside the work the
// command queue runs; the editor holds no rule of its own.
UR_TEST(AdvancedWiring_EverySettingIsTheSdks) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::pair<const char*, const char*> writes[] = {
      {"void SdkHost::SetMinProviders(", "localState_->setMinProviders(minProviders);"},
      {"void SdkHost::SetMaxProviders(", "localState_->setMaxProviders(maxProviders);"},
      {"void SdkHost::SetResidentialOnly(", "localState_->setResidentialOnly(on);"},
      {"void SdkHost::SetUniqueIp(", "localState_->setUniqueIp(on);"},
      {"void SdkHost::SetCarrier(", "localState_->setCarrier(carrierId, carrierName);"},
      {"void SdkHost::SetFixedIpBackup(", "localState_->setFixedIpBackup(location);"},
      {"void SdkHost::ResetAdvancedToDefaults(", "localState_->resetAdvancedToDefaults();"},
  };
  for (const auto& [signature, write] : writes) {
    UR_EXPECT_TRUE_MSG(signature, InOrder(wiring::FunctionBody(host, signature), {"RunCommand(", write}));
  }
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "bool SdkHost::CanBeFixedIpBackup("),
                                  "urnet::canBeFixedIpBackup(location)"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::FindProviderCarriers("),
                         {"urnet::findProviderCarriersArgsForLocation(location)", "PostToMain("}));
  // the exit filter's status: read from the device, its listener bound with it
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "std::string SdkHost::ExitFilterStatus() {"),
                                  "device_->getExitFilterStatus()"));
  UR_EXPECT_TRUE(wiring::Contains(host, "device_->addExitFilterStatusChangeListener("));

  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  // the steppers move within the sdk's bounds and write; the sdk's reading follows
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::StepMin(int delta) {"),
                         {"settings_.minProvidersLower, settings_.minProvidersUpper",
                          "host_.SetMinProviders(next);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::StepMax(int delta) {"),
                         {"settings_.maxProvidersLower, settings_.maxProvidersUpper",
                          "host_.SetMaxProviders(next);"}));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "host_.ResetAdvancedToDefaults();"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "host_.SetCarrier(id, carrierName);"));
}

// The exit type is Pro: turning a switch on without Pro puts it back and opens
// the upgrade flow, and writes nothing; off is always the user's. The status
// line offers Get Pro for the residential gate.
UR_TEST(AdvancedWiring_TheExitTypeIsPro) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(
      wiring::FunctionBody(sheet, "void AdvancedSheet::OnExitTypeToggled(Gtk::Switch& source, bool residential) {"),
      {"if (syncing_) return;", "if (on && !(is_pro && is_pro())) {", "source.set_active(",
       "if (on_upgrade) on_upgrade();", "return;", "host_.SetResidentialOnly(on);",
       "host_.SetUniqueIp(on);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::RefreshStatus() {"),
                         {"advanced::StatusLineFor(host_.ExitFilterStatus())",
                          "\"advanced_residential_requires_pro\"",
                          "\"advanced_no_residential_supply\"", "\"advanced_carrier_note\"",
                          "\"advanced_no_unique_supply\"", "\"advanced_unique_rate_limited\"",
                          "statusGetPro_->set_visible(advanced::OffersGetPro(line));"}));
  // Unique IP on greys out the carrier and Fixed IP's backup, which the sdk
  // ignores then, each with the note under it: as the settings read back, and
  // at the user's own switch (the backup row also with Fixed IP off,
  // AdvancedWiring_TheBackupSectionShowsInEveryMode)
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::ApplyUniqueIpRows() {"),
                         {"const bool usable = !settings_.uniqueIp;",
                          "advanced::BackupRowEnabled(fixedIp_, settings_.uniqueIp);",
                          "carrierRow_->set_sensitive(usable);",
                          "backupRow_->set_sensitive(backupEnabled);",
                          "carrierUnused_->set_visible(!usable);"}));
  UR_EXPECT_EQ(2u, wiring::CountOf(sheet, "T_(\"advanced_unused_with_unique_ip\", \"Not used while Unique IP is on.\")"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::RefreshSettings() {"),
                         {"uniqueIp_->set_active(settings_.uniqueIp);", "ApplyUniqueIpRows();"}));
  UR_EXPECT_TRUE(InOrder(
      wiring::FunctionBody(sheet, "void AdvancedSheet::OnExitTypeToggled(Gtk::Switch& source, bool residential) {"),
      {"settings_.uniqueIp = on;", "ApplyUniqueIpRows();", "host_.SetUniqueIp(on);"}));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(window, "void MainWindow::OpenAdvanced() {"),
                         {"advancedSheet_->is_pro = [this] { return balance_.IsPro(); };",
                          "OpenUpgrade(URNET_PAYWALL_ENTRY_POINT_FEATURE_GATE, URNET_PAYWALL_FEATURE_UNIQUE_EXIT);",
                          "settingsPage_->ShowExcludedExitLocationsSheet(advancedSheet_.get());",
                          "locationsSheet_->OpenToPickBackup(", "host_.SetFixedIpBackup(location);",
                          "advancedSheet_->Open();"}));
}

// The Fixed IP backup section in every mode (owner 2026-12-08: "always show
// the Fixed IP backup section in the Advanced editor, in every mode, not only
// when Fixed IP is on"): built with the editor and never hidden; its row
// greyed while Fixed IP is off (the switch's reading, as the connect options
// read it, with the settings and again at a profile change) or Unique IP is
// on. The note follows the row state, with Unique IP taking precedence.
UR_TEST(AdvancedWiring_TheBackupSectionShowsInEveryMode) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(sheet, {"MakeSection(*form, T_(\"advanced_fixed_ip_backup\", \"Fixed IP backup\"))",
                                 "backupRow_ = MakeOpenRow(*card, T_(\"advanced_backup_exit\", \"Backup exit\"), backupValue_);",
                                 "backupNote_ = MakeFooterLine(\"\");",
                                 "card->append(*backupNote_);"}));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "backupRow_->set_visible("));
  UR_EXPECT_FALSE(wiring::Contains(sheet, "backupSection"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::RefreshSettings() {"),
                         {"host_.GetPerformanceProfile();", "if (!profile) profile = urnet::defaultPerformanceProfile();",
                          "fixedIp_ = SdkHost::IsFixedIpProfile(profile);", "ApplyUniqueIpRows();",
                          "PlaceName(*settings_.fixedIpBackup)", "T_(\"none\", \"None\")"}));
  UR_EXPECT_TRUE(InOrder(
      wiring::FunctionBody(sheet, "void AdvancedSheet::ApplyUniqueIpRows() {"),
      {"backupRow_->set_sensitive(backupEnabled);", "if (backupNote_) {", "if (!usable) {",
       "T_(\"advanced_unused_with_unique_ip\"", "else if (!backupEnabled)",
       "T_(\"advanced_works_with_fixed_ip_on\"", "else {", "T_(\"advanced_fixed_ip_backup_note\""}));
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(wiring::Contains(window, "if (event == DrawerEvent::Profile) advancedSheet_->RefreshSettings();"));
}

// The speed check's controller is open while the editor shows, and closes
// with the presentation as the DNS sheet's lookups do.
UR_TEST(AdvancedWiring_TheSpeedCheckLivesWithTheEditor) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::Open() {"),
                         {"host_.SetSpeedCheckShown(true);", "present();"}));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "signal_hide().connect([this] { host_.SetSpeedCheckShown(false); });"));
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::OpenSpeedCheckLocked() {"),
                         {"if (!speedCheckShown_ || !device_ || speedCheckVc_) return;",
                          "device_->openProviderSpeedCheckViewController();",
                          "EmitDrawerEvent(DrawerEvent::SpeedCheck);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::CloseSpeedCheckLocked() {"),
                         {"speedCheckSub_.reset();", "speedCheckVc_->close();", "speedCheckVc_.reset();"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "void SdkHost::ClosePresentationLocked() {"),
                                  "CloseSpeedCheckLocked();"));
}

// The live list (owner 2026-12-07: "we need to see a list of all the
// providers, and status updates in real time as the checks are running ...
// a remove icon next to each result"; sdk 7118bd0a, b4eaf673): a row for
// every provider the sdk lists, in its order, each kept and read again in
// place at every change (never rebuilt, so nothing moves and the keyboard
// focus stays), named as the provider list names it, the place over its
// figures with one indicator (AdvancedWiring_TheSpeedRowIsOneComponent); a
// remove icon on each, reachable by keyboard and named
// advanced_remove_provider; in place of the list, connect first or finding
// providers, with Test off.
UR_TEST(AdvancedWiring_TheSpeedCheckIsALiveList) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  const std::string refresh = wiring::FunctionBody(sheet, "void AdvancedSheet::RefreshSpeedCheck() {");
  UR_EXPECT_FALSE(wiring::Contains(refresh, "RemoveAllChildren("));
  UR_EXPECT_TRUE(InOrder(refresh, {
      "host_.CurrentSpeedCheck()",
      "advanced::SpeedCheckViewFor(check.connected, check.running, check.results.size())",
      "speedTestStops_ = view.action == advanced::SpeedTestAction::Stop;",
      "T_(\"advanced_speed_stop\", \"Stop testing\")", "\"advanced_test_providers\"",
      "testButton_->set_sensitive(view.actionEnabled);",
      "for (size_t index = 0; index < check.results.size(); ++index) {",
      "result.ClientId.value_or(std::string())",
      "speedRows_->reorder_child_after(*row.root, *previous);",
      "speedRows_->insert_child_after(*row.root, *previous);",
      "ApplySpeedRow(row, result, check.running);",
      "if (gone.root) speedRows_->remove(*gone.root);",
      "speedRows_->set_visible(view.showList);",
      "T_(\"advanced_speed_connect_first\", \"Connect to test your providers.\")",
      "T_(\"conn_finding_providers\", \"Finding providers…\")",
      "removeSlow_->set_sensitive("}));
  const std::string apply = wiring::FunctionBody(
      sheet, "void AdvancedSheet::ApplySpeedRow(SpeedRow& row, const urnet::ProviderSpeedResult& result,");
  UR_EXPECT_TRUE(InOrder(apply, {
      "PlaceLabel(location)", "T_(\"provider_location_unknown\", \"Location unknown\")",
      "advanced::SpeedRowStateFor(result.State)",
      "advanced::SpeedRowViewFor(state, running, result.HasLatency, result.HasSpeed, result.Slow)",
      "T_(\"dns_lookup_latency\", \"{} ms\")",
      "T_(\"provide_share_speed_mbps\", \"{} Mbps\")",
      "T_(\"advanced_speed_no_answer\", \"No answer\")",
      "kit::SetAccessibleLabel(*row.remove,", "T_(\"advanced_remove_provider\", \"Remove provider\")"}));
  const std::string make = wiring::FunctionBody(
      sheet, "AdvancedSheet::SpeedRow AdvancedSheet::MakeSpeedRow(const std::string& key,");
  UR_EXPECT_TRUE(InOrder(make, {"row.remove = Gtk::make_managed<Gtk::Button>();",
                                "row.remove->set_focusable(true);",
                                "T_(\"advanced_remove_provider\", \"Remove provider\")",
                                "row.remove->set_visible(!clientId.empty());",
                                "RemoveSpeedRow(clientId);"}));
  // a slow provider says so in words as well as in its line's tone, in both
  // schemes (the light-theme review): " · Slow" after its figures
  UR_EXPECT_TRUE(InOrder(apply, {"words.slow = T_(\"advanced_speed_slow\", \"Slow\");",
                                 "row.metrics->set_text(advanced::SpeedMetricsLine(view, words));",
                                 "tone(\"ur-danger-text\", view.tone == advanced::SpeedLineTone::Slow);"}));
  // a remove moves the keyboard on before its row goes
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(sheet, "void AdvancedSheet::RemoveSpeedRow(const std::string& clientId) {"),
                         {"focus->grab_focus();", "at->root->set_visible(false);",
                          "host_.RemoveSpeedCheckProvider(clientId);"}));
  // Remove slow providers stays
  UR_EXPECT_TRUE(wiring::Contains(sheet, "host_.RemoveSlowProviders();"));
  // the old empty line, which asked for a test, is gone
  UR_EXPECT_FALSE(wiring::Contains(sheet, "advanced_speed_check_empty"));

  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::RemoveSpeedCheckProvider(const std::string& clientId) {"),
                         {"RunCommand(", "speedCheckVc_->removeProvider(clientId);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "SdkHost::SpeedCheck SdkHost::CurrentSpeedCheck() {"),
                         {"out.connected = speedCheckVc_->getConnected();",
                          "out.results = speedCheckVc_->getResults()"}));
}

// The speed row as one component (owner 2026-12-08: "the latency and speed
// should be combined into a single component with a single progress spinner.
// when any meausrement is in progress, show the spinner for that
// measurement. when there is no active measurement and a pending value, show
// the indefinite spinner. the spinner should be aligned to the right side of
// the row. i want a clean and thoughtful complete layout for both values"):
// line 1 the place, one line ellipsized; line 2 both figures in secondary
// text and tabular figures, its tone one role class at a time; then one
// indicator, vertically centred in a 20 px box that is always there: the ring
// at LatencyProgress or SpeedProgress (sdk 3b1ddb37) while one is measured,
// the spinner (spinning only while it shows) while a value is pending and
// none measured; then the remove icon, trailing-most. The row is a group to
// assistive tech named by the place and its values or state, in the app's
// existing words. The per-cell indicators and the column header are gone.
UR_TEST(AdvancedWiring_TheSpeedRowIsOneComponent) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(wiring::Contains(sheet, ".ur-speed-metrics { font-size: 13px; font-feature-settings: \"tnum\"; }"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, ".ur-speed-progress { color: $blue; min-width: 20px; min-height: 20px; }"));
  UR_EXPECT_TRUE(wiring::Contains(sheet, "constexpr int kSpeedIndicatorPx = 20;"));
  const std::string make = wiring::FunctionBody(
      sheet, "AdvancedSheet::SpeedRow AdvancedSheet::MakeSpeedRow(const std::string& key,");
  UR_EXPECT_TRUE(InOrder(make, {
      "GTK_TYPE_BOX, \"orientation\", GTK_ORIENTATION_HORIZONTAL, \"spacing\", 12, \"accessible-role\",",
      "GTK_ACCESSIBLE_ROLE_GROUP, nullptr",
      "auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);",
      "lines->set_hexpand(true);",
      "row.place = Gtk::make_managed<Gtk::Label>();",
      "row.place->set_ellipsize(Pango::EllipsizeMode::END);",
      "lines->append(*row.place);",
      "row.metrics = Gtk::make_managed<Gtk::Label>();",
      "row.metrics->add_css_class(\"ur-speed-metrics\");",
      "lines->append(*row.metrics);",
      "row.root->append(*lines);",
      "indicator->set_size_request(kSpeedIndicatorPx, kSpeedIndicatorPx);",
      "indicator->set_valign(Gtk::Align::CENTER);",
      "row.queued = Gtk::make_managed<Gtk::Spinner>();",
      "row.queued->add_css_class(\"ur-speed-progress\");",
      "row.queued->set_visible(false);",
      "kit::SetAccessibleLabel(*row.queued, T_(\"advanced_speed_waiting\", \"Waiting\"));",
      "indicator->append(*row.queued);",
      "row.ring = Gtk::make_managed<ProgressRing>(kSpeedIndicatorPx);",
      "row.ring->set_visible(false);",
      "indicator->append(*row.ring);",
      "row.root->append(*indicator);",
      "row.remove = Gtk::make_managed<Gtk::Button>();",
      "row.root->append(*row.remove);"}));
  const std::string apply = wiring::FunctionBody(
      sheet, "void AdvancedSheet::ApplySpeedRow(SpeedRow& row, const urnet::ProviderSpeedResult& result,");
  UR_EXPECT_TRUE(InOrder(apply, {
      "row.place->set_text(name);",
      "advanced::SpeedRowViewFor(state, running, result.HasLatency, result.HasSpeed, result.Slow)",
      "const std::string dash = T_(\"adv_na\", \"—\");",
      "words.latency = Format(T_(\"dns_lookup_latency\", \"{} ms\"), advanced::LatencyMs(result.LatencyMillis));",
      "words.latencyNone = Format(T_(\"dns_lookup_latency\", \"{} ms\"), dash);",
      "advanced::SpeedMbps(result.SpeedBytesPerSecond)",
      "words.speedNone = Format(T_(\"provide_share_speed_mbps\", \"{} Mbps\"), dash);",
      "words.latencyHeading = T_(\"advanced_latency\", \"Latency\");",
      "words.speedHeading = T_(\"advanced_speed\", \"Speed\");",
      "words.slow = T_(\"advanced_speed_slow\", \"Slow\");",
      "words.noAnswer = T_(\"advanced_speed_no_answer\", \"No answer\");",
      "words.waiting = T_(\"advanced_speed_waiting\", \"Waiting\");",
      "words.testingLatency = T_(\"advanced_speed_testing_latency\", \"Testing latency…\");",
      "words.testingSpeed = T_(\"advanced_speed_testing_speed\", \"Testing speed…\");",
      "row.metrics->set_text(advanced::SpeedMetricsLine(view, words));",
      "tone(\"dim-label\", view.tone == advanced::SpeedLineTone::Secondary);",
      "tone(\"ur-label-faint\", view.tone == advanced::SpeedLineTone::Faint);",
      "tone(\"ur-danger-text\", view.tone == advanced::SpeedLineTone::Slow);",
      "row.queued->set_visible(spinner);", "row.queued->set_spinning(spinner);",
      "row.ring->SetProgress(result.LatencyProgress,",
      "advanced::SpeedRingName(words.testingLatency, result.LatencyProgress)",
      "row.ring->SetProgress(result.SpeedProgress,",
      "advanced::SpeedRingName(words.testingSpeed, result.SpeedProgress)",
      "row.ring->set_visible(latencyRing || speedRing);",
      "kit::SetAccessibleLabel(*row.root, advanced::SpeedRowName(name, view, words));"}));
  // the per-cell indicators, the Slow label beside the cells and the column
  // header over them are gone
  const std::string header = wiring::ReadCode("AdvancedSheet.hpp");
  for (const char* gone : {"SpeedSlot", "makeSlot", "SpeedRowCellsFor", "SpeedCell", "speedHeader_",
                           "speedRemoveWidth_", "row.slow", "T_(\"widget_provider\""}) {
    UR_EXPECT_TRUE_MSG(gone, !wiring::Contains(sheet, gone) && !wiring::Contains(header, gone));
  }
  const std::string presentation = wiring::ReadCode("AdvancedPresentation.hpp");
  UR_EXPECT_FALSE(wiring::Contains(presentation, "SpeedCell"));
  UR_EXPECT_FALSE(wiring::Contains(presentation, "SpeedRowCellsFor"));
  UR_EXPECT_EQ(1u, wiring::CountOf(sheet, "kit::SetAccessibleLabel(*row.queued, T_(\"advanced_speed_waiting\", \"Waiting\"));"));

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

// Stop testing (owner 2026-12-08: ""speed check" testing button needs to turn
// into a "stop testing" when testing is running. There needs to be a way to
// stop testing."): while a test runs the Test button reads Stop testing and a
// click stops the test through the speed check's controller (StopTest); idle
// it is Test as before. One button, its place and size and its secondary
// style kept; its disabled states the section's as before.
UR_TEST(AdvancedWiring_TheTestButtonStopsARunningTest) {
  const std::string sheet = wiring::ReadCode("AdvancedSheet.cpp");
  UR_EXPECT_TRUE(InOrder(sheet, {"testButton_ = Gtk::make_managed<Gtk::Button>(",
                                 "testButton_->add_css_class(\"ur-pane-secondary\");",
                                 "testButton_->signal_clicked().connect([this] {", "if (speedTestStops_) {",
                                 "host_.StopSpeedCheckTest();", "} else {", "host_.TestConnectedProviders();",
                                 "card->append(*testButton_);"}));
  const std::string refresh = wiring::FunctionBody(sheet, "void AdvancedSheet::RefreshSpeedCheck() {");
  UR_EXPECT_TRUE(InOrder(refresh, {"advanced::SpeedCheckViewFor(check.connected, check.running, check.results.size())",
                                   "speedTestStops_ = view.action == advanced::SpeedTestAction::Stop;",
                                   "testButton_->set_label(speedTestStops_",
                                   "T_(\"advanced_speed_stop\", \"Stop testing\")",
                                   "T_(\"advanced_test_providers\",",
                                   "testButton_->set_sensitive(view.actionEnabled);"}));
  // the one button, never rebuilt nor restyled: its label alone changes
  UR_EXPECT_EQ(1u, wiring::CountOf(sheet, "testButton_ = Gtk::make_managed<Gtk::Button>("));
  UR_EXPECT_FALSE(wiring::Contains(refresh, "css_class("));
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::StopSpeedCheckTest() {"),
                         {"RunCommand(ConnectCommandQueue::Kind::Device, [this] {",
                          "std::scoped_lock lock(mutex_);", "if (speedCheckVc_) speedCheckVc_->stopTest();"}));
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
