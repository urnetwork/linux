// The Connect page's pill stack as rows to draw (owner, 2026-12-21; the design
// is mmm design/pro-quality-speed-pill.html). Which pills show, in which order,
// with which keys, tag, icons and accessibility label, and the mode switch's
// next window type and toast, are the sdk's (urnet::connectPillStackFor,
// connectPillNextWindowType, connectPillToastKeyFor; sdk
// connect_pill_stack_view_controller.go); nothing here decides one. This only
// names the key ids those answers carry with their English, so each is looked
// up by its store key and its msgid (I18n.hpp), and reads the sdk's tone and
// icon ids as what ConnectPillStack.cpp draws.
//
// A key this build does not know (a newer sdk's) never shows as a raw key: a
// pill whose words are not known is left out, a tag not known is dropped, and
// an accessibility label not known reads as the words. A tone not known draws
// as a readout, and an icon not known draws nothing.
//
// Header-only and free of GTK and the SDK, so the unit tests reach it
// (tests/ConnectPillStackPresentationTest.cpp); ConnectPillStack.cpp checks
// that the ids named here are the sdk header's.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace urnw::pill_stack {

// A store key and its English (the gettext msgid), as DnsPresetsPresentation.hpp's.
// An empty key is a key this build does not know: nothing is shown for it.
struct Text {
  std::string_view key;
  std::string_view english;
};

// The sdk's ConnectPillTone* values: how a pill is drawn.
inline constexpr const char* kToneControl = "control";
inline constexpr const char* kToneStatus = "status";
inline constexpr const char* kToneNotice = "notice";

// The sdk's ConnectPillIcon* values, "" for none.
inline constexpr const char* kIconQuality = "quality";
inline constexpr const char* kIconSpeed = "speed";
inline constexpr const char* kIconSwap = "swap";
inline constexpr const char* kIconPostQuantum = "post_quantum";

// The English of a key id the sdk's pills and toast carry: the mode pill's
// words, its tag and what a screen reader says for it, the post-quantum
// readout, the two notices, and the mode switch's toasts. Android's system
// stop words (system_stop_notice) are not this app's: the sdk gives linux the
// ones that name no platform.
inline Text KeyText(std::string_view key) {
  static constexpr Text kTexts[] = {
      // the mode pill: Auto reads Quality with the Auto tag, Speed reads Speed
      {"connect_pill_quality", "Quality"},
      {"connect_pill_speed", "Speed"},
      {"window_type_auto", "Auto"},
      {"connect_pill_auto_accessibility",
       "Connection mode Auto, using Quality providers. Switch to Speed."},
      {"connect_pill_speed_accessibility",
       "Connection mode Speed. Switch back to Auto, which uses Quality."},
      // the post-quantum readout while connected
      {"connect_pill_post_quantum", "Post-quantum"},
      // the notices while disconnected
      {"kill_switch_notice", "Kill switch is on"},
      {"system_stop_notice_outside_app", "VPN turned off outside the app"},
      {"system_stop_notice_outside_app_accessibility",
       "VPN turned off outside the app. Connect to turn it back on."},
      // the toast after the mode switched to Speed, and to Auto
      {"connect_pill_toast_speed",
       "Speed: connects to more providers for the fastest setup. Tap again for Auto."},
      {"connect_pill_toast_auto", "Auto: as a Pro member, Auto uses Quality providers."},
  };
  if (key.empty()) return {};
  for (const Text& text : kTexts) {
    if (text.key == key) return text;
  }
  return {};
}

// How a pill is drawn (ConnectPillStack.cpp): the mode pill's button, the
// post-quantum readout, the notice pill (KillSwitchNotice.hpp).
enum class Style { Control, Status, Notice };

inline Style StyleFor(std::string_view tone) {
  if (tone == kToneControl) return Style::Control;
  if (tone == kToneNotice) return Style::Notice;
  return Style::Status;
}

// The design's icons: the gem, the bolt, the two arrows and the lock.
enum class Icon { None, Quality, Speed, Swap, PostQuantum };
inline constexpr size_t kIconCount = 5;

