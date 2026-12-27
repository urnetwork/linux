// The device clock message's call sites, read as source the way
// ConnectionRegionWiringTest reads the can't-reach prompt's (DeviceClock.hpp;
// owner 2026-12-18, "Server-clock offset + tell the user"):
//
//   * the window asks the sdk's rule (urnet::deviceClockWrongOnStall) with the
//     reading before this one, ahead of replacing it, and a turn shows the
//     clock message, never the can't-reach prompt or the region picker;
//   * the reading carries the window status's device clock fields whenever a
//     session is up, and the device's window status listener says when to
//     read again;
//   * the Connect page shows it, a tap opens the desktop's date and time
//     settings through ext_launch::RunCommand, and the prominent form's close
//     steps it down;
//   * the tray's tooltip says it, and the daemon's status and journal carry it;
//   * every word is the catalog's, in every locale, and the duration is ICU's
//     full words in the catalog's own language.
//
// SPDX-License-Identifier: MPL-2.0
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

#include "TestHarness.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

std::string ReadFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::string Source(const std::string& relative) {
  return ReadFile(std::string(UR_SRC_DIR) + "/" + relative);
}

// The body of `signature` (up to the next top-level definition), "" if absent.
std::string Body(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool Has(const std::string& haystack, const std::string& needle) {
  return haystack.find(needle) != std::string::npos;
}

}  // namespace

// The sdk's rule, asked with the reading before this one ahead of replacing
// it, as the can't-reach rule is; the turn reaches the clock message and
// nothing else.
UR_TEST(DeviceClockWiring_TheWindowAsksTheSdksRuleOncePerTurn) {
  const std::string window = Source("MainWindow.cpp");
  const std::string apply = Body(window, "void MainWindow::ApplyConnectReading(");
  const size_t ask =
      apply.find("urnet::deviceClockWrongOnStall(reading_.stallReason, reading.stallReason)");
  const size_t replace = apply.find("reading_ = reading;");
  const size_t show = apply.find("ApplyDeviceClock(clockTurnedWrong);");
  UR_EXPECT_TRUE(ask != std::string::npos && replace != std::string::npos && ask < replace);
  UR_EXPECT_TRUE(show != std::string::npos && replace < show);
  // the can't-reach prompt keeps its own rule, which stays false for the clock
  UR_EXPECT_TRUE(Has(apply, "if (platformTurnedUnreachable && signedIn_) OnPlatformUnreachable();"));
  UR_EXPECT_FALSE(Has(apply, "clockTurnedWrong) OnPlatformUnreachable"));
  // the clock message never raises the prompt or opens the region picker
  const std::string clock = Body(window, "void MainWindow::ApplyDeviceClock(") +
                            Body(window, "void MainWindow::PushDeviceClock(") +
                            Body(window, "void MainWindow::OpenDateTimeSettings(");
  UR_EXPECT_TRUE(!clock.empty());
  UR_EXPECT_FALSE(Has(clock, "ShowCantReachPrompt"));
  UR_EXPECT_FALSE(Has(clock, "OpenConnectionRegion"));
  UR_EXPECT_FALSE(Has(clock, "SetIngressCountryCode"));
  // what the tracker observes is this reading's
  const std::string observe = Body(window, "void MainWindow::ApplyDeviceClock(");
  UR_EXPECT_TRUE(Has(observe, "observation.turnedWrongOnStall = turnedWrongOnStall && signedIn_;"));
  UR_EXPECT_TRUE(Has(observe, "observation.deviceClockWrong = reading_.deviceClockWrong;"));
  UR_EXPECT_TRUE(Has(observe, "observation.skewMillis = reading_.deviceClockSkewMillis;"));
  UR_EXPECT_TRUE(Has(observe, "observation.stallReason = reading_.stallReason;"));
  UR_EXPECT_TRUE(Has(observe, "deviceClock_.Observe(observation)"));
  // signed out, it goes with the session
  UR_EXPECT_TRUE(Has(Body(window, "void MainWindow::ApplyAuthState("),
                     "if (!loggedIn) ApplyDeviceClock(false);"));
}

