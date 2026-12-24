// The local destinations stay off the tunnel in every mode, through the
// daemon's real route table and its real nftables ruleset.
//
// Each mode below is the FilterConfig TunnelHost::FilterConfigForLocked builds
// for it (LocalRoutesMatrix_ModesAreTheDaemonsConfigs reads that function),
// with the floor FloorForTransition answers, rendered by BuildNftRuleset
// (NftRuleset.cpp); its routes are CaptureV4Prefixes and CaptureV6Prefixes,
// what Tunnel::InstallRoutes puts in the capture table. A strict reader of the
// rules BuildNftRuleset emits then decides each probe packet: the first rule of
// the hook's chain that matches it, else the chain's policy. It refuses any
// word it does not know, so a new rule shape fails here instead of being
// misread.
//
// The modes: connected with the kill switch off and on, each with and without
// the per-app exclusion (urnetwork-exclude); a first connect (kill switch on
// and off: every connect is floored since 2026-12-18) and a reconnect from the
// armed floor, before and after the capture routes land; the kill
// switch holding with the tunnel down (armed); the kill switch off with the
// tunnel down (no table); provide-only (the provider-only device changes no
// route and no rule, ProvideLifecycle.hpp, and does not start under the armed
// floor); and before sign-in (no table, or the armed floor a crash-restart
// adopts, main.cpp). Linux has no Always-on before sign-in of its own: no
// session means no table, or that adopted floor.
//
// The probes: an address in every local destination of both families (the
// sdk's list, LocalDestinations.hpp), public destinations (documentation
// addresses) and the neighbors of each local range, the tunnel's DNS stand-ins
// (the sdk's defaults, 65.49.70.65 and 2001:db8::65:49:70:65), the resolvers
// that must not answer, and this daemon's own traffic, which must.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include "LocalDestinations.hpp"
#include "Tunnel.hpp"

#include <arpa/inet.h>

#include <array>
#include <cstdint>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

using urnw::FilterConfig;
using urnw::FilterState;
using urnw::testing::localroutes::kSdkExcludedV4;
using urnw::testing::localroutes::kSdkExcludedV6;

// The interfaces: the tun, the physical lan and loopback. "eth0" is a synthetic
// name; the ruleset never names the physical interface.
const std::string kTun = "urnet0";
const std::string kLan = "eth0";

// The tunnel's resolvers: the sdk's DNS stand-ins, which the device hands the
// daemon by default (connect DefaultDnsUpgradeMaskAddress and its v6 twin).
const std::string kDnsStandIn = "65.49.70.65";
const std::string kDnsStandInV6 = "2001:db8::65:49:70:65";

// ---- addresses ------------------------------------------------------------------

// A v4 or v6 address; a v4 address fills the first 4 bytes.
struct Address {
  bool ipv6 = false;
  std::array<std::uint8_t, 16> bytes{};
};

std::optional<Address> ParseAddress(const std::string& text) {
  Address address;
  if (::inet_pton(AF_INET, text.c_str(), address.bytes.data()) == 1) return address;
  address.ipv6 = true;
  if (::inet_pton(AF_INET6, text.c_str(), address.bytes.data()) == 1) return address;
  return std::nullopt;
}

// A literal from this file's tables; a typo fails the test that uses it.
Address Addr(const std::string& text) {
  const auto address = ParseAddress(text);
  if (!address) UR_FAIL("not an address: " + text);
  return address.value_or(Address{});
}

// A prefix; a bare address is a host prefix.
struct Prefix {
  Address address;
  int length = 0;
};

std::optional<Prefix> ParsePrefix(const std::string& text) {
  const size_t slash = text.find('/');
  const auto address = ParseAddress(text.substr(0, slash));
  if (!address) return std::nullopt;
  const int bits = address->ipv6 ? 128 : 32;
  Prefix prefix{*address, bits};
  if (slash != std::string::npos) {
    const std::string length = text.substr(slash + 1);
    if (length.empty() || length.size() > 3 ||
        length.find_first_not_of("0123456789") != std::string::npos) {
      return std::nullopt;
    }
    prefix.length = std::stoi(length);
    if (prefix.length > bits) return std::nullopt;
  }
  return prefix;
}

bool PrefixContains(const Prefix& prefix, const Address& address) {
  if (prefix.address.ipv6 != address.ipv6) return false;
  for (int bit = 0; bit < prefix.length; ++bit) {
    const int mask = 0x80 >> (bit % 8);
    if ((prefix.address.bytes[bit / 8] & mask) != (address.bytes[bit / 8] & mask)) return false;
  }
  return true;
}

// Two aligned prefixes overlap when one holds the other's network address.
bool PrefixesOverlap(const Prefix& a, const Prefix& b) {
  return PrefixContains(a, b.address) || PrefixContains(b, a.address);
}

// "a/n" for a prefix text, "a/32" or "a/128" for a bare address, so permit sets
// compare with the sdk's list.
std::string CanonicalPrefix(const std::string& text) {
  if (text.find('/') != std::string::npos) return text;
  const auto address = ParseAddress(text);
  return text + (address && address->ipv6 ? "/128" : "/32");
}

// ---- the routes -----------------------------------------------------------------

// Whether the capture routes claim the address.
bool Captured(const Address& address) {
  const auto& prefixes = address.ipv6 ? urnw::CaptureV6Prefixes() : urnw::CaptureV4Prefixes();
  for (const auto& text : prefixes) {
    const auto prefix = ParsePrefix(text);
    if (!prefix) {
      UR_FAIL("a capture prefix does not parse: " + text);
      continue;
    }
    if (PrefixContains(*prefix, address)) return true;
  }
  return false;
}

// The interface the kernel routes a packet to. The capture rule sends every
// unmarked packet to the capture table while the routes are installed; the
// daemon's own sockets (kEgressMark) and the per-app exclusion's (kBypassMark)
// route by main, around it, and main sends everything to the lan here.
std::string RoutedInterface(bool routes, std::uint32_t mark, const Address& destination) {
  if (routes && mark != urnw::kEgressMark && mark != urnw::kBypassMark && Captured(destination)) {
    return kTun;
  }
  return kLan;
}

// ---- packets and the ruleset ----------------------------------------------------

enum class Hook { Output, Input, Forward };

struct Packet {
  Address destination;
  Address source;
  std::string protocol;  // udp, tcp or igmp
  int sourcePort = 0;
  int destinationPort = 0;
  std::string outputInterface;
  std::string inputInterface;
  std::uint32_t mark = 0;
  // The sending socket's cgroup path; "" for an ordinary app.
  std::string cgroup;
  bool established = false;
  // A reply of a connection that came in (conntrack's reply direction), and
  // a packet with no connection at all.
  bool reply = false;
  bool untracked = false;
};

enum class Verdict { Accept, Drop, Reject };

const char* VerdictText(Verdict verdict) {
  switch (verdict) {
    case Verdict::Accept: return "accept";
    case Verdict::Drop: return "drop";
    case Verdict::Reject: return "reject";
  }
  return "?";
}

// One rule line as nft reads it: words, a quoted string as one word with its
// quotes, a `{ ... }` set as one word with its braces.
std::vector<std::string> RuleWords(const std::string& line) {
  std::vector<std::string> words;
  size_t i = 0;
  while (i < line.size()) {
    if (line[i] == ' ' || line[i] == '\t') {
      ++i;
      continue;
    }
    size_t end = i;
    if (line[i] == '"') {
      end = line.find('"', i + 1);
      end = end == std::string::npos ? line.size() : end + 1;
    } else if (line[i] == '{') {
      end = line.find('}', i);
      end = end == std::string::npos ? line.size() : end + 1;
    } else {
      while (end < line.size() && line[end] != ' ' && line[end] != '\t') ++end;
    }
    words.push_back(line.substr(i, end - i));
    i = end;
  }
  return words;
}

// The members of a set word ("{ a, b }"), or the word itself.
std::vector<std::string> SetMembers(const std::string& word) {
  if (word.empty() || word.front() != '{') return {word};
  std::vector<std::string> members;
  std::string member;
  for (const char c : word.substr(1, word.size() - 2)) {
    if (c == ',') {
      members.push_back(member);
      member.clear();
    } else if (c != ' ') {
      member += c;
    }
  }
  if (!member.empty()) members.push_back(member);
  return members;
}

std::string Unquoted(const std::string& word) {
  if (word.size() >= 2 && word.front() == '"' && word.back() == '"') {
    return word.substr(1, word.size() - 2);
  }
  return word;
}

// A rule, read: whether it matches the packet and its verdict, or why it could
// not be read.
struct RuleReading {
  bool matches = false;
  std::optional<Verdict> verdict;
  std::string error;
};

RuleReading ReadRule(const std::vector<std::string>& words, const Packet& packet) {
  RuleReading reading;
  bool matches = true;
  const auto fail = [&](const std::string& why) {
    RuleReading failed;
    failed.error = why;
    return failed;
  };
  const auto word = [&](size_t at) -> std::string { return at < words.size() ? words[at] : ""; };
  size_t i = 0;
  while (i < words.size()) {
    const std::string& w = words[i];
    if (w == "counter") {
      ++i;
    } else if (w == "accept" || w == "drop" || w == "reject") {
      if (i + 1 != words.size()) return fail("a verdict before the end of the rule");
      reading.verdict = w == "accept" ? Verdict::Accept
                        : w == "drop" ? Verdict::Drop
                                      : Verdict::Reject;
      ++i;
    } else if (w == "oifname" || w == "iifname") {
      const bool negated = word(i + 1) == "!=";
      const std::string name = Unquoted(word(i + 1 + (negated ? 1 : 0)));
      const std::string& actual = w == "oifname" ? packet.outputInterface : packet.inputInterface;
      matches = matches && ((actual == name) != negated);
      i += negated ? 3 : 2;
    } else if (w == "ip" || w == "ip6") {
      const bool familyMatches = packet.destination.ipv6 == (w == "ip6");
      const std::string field = word(i + 1);
      if (field == "daddr" || field == "saddr") {
        const Address& address = field == "daddr" ? packet.destination : packet.source;
        bool member = false;
        for (const auto& text : SetMembers(word(i + 2))) {
          const auto prefix = ParsePrefix(text);
          if (!prefix) return fail("not a prefix: " + text);
          if (prefix->address.ipv6 != (w == "ip6")) return fail("a prefix of the other family");
          member = member || PrefixContains(*prefix, address);
        }
        matches = matches && familyMatches && member;
      } else if (w == "ip" && field == "protocol") {
        matches = matches && familyMatches && packet.protocol == word(i + 2);
      } else {
        return fail("an unknown " + w + " field: " + field);
      }
      i += 3;
    } else if (w == "udp" || w == "tcp") {
      const std::string field = word(i + 1);
      if (field != "dport" && field != "sport") return fail("an unknown port field: " + field);
      const int port = field == "dport" ? packet.destinationPort : packet.sourcePort;
      bool member = false;
      for (const auto& text : SetMembers(word(i + 2))) {
        if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) {
          return fail("not a port: " + text);
        }
        member = member || std::stoi(text) == port;
      }
      matches = matches && packet.protocol == w && member;
      i += 3;
    } else if (w == "meta" && word(i + 1) == "mark") {
      const bool negated = word(i + 2) == "!=";
      const std::string text = word(i + 2 + (negated ? 1 : 0));
      if (text.rfind("0x", 0) != 0) return fail("not a mark: " + text);
      matches = matches && ((std::stoul(text, nullptr, 16) == packet.mark) != negated);
      i += negated ? 4 : 3;
    } else if (w == "meta" && word(i + 1) == "nfproto") {
      const std::string family = word(i + 2);
      if (family != "ipv6" && family != "ipv4") return fail("an unknown family: " + family);
      matches = matches && packet.destination.ipv6 == (family == "ipv6");
      i += 3;
    } else if (w == "socket" && word(i + 1) == "cgroupv2" && word(i + 2) == "level") {
      matches = matches && packet.cgroup == Unquoted(word(i + 4));
      i += 5;
    } else if (w == "ct" && word(i + 1) == "state" && word(i + 2) == "established,related") {
      matches = matches && packet.established;
      i += 3;
    } else {
      return fail("an unknown word: " + w);
    }
  }
  if (!reading.verdict) return fail("a rule without a verdict");
  reading.matches = matches;
  return reading;
}

