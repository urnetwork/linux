// The pure half of the daemon's nftables policy (NftRuleset.hpp): the ruleset
// BuildNftRuleset renders for each FilterConfig, the predicates that read the
// same derivation, the floor decision and the helpers they share with
// Tunnel.cpp. Moved verbatim from Tunnel.cpp so the unit tests run it on any
// machine; nothing here touches the kernel.
//
// SPDX-License-Identifier: MPL-2.0
#include "NftRuleset.hpp"

#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "TunnelPolicy.hpp"

namespace urnw {

bool ValidInterfaceName(const std::string& name) {
  if (name.empty() || name.size() >= IFNAMSIZ) return false;
  for (const char c : name) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    if (!ok) return false;
  }
  return true;
}

std::string MarkHex(uint32_t mark) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "0x%08x", mark);
  return buf;
}

namespace {

// Anything interpolated into a QUOTED nft string (a cgroup path) must not be
// able to close the quote, escape it, or end the line. The values come from
// /proc/self/cgroup and a fixed candidate list, so this is depth, not the
// boundary — but a ruleset is the last place to find out the assumption was
// wrong.
bool SafeNftString(const std::string& value) {
  if (value.empty() || value.size() > 512) return false;
  for (const unsigned char c : value) {
    if (c < 0x20 || c == 0x7f) return false;
    if (c == '"' || c == '\\') return false;
  }
  return true;
}

}  // namespace

// PURE half: can this ref be written into a rule at all? BuildNftRuleset uses
// only this, so it stays syscall-free and unit-testable.
bool CgroupQuotable(const CgroupRef& ref) {
  return ref.valid && ref.level >= 1 && SafeNftString(ref.path);
}