// The reading carries the device clock whenever a session is up, the
// presentation open or not, from the listener's last word (no device rpc);
// with the presentation open and the attempt building, from the window status
// it reads for the stall reason, so the stall and its skew are one answer's.
UR_TEST(DeviceClockWiring_TheReadingCarriesTheDeviceClock) {
  const std::string host = Source("SdkHost.cpp");
  const std::string facts = Body(host, "ConnectReading SdkHost::ReadConnectFacts(");
  const size_t down = facts.find("if (!sessionUp) {");
  const size_t cached = facts.find("r.deviceClockWrong = deviceClockWrongSeen_;");
  const size_t gate = facts.find("if (connectVc_ && r.sdk != health::SdkStatus::Connected) {");
  UR_EXPECT_TRUE(down != std::string::npos && cached != std::string::npos && down < cached);
  UR_EXPECT_TRUE(gate != std::string::npos && cached < gate);
  UR_EXPECT_TRUE(Has(facts, "r.deviceClockSkewMillis = deviceClockSkewSeen_;"));
  const std::string gated = facts.substr(gate);
  UR_EXPECT_TRUE(Has(gated, "device_->getWindowStatus()"));
  UR_EXPECT_TRUE(Has(gated, "r.stallReason = windowStatus->StallReason;"));
  UR_EXPECT_TRUE(Has(gated, "r.deviceClockWrong = windowStatus->DeviceClockWrong;"));
  UR_EXPECT_TRUE(Has(gated, "windowStatus->DeviceClockWrong ? windowStatus->DeviceClockSkewMillis : 0;"));
  // one device rpc at most, as before: the getter only behind the gate
  UR_EXPECT_FALSE(Has(facts.substr(0, gate), "getWindowStatus"));

  const std::string header = Source("SdkHost.hpp");
  UR_EXPECT_TRUE(Has(header, "deviceClockWrong == o.deviceClockWrong &&"));
  UR_EXPECT_TRUE(Has(header, "deviceClockSkewMillis == o.deviceClockSkewMillis;"));
}

// The device's window status listener, a device-lifetime feed bound with the
// others, publishes a reading when the clock or the stall reason changed.
UR_TEST(DeviceClockWiring_TheWindowStatusListenerSaysWhenToRead) {
  const std::string host = Source("SdkHost.cpp");
  const std::string bind = Body(host, "void SdkHost::BindDeviceClockLocked(");
  UR_EXPECT_TRUE(Has(bind, "subs_.push_back(device_->addWindowStatusChangeListener("));
  UR_EXPECT_TRUE(Has(bind, "if (generation != deviceClockGeneration_) return;"));
  UR_EXPECT_TRUE(Has(bind, "PublishConnectReading();"));
  UR_EXPECT_TRUE(Has(bind, "status->DeviceClockWrong"));
  UR_EXPECT_TRUE(Has(bind, "status->StallReason"));
  // seeded once after registering, and a push that lands meanwhile wins
  const size_t add = bind.find("addWindowStatusChangeListener(");
  const size_t seed = bind.find("[&] { return device_->getWindowStatus(); }");
  UR_EXPECT_TRUE(add != std::string::npos && seed != std::string::npos && add < seed);
  UR_EXPECT_TRUE(Has(bind, "++deviceClockRevision_;"));
  UR_EXPECT_TRUE(Has(bind, "revision == deviceClockRevision_"));
  // bound with the other device-lifetime feeds, before the reading is published
  const size_t bound = host.find("    BindDeviceClockLocked();");
  const size_t hotspot = host.find("    BindHotspotProxyDeviceEventsLocked();");
  UR_EXPECT_TRUE(bound != std::string::npos && hotspot != std::string::npos && hotspot < bound);
}