// A filter chain of a rendered ruleset: its policy and its rule lines.
struct Chain {
  bool present = false;
  Verdict policy = Verdict::Accept;
  std::vector<std::string> rules;
};

// The chain named `name` in a BuildNftRuleset script; absent when the script
// installs no table (Off) or no such chain.
Chain ReadChain(const std::string& script, const std::string& name) {
  Chain chain;
  std::istringstream lines(script);
  std::string line;
  bool inside = false;
  bool typeRead = false;
  while (std::getline(lines, line)) {
    if (!inside) {
      if (line == "\tchain " + name + " {") {
        inside = true;
        chain.present = true;
      }
      continue;
    }
    if (line == "\t}") break;
    const size_t first = line.find_first_not_of('\t');
    if (first == std::string::npos) continue;
    const std::string text = line.substr(first);
    if (!typeRead) {
      typeRead = true;
      const size_t policy = text.find("policy ");
      if (text.rfind("type ", 0) != 0 || policy == std::string::npos) {
        UR_FAIL("chain " + name + " opens without its type and policy: " + text);
        continue;
      }
      chain.policy = text.compare(policy, 13, "policy accept") == 0 ? Verdict::Accept
                     : text.compare(policy, 11, "policy drop") == 0 ? Verdict::Drop
                                                                    : Verdict::Reject;
      continue;
    }
    chain.rules.push_back(text);
  }
  return chain;
}

// The verdict of the ruleset for a packet at a hook, and the rule that gave it
// ("policy" when none matched, "no table" when the script installs nothing).
struct Decision {
  Verdict verdict = Verdict::Accept;
  std::string rule;
};

Decision Decide(const std::string& script, Hook hook, const Packet& packet) {
  const char* name = hook == Hook::Output  ? urnw::kNftOutChainName
                     : hook == Hook::Input ? urnw::kNftInChainName
                                           : urnw::kNftFwdChainName;
  const Chain chain = ReadChain(script, name);
  if (!chain.present) {
    if (script.find("\ttable inet ") != std::string::npos ||
        script.find("table inet urnetwork {") != std::string::npos) {
      UR_FAIL(std::string("the ruleset has a table but no ") + name + " chain");
    }
    return Decision{Verdict::Accept, "no table"};
  }
  for (const auto& rule : chain.rules) {
    const RuleReading reading = ReadRule(RuleWords(rule), packet);
    if (!reading.error.empty()) {
      UR_FAIL("cannot read the rule \"" + rule + "\": " + reading.error);
      return Decision{Verdict::Drop, rule};
    }
    if (reading.matches) return Decision{*reading.verdict, rule};
  }
  return Decision{chain.policy, "policy"};
}

// ---- the modes ------------------------------------------------------------------

struct Mode {
  const char* name;
  // The state the daemon comes from, and the one it installs (Off: no table).
  FilterState previous;
  FilterState state;
  bool killSwitch;
  // The tun exists, with its resolvers and the DNS it took over.
  bool tunnel;
  // The capture routes are installed.
  bool routes;
  // A urnetwork-exclude slice exists for the tunnel's owner.
  bool exclusion;
};

const std::vector<Mode>& Modes() {
  static const std::vector<Mode> modes = {
      {"connected", FilterState::Connecting, FilterState::Connected, false, true, true, false},
      {"connected, kill switch on", FilterState::Connecting, FilterState::Connected, true, true,
       true, false},
      {"connected, per-app exclusion", FilterState::Connecting, FilterState::Connected, false,
       true, true, true},
      {"connected, kill switch on, per-app exclusion", FilterState::Connecting,
       FilterState::Connected, true, true, true, true},
      {"first connect, before the routes", FilterState::Off, FilterState::Connecting, true, false,
       false, false},
      {"first connect, the routes landed", FilterState::Off, FilterState::Connecting, true, false,
       true, false},
      // Since 2026-12-18 a first connect is floored with the kill switch off
      // too (capture starts at Connect), and so is the app's connect hold
      // while its start gate reads the balance (the same ruleset, no routes).
      {"first connect, kill switch off, before the routes", FilterState::Off,
       FilterState::Connecting, false, false, false, false},
      {"first connect, kill switch off, the routes landed, per-app exclusion", FilterState::Off,
       FilterState::Connecting, false, false, true, true},
      {"reconnect from the armed floor, before the routes", FilterState::Armed,
       FilterState::Connecting, true, false, false, false},
      {"reconnect from the armed floor, the routes landed, per-app exclusion",
       FilterState::Armed, FilterState::Connecting, true, false, true, true},
      {"kill switch on, tunnel down", FilterState::Connected, FilterState::Armed, true, false,
       false, false},
      {"kill switch on, tunnel down, per-app exclusion", FilterState::Connected,
       FilterState::Armed, true, false, false, true},
      {"kill switch off, tunnel down", FilterState::Connected, FilterState::Off, false, false,
       false, false},
      {"provide only", FilterState::Off, FilterState::Off, false, false, false, false},
      {"before sign-in", FilterState::Off, FilterState::Off, false, false, false, false},
      {"before sign-in, the armed floor adopted after a crash", FilterState::Off,
       FilterState::Armed, true, false, false, false},
  };
  return modes;
}

urnw::CgroupRef Cgroup(const std::string& path, int level) {
  urnw::CgroupRef ref;
  ref.valid = true;
  ref.path = path;
  ref.level = level;
  return ref;
}

const std::string kDaemonCgroup = "system.slice/urnetworkd.service";
const std::string kResolvedCgroup = "system.slice/systemd-resolved.service";
const std::string kExcludeSlice =
    "user.slice/user-1000.slice/user@1000.service/app.slice/urnetwork-exclude.slice";

// The FilterConfig TunnelHost::FilterConfigForLocked builds for a mode, with the
// floor FloorForTransition answers, as ApplyFilterLocked asks it.
FilterConfig ConfigFor(const Mode& mode) {
  FilterConfig cfg;
  cfg.state = mode.state;
  cfg.floor = urnw::FloorForTransition(mode.previous, mode.state, mode.killSwitch,
                                       /*cgroupMatch=*/true);
  cfg.cgroup = Cgroup(kDaemonCgroup, 2);
  cfg.socket_mark_proven = true;
  cfg.cgroup_socket_match_supported = true;
  cfg.block_ipv6 = true;
  cfg.block_offtunnel_dns = false;
  if (mode.state == FilterState::Connecting || mode.state == FilterState::Connected) {
    cfg.tun_name = kTun;
  }
  if (mode.tunnel) {
    cfg.tunnel_resolvers = {kDnsStandIn, kDnsStandInV6};
    cfg.block_offtunnel_dns = true;
  }
  if (mode.state == FilterState::Connecting && cfg.floor) {
    cfg.dns_helper_cgroups = {Cgroup(kResolvedCgroup, 2)};
  }
  if (mode.state != FilterState::Off && mode.exclusion) {
    cfg.exclude_cgroups = {Cgroup(kExcludeSlice, 5)};
  }
  return cfg;
}

std::string Script(const Mode& mode) {
  if (mode.state == FilterState::Off) return urnw::BuildNftRuleset(FilterConfig{});
  return urnw::BuildNftRuleset(ConfigFor(mode));
}

bool Floored(const Mode& mode) {
  return mode.state != FilterState::Off &&
         urnw::FloorForTransition(mode.previous, mode.state, mode.killSwitch,
                                  /*cgroupMatch=*/true);
}

// The DNS floor: connected, the tun named, DNS taken over and a resolver kept.
bool DnsFloored(const Mode& mode) { return mode.state == FilterState::Connected && mode.tunnel; }

// The armed name floor: the floor with no DNS floor to pin a resolver, armed
// and a reconnect from armed (owner decision 2026-12-05: block them, like
// Windows).
bool ArmedNamesFloored(const Mode& mode) {
  return Floored(mode) &&
         (mode.state == FilterState::Armed || mode.state == FilterState::Connecting);
}

// An ordinary app's packet to `destination`, routed as the kernel routes it.
Packet Outgoing(const Mode& mode, const std::string& destination, const std::string& protocol,
                int port) {
  Packet packet;
  packet.destination = Addr(destination);
  packet.source = Addr(packet.destination.ipv6 ? "fd00::50" : "192.168.1.50");
  packet.protocol = protocol;
  packet.sourcePort = 40000;
  packet.destinationPort = port;
  packet.outputInterface = RoutedInterface(mode.routes, 0, packet.destination);
  return packet;
}

// The same from the per-app exclusion's slice: marked by urnw_mark_out, routed
// by main.
Packet ExcludedOutgoing(const Mode& mode, const std::string& destination,
                        const std::string& protocol, int port) {
  Packet packet = Outgoing(mode, destination, protocol, port);
  packet.mark = urnw::kBypassMark;
  packet.cgroup = kExcludeSlice;
  packet.outputInterface = RoutedInterface(mode.routes, packet.mark, packet.destination);
  return packet;
}

// The daemon's own packet: from its cgroup, or, when the socket lookup misses
// in the output hook, by its mark alone (urnw_out's fallback). Either way it
// routes by main, around the capture table, to the lan.
Packet DaemonOutgoing(const Mode& mode, const std::string& destination,
                      const std::string& protocol, int port, bool byCgroup) {
  Packet packet = Outgoing(mode, destination, protocol, port);
  packet.cgroup = byCgroup ? kDaemonCgroup : "";
  packet.mark = byCgroup ? 0 : urnw::kEgressMark;
  packet.outputInterface = kLan;
  return packet;
}

