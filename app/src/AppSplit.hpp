// Per-app exclusion's availability on this machine: whether urnetworkd can let
// the tunnel owner's urnetwork-exclude slice out of the tunnel, and if it
// cannot, why. Windows' twin is Common/AppSplit.h (windows#28), whose wire
// spellings this shares.
//
// The daemon decides it (TunnelHost). It knows at construction whether this is
// the cgroup v2 unified hierarchy alone; at its start (TunnelHost::
// ProbeAppSplit) and again at every bring-up it asks nftables, without
// committing anything, whether the kernel takes a `socket cgroupv2` match
// (NetFilter::CheckCgroupSocketMatch); and each ruleset install says whether
// the kernel took the slice's rules. Every status carries the answer
// (ControlProtocol.hpp StatusReply app_split, app_split_reason). The GUI draws
// it on the Exclude apps sheet and its Settings row (AppSplitPresentation.hpp).
//
// On a kernel without nftables socket cgroupv2 matching the daemon never emits
// the slice's rules, so excluded apps stay in the tunnel. What it used to drop
// is the answer: the daemon only logged it, urnetwork-exclude only wrote to
// stderr, and the sheet went on making "(outside VPN)" launchers as if they
// worked.
//
// Pure C++17, no GTK, GLib or SDK, so tests/AppSplitTest.cpp runs it anywhere.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <initializer_list>
#include <string>

namespace urnw::appsplit {

enum class Availability : std::uint8_t {
  // Nothing says yet: the daemon has not checked nftables, or it is too old to
  // report it. Drawn as before this existed: apps can be excluded.
  Unknown,
  // The slice's rules can be installed.
  Available,
  // Excluded apps cannot leave outside the tunnel here; the reason says why.
  Unavailable,
};

enum class Reason : std::uint8_t {
  None,
  // Not the cgroup v2 unified hierarchy alone (IsCgroupV2Only): there is no
  // socket cgroup to match, and urnetwork-exclude refuses to run.
  NotCgroupV2,
  // nftables (nft) is not installed.
  NftMissing,
  // The kernel rejects nftables `socket cgroupv2` matching (the probe's
  // --check failed), so the slice can never be matched.
  SocketCgroupUnsupported,
  // The kernel refused the rules of the slice it was offered (they are the
  // only ones that need nftables NAT, Linux 5.2), so the ruleset went in
  // without them.
  RulesRefused,
};

struct State {
  Availability availability = Availability::Unknown;
  Reason reason = Reason::None;
};

inline bool operator==(const State& a, const State& b) {
  return a.availability == b.availability && a.reason == b.reason;
}
inline bool operator!=(const State& a, const State& b) { return !(a == b); }

// What the daemon has found out, which StateFor reads.
struct HostFacts {
  // IsCgroupV2Only(/proc/self/cgroup), read once at construction.
  bool cgroupV2Only = false;
  // nftables was looked at: by ProbeAppSplit at the daemon's start, or by a
  // bring-up. The three below mean nothing until it was.
  bool checked = false;
  bool nftInstalled = false;
  // The kernel takes `socket cgroupv2` (NetFilter::CheckCgroupSocketMatch).
  bool socketCgroupMatch = false;
  // The last ruleset install that offered the slice went in without it; a
  // later install that carries a slice clears it.
  bool rulesRefused = false;
};

// The answer. The hierarchy is known before anything is checked; after a check
// the first missing piece is the reason.
inline State StateFor(const HostFacts& facts) {
  if (!facts.cgroupV2Only) return {Availability::Unavailable, Reason::NotCgroupV2};
  if (!facts.checked) return {};
  if (!facts.nftInstalled) return {Availability::Unavailable, Reason::NftMissing};
  if (!facts.socketCgroupMatch) {
    return {Availability::Unavailable, Reason::SocketCgroupUnsupported};
  }
  if (facts.rulesRefused) return {Availability::Unavailable, Reason::RulesRefused};
  return {Availability::Available, Reason::None};
}

// ---- the wire (StatusReply app_split, app_split_reason) ----

inline const char* ToString(Availability availability) {
  switch (availability) {
    case Availability::Unknown: return "unknown";
    case Availability::Available: return "available";
    case Availability::Unavailable: return "unavailable";
  }
  return "unknown";
}

inline const char* ToString(Reason reason) {
  switch (reason) {
    case Reason::None: return "";
    case Reason::NotCgroupV2: return "cgroup_v2_missing";
    case Reason::NftMissing: return "nft_missing";
    case Reason::SocketCgroupUnsupported: return "socket_cgroup_unsupported";
    case Reason::RulesRefused: return "rules_refused";
  }
  return "";
}

// A status's two fields read back. Absent (a daemon too old to send them, or a
// status redacted for another user's session) or a spelling this build does
// not know, they read as unknown, which draws the sheet as before they
// existed. An unavailable answer always has a reason: one this build does not
// know reads as the kernel's.
inline State FromWire(const std::string& availability, const std::string& reason) {
  if (availability == ToString(Availability::Available)) {
    return {Availability::Available, Reason::None};
  }
  if (availability != ToString(Availability::Unavailable)) return {};
  State state{Availability::Unavailable, Reason::SocketCgroupUnsupported};
  for (Reason known : {Reason::NotCgroupV2, Reason::NftMissing, Reason::RulesRefused}) {
    if (reason == ToString(known)) state.reason = known;
  }
  return state;
}

// The availability a status reports, and the writer the daemon's status goes
// through. Templates over the status by its field names, so ControlProtocol.hpp
// needs no part of this header.
template <class Status>
State FromStatus(const Status& status) {
  return FromWire(status.app_split, status.app_split_reason);
}
template <class Status>
void ReportInto(Status& status, const State& state) {
  status.app_split = ToString(state.availability);
  status.app_split_reason = ToString(state.reason);
}

}  // namespace urnw::appsplit
