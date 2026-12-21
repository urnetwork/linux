// The Connect page's pill stack as rows to draw (ConnectPillStackPresentation.hpp;
// owner, 2026-12-21). The sdk decides the pills (connect_pill_stack_view_controller.go
// connectPillStack: mode, system stop, kill switch, post-quantum, the hidden
// ones too); these pin what the page draws for the sdk's answers: the visible
// pills in the sdk's order, each with the words of its keys, its tag, icons,
// accessibility label and style; a key this build does not know never shown
// raw; the words of every key the sdk names for linux and of the toasts; the
// design's icons; and when the drawn pills are kept in place.
//
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ConnectPillStackPresentation.hpp"
#include "GlyphPath.hpp"
#include "TestHarness.hpp"

namespace {

namespace ps = urnw::pill_stack;

// The sdk's pills as connectPillStack makes them (ConnectPillStackFor with
// SplitPlatformLinux).
ps::Pill Mode(bool visible, bool speed) {
  ps::Pill pill;
  pill.kind = "mode";
  pill.tone = "control";
  if (!visible) return pill;
  pill.visible = true;
  pill.tappable = true;
  pill.labelKey = speed ? "connect_pill_speed" : "connect_pill_quality";
  pill.tagKey = speed ? "" : "window_type_auto";
  pill.iconId = speed ? "speed" : "quality";
  pill.trailingIconId = "swap";
  pill.accessibilityLabelKey =
      speed ? "connect_pill_speed_accessibility" : "connect_pill_auto_accessibility";
  return pill;
}

ps::Pill SystemStop(bool visible) {
  ps::Pill pill;
  pill.kind = "system_stop";
  pill.visible = visible;
  pill.labelKey = "system_stop_notice_outside_app";
  pill.accessibilityLabelKey = "system_stop_notice_outside_app_accessibility";
  pill.tone = "notice";
  return pill;
}

ps::Pill KillSwitch(bool visible) {
  ps::Pill pill;
  pill.kind = "kill_switch";
  pill.visible = visible;
  pill.labelKey = "kill_switch_notice";
  pill.accessibilityLabelKey = "kill_switch_notice";
  pill.tone = "notice";
  return pill;
}

ps::Pill PostQuantum(bool visible) {
  ps::Pill pill;
  pill.kind = "post_quantum";
  pill.visible = visible;
  pill.labelKey = "connect_pill_post_quantum";
  pill.iconId = "post_quantum";
  pill.accessibilityLabelKey = "connect_pill_post_quantum";
  pill.tone = "status";
  return pill;
}

std::string S(std::string_view value) { return std::string(value); }

std::vector<ps::Style> StylesOf(const std::vector<ps::Row>& rows) {
  std::vector<ps::Style> styles;
  for (const ps::Row& row : rows) styles.push_back(row.style);
  return styles;
}

}  // namespace

// Pro in Auto, connected with post-quantum on: the mode pill reads Quality
// with the Auto tag, the gem and the arrows, named by its own label, and the
// post-quantum readout under it with the lock.
UR_TEST(ConnectPillStack_AutoReadsQualityWithTheAutoTag) {
  const std::vector<ps::Row> rows = ps::RowsFor(
      {Mode(true, false), SystemStop(false), KillSwitch(false), PostQuantum(true)});
  UR_EXPECT_EQ(2u, rows.size());
  if (rows.size() != 2) return;
  const ps::Row& mode = rows[0];
  UR_EXPECT_TRUE(mode.kind == "mode");
  UR_EXPECT_TRUE(mode.style == ps::Style::Control);
  UR_EXPECT_TRUE(S(mode.label.english) == "Quality");
  UR_EXPECT_TRUE(S(mode.tag.key) == "window_type_auto");
  UR_EXPECT_TRUE(S(mode.tag.english) == "Auto");
  UR_EXPECT_TRUE(mode.icon == ps::Icon::Quality);
  UR_EXPECT_TRUE(mode.trailingIcon == ps::Icon::Swap);
  UR_EXPECT_TRUE(S(mode.accessible.english) ==
                 "Connection mode Auto, using Quality providers. Switch to Speed.");
  UR_EXPECT_TRUE(mode.tappable);
  const ps::Row& postQuantum = rows[1];
  UR_EXPECT_TRUE(postQuantum.style == ps::Style::Status);
  UR_EXPECT_TRUE(S(postQuantum.label.english) == "Post-quantum");
  UR_EXPECT_TRUE(postQuantum.tag.key.empty());
  UR_EXPECT_TRUE(postQuantum.icon == ps::Icon::PostQuantum);
  UR_EXPECT_TRUE(postQuantum.trailingIcon == ps::Icon::None);
  UR_EXPECT_TRUE(S(postQuantum.accessible.key) == "connect_pill_post_quantum");
  UR_EXPECT_FALSE(postQuantum.tappable);
}