// A packet from `source` on the lan to this machine (or to a group it joined).
Packet Incoming(const std::string& source, const std::string& destination,
                const std::string& protocol, int port) {
  Packet packet;
  packet.source = Addr(source);
  packet.destination = Addr(destination);
  packet.protocol = protocol;
  packet.sourcePort = 40000;
  packet.destinationPort = port;
  packet.inputInterface = kLan;
  return packet;
}

std::string Describe(const Mode& mode, const std::string& what, const Decision& decision) {
  return std::string(mode.name) + ": " + what + " -> " + VerdictText(decision.verdict) + " by \"" +
         decision.rule + "\"";
}

void ExpectVerdict(const Mode& mode, const std::string& script, Hook hook, const Packet& packet,
                   Verdict want, const std::string& what) {
  const Decision decision = Decide(script, hook, packet);
  if (decision.verdict != want) {
    UR_FAIL(Describe(mode, what, decision) + ", want " + VerdictText(want));
  }
}

// An address in every local destination of both families: the router of a home
// lan, the shared address space, a self-assigned link and the cloud metadata
// address, the mdns and ssdp groups, the all-hosts and all-nodes groups and the
// broadcast address.
const char* const kLocalProbes[] = {
    "10.0.0.1",        "172.16.0.1",      "172.31.255.254",  "192.168.1.1",
    "100.64.0.1",      "100.127.255.254", "169.254.1.1",     "169.254.169.254",
    "169.254.255.255", "224.0.0.1",       "224.0.0.251",     "239.255.255.250",
    "255.255.255.255", "fe80::1",         "fd00::1",         "fc00::1",
    "ff02::1",         "ff02::fb",        "ff05::1:3",
};

// Public destinations (documentation addresses) and the neighbors of the local
// ranges, which the tunnel captures.
const char* const kPublicProbes[] = {
    "192.0.2.1",       "198.51.100.1",    "203.0.113.1",     "9.255.255.255",
    "11.0.0.0",        "100.63.255.255",  "100.128.0.0",     "169.253.255.255",
    "169.255.0.0",     "172.15.255.255",  "172.32.0.0",      "192.167.255.255",
    "192.169.0.0",     "223.255.255.255", "240.0.0.1",       "255.255.255.254",
    "2001:db8::1",     "2001:db8:ffff::1", "fec0::1",        "fbff:ffff::1",
};

// The discovery queries the owner allowed on the lan (2026-12-05): mdns and
// llmnr, to their link-local groups.
struct Discovery {
  const char* group;
  int port;
};
const Discovery kDiscoveryQueries[] = {
    {"224.0.0.251", 5353}, {"ff02::fb", 5353}, {"224.0.0.252", 5355}, {"ff02::1:3", 5355}};

// Resolvers that are not the tunnel's: the lan router's, a public one, and their
// v6 twins.
const char* const kOtherResolvers[] = {"192.168.1.1", "198.51.100.53", "fd00::53",
                                       "2001:db8::53"};

std::string ReadSource(const std::string& name) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + name, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

// The body of the function whose definition starts with `signature`, or "".
std::string FunctionBody(const std::string& source, const std::string& signature) {
  const size_t at = source.find(signature);
  if (at == std::string::npos) return std::string();
  const size_t open = source.find('{', at + signature.size() - 1);
  if (open == std::string::npos) return std::string();
  int depth = 0;
  for (size_t i = open; i < source.size(); ++i) {
    if (source[i] == '{') ++depth;
    if (source[i] == '}' && --depth == 0) return source.substr(open, i - open + 1);
  }
  return std::string();
}

bool Contains(const std::string& text, const std::string& needle) {
  return text.find(needle) != std::string::npos;
}

// The members of every rule in `chain` of the exact form `<family> <field> X
// counter accept`: the lan permit a chain holds for that family and direction.
std::set<std::string> PermitMembers(const Chain& chain, const std::string& family,
                                    const std::string& field) {
  std::set<std::string> members;
  for (const auto& rule : chain.rules) {
    const auto words = RuleWords(rule);
    if (words.size() == 5 && words[0] == family && words[1] == field && words[3] == "counter" &&
        words[4] == "accept") {
      for (const auto& member : SetMembers(words[2])) members.insert(CanonicalPrefix(member));
    }
  }
  return members;
}

std::string Joined(const std::set<std::string>& values) {
  std::string text;
  for (const auto& value : values) {
    if (!text.empty()) text += ", ";
    text += value;
  }
  return text;
}

}  // namespace

// ---- the modes are the daemon's ---------------------------------------------------

// ConfigFor builds each mode as the daemon does: TunnelHost::FilterConfigForLocked
// sets these fields this way, ApplyFilterLocked asks FloorForTransition for the
// floor, the provider-only device does not start under the armed floor and
// changes no rule, and a crash-restart adopts the armed floor before anyone
// signs in.
UR_TEST(LocalRoutesMatrix_ModesAreTheDaemonsConfigs) {
  const std::string host = ReadSource("daemon/TunnelHost.cpp");
  const std::string build = FunctionBody(
      host, "FilterConfig TunnelHost::FilterConfigForLocked(FilterState state, bool floor,");
  if (build.empty()) {
    UR_FAIL("could not read TunnelHost::FilterConfigForLocked");
    return;
  }
  const char* const fields[] = {
      "cfg.state = state;",
      "cfg.floor = floor;",
      "cfg.block_ipv6 = true;",
      "cfg.block_offtunnel_dns = false;",
      "if (state == FilterState::Connecting || state == FilterState::Connected) {",
      "cfg.tun_name = tunnel_ ? tunnel_->name() : PlannedTunName();",
      "if (tunnel_ != nullptr) {",
      "cfg.tunnel_resolvers = tunnel_->resolvers();",
      "cfg.block_offtunnel_dns = tunnel_->report().dns_applied;",
      "if (state == FilterState::Connecting && floor) {",
      "cfg.dns_helper_cgroups = DnsHelperCgroupsV2();",
      "if (state != FilterState::Off) {",
      "if (slice.valid) cfg.exclude_cgroups.push_back(slice);",
  };
  size_t at = 0;
  for (const char* field : fields) {
    const size_t next = build.find(field, at);
    if (next == std::string::npos) {
      UR_FAIL(std::string("FilterConfigForLocked no longer has, in order: ") + field);
      return;
    }
    at = next + 1;
  }
  UR_EXPECT_TRUE_MSG("allow_lan keeps its default",
                     !Contains(build, "allow_lan") && FilterConfig().allow_lan);
  const std::string apply = FunctionBody(
      host, "bool TunnelHost::ApplyFilterLocked(FilterState next, std::string* error) {");
  // Its input is the kill switch or a held session (owner rule 2026-12-16;
  // TunnelHost heldForReconnect_): a restart the daemon or the app begins by
  // itself blocks as the kill switch does. And the socket-cgroup match the
  // bring-up probed, which every mode here has (ConfigFor).
  UR_EXPECT_TRUE_MSG("ApplyFilterLocked asks FloorForTransition",
                     Contains(apply, "FloorForTransition(filter_.state(), next,") &&
                         Contains(apply, "killSwitchRequested_.load() || "
                                         "heldForReconnect_.load(),") &&
                         Contains(apply, "cgroupSocketMatchSupported_);"));
  const std::string provider = FunctionBody(host, "TunnelHost::StartProvider(");
  // Since 2026-12-16 (owner decisions, fourth round) providing keeps working
  // under the armed floor (lockdown), through the floor's daemon permit; only a
  // held session's reconnect refuses it.
  UR_EXPECT_TRUE_MSG("the provider-only device runs under the armed floor",
                     !Contains(provider, "if (filter_.state() == FilterState::Armed) {") &&
                         Contains(provider, "if (heldForReconnect_.load()) {"));
  UR_EXPECT_TRUE_MSG("the provider-only device installs no rule and no route",
                     !provider.empty() && !Contains(provider, "ApplyFilterLocked(") &&
                         !Contains(provider, "InstallFilterLocked(") &&
                         !Contains(provider, "Tunnel::Open("));
  UR_EXPECT_TRUE_MSG("a crash-restart adopts the armed floor at startup",
                     Contains(ReadSource("daemon/main.cpp"),
                              "if (sweptArmedFloor) tunnel.AdoptArmedFloor();"));
}

// ---- the matrix ------------------------------------------------------------------

// In every mode an address in every local destination, of both families, is left
// to the lan by the routes and passes the firewall there, out from an ordinary
// app and from the per-app exclusion, and in from the lan, the cloud metadata
// address included.
UR_TEST(LocalRoutesMatrix_LocalDestinationsReachTheLanInEveryMode) {
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    for (const char* probe : kLocalProbes) {
      const Address address = Addr(probe);
      if (Captured(address)) UR_FAIL(std::string(mode.name) + ": the routes capture " + probe);
      const Packet out = Outgoing(mode, probe, "udp", 9);
      if (out.outputInterface != kLan) {
        UR_FAIL(std::string(mode.name) + ": " + probe + " is routed to " + out.outputInterface);
      }
      ExpectVerdict(mode, script, Hook::Output, out, Verdict::Accept,
                    std::string("udp to ") + probe + " on the lan");
      if (mode.exclusion) {
        ExpectVerdict(mode, script, Hook::Output, ExcludedOutgoing(mode, probe, "udp", 9),
                      Verdict::Accept, std::string("the excluded app's udp to ") + probe);
      }
      // the lan forwards to it too: a bridge, a vm or a hotspot share
      Packet forwarded = out;
      forwarded.inputInterface = "virbr0";
      ExpectVerdict(mode, script, Hook::Forward, forwarded, Verdict::Accept,
                    std::string("forwarded udp to ") + probe);
    }
    // in from the lan, from a unicast local address of each range
    const char* const sources[] = {"10.0.0.1",    "172.16.0.1", "192.168.1.1", "100.64.0.1",
                                   "169.254.1.1", "fe80::1",    "fd00::1"};
    for (const char* source : sources) {
      const bool ipv6 = Addr(source).ipv6;
      ExpectVerdict(mode, script, Hook::Input,
                    Incoming(source, ipv6 ? "fd00::50" : "192.168.1.50", "tcp", 8080),
                    Verdict::Accept, std::string("tcp from ") + source);
    }
    // and to the groups this machine joined
    ExpectVerdict(mode, script, Hook::Input,
                  Incoming("192.168.1.20", "239.255.255.250", "udp", 1900), Verdict::Accept,
                  "ssdp from the lan");
    ExpectVerdict(mode, script, Hook::Input, Incoming("fe80::20", "ff02::fb", "udp", 5353),
                  Verdict::Accept, "mdns from a link-local neighbor");
  }
}

