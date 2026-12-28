// The kill switch stays off by default (product decision 2026-10-02; owner,
// 2026-12-07: "It should never default to on"), and the Connect page's notice
// that it is on (owner, 2026-12-07). The surfaces need GTK and the SDK, so this
// reads their sources with the comments blanked (WiringSource.hpp), so prose
// cannot satisfy a contract. The status the notice reads is pure and runs in
// KillSwitchNoticeTest.cpp; the rule is the sdk's (urnet::killSwitchNoticeVisible,
// sdk connect_view_controller_kill_switch.go).
//
// The defaults: the app answers the kill switch off with neither a device nor
// a local state and asks the daemon for what it answers; the daemon starts
// with it off, forgets it at a sign-out, and turns it on by itself only to
// adopt the armed floor of a daemon that died armed, which the /run marker
// says and a reboot clears.
//
// The notice: a pill of the pill stack (owner, 2026-12-21;
// ConnectPillStackWiringTest.cpp), which the sdk's rule shows over the stored
// kill switch and the status the page shows, refreshed with that status and
// with every kill switch change; in the stack under the slow-internet pill in
// one column that moves with the fold; the pill's square frame; a readout with
// one accessible name; and its words in the catalogs.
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

// The app's kill switch is the device's, then the local state's, and with
// neither it is off: never the strict answer for a host that cannot read it.
UR_TEST(KillSwitchDefaults_TheAppAnswersOffWithNothingToRead) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::string requested =
      wiring::FunctionBody(host, "bool SdkHost::KillSwitchRequestedLocked() {");
  UR_EXPECT_TRUE(InOrder(requested, {"if (device_) {", "device_->getRouteLocal()",
                                     "localState_ ? localState_->getRouteLocal() : true);",
                                     "if (localState_) return !localState_->getRouteLocal();",
                                     "return false;"}));
  UR_EXPECT_EQ(1u, wiring::CountOf(requested, "return false;"));
  UR_EXPECT_FALSE(wiring::Contains(requested, "return true;"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "bool SdkHost::GetRouteLocal() {"),
                                  "return !localState_ || localState_->getRouteLocal();"));
  // what a start asks the daemon for is that answer
  UR_EXPECT_TRUE(wiring::Contains(host, "options.kill_switch = KillSwitchRequestedLocked();"));

  const std::string header = wiring::ReadCode("SdkHost.hpp");
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(header, "struct KillSwitchStatus {"),
                                  "bool requested = false;"));
  const std::string protocol = wiring::ReadCode("ControlProtocol.hpp");
  UR_EXPECT_TRUE(wiring::Contains(protocol, "bool kill_switch = false;"));
  UR_EXPECT_TRUE(wiring::Contains(protocol, "KillSwitchState kill_switch = KillSwitchState::Off;"));
}