// Speed reads Speed with the bolt and no tag.
UR_TEST(ConnectPillStack_SpeedReadsSpeedWithNoTag) {
  const std::vector<ps::Row> rows = ps::RowsFor({Mode(true, true)});
  UR_EXPECT_EQ(1u, rows.size());
  if (rows.empty()) return;
  UR_EXPECT_TRUE(S(rows[0].label.english) == "Speed");
  UR_EXPECT_TRUE(rows[0].tag.key.empty());
  UR_EXPECT_TRUE(rows[0].icon == ps::Icon::Speed);
  UR_EXPECT_TRUE(rows[0].trailingIcon == ps::Icon::Swap);
  UR_EXPECT_TRUE(S(rows[0].accessible.english) ==
                 "Connection mode Speed. Switch back to Auto, which uses Quality.");
}

// The hidden pills are left out and the rest keep the sdk's order: the mode
// pill first, then a notice.
UR_TEST(ConnectPillStack_HiddenPillsAreLeftOutInTheSdksOrder) {
  UR_EXPECT_TRUE(ps::RowsFor({Mode(false, false), SystemStop(false), KillSwitch(false),
                              PostQuantum(false)})
                     .empty());
  UR_EXPECT_TRUE(ps::RowsFor({}).empty());

  const std::vector<ps::Row> killSwitch =
      ps::RowsFor({Mode(false, false), SystemStop(false), KillSwitch(true), PostQuantum(false)});
  UR_EXPECT_EQ(1u, killSwitch.size());
  if (killSwitch.size() == 1) {
    UR_EXPECT_TRUE(killSwitch[0].style == ps::Style::Notice);
    UR_EXPECT_TRUE(S(killSwitch[0].label.english) == "Kill switch is on");
    UR_EXPECT_TRUE(S(killSwitch[0].accessible.english) == "Kill switch is on");
    UR_EXPECT_FALSE(killSwitch[0].tappable);
  }

  const std::vector<ps::Row> stopped =
      ps::RowsFor({Mode(true, true), SystemStop(true), KillSwitch(false), PostQuantum(false)});
  UR_EXPECT_EQ(2u, stopped.size());
  if (stopped.size() == 2) {
    UR_EXPECT_TRUE(stopped[0].kind == "mode");
    UR_EXPECT_TRUE(stopped[1].kind == "system_stop");
    UR_EXPECT_TRUE(stopped[1].style == ps::Style::Notice);
    UR_EXPECT_TRUE(S(stopped[1].label.english) == "VPN turned off outside the app");
    UR_EXPECT_TRUE(S(stopped[1].accessible.english) ==
                   "VPN turned off outside the app. Connect to turn it back on.");
  }
}

// A key this build does not know never shows as a raw key: a pill with words
// it does not know is left out (android's system stop words are not this
// app's), a tag it does not know is dropped, and an accessibility label it does
// not know reads as the words.
UR_TEST(ConnectPillStack_AKeyThisBuildDoesNotKnowNeverShowsRaw) {
  ps::Pill newer = Mode(true, false);
  newer.labelKey = "connect_pill_from_a_newer_sdk";
  UR_EXPECT_TRUE(ps::RowsFor({newer}).empty());

  ps::Pill android = SystemStop(true);
  android.labelKey = "system_stop_notice";
  android.accessibilityLabelKey = "system_stop_notice";
  UR_EXPECT_TRUE(ps::RowsFor({android}).empty());

  ps::Pill unknowns = Mode(true, false);
  unknowns.tagKey = "a_newer_tag";
  unknowns.accessibilityLabelKey = "a_newer_accessibility_label";
  unknowns.iconId = "a_newer_icon";
  const std::vector<ps::Row> rows = ps::RowsFor({unknowns});
  UR_EXPECT_EQ(1u, rows.size());
  if (rows.empty()) return;
  UR_EXPECT_TRUE(rows[0].tag.key.empty());
  UR_EXPECT_TRUE(S(rows[0].accessible.key) == "connect_pill_quality");
  UR_EXPECT_TRUE(rows[0].icon == ps::Icon::None);
}