// In every mode with the capture routes the default route still takes every
// public destination (and every neighbor of a local range) into the tunnel, and
// the firewall passes it there; under the kill switch's floor the same packet
// is refused off the tun. Off-tunnel v6 is refused in every installed state,
// the floor or not.
UR_TEST(LocalRoutesMatrix_PublicDestinationsStayInTheTunnel) {
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    for (const char* probe : kPublicProbes) {
      const Address address = Addr(probe);
      if (!Captured(address)) UR_FAIL(std::string("the routes no longer capture ") + probe);
      if (mode.routes) {
        const Packet out = Outgoing(mode, probe, "tcp", 443);
        if (out.outputInterface != kTun) {
          UR_FAIL(std::string(mode.name) + ": " + probe + " is routed to " + out.outputInterface);
        }
        ExpectVerdict(mode, script, Hook::Output, out, Verdict::Accept,
                      std::string("tcp to ") + probe + " by the tun");
      }
      Packet aside = Outgoing(mode, probe, "tcp", 443);
      aside.outputInterface = kLan;
      if (Floored(mode) || (address.ipv6 && mode.state != FilterState::Off)) {
        ExpectVerdict(mode, script, Hook::Output, aside, Verdict::Reject,
                      std::string("tcp to ") + probe + " off the tun");
      }
    }
  }
}

// The user's SMTP while a connect is in flight (owner decision 2026-12-18,
// "Hold port 25 everywhere"). The floor every connect now holds the user's
// traffic with refuses IPv4 port 25 off the tun with the kill switch on or
// off, like any other port, until the tunnel has its destination; once
// connected the safety policy sends port 25 on the ordinary route from inside
// the tunnel. v6 port 25 stays refused off the tun in every installed state.
UR_TEST(LocalRoutesMatrix_SmtpIsHeldWhileConnecting) {
  int connectingOffModes = 0;
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    const bool connectingSwitchOff =
        mode.state == FilterState::Connecting && Floored(mode) && !mode.killSwitch;
    if (connectingSwitchOff) ++connectingOffModes;
    for (const char* probe : {"192.0.2.25", "198.51.100.25"}) {
      // before the routes, or a flow that leaves around them
      Packet smtp = Outgoing(mode, probe, "tcp", 25);
      smtp.outputInterface = kLan;
      const std::string what = std::string("tcp :25 to ") + probe + " off the tun";
      if (Floored(mode)) {
        ExpectVerdict(mode, script, Hook::Output, smtp, Verdict::Reject, what);
      }
      Packet submission = Outgoing(mode, probe, "tcp", 587);
      submission.outputInterface = kLan;
      if (Floored(mode)) {
        ExpectVerdict(mode, script, Hook::Output, submission, Verdict::Reject,
                      std::string("tcp :587 to ") + probe + " off the tun");
      }
      // forwarded (a vm, a bridge) is not the user's own SMTP: held
      Packet forwarded = smtp;
      forwarded.inputInterface = "virbr0";
      if (Floored(mode)) {
        ExpectVerdict(mode, script, Hook::Forward, forwarded, Verdict::Drop,
                      std::string("forwarded tcp :25 to ") + probe);
      }
    }
    Packet smtp6 = Outgoing(mode, "2001:db8::25", "tcp", 25);
    smtp6.outputInterface = kLan;
    if (mode.state != FilterState::Off) {
      ExpectVerdict(mode, script, Hook::Output, smtp6, Verdict::Reject,
                    "tcp :25 to 2001:db8::25 off the tun");
    }
  }
  UR_EXPECT_TRUE_MSG("the matrix has connects with the kill switch off", connectingOffModes >= 2);
}

// The app's own process leaves outside the tunnel in EVERY mode (parity P20,
// GuiExemption.hpp): the GUI's sockets are born in its own scope carrying the
// daemon's egress mark (the sock_create program the daemon attaches there), so
// they route by main, around the capture table, and the mark's permit at the
// top of urnw_out takes them above the DNS floor, the armed name floor, the
// off-tunnel v6 block and the kill-switch floor. Its API (documentation
// addresses), its own DNS to the lan's resolver and to a public one (connect's
// marked resolver, egress_resolver_linux.go), in both families. The SAME
// packets from the same scope without the mark (a GUI the daemon did not
// exempt, or a program it started there by itself, which ExternalLaunch never
// does) are an ordinary app's: wherever the routes capture or a floor holds,
// they never leave by the lan.
UR_TEST(LocalRoutesMatrix_TheGuisOwnTrafficLeavesInEveryMode) {
  const std::string kGuiScope =
      "user.slice/user-1000.slice/user@1000.service/urnetwork.slice/urnetwork-gui-4242.scope";
  const struct {
    const char* destination;
    const char* protocol;
    int port;
  } own[] = {
      {"192.0.2.10", "tcp", 443},   {"2001:db8::10", "tcp", 443}, {"192.168.1.1", "udp", 53},
      {"192.168.1.1", "tcp", 53},   {"1.1.1.1", "udp", 53},       {"2001:4860:4860::8888", "udp", 53},
  };
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    for (const auto& probe : own) {
      Packet marked = Outgoing(mode, probe.destination, probe.protocol, probe.port);
      marked.cgroup = kGuiScope;
      marked.mark = urnw::kEgressMark;
      marked.outputInterface = RoutedInterface(mode.routes, marked.mark, marked.destination);
      const std::string what = std::string("the app's own ") + probe.protocol + " :" +
                               std::to_string(probe.port) + " to " + probe.destination;
      if (marked.outputInterface != kLan) {
        UR_FAIL(std::string(mode.name) + ": " + what + " is routed to " + marked.outputInterface);
      }
      const Decision decision = Decide(script, Hook::Output, marked);
      if (decision.verdict != Verdict::Accept) {
        UR_FAIL(Describe(mode, what, decision) + ", want accept");
      } else if (mode.state != FilterState::Off && decision.rule.rfind("meta mark", 0) != 0) {
        UR_FAIL(Describe(mode, what, decision) + ", want the egress mark's permit");
      }
      Packet unmarked = Outgoing(mode, probe.destination, probe.protocol, probe.port);
      unmarked.cgroup = kGuiScope;
      if (mode.routes || Floored(mode)) {
        const bool leavesByLan = unmarked.outputInterface == kLan &&
                                 Decide(script, Hook::Output, unmarked).verdict == Verdict::Accept;
        const bool lanDestination = std::string(probe.destination).rfind("192.168.", 0) == 0;
        if (leavesByLan && !lanDestination) {
          UR_FAIL(std::string(mode.name) + ": unmarked from the app's scope, " + what +
                  " leaves by the lan");
        }
      }
    }
  }
}

// With the tunnel up its resolvers answer: the stand-ins are captured, and their
// queries pass by the tun.
UR_TEST(LocalRoutesMatrix_DnsGoesToTheTunnelResolver) {
  for (const Mode& mode : Modes()) {
    if (!mode.tunnel) continue;
    const std::string script = Script(mode);
    for (const std::string& resolver : {kDnsStandIn, kDnsStandInV6}) {
      for (const char* protocol : {"udp", "tcp"}) {
        const Packet query = Outgoing(mode, resolver, protocol, 53);
        if (query.outputInterface != kTun) {
          UR_FAIL(std::string(mode.name) + ": the resolver " + resolver + " is routed to " +
                  query.outputInterface);
        }
        ExpectVerdict(mode, script, Hook::Output, query, Verdict::Accept,
                      std::string(protocol) + " :53 to the tunnel resolver " + resolver);
      }
    }
  }
}

// The app's own connection still works while armed or connecting, the kill
// switch's floors included: this daemon's resolver traffic to a resolver on the
// lan and to the tunnel's stand-ins, and its connects to the platform
// (documentation addresses here), from its cgroup and by its mark alone, pass
// through the exemption at the top of urnw_out; and a reconnect from armed
// resolves through the resolver helper's permit (systemd-resolved's cgroup).
UR_TEST(LocalRoutesMatrix_TheAppsOwnConnectionPassesArmedAndConnecting) {
  for (const Mode& mode : Modes()) {
    if (mode.state != FilterState::Armed && mode.state != FilterState::Connecting) continue;
    const std::string script = Script(mode);
    const struct {
      const char* destination;
      const char* protocol;
      int port;
    } own[] = {
        {"192.168.1.1", "udp", 53},           {"192.168.1.1", "tcp", 53},
        {"65.49.70.65", "udp", 53},           {"65.49.70.65", "tcp", 53},
        {"2001:db8::65:49:70:65", "udp", 53}, {"fd00::53", "udp", 53},
        {"192.0.2.1", "tcp", 443},            {"2001:db8::1", "tcp", 443},
    };
    for (const bool byCgroup : {true, false}) {
      for (const auto& packet : own) {
        const Packet out =
            DaemonOutgoing(mode, packet.destination, packet.protocol, packet.port, byCgroup);
        const std::string what = std::string(byCgroup ? "the daemon's " : "the daemon's marked ") +
                                 packet.protocol + " :" + std::to_string(packet.port) + " to " +
                                 packet.destination;
        const Decision decision = Decide(script, Hook::Output, out);
        if (decision.verdict != Verdict::Accept) {
          UR_FAIL(Describe(mode, what, decision) + ", want accept");
        } else if (decision.rule.rfind(byCgroup ? "socket cgroupv2" : "meta mark", 0) != 0) {
          UR_FAIL(Describe(mode, what, decision) + ", want the daemon's exemption");
        }
      }
    }
    if (mode.state == FilterState::Connecting && Floored(mode)) {
      for (const char* resolver : {"192.168.1.1", "198.51.100.53"}) {
        for (const char* protocol : {"udp", "tcp"}) {
          Packet helper = Outgoing(mode, resolver, protocol, 53);
          helper.cgroup = kResolvedCgroup;
          helper.outputInterface = kLan;
          const Decision decision = Decide(script, Hook::Output, helper);
          const std::string what =
              std::string("the resolver helper's ") + protocol + " :53 to " + resolver;
          if (decision.verdict != Verdict::Accept) {
            UR_FAIL(Describe(mode, what, decision) + ", want accept");
          } else if (decision.rule.find(kResolvedCgroup) == std::string::npos) {
            UR_FAIL(Describe(mode, what, decision) + ", want the helper's permit");
          }
        }
      }
    }
  }
}

// ---- local discovery ---------------------------------------------------------------

// The owner's decision of 2026-12-05: mdns and llmnr reach the lan in every mode,
// the kill switch included, as on iOS, macOS and Android. Each query to its
// group is left to the lan by the routes and passes the firewall there. Before,
// the connected states' DNS floor dropped all of 5353 and 5355.
UR_TEST(LocalDiscovery_MdnsAndLlmnrReachTheLanInEveryMode) {
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    for (const Discovery& query : kDiscoveryQueries) {
      const Packet out = Outgoing(mode, query.group, "udp", query.port);
      if (out.outputInterface != kLan) {
        UR_FAIL(std::string(mode.name) + ": " + query.group + " is routed to " +
                out.outputInterface);
      }
      ExpectVerdict(mode, script, Hook::Output, out, Verdict::Accept,
                    std::string("udp :") + std::to_string(query.port) + " to " + query.group);
    }
  }
}