// The daemon starts with the kill switch off, takes it from the app's start
// and set_kill_switch, and forgets it at a sign-out. It turns it on by itself
// only to adopt the armed floor of a daemon that died armed: the startup sweep
// finds that from the /run marker, which a reboot clears.
UR_TEST(KillSwitchDefaults_TheDaemonStartsOffAndForgetsItAtSignOut) {
  const std::string tunnelHeader = wiring::ReadCode("daemon/TunnelHost.hpp");
  UR_EXPECT_TRUE(wiring::Contains(tunnelHeader, "std::atomic<bool> killSwitchRequested_{false};"));

  const std::string tunnel = wiring::ReadCode("daemon/TunnelHost.cpp");
  UR_EXPECT_EQ(1u, wiring::CountOf(tunnel, "killSwitchRequested_.store(true);"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(tunnel, "void TunnelHost::AdoptArmedFloor() {"),
                         {"filter_.AdoptArmedFloor();", "killSwitchRequested_.store(true);"}));
  UR_EXPECT_TRUE(wiring::Contains(tunnel, "killSwitchRequested_.store(config.kill_switch);"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(tunnel, "bool TunnelHost::SetKillSwitch(bool enabled, std::string* error) {"),
      "killSwitchRequested_.store(enabled);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(tunnel, "bool TunnelHost::Logout("),
                                  "killSwitchRequested_.store(false);"));

  const std::string daemonMain = wiring::ReadCode("daemon/main.cpp");
  UR_EXPECT_EQ(1u, wiring::CountOf(daemonMain, "AdoptArmedFloor("));
  UR_EXPECT_TRUE(InOrder(daemonMain, {"const bool sweptArmedFloor = urnw::NetFilter::SweepStaleState(",
                                      "true);", "if (sweptArmedFloor) tunnel.AdoptArmedFloor();"}));
  const std::string filter = wiring::ReadCode("Tunnel.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(filter, "bool NetFilter::SweepStaleState(bool preserveArmed) {"),
      "const bool armed = preserveArmed && ArmedMarkerPresent();"));
}

// The sdk's rule, over the stored kill switch as Settings reads it and the
// status the page shows in the sdk's words, through the pill stack's rule for
// a host with no controller; refreshed with that status and with every change
// of the kill switch.
UR_TEST(KillSwitchNoticeWiring_TheSdksRuleOverTheStoredSwitchAndTheShownStatus) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  const std::string apply = wiring::FunctionBody(page, "void ConnectPage::ApplyPillStack() {");
  // the kill switch's words hide while a system stop holds (owner decision
  // 2026-12-18; SystemStopWiringTest.cpp): the sdk's stack rule decides it
  UR_EXPECT_TRUE(InOrder(apply, {"if (!pillStack_) return;",
                                 "state.ConnectionStatus = pillStackStatus_;",
                                 "state.KillSwitch = host_.CurrentKillSwitch();",
                                 "state.SystemStopped = systemStopped_;",
                                 "urnet::connectPillStackFor(state)",
                                 "pillStack_->Apply(pill_stack::RowsFor(pills));"}));
  // no rule of the page's own: the notice's visibility is the stack's
  UR_EXPECT_FALSE(wiring::Contains(page, "urnet::killSwitchNoticeVisible("));
  UR_EXPECT_FALSE(wiring::Contains(page, "urnet::systemStopNoticeVisible("));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::ApplyConnectStatus() {"),
                         {"const health::Reading view = health::WithTone(",
                          "pillStackStatus_ = health::SdkStatusToken(signals);",
                          "ApplyPillStack();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::OnHostEvent(DrawerEvent event) {"),
                         {"case DrawerEvent::RouteLocal:", "ApplyKillSwitchUi();",
                          "ApplyPillStack();", "break;"}));
  // the stored kill switch is read through the main loop's read, which never
  // waits on a command holding the host
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "bool SdkHost::CurrentKillSwitch() {"),
                         {"ReadOnMain<bool>(\"CurrentKillSwitch\"", "KillSwitchRequestedLocked();"}));
  // a change of the switch tells the page at once, before its legs run
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(host, "void SdkHost::SetKillSwitch(bool on, KillSwitchDone done) {"),
                         {"KeepOnMain<bool>(\"CurrentKillSwitch\", on);",
                          "EmitDrawerEvent(DrawerEvent::RouteLocal);"}));
}

// In the pill stack under the pill, in one column that moves with the fold: 6
// px apart while both show, and the stack in the pill's place while the pill
// is not up. The column shows while either does, so a header with neither
// spaces nothing.
UR_TEST(KillSwitchNoticeWiring_UnderThePillInOneColumn) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(InOrder(page, {"topRight_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);",
                                "slowPill_ = Gtk::make_managed<SlowInternetPill>();",
                                "topRight_->append(*slowPill_);",
                                "pillStack_ = Gtk::make_managed<ConnectPillStack>(",
                                "topRight_->append(*pillStack_);",
                                "topRight_->set_visible(slowPill_->get_visible() || "
                                "pillStack_->get_visible());",
                                "slowPillShown_ = slowPill_->property_visible().signal_changed()"
                                ".connect(showTopRight);",
                                "pillStackShown_ = pillStack_->property_visible().signal_changed()"
                                ".connect(showTopRight);",
                                "showTopRight();", "paneA_.header->append(*topRight_);"}));
  // the two followers are cut before the page's children die
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "ConnectPage::~ConnectPage() {"),
                         {"slowPillShown_.disconnect();", "pillStackShown_.disconnect();"}));
  UR_EXPECT_EQ(1u, wiring::CountOf(page, "->append(*pillStack_)"));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::PlaceSlowPill(int panes) {"),
                         {"g_object_ref(topRight_->gobj());", "->remove(*topRight_);",
                          "header->append(*topRight_);", "g_object_unref(topRight_->gobj());"}));
  // the pill's room and motion read through the column (SlowInternetWiringTest)
  const std::string pill = wiring::ReadCode("SlowInternetPill.cpp");
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(pill, "int SlowInternetPill::HeaderRoom() const {"),
                                  "const Gtk::Widget* inHeader = InHeader();"));
  // the notice is the stack's notice pill, at the stack's right end
  const std::string stack = wiring::ReadCode("ConnectPillStack.cpp");
  UR_EXPECT_TRUE(InOrder(stack, {"case pill_stack::Style::Notice:",
                                 "return Gtk::make_managed<KillSwitchNotice>();"}));
  UR_EXPECT_TRUE(InOrder(stack, {"case pill_stack::Style::Notice:",
                                 "static_cast<KillSwitchNotice*>(slot.widget)->SetWords("
                                 "Words(row.label), Words(row.accessible));"}));
  const std::string notice = wiring::ReadCode("KillSwitchNotice.cpp");
  UR_EXPECT_TRUE(wiring::Contains(notice, "set_halign(Gtk::Align::END);"));
}

