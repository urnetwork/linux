// The Connect page's pill stack (owner, 2026-12-21; the design is mmm
// design/pro-quality-speed-pill.html; sdk connect_pill_stack_view_controller.go).
// The surfaces need GTK and the SDK, so this reads their sources with the
// comments blanked (WiringSource.hpp), so prose cannot satisfy a contract. The
// rows the stack draws from the sdk's pills are pure and run in
// ConnectPillStackPresentationTest.cpp.
//
// The contracts: the page asks the sdk's stack rule for a host with no
// controller, from the plan, the profile its connect options read, the status
// it shows, the stored kill switch and the system stop, again at each change of
// any; it keeps no rule of its own. A press on the mode pill takes the sdk's
// next window type and applies it through the connect options' own mode
// segment, whose handler is the profile's one writer, then shows the sdk's
// toast for the sdk's time, announced. The stack draws the design's square
// pills on one right edge, 8 px apart, the mode pill one button named by the
// sdk's label. The build compiles it and its words are in the catalogs.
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

// The sdk's rule for a host with no controller, over what the page shows, and
// drawn as the presentation reads it; asked again at each change of an input.
UR_TEST(ConnectPillStackWiring_ThePageAsksTheSdksStackRule) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::ApplyPillStack() {"),
                         {"if (!pillStack_) return;", "urnet::ConnectPillStackState state;",
                          "state.Platform = urnet::SplitPlatformLinux;",
                          "state.Pro = balancePro_;", "state.WindowType = pillWindowType_;",
                          "state.PostQuantumEncryption = pillPostQuantum_;",
                          "state.ConnectionStatus = pillStackStatus_;",
                          "state.KillSwitch = host_.CurrentKillSwitch();",
                          "state.SystemStopped = systemStopped_;",
                          "urnet::connectPillStackFor(state)",
                          "pill.Kind, pill.Visible, pill.LabelKey, pill.TagKey,",
                          "pill.IconId, pill.TrailingIconId,",
                          "pill.AccessibilityLabelKey, pill.Tappable, pill.Tone",
                          "pillStack_->Apply(pill_stack::RowsFor(pills));"}));
  // the status shown, the system stop and the kill switch
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::ApplyConnectStatus() {"),
                         {"pillStackStatus_ = health::SdkStatusToken(signals);",
                          "ApplyPillStack();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::SetSystemStopped("),
                         {"systemStopped_ = systemStopped;", "ApplyPillStack();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::OnHostEvent(DrawerEvent event) {"),
                         {"case DrawerEvent::RouteLocal:", "ApplyPillStack();", "break;"}));
  // the plan: a change of it renders the status again, which asks the stack
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::SetBalancePlan("),
                         {"balancePro_ = pro;", "ApplyConnectStatus();"}));
  // the profile as the connect options read it, once they have read it
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::SeedConnectControls() {"),
                         {"if (!controlsSeeded_) return;",
                          "if (!profile) profile = urnet::defaultPerformanceProfile();",
                          "pillWindowType_ = profile ? profile->window_type : std::string();",
                          "pillPostQuantum_ = profile && profile->post_quantum_encryption;",
                          "updatingControls_ = false;", "ApplyPillStack();"}));
  // no rule of the page's own
  for (const char* rule : {"urnet::killSwitchNoticeVisible(", "urnet::systemStopNoticeVisible(",
                           "ConnectPillKindMode", "ConnectPillKindPostQuantum"}) {
    UR_EXPECT_TRUE_MSG(rule, !wiring::Contains(page, rule));
  }
  UR_EXPECT_EQ(1u, wiring::CountOf(page, "urnet::connectPillStackFor("));
}