// Only the queries to the groups pass the DNS floor: 5353 and 5355 to anyone
// else, llmnr by tcp, and the groups by the tun stay dropped.
UR_TEST(LocalDiscovery_OnlyTheGroupsPassTheDnsFloor) {
  for (const Mode& mode : Modes()) {
    if (!DnsFloored(mode)) continue;
    const std::string script = Script(mode);
    const struct {
      const char* destination;
      const char* protocol;
      int port;
    } others[] = {
        {"192.168.1.20", "udp", 5353}, {"192.168.1.20", "udp", 5355},
        {"192.168.1.20", "tcp", 5355}, {"fe80::20", "udp", 5353},
        {"fd00::20", "udp", 5355},     {"198.51.100.1", "udp", 5353},
    };
    for (const auto& other : others) {
      ExpectVerdict(mode, script, Hook::Output,
                    Outgoing(mode, other.destination, other.protocol, other.port), Verdict::Drop,
                    std::string(other.protocol) + " :" + std::to_string(other.port) + " to " +
                        other.destination);
    }
    for (const Discovery& query : kDiscoveryQueries) {
      Packet byTheTun = Outgoing(mode, query.group, "udp", query.port);
      byTheTun.outputInterface = kTun;
      ExpectVerdict(mode, script, Hook::Output, byTheTun, Verdict::Drop,
                    std::string("udp :") + std::to_string(query.port) + " to " + query.group +
                        " by the tun");
    }
  }
}

// NetBIOS stays blocked under every floor that closes the name channels: the
// Connected DNS floor and the armed name floor (armed, a reconnect from armed).
// Its name service, datagrams and session, to a host on the lan, in the
// shared address space and to the broadcast address. Floorless states block
// nothing.
UR_TEST(LocalDiscovery_NetbiosStaysBlocked) {
  for (const Mode& mode : Modes()) {
    if (!DnsFloored(mode) && !ArmedNamesFloored(mode)) continue;
    const std::string script = Script(mode);
    const struct {
      const char* destination;
      const char* protocol;
      int port;
    } netbios[] = {
        {"192.168.1.20", "udp", 137},    {"192.168.1.20", "udp", 138},
        {"192.168.1.20", "tcp", 139},    {"255.255.255.255", "udp", 137},
        {"255.255.255.255", "udp", 138}, {"100.64.0.20", "udp", 137},
        {"fd00::20", "udp", 137},        {"fd00::20", "tcp", 139},
    };
    for (const auto& packet : netbios) {
      ExpectVerdict(mode, script, Hook::Output,
                    Outgoing(mode, packet.destination, packet.protocol, packet.port),
                    Verdict::Drop,
                    std::string("netbios ") + packet.protocol + " :" +
                        std::to_string(packet.port) + " to " + packet.destination);
    }
  }
}

// Under the Connected DNS floor unicast DNS reaches no resolver but the
// tunnel's: not the lan router's, not a public one, by whichever interface it
// is sent, and not DNS over TLS either. Under the armed name floor (armed, a
// reconnect from armed) no resolver is pinned and :53 to any of them is refused
// off the tun; what the routes send into the tun goes to the tunnel's resolver
// (LocalRoutesRegression_TheArmedFloorRefusesLanDnsAndNetbios). DNS over TLS
// there was not part of the owner's decision and is left as it was. The
// per-app exclusion's own traffic is the exception by design: that slice
// leaves the tunnel whole, above every block.
UR_TEST(LocalDiscovery_UnicastDnsToAnyOtherResolverStaysBlocked) {
  for (const Mode& mode : Modes()) {
    if (!DnsFloored(mode) && !ArmedNamesFloored(mode)) continue;
    const std::string script = Script(mode);
    const std::vector<int> ports =
        DnsFloored(mode) ? std::vector<int>{53, 853} : std::vector<int>{53};
    for (const char* resolver : kOtherResolvers) {
      for (const char* protocol : {"udp", "tcp"}) {
        for (const int port : ports) {
          Packet query = Outgoing(mode, resolver, protocol, port);
          const std::string what = std::string(protocol) + " :" + std::to_string(port) + " to " +
                                   resolver;
          if (DnsFloored(mode)) {
            ExpectVerdict(mode, script, Hook::Output, query, Verdict::Reject, what);
            query.outputInterface = query.outputInterface == kTun ? kLan : kTun;
            ExpectVerdict(mode, script, Hook::Output, query, Verdict::Reject,
                          what + " by the other interface");
          } else {
            query.outputInterface = kLan;
            ExpectVerdict(mode, script, Hook::Output, query, Verdict::Reject,
                          what + " off the tun");
          }
        }
      }
      if (mode.exclusion) {
        ExpectVerdict(mode, script, Hook::Output, ExcludedOutgoing(mode, resolver, "udp", 53),
                      Verdict::Accept, std::string("the excluded app's udp :53 to ") + resolver);
      }
    }
  }
}

// ---- the regressions ---------------------------------------------------------------

// Before 2026-12-05 the capture routes took link-local, multicast and the
// limited broadcast address into the tunnel, so a self-assigned link, mdns and
// ssdp discovery and broadcasts stopped working while connected.
UR_TEST(LocalRoutesRegression_LinkLocalMulticastAndBroadcastAreNotCaptured) {
  for (const char* probe : {"169.254.0.1", "169.254.1.1", "169.254.255.255", "224.0.0.1",
                            "224.0.0.251", "224.0.0.252", "239.255.255.250", "239.255.255.255",
                            "255.255.255.255"}) {
    if (Captured(Addr(probe))) UR_FAIL(std::string("the capture routes take ") + probe);
  }
}

// The capture set held 224.0.0.0/3, which swept all of multicast and the
// broadcast address in with the reserved space above them: no capture prefix
// may reach into 224.0.0.0/4 or 255.255.255.255, while the reserved addresses
// beside them stay captured.
UR_TEST(LocalRoutesRegression_NoCapturePrefixReachesMulticastOrBroadcast) {
  const Prefix multicast = *ParsePrefix("224.0.0.0/4");
  const Prefix broadcast = *ParsePrefix("255.255.255.255/32");
  for (const auto& text : urnw::CaptureV4Prefixes()) {
    const auto prefix = ParsePrefix(text);
    if (!prefix) {
      UR_FAIL("a capture prefix does not parse: " + text);
      continue;
    }
    if (PrefixesOverlap(*prefix, multicast)) UR_FAIL(text + " reaches into 224.0.0.0/4");
    if (PrefixesOverlap(*prefix, broadcast)) UR_FAIL(text + " reaches the broadcast address");
  }
  for (const char* reserved : {"240.0.0.0", "247.255.255.255", "255.255.255.254"}) {
    if (!Captured(Addr(reserved))) UR_FAIL(std::string("the capture routes leave ") + reserved);
  }
}

// The kill switch's lan permits are exactly the sdk's local destinations in
// every floored state: the output and forward chains' destination permits and
// the input chain's source permits, v4 and the off-tunnel v6. Before 2026-12-05
// the v4 permit held the private networks and only 224.0.0.0/24 of multicast,
// and the v6 permits only fe80::/10, ff02::/16 and ff05::1:3, so under the
// floor the lan's discovery, a self-assigned link and a lan's own unique-local
// v6 were refused though the routes left them to the lan.
UR_TEST(LocalRoutesRegression_TheKillSwitchPermitsEveryLocalDestination) {
  const std::set<std::string> v4(kSdkExcludedV4.begin(), kSdkExcludedV4.end());
  const std::set<std::string> v6(kSdkExcludedV6.begin(), kSdkExcludedV6.end());
  size_t floored = 0;
  for (const Mode& mode : Modes()) {
    if (!Floored(mode)) continue;
    ++floored;
    const std::string script = Script(mode);
    const struct {
      const char* chain;
      const char* field;
    } permits[] = {
        {urnw::kNftOutChainName, "daddr"},
        {urnw::kNftInChainName, "saddr"},
        {urnw::kNftFwdChainName, "daddr"},
    };
    for (const auto& permit : permits) {
      const Chain chain = ReadChain(script, permit.chain);
      const auto actualV4 = PermitMembers(chain, "ip", permit.field);
      const auto actualV6 = PermitMembers(chain, "ip6", permit.field);
      if (actualV4 != v4) {
        UR_FAIL(std::string(mode.name) + ": " + permit.chain + "'s ip " + permit.field +
                " permit is {" + Joined(actualV4) + "}, want the sdk's {" + Joined(v4) + "}");
      }
      if (actualV6 != v6) {
        UR_FAIL(std::string(mode.name) + ": " + permit.chain + "'s ip6 " + permit.field +
                " permit is {" + Joined(actualV6) + "}, want the sdk's {" + Joined(v6) + "}");
      }
    }
  }
  UR_EXPECT_TRUE_MSG("the modes include floored states", floored >= 3);
}

// The shared address space 100.64.0.0/10 (RFC 6598) bypasses the tunnel in
// every mode: the Cure53 audit found the tunnel capturing it, and the owner
// decided on 2026-12-05 that it must bypass, so a carrier's nat and another
// overlay vpn on this machine keep their own routes. Before, the routes
// captured it and the kill switch's floor refused it on the lan.
UR_TEST(LocalRoutesRegression_TheSharedAddressSpaceBypassesTheTunnel) {
  const Prefix shared = *ParsePrefix("100.64.0.0/10");
  for (const auto& text : urnw::CaptureV4Prefixes()) {
    const auto prefix = ParsePrefix(text);
    if (prefix && PrefixesOverlap(*prefix, shared)) {
      UR_FAIL(text + " captures part of the shared address space");
    }
  }
  for (const char* neighbor : {"100.63.255.255", "100.128.0.0"}) {
    if (!Captured(Addr(neighbor))) UR_FAIL(std::string("the routes no longer capture ") + neighbor);
  }
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    for (const char* probe : {"100.64.0.1", "100.127.255.254"}) {
      const Packet out = Outgoing(mode, probe, "tcp", 443);
      if (out.outputInterface != kLan) {
        UR_FAIL(std::string(mode.name) + ": " + probe + " is routed to " + out.outputInterface);
      }
      ExpectVerdict(mode, script, Hook::Output, out, Verdict::Accept,
                    std::string("tcp to ") + probe + " on the lan");
    }
    ExpectVerdict(mode, script, Hook::Input, Incoming("100.64.0.1", "100.64.0.50", "tcp", 8080),
                  Verdict::Accept, "tcp from 100.64.0.1");
  }
}