inline Icon IconFor(std::string_view iconId) {
  if (iconId == kIconQuality) return Icon::Quality;
  if (iconId == kIconSpeed) return Icon::Speed;
  if (iconId == kIconSwap) return Icon::Swap;
  if (iconId == kIconPostQuantum) return Icon::PostQuantum;
  return Icon::None;
}

// An icon's path data, the design's: a 24 x 24 box, stroked 2 wide with round
// caps and joins (GlyphPath.hpp reads it). "" for none.
inline std::string_view IconPath(Icon icon) {
  switch (icon) {
    case Icon::Quality:
      return "M6 3h12l4 6-10 12L2 9zM2 9h20M12 21 8 9l4-6 4 6z";
    case Icon::Speed:
      return "M13 2 4 14h7l-1 8 9-12h-7z";
    case Icon::Swap:
      return "M7 4 3 8l4 4M3 8h14M17 20l4-4-4-4M21 16H7";
    case Icon::PostQuantum:
      return "M7 11h10a2 2 0 0 1 2 2v6a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2v-6a2 2 0 0 1 2-2zM8 11V7a4 4 0 "
             "0 1 8 0v4";
    case Icon::None:
      break;
  }
  return {};
}

// One pill as the sdk hands it (urnet::ConnectPill), the hidden ones too.
struct Pill {
  std::string kind;
  bool visible = false;
  std::string labelKey;
  std::string tagKey;
  std::string iconId;
  std::string trailingIconId;
  std::string accessibilityLabelKey;
  bool tappable = false;
  std::string tone;
};

// One pill to draw.
struct Row {
  // the sdk's ConnectPillKind* value
  std::string kind;
  Style style = Style::Status;
  Text label;
  // after the words, set off by a hairline; an empty key for none
  Text tag;
  Icon icon = Icon::None;
  Icon trailingIcon = Icon::None;
  // what a screen reader says for the whole pill
  Text accessible;
  // a press switches the mode
  bool tappable = false;
};

// The pills that show, in the sdk's order.
inline std::vector<Row> RowsFor(const std::vector<Pill>& pills) {
  std::vector<Row> rows;
  for (const Pill& pill : pills) {
    if (!pill.visible) continue;
    const Text label = KeyText(pill.labelKey);
    if (label.key.empty()) continue;
    Row row;
    row.kind = pill.kind;
    row.style = StyleFor(pill.tone);
    row.label = label;
    row.tag = KeyText(pill.tagKey);
    row.icon = IconFor(pill.iconId);
    row.trailingIcon = IconFor(pill.trailingIconId);
    const Text accessible = KeyText(pill.accessibilityLabelKey);
    row.accessible = accessible.key.empty() ? label : accessible;
    row.tappable = pill.tappable;
    rows.push_back(row);
  }
  return rows;
}

inline bool SameText(const Text& a, const Text& b) {
  return a.key == b.key && a.english == b.english;
}

// The two say the same: a stack drawn for one needs nothing for the other.
inline bool SameRows(const std::vector<Row>& a, const std::vector<Row>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    const Row& x = a[i];
    const Row& y = b[i];
    if (x.kind != y.kind || x.style != y.style || !SameText(x.label, y.label) ||
        !SameText(x.tag, y.tag) || x.icon != y.icon || x.trailingIcon != y.trailingIcon ||
        !SameText(x.accessible, y.accessible) || x.tappable != y.tappable) {
      return false;
    }
  }
  return true;
}

// The two draw with the same pills in the same order (their styles), so the
// pills drawn for one are drawn again in place for the other: the mode
// button keeps the keyboard focus across a switch.
inline bool SameShape(const std::vector<Style>& drawn, const std::vector<Row>& rows) {
  if (drawn.size() != rows.size()) return false;
  for (size_t i = 0; i < rows.size(); ++i) {
    if (drawn[i] != rows[i].style) return false;
  }
  return true;
}

}  // namespace urnw::pill_stack