// A press on the mode pill: the sdk's next window type from the mode the
// options select, applied through their own segment (its toggled handler moves
// Fixed IP and pushes the profile through the one writer), then the sdk's
// toast. Nothing writes the profile any other way.
UR_TEST(ConnectPillStackWiring_TheModeSwitchGoesThroughTheConnectOptions) {
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      page, "pillStack_ = Gtk::make_managed<ConnectPillStack>([this] { OnModePillPressed(); });"));
  const std::string press = wiring::FunctionBody(page, "void ConnectPage::OnModePillPressed() {");
  UR_EXPECT_TRUE(InOrder(press, {"if (!controlsSeeded_ || !modeAuto_ || !modeStreaming_) return;",
                                 "urnet::connectPillNextWindowType(SelectedWindowType())",
                                 "next == urnet::WindowTypeSpeed", "modeStreaming_",
                                 "next == urnet::WindowTypeAuto", "modeAuto_",
                                 "if (!segment) return;", "segment->set_active(true);",
                                 "pillToast_->Show(urnet::connectPillToastKeyFor(next));"}));
  for (const char* writer : {"SetPerformanceProfile", "SetConnectOptions", "PushPerformanceProfile",
                             "updatingControls_"}) {
    UR_EXPECT_TRUE_MSG(writer, !wiring::Contains(press, writer));
  }
  // the segment's own handler: one push per selection, through the one writer
  UR_EXPECT_TRUE(InOrder(page, {"button->signal_toggled().connect([this, button] {",
                                "if (button->get_active()) OnConnectionModeChanged();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::OnConnectionModeChanged() {"),
                         {"if (updatingControls_) return;", "PushPerformanceProfile();"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(page, "void ConnectPage::PushPerformanceProfile() {"),
                         {"const std::string windowType = SelectedWindowType();",
                          "host_.SetConnectOptions(windowType,"}));
  // the mode pill asks the page only while the sdk says it takes a press
  const std::string stack = wiring::ReadCode("ConnectPillStack.cpp");
  UR_EXPECT_TRUE(InOrder(stack, {"signal_clicked().connect([this] {",
                                 "if (tappable_ && pressed_) pressed_();"}));
  UR_EXPECT_TRUE(InOrder(stack, {"tappable_ = row.tappable;", "set_sensitive(row.tappable);"}));
}

// The toast: the sdk's words for the sdk's time, a status announced as it
// shows, over the foot of the hero, 20 px in from each side, letting a press
// through to the connect shape.
UR_TEST(ConnectPillStackWiring_TheToastShowsTheSdksWordsForTheSdksTime) {
  const std::string stack = wiring::ReadCode("ConnectPillStack.cpp");
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(stack, "ConnectPillToast::ConnectPillToast() {"),
                         {"\"accessible-role\", GTK_ACCESSIBLE_ROLE_STATUS",
                          "set_can_target(false);", "set_visible(false);",
                          "label_->add_css_class(\"ur-pill-toast\");",
                          "kit::MarkDecorative(*label_);"}));
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(stack, "void ConnectPillToast::Show("),
                         {"Words(pill_stack::KeyText(toastKey));", "if (words.empty()) return;",
                          "kit::SetAccessibleLabel(*this, words);", "set_visible(true);",
                          "gtk_accessible_announce(", "hide_.disconnect();",
                          "hide_ = Glib::signal_timeout().connect(", "set_visible(false);",
                          "static_cast<unsigned>(urnet::ConnectPillToastMillis)"}));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(stack, "ConnectPillToast::~ConnectPillToast() {"),
                                  "hide_.disconnect();"));
  const std::string page = wiring::ReadCode("ConnectPage.cpp");
  UR_EXPECT_TRUE(InOrder(page, {"heroOverlay->set_child(*hero_);",
                                "pillToast_ = Gtk::make_managed<ConnectPillToast>();",
                                "pillToast_->set_valign(Gtk::Align::END);",
                                "pillToast_->set_margin_start(16);",
                                "pillToast_->set_margin_end(16);",
                                "heroOverlay->add_overlay(*pillToast_);",
                                "paneAContent_->append(*heroOverlay);",
                                "locationRow_ = Gtk::make_managed<Gtk::Button>();"}));
}