// The pill's frame, a notice's corners, with the pill label's words; a readout with one
// accessible name and nothing to press; and its words in the catalogs.
UR_TEST(KillSwitchNoticeWiring_ThePillsSquareFrameAndAReadout) {
  const std::string notice = wiring::ReadCode("KillSwitchNotice.cpp");
  const std::string pill = wiring::ReadCode("SlowInternetPill.cpp");
  // the notice pill's roles (the light-theme review): black and amber in dark
  // as before, the raised fill and the light amber in light
  const std::string frame =
      "background-color: $pillFill; border: 1px solid alpha($amber, .35); border-radius: 12px;";
  const std::string words = "{ color: $amber; font-size: 10.5pt; line-height: 15pt; font-weight: bold; }";
  UR_EXPECT_TRUE(wiring::Contains(pill, frame));
  UR_EXPECT_TRUE(wiring::Contains(pill, ".ur-slow-pill-label " + words));
  UR_EXPECT_TRUE(InOrder(notice, {".ur-kill-switch-notice {", frame,
                                  "min-height: 22px; padding: 4px 8px;",
                                  ".ur-kill-switch-notice-label " + words}));
  UR_EXPECT_EQ(1u, wiring::CountOf(notice, "border-radius"));
  UR_EXPECT_TRUE(InOrder(notice, {"\"accessible-role\", GTK_ACCESSIBLE_ROLE_STATUS",
                                  "frame_->add_css_class(\"ur-kill-switch-notice\");",
                                  "kit::MarkDecorative(*frame_);",
                                  "label_->add_css_class(\"ur-kill-switch-notice-label\");"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(notice, "void KillSwitchNotice::SetWords("),
                         {"label_->set_text(words);",
                          "kit::SetAccessibleLabel(*this, accessibleLabel);"}));
  // a readout, not a button: nothing opens from it
  const std::string header = wiring::ReadCode("KillSwitchNotice.hpp");
  for (const char* control : {"Button", "MenuButton", "Popover", "GestureClick", "signal_clicked",
                              "add_controller", "set_focusable(true)"}) {
    UR_EXPECT_FALSE(wiring::Contains(notice, control));
    UR_EXPECT_FALSE(wiring::Contains(header, control));
  }

  // the build compiles it, and its words are looked up by the stack, which
  // names their key and English (ConnectPillStackPresentation.hpp), and are in
  // the catalogs
  const std::string build = wiring::ReadRaw("../meson.build");
  UR_EXPECT_TRUE(wiring::Contains(build, "'src/KillSwitchNotice.cpp',"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadRaw("ConnectPillStackPresentation.hpp"),
                                  "{\"kill_switch_notice\", \"Kill switch is on\"},"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadRaw("../po/POTFILES.in"), "src/ConnectPillStack.cpp\n"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadRaw("../po/linux-keys.txt"), "kill_switch_notice\n"));
  UR_EXPECT_TRUE(InOrder(wiring::ReadRaw("../po/urnetwork.pot"),
                         {"msgctxt \"kill_switch_notice\"", "msgid \"Kill switch is on\""}));
}