namespace {

// A bypass route as nft matches it: the address with its host bits cleared,
// and its prefix length (32 or 128 for an address).
struct BypassRoute {
  bool ipv6 = false;
  unsigned char bytes[16] = {};
  int length = 0;
};

// An address or a prefix of one ("192.0.2.10", "198.51.100.0/24",
// "2001:db8::1"); nullopt for anything else, a name included, so no other
// text reaches a rule.
std::optional<BypassRoute> ParseBypassRoute(const std::string& value) {
  if (value.empty() || value.size() > 64) return std::nullopt;
  const size_t slash = value.find('/');
  const std::string address = value.substr(0, slash);
  BypassRoute route;
  if (::inet_pton(AF_INET, address.c_str(), route.bytes) == 1) {
    route.length = 32;
  } else if (::inet_pton(AF_INET6, address.c_str(), route.bytes) == 1) {
    route.ipv6 = true;
    route.length = 128;
  } else {
    return std::nullopt;
  }
  if (slash != std::string::npos) {
    const std::string length = value.substr(slash + 1);
    if (length.empty() || length.size() > 3 ||
        length.find_first_not_of("0123456789") != std::string::npos) {
      return std::nullopt;
    }
    const int bits = std::stoi(length);
    if (bits > route.length) return std::nullopt;
    route.length = bits;
  }
  // the network address, as nft lists a prefix
  for (int bit = route.length; bit < (route.ipv6 ? 128 : 32); ++bit) {
    route.bytes[bit / 8] &= static_cast<unsigned char>(~(0x80 >> (bit % 8)));
  }
  return route;
}

bool BypassRouteCovers(const BypassRoute& outer, const BypassRoute& inner) {
  if (outer.ipv6 != inner.ipv6 || outer.length > inner.length) return false;
  for (int bit = 0; bit < outer.length; ++bit) {
    const int mask = 0x80 >> (bit % 8);
    if ((outer.bytes[bit / 8] & mask) != (inner.bytes[bit / 8] & mask)) return false;
  }
  return true;
}

std::string BypassRouteText(const BypassRoute& route) {
  char text[INET6_ADDRSTRLEN] = {};
  ::inet_ntop(route.ipv6 ? AF_INET6 : AF_INET, route.bytes, text, sizeof(text));
  if (route.length == (route.ipv6 ? 128 : 32)) return text;
  return std::string(text) + "/" + std::to_string(route.length);
}

// The routes nft can take, per family: each one parsed, less one that another
// covers or repeats, so no element of a set overlaps another.
void DeriveBypassRoutes(const std::vector<std::string>& values, std::vector<std::string>* routes4,
                        std::vector<std::string>* routes6) {
  std::vector<BypassRoute> parsed;
  for (const auto& value : values) {
    if (const auto route = ParseBypassRoute(value)) parsed.push_back(*route);
  }
  for (size_t i = 0; i < parsed.size(); ++i) {
    bool covered = false;
    for (size_t j = 0; j < parsed.size() && !covered; ++j) {
      if (i == j || !BypassRouteCovers(parsed[j], parsed[i])) continue;
      // of two equal routes the first stays
      covered = parsed[j].length < parsed[i].length || j < i;
    }
    if (covered) continue;
    (parsed[i].ipv6 ? routes6 : routes4)->push_back(BypassRouteText(parsed[i]));
  }
}

// Everything BuildNftRuleset derives from a config, in ONE place, so the
// predicates below and the emitted text can never disagree.
struct FilterDerived {
  bool tun_named = false;  // emit the oifname/iifname permits
  bool dns_floor = false;  // pin :53 to the tunnel resolvers and close the rest
  // Refuse :53 and NetBIOS under a floor no DNS floor pins (armed, and a
  // reconnect from armed), so the lan permit cannot reopen them.
  bool armed_names = false;
  bool block_v6 = false;
  bool helper_dns = false;
  std::vector<std::string> resolvers;   // the v4 resolvers that passed inet_pton
  std::vector<std::string> resolvers6;  // the v6 resolvers that passed inet_pton
  // The urnetwork-exclude slices to mark, route around the tunnel and accept.
  // Only with the socket-cgroup match: the mark rule is that match.
  std::vector<CgroupRef> excluded;
  // Include mode and its include slices, under the same match.
  bool include_mode = false;
  std::vector<CgroupRef> included;
  std::vector<CgroupRef> includeResolvers;
  // Something leaves outside the tunnel: an excluded slice or include mode.
  // The bypass accept, the masquerade and the native DNS redirect follow it.
  bool bypassing = false;
  // The native DNS forwarder's port: its guard in every installed state, so
  // nothing in the tunnel resolves around it, and its redirect while
  // something is bypassed.
  uint16_t native_dns_port = 0;
  bool native_dns_redirect = false;
  // The host bypasses' addresses and ranges, per family, that every installed
  // state lets through (FilterConfig::bypass_routes).
  std::vector<std::string> bypass_routes4;
  std::vector<std::string> bypass_routes6;
  // The network's own devices' prefixes, per family, refused off the tunnel
  // (FilterConfig::bridge_routes).
  std::vector<std::string> bridge_routes4;
  std::vector<std::string> bridge_routes6;
};

FilterDerived DeriveFilter(const FilterConfig& cfg) {
  FilterDerived d;
  if (cfg.state == FilterState::Off) return d;
  d.tun_named = !cfg.tun_name.empty() && ValidInterfaceName(cfg.tun_name) &&
                (cfg.state == FilterState::Connecting || cfg.state == FilterState::Connected);
  for (const auto& r : cfg.tunnel_resolvers) {
    if (IsIpv4Address(r)) {
      d.resolvers.push_back(r);
    } else if (IsIpv6Address(r)) {
      d.resolvers6.push_back(r);
    }
  }
  // Gated on dns_applied by the CALLER (block_offtunnel_dns) and on a
  // surviving resolver of EITHER family here: closing :53 with no permitted
  // path is a total resolution outage, which is worse than the leak it would
  // prevent.
  d.dns_floor = cfg.state == FilterState::Connected && d.tun_named &&
                cfg.block_offtunnel_dns && (!d.resolvers.empty() || !d.resolvers6.empty());
  // The owner's decision of 2026-12-05 (block them, like Windows): where the
  // floor holds and no DNS floor pins a tunnel resolver, the name channels the
  // lan permit would pass close too. Never without the floor, and never in
  // Connected, where a DNS floor that DNS did not land for must not turn into a
  // resolution outage.
  d.armed_names = cfg.floor &&
                  (cfg.state == FilterState::Armed || cfg.state == FilterState::Connecting);
  d.block_v6 = cfg.block_ipv6;
  const NftCgroupMode cgroupMode =
      SelectNftCgroupMode(cfg.socket_mark_proven, cfg.cgroup_socket_match_supported,
                          cfg.floor, !cfg.dns_helper_cgroups.empty());
  d.helper_dns = cgroupMode == NftCgroupMode::CgroupAndMark &&
                 cfg.state == FilterState::Connecting && cfg.floor &&
                 !cfg.dns_helper_cgroups.empty();
  if (cgroupMode == NftCgroupMode::CgroupAndMark) {
    for (const auto& excluded : cfg.exclude_cgroups) {
      if (CgroupQuotable(excluded)) d.excluded.push_back(excluded);
    }
    d.include_mode = cfg.include_mode;
    if (d.include_mode) {
      for (const auto& included : cfg.include_cgroups) {
        if (CgroupQuotable(included)) d.included.push_back(included);
      }
      for (const auto& resolver : cfg.include_resolver_cgroups) {
        if (CgroupQuotable(resolver)) d.includeResolvers.push_back(resolver);
      }
    }
  }
  d.bypassing = !d.excluded.empty() || d.include_mode;
  d.native_dns_port = cfg.native_dns_port;
  d.native_dns_redirect = d.bypassing && d.native_dns_port != 0;
  DeriveBypassRoutes(cfg.bypass_routes, &d.bypass_routes4, &d.bypass_routes6);
  DeriveBypassRoutes(cfg.bridge_routes, &d.bridge_routes4, &d.bridge_routes6);
  return d;
}

}  // namespace

bool IsIpv4Address(const std::string& value) {
  if (value.empty() || value.size() > 15) return false;
  in_addr addr{};
  return ::inet_pton(AF_INET, value.c_str(), &addr) == 1;
}

bool IsIpv6Address(const std::string& value) {
  if (value.empty() || value.size() > 45) return false;
  in6_addr addr{};
  return ::inet_pton(AF_INET6, value.c_str(), &addr) == 1;
}

// ---- nftables --------------------------------------------------------------

const char* ToString(FilterState s) {
  switch (s) {
    case FilterState::Off: return "off";
    case FilterState::Connecting: return "connecting";
    case FilterState::Armed: return "armed";
    case FilterState::Connected: return "connected";
  }
  return "off";
}