// The armed name floor (owner decision 2026-12-05: block them, like Windows).
// Armed and a reconnect from armed hold the floor with no DNS floor, and before
// it the lan permit passed a query to the lan router's resolver and NetBIOS to
// a lan host around the tunnel. Now :53 to a resolver on the lan, of either
// family, is refused and NetBIOS to a lan host dropped, while mdns and llmnr to
// their groups still pass and a floorless state stays open. The decision closes
// DNS to any resolver but the tunnel's: once a reconnect's routes land, a query
// the routes send into the tun, to the tunnel's stand-ins, passes by the tun
// permit, while the lan's resolvers stay refused.
UR_TEST(LocalRoutesRegression_TheArmedFloorRefusesLanDnsAndNetbios) {
  size_t armedModes = 0;
  size_t tunModes = 0;
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    if (!ArmedNamesFloored(mode)) {
      // a floorless state with no DNS floor stays open (since 2026-12-18 every
      // connect is floored, so only a kernel without the socket-cgroup match
      // has a floorless connect, and none of these modes is one)
      if (!Floored(mode) && !DnsFloored(mode) && mode.state != FilterState::Off) {
        ExpectVerdict(mode, script, Hook::Output, Outgoing(mode, "192.168.1.1", "udp", 53),
                      Verdict::Accept, "udp :53 to the lan router without a floor");
      }
      continue;
    }
    ++armedModes;
    for (const char* resolver : {"192.168.1.1", "100.64.0.53", "fd00::53", "fe80::53"}) {
      for (const char* protocol : {"udp", "tcp"}) {
        ExpectVerdict(mode, script, Hook::Output, Outgoing(mode, resolver, protocol, 53),
                      Verdict::Reject,
                      std::string(protocol) + " :53 to the lan resolver " + resolver);
      }
    }
    const struct {
      const char* destination;
      const char* protocol;
      int port;
    } netbios[] = {
        {"192.168.1.20", "udp", 137},
        {"192.168.1.20", "udp", 138},
        {"192.168.1.20", "tcp", 139},
        {"fd00::20", "udp", 137},
    };
    for (const auto& packet : netbios) {
      ExpectVerdict(mode, script, Hook::Output,
                    Outgoing(mode, packet.destination, packet.protocol, packet.port),
                    Verdict::Drop,
                    std::string("netbios ") + packet.protocol + " :" +
                        std::to_string(packet.port) + " to " + packet.destination);
    }
    for (const Discovery& query : kDiscoveryQueries) {
      ExpectVerdict(mode, script, Hook::Output, Outgoing(mode, query.group, "udp", query.port),
                    Verdict::Accept,
                    std::string("udp :") + std::to_string(query.port) + " to " + query.group);
    }
    if (mode.state == FilterState::Connecting && mode.routes) {
      ++tunModes;
      for (const std::string& resolver : {kDnsStandIn, kDnsStandInV6}) {
        for (const char* protocol : {"udp", "tcp"}) {
          const Packet query = Outgoing(mode, resolver, protocol, 53);
          const std::string what = std::string(protocol) + " :53 to the tunnel's " + resolver;
          if (query.outputInterface != kTun) {
            UR_FAIL(std::string(mode.name) + ": " + what + " is routed to " +
                    query.outputInterface);
            continue;
          }
          const Decision decision = Decide(script, Hook::Output, query);
          if (decision.verdict != Verdict::Accept) {
            UR_FAIL(Describe(mode, what, decision) + ", want accept");
          } else if (decision.rule != "oifname \"" + kTun + "\" counter accept") {
            UR_FAIL(Describe(mode, what, decision) + ", want the tun permit");
          }
        }
      }
    }
  }
  UR_EXPECT_TRUE_MSG("the modes include the armed name floor", armedModes >= 4);
  UR_EXPECT_TRUE_MSG("the modes include a reconnect whose routes landed", tunModes >= 1);
}

// The cloud metadata address, 169.254.169.254, is link-local like the rest of
// 169.254.0.0/16 (owner decision 2026-12-05: treat it like link-local). In
// every mode the routes leave it to the lan, and the firewall passes it there,
// from an ordinary app and from the per-app exclusion, the floor or not, and
// in from it. Before, urnw_out dropped it in every installed state, above the
// lan permit and the exclusion's accept.
UR_TEST(LocalRoutesRegression_TheMetadataAddressIsLinkLocal) {
  const Address metadata = Addr("169.254.169.254");
  if (Captured(metadata)) UR_FAIL("the routes capture the metadata address");
  for (const Mode& mode : Modes()) {
    const std::string script = Script(mode);
    for (const char* protocol : {"tcp", "udp"}) {
      const Packet out = Outgoing(mode, "169.254.169.254", protocol, 80);
      if (out.outputInterface != kLan) {
        UR_FAIL(std::string(mode.name) + ": the metadata address is routed to " +
                out.outputInterface);
      }
      ExpectVerdict(mode, script, Hook::Output, out, Verdict::Accept,
                    std::string(protocol) + " to the metadata address on the lan");
      if (mode.exclusion) {
        ExpectVerdict(mode, script, Hook::Output,
                      ExcludedOutgoing(mode, "169.254.169.254", protocol, 80), Verdict::Accept,
                      std::string("the excluded app's ") + protocol + " to the metadata address");
      }
    }
    ExpectVerdict(mode, script, Hook::Input,
                  Incoming("169.254.169.254", "169.254.1.50", "tcp", 8080), Verdict::Accept,
                  "tcp from the metadata address");
  }
}

// ---- the reader ---------------------------------------------------------------------

// The reader refuses what it does not know and decides by the first matching
// rule, so a rule shape added to BuildNftRuleset cannot be silently misread.
UR_TEST(LocalRoutesMatrix_TheRuleReaderIsStrict) {
  Packet packet;
  packet.destination = Addr("192.0.2.1");
  packet.source = Addr("192.168.1.50");
  packet.protocol = "udp";
  packet.destinationPort = 53;
  packet.outputInterface = kLan;
  const struct {
    const char* rule;
    bool matches;
  } known[] = {
      {"ip daddr { 192.0.2.0/24, 10.0.0.0/8 } counter accept", true},
      {"ip6 daddr { 2001:db8::/32 } counter accept", false},
      {"udp dport { 53, 853 } counter reject", true},
      {"tcp dport 53 counter reject", false},
      {"oifname != \"urnet0\" ip daddr 192.0.2.1 udp dport 53 counter accept", true},
      {"oifname \"urnet0\" counter accept", false},
      {"meta nfproto ipv6 counter reject", false},
      {"ct state established,related counter accept", false},
      {"counter drop", true},
  };
  for (const auto& rule : known) {
    const RuleReading reading = ReadRule(RuleWords(rule.rule), packet);
    if (!reading.error.empty()) UR_FAIL(std::string(rule.rule) + ": " + reading.error);
    if (reading.matches != rule.matches) UR_FAIL(std::string("misread: ") + rule.rule);
  }
  for (const char* unknown : {"ip daddr 192.0.2.1 counter queue", "meta l4proto udp counter accept",
                              "udp dport 53 counter", "fib daddr type local counter accept",
                              "ip daddr 192.0.2.1 accept counter"}) {
    if (ReadRule(RuleWords(unknown), packet).error.empty()) {
      UR_FAIL(std::string("read a rule it does not know: ") + unknown);
    }
  }
}

// ---- include mode and native DNS (owner decisions 2026-12-21) ----------------------
//
// Include mode: while an app rule includes an app, only the owner's include
// slice keeps the tunnel and every other app leaves outside it ("per-app
// include mode", TunnelPolicy.hpp). The mark chain decides it, so these cases
// run urnw_mark_out first (MarkChainMark), route by the mark it leaves, and
// then decide urnw_out as above. Native DNS: a bypassed app's query to a local
// stub or a tunnel resolver goes to urnetworkd's forwarder (RedirectedPort),
// and only such a query reaches it (urnw_out's guard).

namespace {

const std::string kIncludeSlice =
    "user.slice/user-1000.slice/user@1000.service/urnetwork.slice/urnetwork-include.slice";
// Another VPN's own sockets (wg-quick's fwmark).
constexpr std::uint32_t kOtherVpnMark = 0xca6cu;
constexpr std::uint16_t kForwarderPort = 45353;

// The mark a packet leaves urnw_mark_out with: its rules in order, `meta mark
// set` changing the mark and `return` ending the chain.
std::uint32_t MarkChainMark(const std::string& script, Packet packet) {
  const Chain chain = ReadChain(script, urnw::kNftMarkChainName);
  for (const auto& rule : chain.rules) {
    const auto words = RuleWords(rule);
    bool matches = true;
    bool stop = false;
    std::optional<std::uint32_t> setMark;
    size_t i = 0;
    const auto word = [&](size_t at) -> std::string { return at < words.size() ? words[at] : ""; };
    while (i < words.size()) {
      const std::string& w = words[i];
      if (w == "counter") {
        i += word(i + 1) == "name" ? 3 : 1;
      } else if (w == "return") {
        stop = true;
        ++i;
      } else if (w == "meta" && word(i + 1) == "mark" && word(i + 2) == "set") {
        setMark = static_cast<std::uint32_t>(std::stoul(word(i + 3), nullptr, 16));
        i += 4;
      } else if (w == "meta" && word(i + 1) == "mark") {
        matches = matches && std::stoul(word(i + 2), nullptr, 16) == packet.mark;
        i += 3;
      } else if (w == "socket" && word(i + 1) == "cgroupv2") {
        matches = matches && packet.cgroup == Unquoted(word(i + 4));
        i += 5;
      } else if (w == "ct" && word(i + 1) == "direction" && word(i + 2) == "original") {
        matches = matches && !packet.reply && !packet.untracked;
        i += 3;
      } else if ((w == "ip" || w == "ip6") && word(i + 1) == "daddr") {
        bool member = false;
        for (const auto& text : SetMembers(word(i + 2))) {
          const auto prefix = ParsePrefix(text);
          member = member || (prefix && PrefixContains(*prefix, packet.destination));
        }
        matches = matches && packet.destination.ipv6 == (w == "ip6") && member;
        i += 3;
      } else {
        UR_FAIL("cannot read the mark rule \"" + rule + "\": " + w);
        return packet.mark;
      }
    }
    if (!matches) continue;
    if (setMark) packet.mark = *setMark;
    if (stop) break;
  }
  return packet.mark;
}

// The port urnw_dns redirects a packet to, 0 when it does not.
int RedirectedPort(const std::string& script, const Packet& packet) {
  const Chain chain = ReadChain(script, urnw::kNftDnsChainName);
  for (const auto& rule : chain.rules) {
    const auto words = RuleWords(rule);
    // meta mark M ip|ip6 daddr SET udp|tcp dport 53 counter redirect to :P
    if (words.size() != 13 || words[0] != "meta" || words[1] != "mark" ||
        words[10] != "redirect" || words[11] != "to") {
      UR_FAIL("cannot read the dns rule \"" + rule + "\"");
      return 0;
    }
    if (std::stoul(words[2], nullptr, 16) != packet.mark) continue;
    if (packet.destination.ipv6 != (words[3] == "ip6")) continue;
    bool member = false;
    for (const auto& text : SetMembers(words[5])) {
      const auto prefix = ParsePrefix(text);
      member = member || (prefix && PrefixContains(*prefix, packet.destination));
    }
    if (!member || packet.protocol != words[6] || std::stoi(words[8]) != packet.destinationPort) {
      continue;
    }
    return std::stoi(words[12].substr(1));
  }
  return 0;
}

// A mode's config with include mode on: the include slice exists while
// `includeSliceRunning`.
FilterConfig IncludeConfigFor(const Mode& mode, bool includeSliceRunning) {
  FilterConfig cfg = ConfigFor(mode);
  cfg.include_mode = true;
  if (includeSliceRunning) cfg.include_cgroups = {Cgroup(kIncludeSlice, 5)};
  if (mode.tunnel) cfg.include_resolver_cgroups = {Cgroup(kResolvedCgroup, 2)};
  return cfg;
}

// A packet from `cgroup` with `mark` as its socket made it, through
// urnw_mark_out and the routes.
Packet MarkedOutgoing(const Mode& mode, const std::string& script, const std::string& cgroup,
                      std::uint32_t mark, const std::string& destination,
                      const std::string& protocol, int port) {
  Packet packet = Outgoing(mode, destination, protocol, port);
  packet.cgroup = cgroup;
  packet.mark = mark;
  packet.mark = MarkChainMark(script, packet);
  packet.outputInterface = RoutedInterface(mode.routes, packet.mark, packet.destination);
  return packet;
}

const std::vector<Mode>& IncludeModes() {
  static const std::vector<Mode> modes = {
      {"connected, include mode", FilterState::Connecting, FilterState::Connected, false, true,
       true, false},
      {"connected, kill switch on, include mode", FilterState::Connecting,
       FilterState::Connected, true, true, true, false},
      {"first connect, the routes landed, include mode", FilterState::Off,
       FilterState::Connecting, true, false, true, false},
      {"kill switch on, tunnel down, include mode", FilterState::Connected, FilterState::Armed,
       true, false, false, false},
  };
  return modes;
}

}  // namespace