// The Connect page shows it under the status; a tap opens the desktop's date
// and time settings outside the GUI's scope, and the close steps it down.
UR_TEST(DeviceClockWiring_ThePageShowsItAndATapOpensTheSettings) {
  const std::string page = Source("ConnectPage.cpp");
  UR_EXPECT_TRUE(Has(page, "statusColumn->append(*deviceClockAlert_);"));
  UR_EXPECT_TRUE(Has(page, "if (on_device_clock_open) on_device_clock_open();"));
  UR_EXPECT_TRUE(Has(page, "if (on_device_clock_close) on_device_clock_close();"));
  const std::string apply = Body(page, "void ConnectPage::ApplyDeviceClockNotice(");
  UR_EXPECT_TRUE(Has(apply, "deviceClockClose_->set_visible(prominent);"));
  UR_EXPECT_TRUE(Has(apply, "deviceClockTap_->set_can_target(view.opensSettings);"));

  const std::string window = Source("MainWindow.cpp");
  UR_EXPECT_TRUE(Has(window, "connectPage_->on_device_clock_open = [this] { OpenDateTimeSettings(); };"));
  UR_EXPECT_TRUE(Has(window, "if (deviceClock_.Close()) PushDeviceClock();"));
  const std::string open = Body(window, "void MainWindow::OpenDateTimeSettings(");
  UR_EXPECT_TRUE(Has(open, "ext_launch::RunCommand(command)"));
  UR_EXPECT_FALSE(Has(open, "g_spawn"));
  UR_EXPECT_FALSE(Has(open, "g_app_info"));
  const std::string command = Body(window, "const std::vector<std::string>& MainWindow::DateTimeSettingsCommand(");
  UR_EXPECT_TRUE(Has(command, "device_clock::SettingsCommand("));
  UR_EXPECT_TRUE(Has(command, "g_getenv(\"XDG_CURRENT_DESKTOP\")"));
  UR_EXPECT_TRUE(Has(command, "Glib::find_program_in_path(program)"));
}

// The words: the sentence by the sign with the duration in full words in the
// catalog's language, the dual-boot line with it, on the page and in the tray.
UR_TEST(DeviceClockWiring_TheWordsAndTheTray) {
  const std::string window = Source("MainWindow.cpp");
  UR_EXPECT_TRUE(Has(window, "device_clock::LanguageOfCatalogHeader(g_dgettext(GETTEXT_PACKAGE, \"\"))"));
  UR_EXPECT_TRUE(Has(window, "duration_words::Format(duration, UiLanguage())"));
  // at most its two largest units, on the calendar from this computer's clock
  // now (owner 2026-12-19, "Two largest units")
  UR_EXPECT_TRUE(Has(Body(window, "std::string ClockSkewWords(int64_t skewMillis) {"),
                     "device_clock::MessageDuration(skewMillis, g_get_real_time() / 1000)"));
  UR_EXPECT_TRUE(!Has(window, "device_clock::DurationFor("));
  UR_EXPECT_TRUE(Has(window, "Format(T_(sentence.key, sentence.english), ClockSkewWords(skewMillis))"));
  const std::string push = Body(window, "void MainWindow::PushDeviceClock(");
  UR_EXPECT_TRUE(Has(push, "T_(device_clock::kDualBoot.key, device_clock::kDualBoot.english)"));
  UR_EXPECT_TRUE(Has(push, "connectPage_->ApplyDeviceClockNotice(view);"));
  UR_EXPECT_TRUE(Has(push, "on_tray_clock(trayText);"));

  UR_EXPECT_TRUE(Has(Source("main.cpp"), "if (tray) tray->SetDeviceClock(text);"));
  UR_EXPECT_TRUE(Has(Source("Tray.cpp"), "tray_policy::WithClockLine("));
  UR_EXPECT_TRUE(Has(Source("Tray.cpp"), "self->clockForToolTip()"));

  // the GUI is built with ICU when it is built at all (-Dgui=enabled)
  const std::string meson = ReadFile(std::string(UR_SRC_DIR) + "/../meson.build");
  UR_EXPECT_TRUE(Has(meson, "icu = dependency('icu-i18n', required : get_option('gui'))"));
  UR_EXPECT_TRUE(Has(meson, "'src/DurationWords.cpp',"));
}

// The daemon's status and journal carry the device clock as the session's
// device measures it, cleared with the session.
UR_TEST(DeviceClockWiring_TheDaemonStatusCarriesIt) {
  const std::string sampler = Source("daemon/ExitSampler.cpp");
  UR_EXPECT_TRUE(Has(sampler, "channel->deviceClockWrong = window->DeviceClockWrong;"));
  UR_EXPECT_TRUE(Has(sampler, "reading.deviceClockSkewMillis = channel_->deviceClockSkewMillis;"));
  const std::string host = Source("daemon/TunnelHost.cpp");
  UR_EXPECT_TRUE(Has(host, "status_.device_clock_wrong = sample.deviceClockWrong;"));
  UR_EXPECT_TRUE(Has(host, "status_.device_clock_skew_millis = sample.deviceClockSkewMillis;"));
  UR_EXPECT_TRUE(Has(host, "[tunnel] device clock: this computer's clock is"));
  // cleared at the head of a bring-up and at a teardown, as the hold is
  size_t cleared = 0;
  for (size_t at = host.find("status_.device_clock_wrong = false;"); at != std::string::npos;
       at = host.find("status_.device_clock_wrong = false;", at + 1)) {
    ++cleared;
  }
  UR_EXPECT_EQ(2, static_cast<int>(cleared));
}