bool FloorForTransition(FilterState previous, FilterState next, bool killSwitchRequested,
                        bool cgroupMatch) {
  switch (next) {
    case FilterState::Off:
      // Off is the table removed: nothing to carry a floor. Whether a stop
      // goes to Off at all is LandingForStop's (Tunnel.hpp): since 2026-12-16
      // a stop with the kill switch on lands Armed instead (lockdown).
      return false;
    case FilterState::Armed:
      // Structural: an Armed state without the floor is not a state, it is an
      // open machine with a label on it.
      return true;
    case FilterState::Connected:
      return killSwitchRequested;
    case FilterState::Connecting:
      // CAPTURE STARTS AT CONNECT (owner rule 2026-12-16, connect/CODESTYLE.md
      // "Connected apps hold traffic until a provider is available"; fixed on
      // Linux 2026-12-18). Every bring-up holds the user's traffic from the
      // press on, kill switch on or off and from wherever it starts: the floor
      // goes in before the device, the tun and the capture routes, so nothing
      // the user sends takes the ordinary route while they land. Until
      // 2026-12-18 a first connect from a clean machine (Off) was floorless,
      // and its IPv4 left in the clear for the 0.3-1 s the routes took; only a
      // reconnect from Armed with the kill switch on was floored.
      //
      // A failed start does not cut the user off because of this: where it
      // lands is LandingForFailedStart's (Tunnel.hpp), Off with the switch off.
      // The floor's /run marker stays the kill switch's alone
      // (FilterConfig::floor_survives_crash), so a crash mid-connect with the
      // switch off lifts it.
      //
      // Where this kernel has no nftables socket-cgroup match, a floor cannot
      // exempt the daemon's own sockets once its BPF program is gone, and
      // NetFilter::Apply refuses one (SelectNftCgroupMode): there a first
      // connect stays floorless, as before, and a reconnect from Armed keeps
      // asking for the floor it had.
      return cgroupMatch || (killSwitchRequested && previous == FilterState::Armed);
  }
  return false;
}

std::string CgroupMatch(const CgroupRef& ref) {
  return "socket cgroupv2 level " + std::to_string(ref.level) + " \"" + ref.path + "\"";
}

