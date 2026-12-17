// Per-app exclusion's availability, from the daemon's nftables probe to the
// Exclude apps sheet (AppSplit.hpp). On a kernel without nftables socket
// cgroupv2 matching the daemon only logged that the urnetwork-exclude slice
// stays in the tunnel, and the sheet went on making "(outside VPN)" launchers.
// TunnelHost needs glib and the SDK, and the window, Settings and the sheet
// need GTK, so these read their sources with comments blanked, so prose cannot
// satisfy them. AppSplitTest.cpp runs the state, the wire and the sheet's
// model.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;
using urnw::testing::wiring::ReadRaw;

}  // namespace

// The root cause, in the daemon: the answer of the nftables probe reaches the
// status, at the daemon's start and at every bring-up, and a slice whose rules
// the kernel refused is reported too.
UR_TEST(AppSplitWiring_TheDaemonReportsTheProbe) {
  const std::string host = ReadCode("daemon/TunnelHost.cpp");
  UR_EXPECT_TRUE(!host.empty());

  // the bring-up's probe, the one that decides whether a slice is emitted
  const std::string runStart = FunctionBody(host, "void TunnelHost::RunStart(");
  UR_EXPECT_TRUE(Before(runStart, "NetFilter::CheckCgroupSocketMatch(cgroup_, &cgroupProbeError)",
                        "NoteAppSplitProbe(nftAvailable, cgroupSocketMatchSupported_);"));

  // the same probe before any session
  const std::string probe = FunctionBody(host, "void TunnelHost::ProbeAppSplit(");
  UR_EXPECT_TRUE(Before(probe, "NetFilter::CheckCgroupSocketMatch(cgroup_, &probeError)",
                        "NoteAppSplitProbe(nftInstalled, match);"));

  // every note is published into the status, under its lock
  for (const char* note : {"void TunnelHost::NoteAppSplitProbe(",
                           "void TunnelHost::NoteAppSplitRulesRefused("}) {
    const std::string body = FunctionBody(host, note);
    UR_EXPECT_TRUE_MSG(note, Before(body, "std::scoped_lock lock(statusMutex_);",
                                    "PublishAppSplitLocked()"));
  }
  const std::string publish = FunctionBody(host, "bool TunnelHost::PublishAppSplitLocked(");
  UR_EXPECT_TRUE(Before(publish, "appsplit::StateFor(appSplitFacts_)",
                        "appsplit::ReportInto(status_, state);"));

  // the constructor publishes what the hierarchy answers
  const std::string ctor = FunctionBody(host, "TunnelHost::TunnelHost(");
  UR_EXPECT_TRUE(Before(ctor, "cgroupV2Only_ = IsCgroupV2Only(text.str());",
                        "appSplitFacts_.cgroupV2Only = cgroupV2Only_;"));
  UR_EXPECT_TRUE(Contains(ctor, "PublishAppSplitLocked();"));

  // an install that went in without the slice says so, and one with it clears it
  const std::string install = FunctionBody(host, "bool TunnelHost::InstallFilterLocked(");
  UR_EXPECT_TRUE(Before(install, "excludeRefusedId_ = excludeId;",
                        "NoteAppSplitRulesRefused(true);"));
  UR_EXPECT_TRUE(Contains(install, "} else if (excluded) {\n      NoteAppSplitRulesRefused(false);"));

  // asked before the control socket serves anyone
  const std::string daemon = ReadCode("daemon/main.cpp");
  UR_EXPECT_TRUE(Before(daemon, "tunnel.ProbeAppSplit();", "server.Start()"));
}