// The sdk's tones and icon ids, and what one not known draws as.
UR_TEST(ConnectPillStack_TonesAndIcons) {
  UR_EXPECT_TRUE(ps::StyleFor("control") == ps::Style::Control);
  UR_EXPECT_TRUE(ps::StyleFor("status") == ps::Style::Status);
  UR_EXPECT_TRUE(ps::StyleFor("notice") == ps::Style::Notice);
  UR_EXPECT_TRUE(ps::StyleFor("a_newer_tone") == ps::Style::Status);
  UR_EXPECT_TRUE(ps::StyleFor("") == ps::Style::Status);
  UR_EXPECT_TRUE(ps::IconFor("quality") == ps::Icon::Quality);
  UR_EXPECT_TRUE(ps::IconFor("speed") == ps::Icon::Speed);
  UR_EXPECT_TRUE(ps::IconFor("swap") == ps::Icon::Swap);
  UR_EXPECT_TRUE(ps::IconFor("post_quantum") == ps::Icon::PostQuantum);
  UR_EXPECT_TRUE(ps::IconFor("") == ps::Icon::None);
  UR_EXPECT_TRUE(ps::IconFor("a_newer_icon") == ps::Icon::None);
}

// Every key the sdk names for linux has its words, the store's English, and
// so do the mode switch's toasts (connectPillToastKeyFor).
UR_TEST(ConnectPillStack_EveryKeyTheSdkNamesHasItsWords) {
  const std::vector<std::pair<std::string, std::string>> keys = {
      {"connect_pill_quality", "Quality"},
      {"connect_pill_speed", "Speed"},
      {"window_type_auto", "Auto"},
      {"connect_pill_auto_accessibility",
       "Connection mode Auto, using Quality providers. Switch to Speed."},
      {"connect_pill_speed_accessibility",
       "Connection mode Speed. Switch back to Auto, which uses Quality."},
      {"connect_pill_post_quantum", "Post-quantum"},
      {"kill_switch_notice", "Kill switch is on"},
      {"system_stop_notice_outside_app", "VPN turned off outside the app"},
      {"system_stop_notice_outside_app_accessibility",
       "VPN turned off outside the app. Connect to turn it back on."},
      {"connect_pill_toast_speed",
       "Speed: connects to more providers for the fastest setup. Tap again for Auto."},
      {"connect_pill_toast_auto", "Auto: as a Pro member, Auto uses Quality providers."},
  };
  for (const auto& [key, english] : keys) {
    const ps::Text text = ps::KeyText(key);
    UR_EXPECT_TRUE_MSG(key, S(text.key) == key && S(text.english) == english);
  }
  UR_EXPECT_TRUE(ps::KeyText("").key.empty());
  UR_EXPECT_TRUE(ps::KeyText("system_stop_notice").key.empty());
}

// The design's icons read whole and draw inside their 24 x 24 box; no icon
// has no path.
UR_TEST(ConnectPillStack_TheIconsReadAndFitTheirBox) {
  for (const ps::Icon icon :
       {ps::Icon::Quality, ps::Icon::Speed, ps::Icon::Swap, ps::Icon::PostQuantum}) {
    const std::string name = std::to_string(static_cast<int>(icon));
    const auto segments = urnw::glyph::ParsePath(ps::IconPath(icon));
    UR_EXPECT_TRUE_MSG("icon " + name + " reads", segments.has_value() && !segments->empty());
    if (!segments || segments->empty()) continue;
    const urnw::glyph::Bounds box = urnw::glyph::BoundsOf(*segments);
    UR_EXPECT_TRUE_MSG("icon " + name + " fits its box",
                       box.minX >= 0 && box.minY >= 0 && box.maxX <= 24 && box.maxY <= 24);
  }
  UR_EXPECT_TRUE(ps::IconPath(ps::Icon::None).empty());
  UR_EXPECT_EQ(5u, ps::kIconCount);
}

// A stack draws again only for a change, and a switch of the mode keeps the
// pills in place (the mode button keeps the keyboard focus); a pill that comes
// or goes builds them anew.
UR_TEST(ConnectPillStack_ASwitchKeepsThePillsInPlace) {
  const std::vector<ps::Row> autoRows = ps::RowsFor({Mode(true, false), PostQuantum(true)});
  const std::vector<ps::Row> speedRows = ps::RowsFor({Mode(true, true), PostQuantum(true)});
  UR_EXPECT_TRUE(ps::SameRows(autoRows, ps::RowsFor({Mode(true, false), PostQuantum(true)})));
  UR_EXPECT_FALSE(ps::SameRows(autoRows, speedRows));
  UR_EXPECT_TRUE(ps::SameShape(StylesOf(autoRows), speedRows));
  UR_EXPECT_FALSE(ps::SameShape(StylesOf(autoRows), ps::RowsFor({Mode(true, true)})));
  UR_EXPECT_FALSE(ps::SameShape(StylesOf(autoRows),
                                ps::RowsFor({Mode(true, false), KillSwitch(true)})));
  UR_EXPECT_TRUE(ps::SameShape({}, {}));
}