std::string BuildNftRuleset(const FilterConfig& cfg) {
  // Off is the atomic no-op teardown: add (so the delete cannot fail on a
  // missing table — measured, a bare `delete table` is REFUSED) then delete.
  if (cfg.state == FilterState::Off) {
    return std::string("add table inet ") + kNftTableName + "\ndelete table inet " +
           kNftTableName + "\n";
  }

  const FilterDerived d = DeriveFilter(cfg);
  const std::string mark = MarkHex(cfg.mark);
  const char* policy = cfg.floor ? "drop" : "accept";
  const NftCgroupMode cgroupMode =
      SelectNftCgroupMode(cfg.socket_mark_proven, cfg.cgroup_socket_match_supported,
                          cfg.floor, !cfg.dns_helper_cgroups.empty());
  const bool cg = cgroupMode == NftCgroupMode::CgroupAndMark &&
                  CgroupQuotable(cfg.cgroup);

  std::string s;
  const auto line = [&s](const std::string& text) {
    s += text;
    s += '\n';
  };

  // Atomic swap idiom: declare, delete, recreate — all in one -f file, so
  // there is never an all-open or an all-blocked window between states.
  line(std::string("add table inet ") + kNftTableName);
  line(std::string("delete table inet ") + kNftTableName);
  line(std::string("table inet ") + kNftTableName + " {");

  // Named counter objects, so every reader finds them by NAME. A positional
  // parse of a chain listing (which is what the shipped build did) inverts
  // silently the day nft reorders its output or a rule is inserted above.
  if (cg) {
    line(std::string("\tcounter ") + kNftMarkTotalCounter + " {");
    line("\t}");
    line(std::string("\tcounter ") + kNftMarkDaemonCounter + " {");
    line("\t}");
  }
  if (d.tun_named) {
    line(std::string("\tcounter ") + kNftProbeTunCounter + " {");
    line("\t}");
    line(std::string("\tcounter ") + kNftProbePhyCounter + " {");
    line("\t}");
  }
  if (cg || d.tun_named) line("");

  // -- 0. EGRESS SELF-EXCLUSION (R4), SECOND LAYER. The FIRST layer is
  //    EgressSocketMarker, which puts the mark on the socket at socket()
  //    time — before connect(), which is the only moment at which it can stop
  //    the tun route (and the tun SOURCE ADDRESS) from being chosen at all.
  //
  //    This chain is the belt. `type route` so the mark triggers the routing
  //    re-lookup for the packet the daemon just produced; the paired `ip rule`
  //    sends anything NOT carrying this mark into the tunnel table. What it
  //    CANNOT do is undo a source address connect() already bound:
  //    ip_route_me_harder() sets FLOWI_FLAG_ANYSRC for an RTN_LOCAL saddr and
  //    reuses it, so a socket that resolved the tun first leaves the physical
  //    NIC sourced from the tunnel's own address and never hears back. That is
  //    why this is no longer the mechanism, and why nothing here is believed
  //    without the packet witness.
  //
  //    The bare `counter name` on the first line is the DENOMINATOR. Without
  //    it the chain reported matches with nothing to compare them against, and
  //    "egress mark applied to 2 packet(s)" was equally consistent with a rule
  //    that worked and a rule that was dead — which is exactly how it was read.
  //
  //    FOR THE RECORD, because the incident write-up got this backwards: the
  //    "2 packets" line was NOT two packets in forty minutes. The owner's own
  //    journal puts `[filter] connecting`, `egress split verified`, `egress
  //    mark applied to 2 packet(s)` and `[tun] up` ALL AT 19:15:22 — the
  //    counter was read under a second after the chain was created, and the
  //    table it belonged to was destroyed by the Connected apply moments
  //    later. Two packets in under a second says nothing either way. Nothing
  //    ever read the counter of the ruleset the tunnel actually ran under, and
  //    that — not the number — is the defect.
  line(std::string("\tchain ") + kNftMarkChainName + " {");
  line("\t\ttype route hook output priority " + std::to_string(kMarkChainPriority) +
       "; policy accept;");
  if (cg) {
    line(std::string("\t\tcounter name \"") + kNftMarkTotalCounter + "\"");
    line("\t\t" + CgroupMatch(cfg.cgroup) + " counter name \"" + kNftMarkDaemonCounter +
         "\" meta mark set " + mark);
  }
  // The urnetwork-exclude slice: its own mark, which the policy rule sends to
  // main. Every packet, not only a flow's first, so a connection the command
  // opened before the tunnel came up keeps its physical path.
  for (const auto& excluded : d.excluded) {
    line("\t\t" + ExcludeMarkRule(excluded.path, excluded.level));
  }
  // Include mode: the include slice and the system resolver's queries to the
  // tunnel resolvers keep the tunnel, and what is left unmarked gets the
  // exclusion's mark ("per-app include mode", TunnelPolicy.hpp). After the
  // daemon's rule, so its own packets keep kEgressMark.
  if (d.include_mode) {
    for (const auto& included : d.included) {
      line("\t\t" + IncludeKeepRule(included.path, included.level));
    }
    for (const auto& resolver : d.includeResolvers) {
      if (!d.resolvers.empty()) {
        line("\t\t" + IncludeResolverKeepRule(resolver.path, resolver.level, /*ipv6=*/false,
                                               NftSetText(d.resolvers)));
      }
      if (!d.resolvers6.empty()) {
        line("\t\t" + IncludeResolverKeepRule(resolver.path, resolver.level, /*ipv6=*/true,
                                               NftSetText(d.resolvers6)));
      }
    }
    line("\t\t" + IncludeBypassRule());
  }
  line("\t}");
  line("");

  // -- 0b. THE INSTRUMENT. Counts only: policy accept, no verdict on any rule,
  //    so this chain cannot change the fate of a single packet.
  //
  //    IT MATCHES THE MARK, NOT A PROBE DESTINATION, AND THAT IS THE WHOLE
  //    REASON THE FLOOR NO LONGER CARRIES A HOLE. The previous cut matched
  //    `ip daddr 192.0.2.1 udp dport 9`, which meant the witness had to EMIT
  //    datagrams to that address, which in turn meant urnw_out needed a
  //    standing `accept` for them — a permanent hole in the kill-switch floor,
  //    installed for as long as the table existed, so that a measurement could
  //    be taken twice a minute. These two rules watch the daemon's OWN REAL
  //    TRAFFIC instead (every packet leaving a socket that carries kEgressMark,
  //    whether the mark came from the sock_create program or from the belt
  //    chain above), so the witness reads a counter the kernel is already
  //    keeping and sends nothing at all. No emission, therefore no permit.
  //
  //    urnw_probe_tun IS THE STORM SIGNATURE, EXACTLY. A marked daemon packet
  //    leaving through our own tun is the packet the SDK's IoLoop reads back
  //    out and re-sends: on 2026-08-15 that loop ran forty minutes at 1.34 Gbps
  //    with 0 in. It must be zero for the life of the ruleset, and one is the
  //    whole defect.
  //
  //    POSTROUTING, NOT OUTPUT, AND THIS IS LOAD-BEARING. nf_hook_state.out is
  //    captured from skb_dst(skb)->dev before the output hooks run, so at the
  //    output hook a packet the mark chain successfully re-routed STILL reports
  //    the tun. Counting the interface at the output hook would have rebuilt
  //    the original false-confidence check in a new place.
  //
  //    `lo` is excluded from the physical leg on purpose: the daemon's own
  //    device RPC on 127.0.0.1 is marked like everything else it opens, and
  //    counting it would inflate "left the machine properly" with traffic that
  //    never left the machine.
  //
  //    The tun rule also logs, rate-limited, after its counter, so the packets
  //    that stop a session can be named (ProbeTunRule). The count is the same
  //    with the log or without it.
  if (d.tun_named) {
    line(std::string("\tchain ") + kNftProbeChainName + " {");
    line("\t\ttype filter hook postrouting priority " + std::to_string(kMarkChainPriority) +
         "; policy accept;");
    line("\t\t" + ProbeTunRule(cfg.mark, cfg.tun_name, kNftProbeTunCounter, cfg.witness_log));
    line("\t\tmeta mark " + mark + " oifname != \"" + cfg.tun_name +
         "\" oifname != \"lo\" counter name \"" + kNftProbePhyCounter + "\"");
    line("\t}");
    line("");
  }

  // -- 1. EGRESS. Order is load-bearing: it is the Windows Baseline/Dns
  //    two-sublayer trick flattened into one chain.
  line(std::string("\tchain ") + kNftOutChainName + " {");
  line(std::string("\t\ttype filter hook output priority ") +
       std::to_string(kFilterChainPriority) + "; policy " + policy + ";");
  line("");
  // Rank 0: the native DNS forwarder takes only the queries urnw_dns
  // redirected to it, which carry kBypassMark, so nothing in the tunnel
  // resolves around it.
  if (d.native_dns_port != 0) {
    for (const bool tcp : {false, true}) {
      line("\t\t" + NativeDnsGuardRule(/*ipv6=*/false, tcp, d.native_dns_port));
      if (cfg.native_dns_ipv6) {
        line("\t\t" + NativeDnsGuardRule(/*ipv6=*/true, tcp, d.native_dns_port));
      }
    }
    line("");
  }
  // Rank 1: our own sockets. By CGROUP first — SO_MARK needs CAP_NET_ADMIN, so
  // a privileged third party could forge the mark and inherit our exemption,
  // while cgroup membership cannot be forged. Without this rule the machine is
  // armed, blocked and structurally unable to reconnect.
  //
  // It is also what lets PROVIDING keep working under lockdown (owner decisions
  // 2026-12-16, fourth round): with the kill switch on and the user
  // disconnected, the armed floor blocks the user's own traffic, and the
  // provider-only device, a socket of this process like the rest, leaves here,
  // as the app's operator-service calls do. In every floored state, Armed
  // included; replies come back through the input chain's established permit.
  if (cg) {
    line("\t\t" + CgroupMatch(cfg.cgroup) + " counter accept");
  }
  line("\t\tmeta mark " + mark + " counter accept");
  // Loopback: the device RPC on 127.0.0.1, local stub resolvers, dev servers.
  // Linux routes host-address -> own-other-host-address via `lo`, so this is
  // the exact analogue of matching FWP_CONDITION_FLAG_IS_LOOPBACK rather than
  // 127/8.
  line("\t\toifname \"lo\" counter accept");
  // THE WITNESS PERMIT IS GONE, AND NOTHING REPLACED IT. Builds before this one
  // carried `ip daddr 192.0.2.1 udp dport 9 counter accept` here — a standing
  // accept in the kill-switch floor, present for as long as the table was
  // installed, whose only purpose was to let a synthetic probe reach a counter.
  // The witness no longer sends anything (Tunnel::VerifyEgressWitness measures
  // two connect() calls and reads the mark counters above), so there is no
  // packet left to permit. A hole that exists only to make a measurement
  // possible is a hole the measurement should not have needed.
  line("");
  // No rule singles out the cloud metadata address, 169.254.169.254: it is
  // link-local like the rest of 169.254.0.0/16 (owner decision, 2026-12-05:
  // treat it like link-local), so the routes leave it to the lan and the lan
  // permit below accepts it under the floor.

  // Per-app exclusion (urnetwork-exclude). Above every block that follows — the
  // DNS floor, the armed name floor, the off-tunnel v6 block and the floor
  // itself — because the command was explicitly asked to leave outside the
  // tunnel. Only packets the mark chain marked from the tunnel owner's slice
  // carry this mark.
  if (d.bypassing) {
    line("\t\t" + ExcludeAcceptRule());
    line("");
  }

  // The Connecting-with-floor DNS path (every bring-up since 2026-12-18,
  // FloorForTransition). On a systemd-resolved host the SDK's
  // wire query leaves RESOLVED's cgroup, not ours — the Linux reappearance of
  // the Windows svchost/Dnscache problem. Scoped to one service instead of
  // Windows' address-scoped machine-wide permit, and bounded by the caller's
  // kConnectingWindowSeconds watchdog. Armed itself carries NO DNS permit:
  // nothing on the machine resolves, which is what the state means, and the
  // armed name floor below keeps the lan permit from reopening :53.
  if (d.helper_dns) {
    for (const auto& helper : cfg.dns_helper_cgroups) {
      if (!CgroupQuotable(helper)) continue;
      line("\t\t" + CgroupMatch(helper) + " udp dport 53 counter accept");
      line("\t\t" + CgroupMatch(helper) + " tcp dport 53 counter accept");
    }
    line("");
  }

  if (d.dns_floor) {
    const auto nftSet = [](const std::vector<std::string>& members) {
      std::string set = "{ ";
      for (size_t i = 0; i < members.size(); ++i) {
        if (i != 0) set += ", ";
        set += members[i];
      }
      return set + " }";
    };
    // Pin :53 to the tunnel's own resolvers over the tun ONLY (Windows filter
    // 10), then close every other name channel. This MUST sit above the LAN
    // permit or that permit re-opens the router's resolver at 192.168.1.1:53 —
    // the exact hole the separate Dns sublayer exists to close. One pin per
    // family that has a resolver: an empty set is a syntax error to nft, and
    // a family with no resolver has nothing to permit.
    if (!d.resolvers.empty()) {
      const std::string set = nftSet(d.resolvers);
      line("\t\toifname \"" + cfg.tun_name + "\" ip daddr " + set + " udp dport 53 counter accept");
      line("\t\toifname \"" + cfg.tun_name + "\" ip daddr " + set + " tcp dport 53 counter accept");
    }
    if (!d.resolvers6.empty()) {
      const std::string set6 = nftSet(d.resolvers6);
      line("\t\toifname \"" + cfg.tun_name + "\" ip6 daddr " + set6 +
           " udp dport 53 counter accept");
      line("\t\toifname \"" + cfg.tun_name + "\" ip6 daddr " + set6 +
           " tcp dport 53 counter accept");
    }
    // Local discovery (LocalDiscoveryAcceptRules, TunnelPolicy.hpp): mdns and
    // llmnr queries to their link-local groups leave by the lan, never by the
    // tun, as on iOS, macOS and Android (owner decision, 2026-12-05). Above the
    // drops below, which still take every other 5353 and 5355 packet and
    // NetBIOS.
    for (const auto& rule : LocalDiscoveryAcceptRules(cfg.tun_name)) line("\t\t" + rule);
    // reject for unicast 53/853 so a stray query fails in milliseconds; drop
    // for the multicast-destined channels, where no ICMP error is generated
    // anyway.
    for (const auto& rule : UnicastDnsRejectRules()) line("\t\t" + rule);
    line("\t\tudp dport 853 counter reject");
    line("\t\ttcp dport 853 counter reject");
    line("\t\tudp dport 5353 counter drop");
    line("\t\tudp dport 5355 counter drop");
    line("\t\ttcp dport 5355 counter drop");
    for (const auto& rule : NetbiosDropRules()) line("\t\t" + rule);
    line("");
  }

  // The armed name floor (owner decision, 2026-12-05: block them, like
  // Windows). Armed and a reconnect made from Armed hold the floor with no DNS
  // floor and no tunnel resolver to pin, so the lan permit below would let a
  // query to the lan router's resolver, or NetBIOS to a lan host, leave around
  // the tunnel. Unicast :53 is refused and NetBIOS dropped here, as the DNS
  // floor does, for every packet the exemptions above did not take: this
  // daemon (its cgroup and its mark), the per-app exclusion and, while
  // connecting, the resolver helper. While connecting a tun is named, and :53
  // is refused only off it: the decision closes DNS to any resolver but the
  // tunnel's, and DNS the routes send into the tun goes to the tunnel's
  // resolver, through the tun permit below. Armed has no tun, so there it is
  // refused on every interface. NetBIOS is dropped on every interface. mdns and
  // llmnr to their groups still pass by the lan permit; :853 is not part of the
  // decision and is unchanged.
  if (d.armed_names) {
    for (const auto& rule : UnicastDnsRejectRules(d.tun_named ? cfg.tun_name : std::string())) {
      line("\t\t" + rule);
    }
    for (const auto& rule : NetbiosDropRules()) line("\t\t" + rule);
    line("");
  }

  // The rest of the tunnel — AFTER the DNS rules, so DNS is pinned rather than
  // "anything over the tun". By NAME, so it can be installed before the tun
  // exists.
  if (d.tun_named) {
    line("\t\toifname \"" + cfg.tun_name + "\" counter accept");
    line("");
  }

  // The hosts the user sends around the VPN (owner decisions 2026-12-21: a
  // bypassed host always goes out directly, and the kill switch holds only
  // the traffic meant for the VPN), in every installed state. Armed has no
  // tunnel and no packet reaches the sdk, so this is what lets them out under
  // the floor; with a tunnel the routes send them into it, and the sdk sends
  // them out locally. Below the DNS floors, so :53 to such a host is decided
  // there, as Windows' DNS sublayer decides it, and above the off-tunnel v6
  // block, which would refuse a bypassed v6 host.
  if (!d.bypass_routes4.empty() || !d.bypass_routes6.empty()) {
    if (!d.bypass_routes4.empty()) {
      line("\t\t" + BypassHostsAcceptRule(/*ipv6=*/false, NftSetText(d.bypass_routes4)));
    }
    if (!d.bypass_routes6.empty()) {
      line("\t\t" + BypassHostsAcceptRule(/*ipv6=*/true, NftSetText(d.bypass_routes6)));
    }
    line("");
  }

  // The network's own devices are reached through the tunnel or not at all
  // (BridgeRoutesRefuseRule, TunnelPolicy.hpp): above the lan permits.
  if (!d.bridge_routes4.empty()) {
    line("\t\t" + BridgeRoutesRefuseRule(/*ipv6=*/false, NftSetText(d.bridge_routes4)));
  }
  if (!d.bridge_routes6.empty()) {
    line("\t\t" + BridgeRoutesRefuseRule(/*ipv6=*/true, NftSetText(d.bridge_routes6)));
  }

  if (d.block_v6) {
    // OFF-TUNNEL v6 ONLY. Everything the v6 capture routes send into the tun
    // was accepted by the `oifname` permit just above, and the daemon's own
    // marked sockets (the v6-pinned provider transport included) by the mark
    // permit at rank 1 — so what reaches these rules is v6 that would leave
    // AROUND the tunnel. Permitted: the v6 local destinations the v6 routes
    // leave to the lan (ExcludedV6Prefixes: link-local, so neighbor discovery
    // and router solicitation work; unique local, the lan's own v6 space; and
    // multicast of every scope, the solicited-node block duplicate address
    // detection depends on and the all-DHCP-servers groups included), and
    // DHCPv6. Everything else, all global unicast, is refused.
    line("\t\t" + LanAcceptRule(/*ipv6=*/true));
    line("\t\tudp sport 546 udp dport 547 counter accept");
    // reject on OUTPUT: the ICMPv6 admin-prohibited is generated locally and
    // delivered to the local socket, never onto the wire, so connect() fails
    // in milliseconds and Happy Eyeballs falls back to v4 at once.
    line("\t\tmeta nfproto ipv6 counter reject");
    line("");
  }

  // No SMTP permit while a connect is in flight (owner decision 2026-12-18,
  // "Hold port 25 everywhere"): from the press until the tunnel has its
  // destination the user's port 25 is held with everything else, kill switch
  // on or off. Once connected, the safety policy sends port 25 on the ordinary
  // route from inside the tunnel (connect ip_smtp_policy.go), as before.

  // DHCPv4. Precise sport/dport pairs, not a bare `dport {67,68}`. The initial
  // DISCOVER/OFFER uses AF_PACKET and never reaches this hook; what this rule
  // keeps alive is the unicast RENEW. Without it everything works for hours
  // and then the lease dies — a delayed failure nobody attributes to the VPN.
  // The server direction is kept for a host running a libvirt/hotspot bridge.
  line("\t\tudp sport 68 udp dport 67 counter accept");
  line("\t\tudp sport 67 udp dport 68 counter accept");
  line("");

  if (cfg.allow_lan) {
    // The v4 local destinations the routes leave to the lan (ExcludedV4Prefixes):
    // the private networks, the shared address space, link-local, multicast and
    // the broadcast address. By the owner's decision of 2026-12-05 all of
    // multicast is local, so the lan's discovery (mdns, ssdp) keeps working in
    // every mode, the kill switch included. While the DNS floor or the armed
    // name floor above is in force, :53 and NetBIOS never reach this permit,
    // and under the DNS floor mdns and llmnr pass only to their own groups (the
    // discovery accepts above its drops).
    line("\t\t" + LanAcceptRule(/*ipv6=*/false));
    line("\t\tip protocol igmp counter accept");
    line("");
  }

  if (cfg.floor) line("\t\tcounter reject");
  line("\t}");
  line("");

  // -- 2. INGRESS. Blocked too, not just egress: a listening service on the
  //    box would otherwise stay reachable at the user's real global v6 address
  //    while they believe they are tunnelled (Windows' ALE_AUTH_RECV_ACCEPT_V6
  //    block).
  line(std::string("\tchain ") + kNftInChainName + " {");
  line(std::string("\t\ttype filter hook input priority ") +
       std::to_string(kFilterChainPriority) + "; policy " + policy + ";");
  line("");
  line("\t\tct state established,related counter accept");
  line("\t\tiifname \"lo\" counter accept");
  if (d.tun_named) {
    line("\t\tiifname \"" + cfg.tun_name + "\" counter accept");
  }
  line("");
  // From a host the user sends around the VPN, as Windows' floor permits it
  // in (urnw_out's bypass permit).
  if (!d.bypass_routes4.empty() || !d.bypass_routes6.empty()) {
    if (!d.bypass_routes4.empty()) {
      line("\t\t" + BypassHostsSourceAcceptRule(/*ipv6=*/false, NftSetText(d.bypass_routes4)));
    }
    if (!d.bypass_routes6.empty()) {
      line("\t\t" + BypassHostsSourceAcceptRule(/*ipv6=*/true, NftSetText(d.bypass_routes6)));
    }
    line("");
  }
  if (d.block_v6) {
    // From the lan, and to a multicast group: the same table as the egress
    // permits, matched by source so nothing on the internet reaches in.
    line("\t\t" + LanSourceAcceptRule(/*ipv6=*/true));
    line("\t\t" + LanDestinationOnlyAcceptRule(/*ipv6=*/true));
    line("\t\tudp sport 547 udp dport 546 counter accept");
    // drop, NOT reject, on the way in: a reject would emit a packet FROM the
    // machine's real IPv6 address, which is a beacon — exactly the
    // deanonymisation the block exists to prevent.
    line("\t\tmeta nfproto ipv6 counter drop");
    line("");
  }
  line("\t\tudp sport 67 udp dport 68 counter accept");
  line("\t\tudp sport 68 udp dport 67 counter accept");
  line("");
  if (cfg.allow_lan) {
    // From the lan by source; multicast and broadcast by destination, never the
    // unicast lan prefixes, so an internet host cannot reach a lan address
    // through a port forward while the kill switch holds.
    line("\t\t" + LanSourceAcceptRule(/*ipv6=*/false));
    line("\t\t" + LanDestinationOnlyAcceptRule(/*ipv6=*/false));
    line("\t\tip protocol igmp counter accept");
    line("");
  }
  if (cfg.floor) line("\t\tcounter drop");
  line("\t}");
  line("");

  // -- 3. FORWARD. NOT scope creep: the output hook only sees LOCALLY
  //    GENERATED packets, so a docker/podman/libvirt bridge, a VM or a phone
  //    hotspot share would leave via the physical NIC completely untouched by
  //    the egress chain while the machine is armed.
  line(std::string("\tchain ") + kNftFwdChainName + " {");
  line(std::string("\t\ttype filter hook forward priority ") +
       std::to_string(kFilterChainPriority) + "; policy " + policy + ";");
  line("");
  line("\t\tct state established,related counter accept");
  if (d.tun_named) {
    line("\t\toifname \"" + cfg.tun_name + "\" counter accept");
    line("\t\tiifname \"" + cfg.tun_name + "\" counter accept");
  }
  line("");
  // To a host the user sends around the VPN: forwarded traffic reaches it
  // through the sdk while a tunnel is up, so the floor lets it out too.
  if (!d.bypass_routes4.empty() || !d.bypass_routes6.empty()) {
    if (!d.bypass_routes4.empty()) {
      line("\t\t" + BypassHostsAcceptRule(/*ipv6=*/false, NftSetText(d.bypass_routes4)));
    }
    if (!d.bypass_routes6.empty()) {
      line("\t\t" + BypassHostsAcceptRule(/*ipv6=*/true, NftSetText(d.bypass_routes6)));
    }
    line("");
  }
  // The network's own devices are reached through the tunnel or not at all
  // (BridgeRoutesRefuseRule, TunnelPolicy.hpp): above the lan permits, forwarded too.
  if (!d.bridge_routes4.empty()) {
    line("\t\t" + BridgeRoutesRefuseRule(/*ipv6=*/false, NftSetText(d.bridge_routes4)));
  }
  if (!d.bridge_routes6.empty()) {
    line("\t\t" + BridgeRoutesRefuseRule(/*ipv6=*/true, NftSetText(d.bridge_routes6)));
  }

  if (d.block_v6) {
    line("\t\t" + LanAcceptRule(/*ipv6=*/true));
    line("\t\tmeta nfproto ipv6 counter drop");
    line("");
  }
  if (cfg.allow_lan) {
    line("\t\t" + LanAcceptRule(/*ipv6=*/false));
    line("");
  }
  if (cfg.floor) line("\t\tcounter drop");
  line("\t}");

  // -- 4. The excluded slice's source address. connect() looked the route up
  //    before the mark chain marked the packet, so the socket is bound to the
  //    tun's address; the mark re-routes the packet out of the physical
  //    interface but keeps that address (see EgressSocketMarker). Masquerade
  //    gives it the physical one. Only in the states that route into a tun.
  if (d.bypassing && d.tun_named) {
    line("");
    line(std::string("\tchain ") + kNftNatChainName + " {");
    line("\t\ttype nat hook postrouting priority " + std::to_string(kNatChainPriority) +
         "; policy accept;");
    line("\t\t" + ExcludeMasqueradeRule(cfg.tun_name));
    line("\t}");
  }

  // -- 5. Native DNS for what leaves outside the tunnel (owner decision
  //    2026-12-21): a bypassed query for a local stub or a tunnel resolver
  //    goes to the forwarder, which asks the native network's resolvers. In
  //    every installed state: under the armed floor it is also how an
  //    excluded app resolves at all.
  if (d.native_dns_redirect) {
    std::vector<std::string> targets4 = NativeDnsStubAddresses();
    targets4.insert(targets4.end(), d.resolvers.begin(), d.resolvers.end());
    line("");
    line(std::string("\tchain ") + kNftDnsChainName + " {");
    line("\t\ttype nat hook output priority " + std::to_string(kDnatChainPriority) +
         "; policy accept;");
    for (const bool tcp : {false, true}) {
      line("\t\t" + NativeDnsRedirectRule(/*ipv6=*/false, NftSetText(targets4), tcp,
                                           d.native_dns_port));
      if (cfg.native_dns_ipv6 && !d.resolvers6.empty()) {
        line("\t\t" + NativeDnsRedirectRule(/*ipv6=*/true, NftSetText(d.resolvers6), tcp,
                                             d.native_dns_port));
      }
    }
    line("\t}");
  }
  line("}");
  return s;
}