// Include mode: an app outside the include slice leaves outside the tunnel, to
// a public destination, in both families, past the kill switch's floor (owner
// decision 2026-12-21: the kill switch lets excluded apps out). The included
// app keeps the tunnel, and under the armed floor it is held with it.
UR_TEST(IncludeMode_OnlyTheIncludeSliceKeepsTheTunnel) {
  for (const Mode& mode : IncludeModes()) {
    const std::string script = urnw::BuildNftRuleset(IncludeConfigFor(mode, true));
    for (const char* probe : {"192.0.2.1", "2001:db8::1"}) {
      const Packet app = MarkedOutgoing(mode, script, "", 0, probe, "tcp", 443);
      UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": an app outside the include slice is marked",
                         app.mark == urnw::kBypassMark);
      UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": and routed around the tunnel",
                         app.outputInterface == kLan);
      ExpectVerdict(mode, script, Hook::Output, app, Verdict::Accept,
                    std::string("an app outside the include slice to ") + probe);

      const Packet included = MarkedOutgoing(mode, script, kIncludeSlice, 0, probe, "tcp", 443);
      UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": the included app is not marked",
                         included.mark == 0);
      if (mode.routes) {
        UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": the included app keeps the tunnel",
                           included.outputInterface == kTun);
        ExpectVerdict(mode, script, Hook::Output, included, Verdict::Accept,
                      std::string("the included app to ") + probe + " by the tun");
      } else {
        ExpectVerdict(mode, script, Hook::Output, included, Verdict::Reject,
                      std::string("the included app to ") + probe + " under the floor");
      }
    }
    // the daemon keeps its own mark; another VPN's marked socket keeps its
    // mark and the capture rule decides it
    UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": the daemon keeps its mark",
                       MarkChainMark(script, MarkedOutgoing(mode, script, kDaemonCgroup, 0,
                                                            "192.0.2.1", "tcp", 443)) ==
                           urnw::kEgressMark);
    UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": another program's mark is kept",
                       MarkedOutgoing(mode, script, "", kOtherVpnMark, "192.0.2.1", "tcp", 443)
                               .mark == kOtherVpnMark);
  }
}

// Include mode marks only connections this machine opens: a reply of one that
// came in through the tunnel goes back the way it came, and a packet with no
// connection (the kernel's reset of an unknown one) follows the capture rule,
// never the physical network with the tunnel's address.
UR_TEST(IncludeMode_RepliesAndUntrackedPacketsKeepTheirWay) {
  for (const Mode& mode : IncludeModes()) {
    const std::string script = urnw::BuildNftRuleset(IncludeConfigFor(mode, true));
    Packet reply = Outgoing(mode, "192.0.2.1", "tcp", 443);
    reply.reply = true;
    UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": a reply is not marked",
                       MarkChainMark(script, reply) == 0);
    Packet reset = Outgoing(mode, "192.0.2.1", "tcp", 443);
    reset.untracked = true;
    UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": an untracked packet is not marked",
                       MarkChainMark(script, reset) == 0);
  }
}

// The system resolver answers the included apps through the tunnel: its query
// to a tunnel resolver keeps the tunnel in include mode. An app outside the
// include slice that asks a tunnel resolver itself (where the tunnel wrote
// /etc/resolv.conf) or the stub is marked and answered natively, by the
// forwarder.
UR_TEST(IncludeMode_TheTunnelResolversKeepTheTunnel) {
  for (const Mode& mode : IncludeModes()) {
    if (!mode.tunnel) continue;
    const std::string script = urnw::BuildNftRuleset(IncludeConfigFor(mode, true));
    for (const std::string& resolver : {kDnsStandIn, kDnsStandInV6}) {
      const Packet query = MarkedOutgoing(mode, script, kResolvedCgroup, 0, resolver, "udp", 53);
      UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": resolved's query to " + resolver +
                             " is not marked",
                         query.mark == 0 && query.outputInterface == kTun);
      ExpectVerdict(mode, script, Hook::Output, query, Verdict::Accept,
                    "resolved's query to " + resolver + " by the tun");
    }
    FilterConfig withForwarder = IncludeConfigFor(mode, true);
    withForwarder.native_dns_port = kForwarderPort;
    withForwarder.native_dns_ipv6 = true;
    const std::string forwarded = urnw::BuildNftRuleset(withForwarder);
    for (const std::string& target : {kDnsStandIn, kDnsStandInV6, std::string("127.0.0.53")}) {
      const Packet app = MarkedOutgoing(mode, forwarded, "", 0, target, "udp", 53);
      UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": a bypassed app's query to " + target +
                             " goes to the forwarder",
                         app.mark == urnw::kBypassMark &&
                             RedirectedPort(forwarded, app) == kForwarderPort);
      const Packet included = MarkedOutgoing(mode, forwarded, kIncludeSlice, 0, target, "udp", 53);
      UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": the included app's query to " + target +
                             " is not redirected",
                         included.mark == 0 && RedirectedPort(forwarded, included) == 0);
    }
  }
}

// No included app running: every app leaves outside the tunnel, as include
// mode means. Without the socket-cgroup match there is no include mode, and
// every app keeps the tunnel (the safe way for it to fail).
UR_TEST(IncludeMode_NoSliceAndNoCgroupMatch) {
  const Mode& connected = IncludeModes()[0];
  const std::string noSlice = urnw::BuildNftRuleset(IncludeConfigFor(connected, false));
  UR_EXPECT_TRUE(MarkedOutgoing(connected, noSlice, "", 0, "192.0.2.1", "tcp", 443).mark ==
                 urnw::kBypassMark);
  UR_EXPECT_TRUE(urnw::RulesetIncludesApps(IncludeConfigFor(connected, false)));

  FilterConfig noMatch = IncludeConfigFor(connected, true);
  noMatch.cgroup_socket_match_supported = false;
  const std::string script = urnw::BuildNftRuleset(noMatch);
  UR_EXPECT_FALSE(urnw::RulesetIncludesApps(noMatch));
  const Packet app = MarkedOutgoing(connected, script, "", 0, "192.0.2.1", "tcp", 443);
  UR_EXPECT_TRUE(app.mark == 0 && app.outputInterface == kTun);
}

// The include slice's rules are the ruleset's only include rules, and the
// launcher's state file says include mode and lists the kept slice.
UR_TEST(IncludeMode_TheStateFileSaysIncludeMode) {
  FilterConfig cfg = IncludeConfigFor(IncludeModes()[0], true);
  cfg.exclude_cgroups = {Cgroup(kExcludeSlice, 5)};
  UR_EXPECT_TRUE(urnw::ExcludeStateText(cfg) == kExcludeSlice + "\n" +
                                                   urnw::kIncludeModeStateLine + "\n" +
                                                   kIncludeSlice + "\n");
  cfg.include_mode = false;
  UR_EXPECT_TRUE(urnw::ExcludeStateText(cfg) == kExcludeSlice + "\n");
}

// The root cause of excluded apps resolving through the tunnel: their query to
// the system resolver's stub, or to the tunnel's resolver where the tunnel
// wrote /etc/resolv.conf, went where every other app's went. With the
// forwarder up, a bypassed query is redirected to it, over UDP and TCP, in
// every installed state; a tunnelled app's query is not.
UR_TEST(NativeDns_BypassedQueriesGoToTheForwarder) {
  for (const Mode& mode : Modes()) {
    if (!mode.exclusion) continue;
    FilterConfig cfg = ConfigFor(mode);
    cfg.native_dns_port = kForwarderPort;
    cfg.native_dns_ipv6 = true;
    const std::string script = urnw::BuildNftRuleset(cfg);
    UR_EXPECT_TRUE_MSG(mode.name, urnw::RulesetRedirectsNativeDns(cfg));
    std::vector<std::string> targets = {"127.0.0.53", "127.0.0.54"};
    if (mode.tunnel) {
      targets.push_back(kDnsStandIn);
      targets.push_back(kDnsStandInV6);
    }
    for (const auto& target : targets) {
      for (const char* protocol : {"udp", "tcp"}) {
        Packet excluded = ExcludedOutgoing(mode, target, protocol, 53);
        UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": the excluded app's " + protocol +
                               " query to " + target + " goes to the forwarder",
                           RedirectedPort(script, excluded) == kForwarderPort);
        Packet app = Outgoing(mode, target, protocol, 53);
        UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": a tunnelled app's query to " + target +
                               " is not redirected",
                           RedirectedPort(script, app) == 0);
      }
    }
  }
}

// Only a redirected query reaches the forwarder: an app in the tunnel that
// sends to its port directly is dropped before the loopback permit, in every
// installed state, with or without anything bypassed.
UR_TEST(NativeDns_OnlyRedirectedQueriesReachTheForwarder) {
  for (const Mode& mode : Modes()) {
    if (mode.state == FilterState::Off) continue;
    FilterConfig cfg = ConfigFor(mode);
    cfg.native_dns_port = kForwarderPort;
    cfg.native_dns_ipv6 = true;
    const std::string script = urnw::BuildNftRuleset(cfg);
    UR_EXPECT_TRUE_MSG(std::string(mode.name) + ": no redirect without a bypass",
                       mode.exclusion || !urnw::RulesetRedirectsNativeDns(cfg));
    for (const char* loopback : {"127.0.0.1", "::1"}) {
      for (const char* protocol : {"udp", "tcp"}) {
        Packet direct = Outgoing(mode, loopback, protocol, kForwarderPort);
        direct.outputInterface = "lo";
        ExpectVerdict(mode, script, Hook::Output, direct, Verdict::Drop,
                      std::string("a tunnelled app's ") + protocol + " to the forwarder at " +
                          loopback);
        Packet redirected = direct;
        redirected.mark = urnw::kBypassMark;
        ExpectVerdict(mode, script, Hook::Output, redirected, Verdict::Accept,
                      std::string("a redirected ") + protocol + " query at " + loopback);
      }
    }
  }
}