// The design's pills: round as free shapes are, on one right edge, 8 px apart; the mode pill a
// button 44 tall named by the sdk's label, the readouts statuses named by
// theirs, the notices the notice pill; drawn again in place for the same
// shape; the sdk's ids checked against its header.
UR_TEST(ConnectPillStackWiring_TheStackDrawsTheDesignsPills) {
  const std::string stack = wiring::ReadCode("ConnectPillStack.cpp");
  const std::string raw = wiring::ReadRaw("ConnectPillStack.cpp");
  UR_EXPECT_TRUE(wiring::Contains(stack, "constexpr int kGapPx = 8;"));
  UR_EXPECT_TRUE(InOrder(stack, {"ConnectPillStack::ConnectPillStack(std::function<void()> modePressed)",
                                 ": Gtk::Box(Gtk::Orientation::VERTICAL, kGapPx)",
                                 "EnsureStackCss();", "set_halign(Gtk::Align::END);",
                                 "set_visible(false);"}));
  UR_EXPECT_TRUE(InOrder(raw, {"button.ur-pill-mode {",
                               "background-color: $card; background-image: none; border: 1px "
                               "solid $hairline;",
                               "border-radius: 12px;", "min-height: 34px;", "padding: 0 12px;",
                               ".ur-pill-mode-words { color: $text; font-size: 10.5pt; "
                               "line-height: 15pt; font-weight: bold; }",
                               ".ur-pill-tag {", "color: $textMuted; font-size: 9pt; line-height: 12pt;",
                               "border-left: 1px solid $hairline; padding-left: 8px;",
                               ".ur-pill-status {",
                               "background-color: $card; border: 1px solid $hairline; "
                               "border-radius: 8px;",
                               "min-height: 30px; padding: 0 12px; color: $textMuted;",
                               ".ur-pill-toast {",
                               "background-color: $pillToastFill; color: $pillToastText; "
                               "border-radius: 12px;",
                               "padding: 12px 16px; font-size: 10.5pt; line-height: 15pt;"}));
  // the mode pill: one element named by the sdk's label, its insides hidden
  UR_EXPECT_TRUE(InOrder(stack, {"class ModePill : public Gtk::Button {",
                                 "add_css_class(\"ur-pill-mode\");", "set_halign(Gtk::Align::END);",
                                 "Gtk::make_managed<PillIcon>(kModeIconPx);",
                                 "tag_->add_css_class(\"ur-pill-tag\");",
                                 "Gtk::make_managed<PillIcon>(kSmallIconPx);",
                                 "set_child(*content);", "kit::MarkDecorative(*content);",
                                 "kit::SetAccessibleLabel(*this, Words(row.accessible));"}));
  // the post-quantum readout: a status named by the sdk's label
  UR_EXPECT_TRUE(InOrder(stack, {"class StatusPill : public Gtk::Widget {",
                                 "\"accessible-role\", GTK_ACCESSIBLE_ROLE_STATUS",
                                 "frame_->add_css_class(\"ur-pill-status\");",
                                 "kit::MarkDecorative(*frame_);",
                                 "kit::SetAccessibleLabel(*this, Words(row.accessible));"}));
  // the icons: the mode's colours, the rest the muted CSS colour
  UR_EXPECT_TRUE(InOrder(stack, {"icon_ == pill_stack::Icon::Quality ? kUrPink.Get() : "
                                 "kUrConnectedGreen.Get();",
                                 "gtk_widget_get_color(GTK_WIDGET(gobj()), &color);"}));
  // drawn again in place for the same shape, anew otherwise
  UR_EXPECT_TRUE(InOrder(wiring::FunctionBody(stack, "void ConnectPillStack::Apply("),
                         {"if (drawn_ && pill_stack::SameRows(rows, rows_)) return;",
                          "if (!pill_stack::SameShape(drawnStyles, rows)) {",
                          "remove(*slot.widget);", "append(*widget);",
                          "Draw(slots_[i], rows[i]);", "set_visible(!rows.empty());"}));
  // the sdk's tones and icons are the presentation's
  UR_EXPECT_TRUE(InOrder(stack, {"std::string_view(urnet::ConnectPillToneControl) == "
                                 "pill_stack::kToneControl",
                                 "std::string_view(urnet::ConnectPillIconQuality) == "
                                 "pill_stack::kIconQuality"}));
  // installed past the theme host (ThemeWiringTest reads its roles)
  UR_EXPECT_TRUE(wiring::Contains(stack, "theme::AddStylesheet(kStackCss, "
                                         "GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);"));
}

// The build compiles it and runs its tests; it looks its words up, so po/
// lists it; and the seven new keys are tagged linux.
UR_TEST(ConnectPillStackWiring_TheBuildAndTheCatalogs) {
  const std::string build = wiring::ReadRaw("../meson.build");
  for (const char* file : {"'src/ConnectPillStack.cpp',",
                           "'tests/ConnectPillStackPresentationTest.cpp',",
                           "'tests/ConnectPillStackWiringTest.cpp',"}) {
    UR_EXPECT_TRUE_MSG(file, wiring::Contains(build, file));
  }
  const std::string potfiles = wiring::ReadRaw("../po/POTFILES.in");
  UR_EXPECT_TRUE(wiring::Contains(potfiles, "src/ConnectPillStack.cpp\n"));
  // the notice pill takes its words from the stack and looks nothing up
  UR_EXPECT_FALSE(wiring::Contains(potfiles, "src/KillSwitchNotice.cpp\n"));
  UR_EXPECT_FALSE(wiring::Contains(wiring::ReadCode("KillSwitchNotice.cpp"), "T_("));
  const std::string keys = wiring::ReadRaw("../po/linux-keys.txt");
  for (const char* key :
       {"\nconnect_pill_auto_accessibility\n", "\nconnect_pill_post_quantum\n",
        "\nconnect_pill_quality\n", "\nconnect_pill_speed\n",
        "\nconnect_pill_speed_accessibility\n", "\nconnect_pill_toast_auto\n",
        "\nconnect_pill_toast_speed\n", "\nwindow_type_auto\n", "\nkill_switch_notice\n"}) {
    UR_EXPECT_TRUE_MSG(key, wiring::Contains(keys, key));
  }
}