bool RulesetHasBlockFloor(const FilterConfig& cfg) {
  return cfg.state != FilterState::Off && cfg.floor;
}

bool RulesetBlocksIpv6(const FilterConfig& cfg) { return DeriveFilter(cfg).block_v6; }

bool RulesetPinsDns(const FilterConfig& cfg) { return DeriveFilter(cfg).dns_floor; }

bool RulesetOpensHelperDns(const FilterConfig& cfg) { return DeriveFilter(cfg).helper_dns; }

bool RulesetExcludesApps(const FilterConfig& cfg) { return !DeriveFilter(cfg).excluded.empty(); }

bool RulesetIncludesApps(const FilterConfig& cfg) { return DeriveFilter(cfg).include_mode; }

std::string ExcludeStateText(const FilterConfig& cfg) {
  const FilterDerived d = DeriveFilter(cfg);
  std::string text;
  for (const auto& excluded : d.excluded) text += excluded.path + "\n";
  if (d.include_mode) {
    text += std::string(kIncludeModeStateLine) + "\n";
    for (const auto& included : d.included) text += included.path + "\n";
  }
  return text;
}

bool RulesetRedirectsNativeDns(const FilterConfig& cfg) {
  return DeriveFilter(cfg).native_dns_redirect;
}

std::vector<std::string> RulesetBypassRoutes(const FilterConfig& cfg) {
  const FilterDerived d = DeriveFilter(cfg);
  std::vector<std::string> routes = d.bypass_routes4;
  routes.insert(routes.end(), d.bypass_routes6.begin(), d.bypass_routes6.end());
  return routes;
}

BridgeRoutes RoutesForBridge(const std::vector<std::string>& prefixes) {
  BridgeRoutes routes;
  DeriveBypassRoutes(prefixes, &routes.v4, &routes.v6);
  return routes;
}

std::vector<std::string> WithoutOwnAddresses(const std::vector<std::string>& prefixes,
                                             const std::vector<std::string>& own) {
  std::vector<std::string> kept;
  for (const auto& prefix : prefixes) {
    const auto route = ParseBypassRoute(prefix);
    if (!route) continue;
    bool ours = false;
    for (const auto& address : own) {
      const auto at = ParseBypassRoute(address);
      ours = ours || (at && BypassRouteCovers(*route, *at));
    }
    if (!ours) kept.push_back(prefix);
  }
  return kept;
}


// The log rides on urnw_probe's tun rule, so only a ruleset with a tun has it.
bool RulesetLogsWitness(const FilterConfig& cfg) {
  return cfg.witness_log && DeriveFilter(cfg).tun_named;
}

}  // namespace urnw