// ---- host bypass rules under the floor (owner decisions 2026-12-21) ---------------
//
// A host rule in bypass mode sends its host around the VPN, and the kill switch
// holds only the traffic meant for the VPN. While a tunnel is up the sdk sends
// a bypassed host's traffic out locally from inside it; with the kill switch
// holding and no tunnel (armed) no packet reaches the sdk, so the ruleset lets
// the plan's bypass routes (FilterConfig::bypass_routes, the sdk's
// SplitTunnelPlan.BypassHostRoutes) through itself, as Windows' WFP floor does.

namespace {

// A plan's routes: an address, a range and a v6 address (documentation
// addresses), and the probes inside them.
const std::vector<std::string> kBypassRoutes = {"192.0.2.10", "198.51.100.0/24", "2001:db8::1"};
const char* const kBypassedProbes[] = {"192.0.2.10", "198.51.100.77", "2001:db8::1"};
// Their neighbors, which no rule bypasses.
const char* const kNotBypassedProbes[] = {"192.0.2.11", "198.51.101.1", "2001:db8::2"};

FilterConfig BypassConfigFor(const Mode& mode) {
  FilterConfig cfg = ConfigFor(mode);
  cfg.bypass_routes = kBypassRoutes;
  return cfg;
}

}  // namespace

// The root cause: the floor had no permit for a bypassed host, so with the kill
// switch holding and no tunnel its traffic was held with everything else. In
// every installed state an ordinary app's packet to a bypassed address or
// range passes, out, in and forwarded, in both families; its neighbors stay
// held wherever the floor holds them.
UR_TEST(BypassHosts_LeaveInEveryInstalledState) {
  for (const Mode& mode : Modes()) {
    if (mode.state == FilterState::Off) continue;
    const std::string script = urnw::BuildNftRuleset(BypassConfigFor(mode));
    for (const char* probe : kBypassedProbes) {
      ExpectVerdict(mode, script, Hook::Output, Outgoing(mode, probe, "tcp", 443), Verdict::Accept,
                    std::string("an app to the bypassed ") + probe);
      ExpectVerdict(mode, script, Hook::Output, Outgoing(mode, probe, "udp", 443), Verdict::Accept,
                    std::string("an app's udp to the bypassed ") + probe);
      const bool ipv6 = Addr(probe).ipv6;
      ExpectVerdict(mode, script, Hook::Input,
                    Incoming(probe, ipv6 ? "fd00::50" : "192.168.1.50", "tcp", 22),
                    Verdict::Accept, std::string("a connection in from the bypassed ") + probe);
      Packet forwarded = Outgoing(mode, probe, "tcp", 443);
      forwarded.inputInterface = "docker0";
      ExpectVerdict(mode, script, Hook::Forward, forwarded, Verdict::Accept,
                    std::string("a container to the bypassed ") + probe);
    }
    if (!Floored(mode) || mode.routes) continue;
    for (const char* probe : kNotBypassedProbes) {
      const Decision decision = Decide(script, Hook::Output, Outgoing(mode, probe, "tcp", 443));
      if (decision.verdict == Verdict::Accept) {
        UR_FAIL(Describe(mode, std::string("an app to ") + probe + ", which no rule bypasses",
                         decision) +
                ", want it held");
      }
    }
  }
}

// The same probes without the plan's routes are held under the armed floor:
// what the permit changes, and nothing else.
UR_TEST(BypassHosts_WithoutTheRoutesTheArmedFloorHoldsThem) {
  for (const Mode& mode : Modes()) {
    if (mode.state != FilterState::Armed) continue;
    const std::string script = urnw::BuildNftRuleset(ConfigFor(mode));
    for (const char* probe : kBypassedProbes) {
      const Decision decision = Decide(script, Hook::Output, Outgoing(mode, probe, "tcp", 443));
      UR_EXPECT_TRUE_MSG(Describe(mode, std::string("an app to ") + probe, decision),
                         decision.verdict != Verdict::Accept);
    }
    UR_EXPECT_TRUE_MSG(mode.name, !Contains(script, "198.51.100.0/24"));
  }
}

// :53 to a bypassed host stays the DNS floors' to decide, as Windows' DNS
// sublayer decides it: in every installed state a query to a bypassed address
// gets the verdict it gets without the routes, so a resolver the user routes
// locally does not reopen the name channels the armed name floor and the DNS
// floor close.
UR_TEST(BypassHosts_DnsStaysTheFloorsToDecide) {
  for (const Mode& mode : Modes()) {
    if (mode.state == FilterState::Off) continue;
    const std::string script = urnw::BuildNftRuleset(BypassConfigFor(mode));
    const std::string without = urnw::BuildNftRuleset(ConfigFor(mode));
    for (const char* probe : {"192.0.2.10", "198.51.100.53", "2001:db8::1"}) {
      for (const char* protocol : {"udp", "tcp"}) {
        const Packet query = Outgoing(mode, probe, protocol, 53);
        const Decision decision = Decide(script, Hook::Output, query);
        const Decision before = Decide(without, Hook::Output, query);
        if (decision.verdict != before.verdict) {
          UR_FAIL(Describe(mode, std::string(protocol) + " :53 to the bypassed " + probe,
                           decision) +
                  ", want " + VerdictText(before.verdict) + " as without the routes");
        }
      }
    }
    if (ArmedNamesFloored(mode) && !mode.routes) {
      const Decision decision =
          Decide(script, Hook::Output, Outgoing(mode, "192.0.2.10", "udp", 53));
      UR_EXPECT_TRUE_MSG(Describe(mode, "udp :53 to the bypassed 192.0.2.10", decision),
                         decision.verdict == Verdict::Reject);
    }
  }
}

// Only an address or a prefix of one reaches the ruleset, in nft's text: a
// name (the plan has none, and a firewall cannot match one), anything
// malformed or carrying nft syntax is left out, a prefix's host bits are
// cleared, and a route another covers or repeats is left out, so no element
// of a set overlaps another. Nothing at all leaves no rule, never an empty
// set (which nft refuses).
UR_TEST(BypassHosts_OnlyAddressesReachTheRuleset) {
  const Mode& armed = Modes()[10];
  UR_EXPECT_TRUE(armed.state == FilterState::Armed);
  FilterConfig cfg = ConfigFor(armed);
  cfg.bypass_routes = {"teams.bypass.example",
                       "192.0.2.300",
                       "10.0.0.0/33",
                       "192.0.2.1/",
                       "192.0.2.1/-1",
                       "192.0.2.1; flush ruleset",
                       "192.0.2.1 } counter accept",
                       "\"",
                       "",
                       "198.51.100.0/24",
                       "198.51.100.7",
                       "198.51.100.0/24",
                       "203.0.113.5/24",
                       "2001:DB8:0:0::1",
                       "2001:db8::/32",
                       "::ffff:192.0.2.1"};
  const std::vector<std::string> want = {"198.51.100.0/24", "203.0.113.0/24", "2001:db8::/32",
                                         "::ffff:192.0.2.1"};
  const std::vector<std::string> routes = urnw::RulesetBypassRoutes(cfg);
  std::string got;
  for (const auto& route : routes) got += route + " ";
  UR_EXPECT_TRUE_MSG("the routes: " + got, routes == want);
  const std::string script = urnw::BuildNftRuleset(cfg);
  for (const char* left : {"example", "flush", "192.0.2.300", "/33", "198.51.100.7",
                           "203.0.113.5", "2001:db8::1 "}) {
    UR_EXPECT_TRUE_MSG(std::string("the ruleset carries ") + left, !Contains(script, left));
  }
  cfg.bypass_routes = {"teams.bypass.example", "not an address"};
  const std::string none = urnw::BuildNftRuleset(cfg);
  UR_EXPECT_TRUE(urnw::RulesetBypassRoutes(cfg).empty());
  UR_EXPECT_TRUE(!Contains(none, "{  }") && !Contains(none, "{ }"));
  UR_EXPECT_TRUE(none == urnw::BuildNftRuleset(ConfigFor(armed)));
}

// The daemon lifts the plan's routes: the split tunnel adapter hands them on,
// every installed state's config carries them, a change installs the ruleset
// again on the reaper's next tick, a sign-out drops them with the account's
// rules, and a kernel that refuses the ruleset never costs the floor for them.
UR_TEST(BypassHosts_TheDaemonLiftsThePlansRoutes) {
  const std::string host = ReadSource("daemon/TunnelHost.cpp");
  const std::string open = FunctionBody(host, "void TunnelHost::OpenSplitEnforcementLocked() {");
  UR_EXPECT_TRUE_MSG("the adapter hands the plan's routes on",
                     Contains(open, "SetBypassHostRoutes(plan->BypassHostRoutes.value_or("));
  const std::string build = FunctionBody(
      host, "FilterConfig TunnelHost::FilterConfigForLocked(FilterState state, bool floor,");
  const size_t installed = build.find("if (state != FilterState::Off) {");
  const size_t routes = build.find("cfg.bypass_routes = BypassHostRoutesRequested();");
  UR_EXPECT_TRUE_MSG("every installed state's config carries the routes",
                     installed != std::string::npos && routes != std::string::npos &&
                         installed < routes);
  const std::string install =
      FunctionBody(host, "bool TunnelHost::InstallFilterLocked(FilterState state, bool floor,");
  UR_EXPECT_TRUE_MSG("an install records the routes it was built with",
                     Contains(install, "bypassRoutesApplied_ = cfg.bypass_routes;"));
  const std::string maintain = FunctionBody(host, "void TunnelHost::MaintainFilterLocked() {");
  UR_EXPECT_TRUE_MSG("a change of the routes installs the ruleset again",
                     Contains(maintain, "BypassHostRoutesRequested() != bypassRoutesApplied_") &&
                         Contains(maintain, "|| bypassChanged)"));
  const std::string logout = FunctionBody(host, "bool TunnelHost::Logout(");
  UR_EXPECT_TRUE_MSG("a sign-out drops the routes", Contains(logout, "SetBypassHostRoutes({});"));
  const std::string apply =
      FunctionBody(ReadSource("Tunnel.cpp"), "bool NetFilter::Apply(const FilterConfig& requested,");
  UR_EXPECT_TRUE_MSG("the floor goes in without the routes when the kernel refuses them",
                     Contains(apply, "cfg.bypass_routes.clear();"));
}