// The app: the health poll hands each status's answer to Settings, which draws
// its row's note and hands it to the sheet; the sheet shows the notice and
// makes no new launcher while unavailable.
UR_TEST(AppSplitWiring_TheSheetDrawsTheDaemonsAnswer) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string health = FunctionBody(window, "void MainWindow::ApplyDaemonHealth(");
  UR_EXPECT_TRUE(Before(health, "daemonStatus_ = status;",
                        "settingsPage_->SetAppSplit(appsplit::FromStatus(*status));"));

  const std::string settings = ReadCode("SettingsPage.cpp");
  const std::string set = FunctionBody(settings, "void SettingsPage::SetAppSplit(");
  UR_EXPECT_TRUE(Before(set, "appSplit_ = state;", "DrawExcludeAppsNote();"));
  UR_EXPECT_TRUE(Contains(set, "excludeAppsSheet_->SetAppSplit(state);"));
  const std::string note = FunctionBody(settings, "void SettingsPage::DrawExcludeAppsNote(");
  UR_EXPECT_TRUE(Contains(note, "appsplit::ShowsUnavailableNotice(appSplit_)"));
  UR_EXPECT_TRUE(Contains(note, "T_(\"app_split_unavailable\", \"Not available on this PC\")"));
  const std::string show = FunctionBody(settings, "void SettingsPage::ShowExcludeAppsSheet(");
  UR_EXPECT_TRUE(Before(show, "excludeAppsSheet_->SetAppSplit(appSplit_);",
                        "excludeAppsSheet_->Open();"));
  const size_t gate = settings.find("if (HostCanExcludeApps()) {");
  UR_EXPECT_TRUE(gate != std::string::npos);
  if (gate != std::string::npos) {
    const std::string row = settings.substr(gate, settings.find("\n  }\n", gate) - gate);
    UR_EXPECT_TRUE(Contains(row, "&excludeAppsNote_);"));
    UR_EXPECT_TRUE(Contains(row, "DrawExcludeAppsNote();"));
  }

  const std::string sheet = ReadCode("ExcludeAppsSheet.cpp");
  const std::string notice = FunctionBody(sheet, "void ExcludeAppsSheet::ApplyNotice(");
  UR_EXPECT_TRUE(Contains(notice, "appsplit::ShowsUnavailableNotice(appSplit_)"));
  UR_EXPECT_TRUE(Contains(notice, "launcherNote_->set_visible(!unavailable);"));
  UR_EXPECT_TRUE(Contains(notice, "unavailableTitle_->set_visible(unavailable);"));
  UR_EXPECT_TRUE(Contains(notice, "unavailableNote_->set_visible(unavailable);"));
  UR_EXPECT_TRUE(Contains(sheet, "T_(\"app_split_unavailable\", \"Not available on this PC\")"));
  UR_EXPECT_TRUE(Contains(sheet, "T_(\"app_split_unavailable_linux_note\","));
  const std::string open = FunctionBody(sheet, "void ExcludeAppsSheet::Open(");
  UR_EXPECT_TRUE(Before(open, "ApplyNotice();", "Render();"));
  const std::string follow = FunctionBody(sheet, "void ExcludeAppsSheet::SetAppSplit(");
  UR_EXPECT_TRUE(Before(follow, "ApplyNotice();", "Render();"));

  // a row's switch: offered only where a launcher can be made or removed, and a
  // change it should not take never reaches the file
  const std::string row = FunctionBody(sheet, "void ExcludeAppsSheet::RenderRow(");
  UR_EXPECT_TRUE(Contains(row, "toggle->set_sensitive(appsplit::SwitchSensitive(appSplit_.availability, "
                               "!app.copyPath.empty(),"));
  UR_EXPECT_TRUE(Before(row, "appsplit::AllowsChange(appSplit_.availability, excluded,",
                        "!SetExcluded(changed, excluded)"));
}

UR_TEST(AppSplitWiring_StringsAreInTheCatalog) {
  const std::string catalog = ReadRaw("../po/en.po");
  UR_EXPECT_TRUE(!catalog.empty());
  for (const char* entry : {
           "msgctxt \"app_split_unavailable\"\nmsgid \"Not available on this PC\"",
           "msgctxt \"app_split_unavailable_linux_note\"\nmsgid \"This Linux system doesn't "
           "support the nftables rules that excluding apps needs, so apps opened from their "
           "(outside VPN) launchers stay in the VPN. Your launchers are kept.\"",
       }) {
    if (!Contains(catalog, entry)) UR_FAIL(std::string("po/en.po lacks ") + entry);
  }
  const std::string keys = ReadRaw("../po/linux-keys.txt");
  UR_EXPECT_TRUE(Contains(keys, "\napp_split_unavailable\n"));
  UR_EXPECT_TRUE(Contains(keys, "\napp_split_unavailable_linux_note\n"));
}
