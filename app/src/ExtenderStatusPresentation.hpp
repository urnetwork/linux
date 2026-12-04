// The extender panel's reading of ExtenderStatus (connect/EXTENDER.md K4/K5),
// computed as one pure step so every display rule is deterministic and
// testable, and so the panel widget only draws what this decided.
//
// Left to right the panel shows: one hollow ring per ACTIVE extender in its
// own color (active = carrying at least one live connection right now, which
// is ExtenderInfo::InUse > 0), the count "N of M" where M is every usable
// directory entry (active state, not on hold), and a gossip status dot --
// green connected, yellow connecting, red disconnected -- with the state's
// label and the count of records and revocations applied in the trailing 60 s.
//
// Windows' rules (its ExtenderPresentation.h): with no status (no session) the
// panel reads as the disconnected network, a red dot and "0 of 0" with no
// rings, which is the truth rather than an empty state to hide; an entry with
// no address is not a ring; and "0 of 0" is drawn faint so it does not read as
// a figure to act on.
//
// Under the rows, the always use extenders switch and its "No extender
// reachable" line (AlwaysUseExtendersToggle below).
//
// Header-only and free of GTK and the SDK so the unit tests need no vendored
// headers (tests/ExtenderStatusPresentationTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace urnw::extender {

// Mirrors of the SDK's gossip-state vocabulary (URNET_EXTENDER_GOSSIP_STATE_*),
// kept here so this header stays SDK-free.
inline constexpr const char* kGossipStateConnected = "connected";
inline constexpr const char* kGossipStateConnecting = "connecting";
inline constexpr const char* kGossipStateDisconnected = "disconnected";

enum class GossipState { Connected, Connecting, Disconnected };

// The three status-dot colors, named by role rather than by pixel so this
// header carries no palette.
enum class StatusDot { Green, Yellow, Red };

// A state this build does not recognize -- and an ABSENT state, which is what
// an older SDK sends -- reads as DISCONNECTED. Green would claim a mesh that
// may not exist, and "nothing in progress" is the honest default for a word
// this app cannot interpret.
inline GossipState GossipStateFor(const std::string& raw) {
  if (raw == kGossipStateConnected) return GossipState::Connected;
  if (raw == kGossipStateConnecting) return GossipState::Connecting;
  return GossipState::Disconnected;
}

inline StatusDot DotFor(GossipState state) {
  switch (state) {
    case GossipState::Connected: return StatusDot::Green;
    case GossipState::Connecting: return StatusDot::Yellow;
    case GossipState::Disconnected: return StatusDot::Red;
  }
  return StatusDot::Red;
}

// The localization-store key id for the state's label, and the English source
// that key carries. The store has no bare `connecting` key -- the gossip
// panel's yellow state is `gossip_connecting` -- so the three do not share a
// prefix; that is the store's shape, not a choice made here.
inline const char* StateLabelKey(GossipState state) {
  switch (state) {
    case GossipState::Connected: return "connected";
    case GossipState::Connecting: return "gossip_connecting";
    case GossipState::Disconnected: return "disconnected";
  }
  return "disconnected";
}

inline const char* StateLabelEnglish(GossipState state) {
  switch (state) {
    case GossipState::Connected: return "Connected";
    case GossipState::Connecting: return "Connecting";
    case GossipState::Disconnected: return "Disconnected";
  }
  return "Disconnected";
}

// One directory entry, reduced to the fields the panel reads.
struct Entry {
  std::string ip;
  std::string colorHex;
  int64_t inUse = 0;
};

// A malformed or runaway status must not build ten thousand widgets. The
// overflow is counted, not drawn: the "N of M" figure beside the rings already
// states the real number.
//
// NOT ExtenderRingGeometry.hpp's kMaxRings, which is the three-ring cap around
// a single provider dot. These rings are one per live extender across the whole
// device, and the two headers share a namespace.
inline constexpr int kMaxPanelRings = 32;

struct Panel {
  // one ring per active extender, in the SDK's order, in its own color
  std::vector<std::string> ringColorHexes;
  // active extenders the ring cap dropped; 0 normally
  int hiddenRings = 0;
  int64_t active = 0;   // ExtenderStatus::ActiveCount (K5's redefined active)
  int64_t reserve = 0;  // ExtenderStatus::ReserveCount (usable, not on hold)
  GossipState gossip = GossipState::Disconnected;
  int64_t eventsPerMinute = 0;
  // ExtenderStatus::NoExtenderReachable: the always use extenders setting is
  // on and the device's last full attempt reached no extender. Whether the
  // line shows is the switch's to say (AlwaysUseExtendersToggle).
  bool noExtenderReachable = false;