// Every text is the catalog's: the English the code looks up is the msgid of
// the store's key, in the template and in English, and every locale's catalog
// translates it.
UR_TEST(DeviceClockWiring_EveryTextIsTheCatalogs) {
  const std::filesystem::path po = std::filesystem::path(UR_SRC_DIR) / ".." / "po";
  const std::string english = ReadFile((po / "en.po").string());
  const std::string pot = ReadFile((po / "urnetwork.pot").string());
  const std::string keys = ReadFile((po / "linux-keys.txt").string());
  UR_EXPECT_TRUE(!english.empty() && !pot.empty() && !keys.empty());
  const std::pair<const char*, const char*> texts[] = {
      {"device_clock_ahead",
       "This device's clock is {} ahead. Turn on setting the date and time automatically, then "
       "connect again."},
      {"device_clock_behind",
       "This device's clock is {} behind. Turn on setting the date and time automatically, then "
       "connect again."},
      {"device_clock_fix_dual_boot",
       "If this computer also runs another operating system, or this is a virtual machine, they "
       "may disagree about the time zone of the hardware clock: set both to keep it in UTC."},
  };
  const std::string header = Source("DeviceClock.hpp");
  for (const auto& [key, text] : texts) {
    const std::string entry = std::string("msgctxt \"") + key + "\"\nmsgid \"" + text + "\"\n";
    UR_EXPECT_TRUE_MSG(entry, Has(english, entry));
    UR_EXPECT_TRUE_MSG(entry, Has(pot, entry));
    UR_EXPECT_TRUE_MSG(key, Has(keys, std::string("\n") + key + "\n"));
    UR_EXPECT_TRUE_MSG(key, Has(header, std::string("\"") + key + "\""));
    int catalogs = 0;
    for (const auto& file : std::filesystem::directory_iterator(po)) {
      if (file.path().extension() != ".po") continue;
      ++catalogs;
      const std::string catalog = ReadFile(file.path().string());
      const size_t at = catalog.find(entry);
      UR_EXPECT_TRUE_MSG(file.path().filename().string() + " " + key, at != std::string::npos);
      if (at == std::string::npos) continue;
      const size_t msgstr = catalog.find("msgstr \"", at);
      const bool translated = msgstr != std::string::npos &&
                              catalog.compare(msgstr, 9, "msgstr \"\"") != 0;
      UR_EXPECT_TRUE_MSG(file.path().filename().string() + " translates " + key, translated);
      // the duration's one placeholder survives every translation
      if (std::string(key) != "device_clock_fix_dual_boot" && msgstr != std::string::npos) {
        const size_t end = catalog.find('\n', msgstr);
        UR_EXPECT_TRUE_MSG(file.path().filename().string() + " keeps {} in " + key,
                           catalog.substr(msgstr, end - msgstr).find("{}") != std::string::npos);
      }
    }
    UR_EXPECT_TRUE(catalogs >= 30);
  }
}

// The line over the tabs says it wherever the Connect page, which has its own, is not in
// sight; the sidecar's measure stands in where the tunnel has none.
UR_TEST(DeviceClockWiring_TheLineOverTheTabsIsSaidOnce) {
  const std::string window = Source("MainWindow.cpp");
  const std::string line = Body(window, "void MainWindow::ShowClockLine(");
  UR_EXPECT_TRUE(Has(line, "notice.Shows() && shell_->CurrentTag() == \"connect\""));
  UR_EXPECT_TRUE(Has(line, "sidecarClockAhead_"));
  UR_EXPECT_TRUE(Has(Body(window, "void MainWindow::PushDeviceClock("), "ShowClockLine();"));
}