  StatusDot dot() const { return DotFor(gossip); }
  const char* stateLabelKey() const { return StateLabelKey(gossip); }
  const char* stateLabelEnglish() const { return StateLabelEnglish(gossip); }
  // nothing usable at all: the "N of M" figure is drawn faint
  bool countFaint() const { return reserve == 0; }

  // By value, so the panel can drop a push that changes nothing rather than
  // rebuilding its ring strip once a second forever.
  friend bool operator==(const Panel& a, const Panel& b) {
    return a.ringColorHexes == b.ringColorHexes && a.hiddenRings == b.hiddenRings &&
           a.active == b.active && a.reserve == b.reserve && a.gossip == b.gossip &&
           a.eventsPerMinute == b.eventsPerMinute &&
           a.noExtenderReachable == b.noExtenderReachable;
  }
  friend bool operator!=(const Panel& a, const Panel& b) { return !(a == b); }
};

// The panel's whole reading, from the fields of one ExtenderStatus.
//
// The rings come from the ENTRIES (only the SDK knows which address is in use
// and what color it wears) while the two figures come from the status COUNTS,
// which is what K5 defines them to be. The two can legitimately disagree for
// one sample -- a status whose extender list was truncated, or a count updated
// a tick apart -- and when they do the figures win, because they are the
// authority the design names.
//
// Every count is clamped at zero: a negative figure is a bug somewhere else
// and "-1 of 3" is not a reading a user can act on. No status at all is read
// as the empty one (no entries, zero counts, no state), which is the
// disconnected panel.
inline Panel PanelFor(const std::vector<Entry>& extenders, int64_t activeCount,
                      int64_t reserveCount, const std::string& gossipState,
                      int64_t eventCountLastMinute, bool noExtenderReachable = false) {
  Panel out;
  out.active = std::max<int64_t>(activeCount, 0);
  out.reserve = std::max<int64_t>(reserveCount, 0);
  out.gossip = GossipStateFor(gossipState);
  out.eventsPerMinute = std::max<int64_t>(eventCountLastMinute, 0);
  out.noExtenderReachable = noExtenderReachable;
  for (const auto& entry : extenders) {
    if (entry.inUse <= 0) continue;  // "active" is carrying traffic right now
    if (entry.ip.empty()) continue;  // an entry with no address is not an extender
    if (static_cast<int>(out.ringColorHexes.size()) >= kMaxPanelRings) {
      ++out.hiddenRings;
      continue;
    }
    out.ringColorHexes.push_back(entry.colorHex);
  }
  return out;
}

// The always use extenders switch under the panel's rows (sdk
// EXTENDER-ALWAYS.md, owner 2026-12-04): while it is on the device connects
// only through extenders, never directly. The setting is the device's, which
// saves it and applies it, so this only shows it and passes a tap on.
//
// It reads the device on a forced refresh (a device arriving or leaving, a
// re-show, the build), then each extender status, which carries the setting
// in force. A status can be older than what the switch already knows: one
// computed before a tap landed, or the last one the remote knew before a
// queued write reached urnetworkd. So the device's answer and a tap are held
// until a status agrees with them, and a status that disagrees meanwhile is
// the older value and is not shown. With no device there is nothing to take a
// write: the switch is off and insensitive, as Windows' is with no session.
struct AlwaysUseExtendersToggle {
  // what the switch shows
  bool on = false;
  // the device's answer or the tap that no status has agreed with yet
  std::optional<bool> held;
  // whether a device takes the switch's write
  bool enabled = false;

  // The device's answer; nullopt with no device.
  AlwaysUseExtendersToggle Seeded(const std::optional<bool>& deviceValue) const {
    if (!deviceValue) return AlwaysUseExtendersToggle{};
    return AlwaysUseExtendersToggle{*deviceValue, *deviceValue, true};
  }

  // A tap, which the device is told.
  AlwaysUseExtendersToggle Tapped(bool value) const {
    return AlwaysUseExtendersToggle{value, value, enabled};
  }

  // One extender status, with the setting the device has in force.
  AlwaysUseExtendersToggle WithStatus(bool statusValue) const {
    if (!held || *held == statusValue) {
      return AlwaysUseExtendersToggle{statusValue, std::nullopt, enabled};
    }
    return *this;
  }

  // Whether "No extender reachable" shows: the status says so and the switch
  // is on. A switch just turned off drops the line at once.
  bool NoExtenderReachableShown(bool statusNoExtenderReachable) const {
    return on && statusNoExtenderReachable;
  }

  friend bool operator==(const AlwaysUseExtendersToggle& a, const AlwaysUseExtendersToggle& b) {
    return a.on == b.on && a.held == b.held && a.enabled == b.enabled;
  }
  friend bool operator!=(const AlwaysUseExtendersToggle& a, const AlwaysUseExtendersToggle& b) {
    return !(a == b);
  }
};

}  // namespace urnw::extender
