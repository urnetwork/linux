// The local destinations stay off the tunnel, in the routes and in the firewall.
//
// By the owner's decision of 2026-12-05 the tunnel never captures a local
// destination, in any mode: the private networks, link-local, multicast and the
// limited broadcast address for v4, and link-local, unique local and multicast
// for v6, the sdk's one list (sdk tunnel_local_routes.go). Before it this daemon
// captured 169.254.0.0/16 and all of 224.0.0.0/3, so a self-assigned link, mdns
// and ssdp discovery and the broadcast address went into the tunnel while
// connected, and the kill switch's lan permit let through only 224.0.0.0/24 of
// multicast. The tests pin the lists to the sdk's, check that each capture set
// is the exact complement of its local destinations, and read BuildNftRuleset
// and the route install to prove both are built from the one table.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include "TunnelPolicy.hpp"

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

// The capture set's verdicts are compile-time facts too.
static_assert(urnw::CaptureV4Claims("192.0.2.1"));
static_assert(urnw::CaptureV4Claims("100.64.0.1"));
static_assert(!urnw::CaptureV4Claims("169.254.1.1"));
static_assert(!urnw::CaptureV4Claims("224.0.0.251"));
static_assert(!urnw::CaptureV4Claims("255.255.255.255"));
static_assert(urnw::Ipv4PrefixContains("224.0.0.0/4", "239.255.255.250"));
static_assert(!urnw::Ipv4PrefixContains("224.0.0.0/4", "240.0.0.0"));
static_assert(urnw::Ipv4PrefixContains("0.0.0.0/0", "203.0.113.7"));
static_assert(!urnw::Ipv4PrefixContains("192.0.2.0/33", "192.0.2.1"));

// The sdk's lists, verbatim: TestTunnelExcludedRoutesAreTheLocalDestinations
// and TestTunnelCaptureRoutesArePinned in sdk tunnel_local_routes_test.go pin
// the same text.
const std::vector<std::string> kSdkExcludedV4 = {
    "10.0.0.0/8",     "172.16.0.0/12", "192.168.0.0/16",
    "169.254.0.0/16", "224.0.0.0/4",   "255.255.255.255/32",
};
const std::vector<std::string> kSdkExcludedV6 = {"fe80::/10", "fc00::/7", "ff00::/8"};
const std::vector<std::string> kSdkCaptureV4 = {
    "0.0.0.0/5",          "8.0.0.0/7",          "11.0.0.0/8",         "12.0.0.0/6",
    "16.0.0.0/4",         "32.0.0.0/3",         "64.0.0.0/2",         "128.0.0.0/3",
    "160.0.0.0/5",        "168.0.0.0/8",        "169.0.0.0/9",        "169.128.0.0/10",
    "169.192.0.0/11",     "169.224.0.0/12",     "169.240.0.0/13",     "169.248.0.0/14",
    "169.252.0.0/15",     "169.255.0.0/16",     "170.0.0.0/7",        "172.0.0.0/12",
    "172.32.0.0/11",      "172.64.0.0/10",      "172.128.0.0/9",      "173.0.0.0/8",
    "174.0.0.0/7",        "176.0.0.0/4",        "192.0.0.0/9",        "192.128.0.0/11",
    "192.160.0.0/13",     "192.169.0.0/16",     "192.170.0.0/15",     "192.172.0.0/14",
    "192.176.0.0/12",     "192.192.0.0/10",     "193.0.0.0/8",        "194.0.0.0/7",
    "196.0.0.0/6",        "200.0.0.0/5",        "208.0.0.0/4",        "240.0.0.0/5",
    "248.0.0.0/6",        "252.0.0.0/7",        "254.0.0.0/8",        "255.0.0.0/9",
    "255.128.0.0/10",     "255.192.0.0/11",     "255.224.0.0/12",     "255.240.0.0/13",
    "255.248.0.0/14",     "255.252.0.0/15",     "255.254.0.0/16",     "255.255.0.0/17",
    "255.255.128.0/18",   "255.255.192.0/19",   "255.255.224.0/20",   "255.255.240.0/21",
    "255.255.248.0/22",   "255.255.252.0/23",   "255.255.254.0/24",   "255.255.255.0/25",
    "255.255.255.128/26", "255.255.255.192/27", "255.255.255.224/28", "255.255.255.240/29",
    "255.255.255.248/30", "255.255.255.252/31", "255.255.255.254/32",
};
const std::vector<std::string> kSdkCaptureV6 = {
    "::/1", "8000::/2", "c000::/3", "e000::/4", "f000::/5", "f800::/6", "fe00::/9", "fec0::/10",
};

std::string Joined(const std::vector<std::string>& values) {
  std::string text;
  for (const auto& value : values) {
    if (!text.empty()) text += ", ";
    text += value;
  }
  return text;
}

void ExpectList(const char* what, const std::vector<std::string>& expected,
                const std::vector<std::string>& actual) {
  if (expected != actual) {
    UR_FAIL(std::string(what) + ": expected [" + Joined(expected) + "], got [" + Joined(actual) +
            "]");
  }
}

// A v4 prefix as its network value and length; length -1 when the text is not
// a prefix.
struct V4Prefix {
  std::uint32_t network = 0;
  int length = -1;
};

V4Prefix ParseV4Prefix(const std::string& text) {
  V4Prefix prefix;
  const size_t slash = text.find('/');
  if (slash == std::string::npos) return prefix;
  std::uint32_t network = 0;
  if (!urnw::tunnelpolicy_detail::ParseIpv4Value(text.substr(0, slash), &network)) return prefix;
  const std::string lengthText = text.substr(slash + 1);
  if (lengthText.empty() || lengthText.size() > 2 ||
      lengthText.find_first_not_of("0123456789") != std::string::npos) {
    return prefix;
  }
  const int length = std::stoi(lengthText);
  if (length > 32) return prefix;
  prefix.network = network;
  prefix.length = length;
  return prefix;
}

std::uint64_t V4Size(const V4Prefix& prefix) { return std::uint64_t{1} << (32 - prefix.length); }

bool V4Overlap(const V4Prefix& a, const V4Prefix& b) {
  const std::uint64_t aEnd = std::uint64_t{a.network} + V4Size(a);
  const std::uint64_t bEnd = std::uint64_t{b.network} + V4Size(b);
  return std::uint64_t{a.network} < bEnd && std::uint64_t{b.network} < aEnd;
}

// A source file below app/src, or "" when it cannot be read.
std::string ReadSource(const std::string& name) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + name, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

// The text with every `//` comment removed, and the lines that held only a
// comment dropped, so a check reads code, not prose.
std::string WithoutLineComments(const std::string& source) {
  std::string code;
  size_t at = 0;
  while (at < source.size()) {
    size_t end = source.find('\n', at);
    if (end == std::string::npos) end = source.size();
    std::string line = source.substr(at, end - at);
    at = end + 1;
    const size_t comment = line.find("//");
    if (comment != std::string::npos) {
      line = line.substr(0, comment);
      if (line.find_first_not_of(" \t") == std::string::npos) continue;
    }
    code += line;
    code += '\n';
  }
  return code;
}

// The body of the function whose definition starts with `signature`, or ""
// (braces balanced from the first '{' after the signature).
std::string FunctionBody(const std::string& source, const std::string& signature) {
  const size_t at = source.find(signature);
  if (at == std::string::npos) return std::string();
  const size_t open = source.find('{', at);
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

}  // namespace

// ---- the tables ---------------------------------------------------------------

UR_TEST(localDestinationsAreTheSdkList) {
  ExpectList("ExcludedV4Prefixes", kSdkExcludedV4, urnw::ExcludedV4Prefixes());
  ExpectList("ExcludedV6Prefixes", kSdkExcludedV6, urnw::ExcludedV6Prefixes());
}

UR_TEST(captureSetsAreTheSdkCaptureRoutes) {
  ExpectList("CaptureV4Prefixes", kSdkCaptureV4, urnw::CaptureV4Prefixes());
  ExpectList("CaptureV6Prefixes", kSdkCaptureV6, urnw::CaptureV6Prefixes());
}

// The v4 capture set and the local destinations are aligned prefixes that never
// overlap and together cover all 2^32 addresses exactly once; the capture set
// is in address order and no two of its prefixes could merge into one.
UR_TEST(captureV4SetAndTheLocalDestinationsCoverTheSpaceOnce) {
  std::vector<V4Prefix> capture;
  for (const auto& text : urnw::CaptureV4Prefixes()) capture.push_back(ParseV4Prefix(text));
  std::vector<V4Prefix> excluded;
  for (const auto& text : urnw::ExcludedV4Prefixes()) excluded.push_back(ParseV4Prefix(text));

  std::vector<V4Prefix> all = capture;
  all.insert(all.end(), excluded.begin(), excluded.end());
  std::uint64_t covered = 0;
  for (size_t i = 0; i < all.size(); ++i) {
    const V4Prefix& prefix = all[i];
    if (prefix.length < 0) {
      UR_FAIL("a prefix in the tables does not parse");
      return;
    }
    if ((std::uint64_t{prefix.network} & (V4Size(prefix) - 1)) != 0) {
      UR_FAIL("prefix " + std::to_string(i) + " has host bits set");
    }
    covered += V4Size(prefix);
    for (size_t j = i + 1; j < all.size(); ++j) {
      if (V4Overlap(prefix, all[j])) {
        UR_FAIL("prefixes " + std::to_string(i) + " and " + std::to_string(j) + " overlap");
      }
    }
  }
  UR_EXPECT_TRUE_MSG("the capture set and the local destinations cover 2^32 addresses",
                     covered == (std::uint64_t{1} << 32));

  for (size_t i = 1; i < capture.size(); ++i) {
    const V4Prefix& previous = capture[i - 1];
    const V4Prefix& prefix = capture[i];
    if (prefix.network <= previous.network) {
      UR_FAIL("the capture set is out of address order at " + std::to_string(i));
    }
    // siblings: the same length, in the same parent, both kept
    if (prefix.length == previous.length && 0 < prefix.length &&
        (std::uint64_t{previous.network} ^ std::uint64_t{prefix.network}) == V4Size(prefix)) {
      UR_FAIL("capture prefixes " + std::to_string(i - 1) + " and " + std::to_string(i) +
              " could merge into one");
    }
  }
}

// The same for v6, as fractions of the address space: every length is at most
// /10, so each share is exact in a double.
UR_TEST(captureV6SetAndTheLocalDestinationsCoverTheSpaceOnce) {
  std::vector<std::string> all = urnw::CaptureV6Prefixes();
  all.insert(all.end(), urnw::ExcludedV6Prefixes().begin(), urnw::ExcludedV6Prefixes().end());
  double covered = 0;
  for (size_t i = 0; i < all.size(); ++i) {
    const size_t slash = all[i].find('/');
    UR_EXPECT_TRUE(slash != std::string::npos && urnw::IsIpv6Literal(all[i].substr(0, slash)));
    const int length = std::stoi(all[i].substr(slash + 1));
    UR_EXPECT_TRUE(0 < length && length <= 32);
    covered += 1.0 / static_cast<double>(std::uint64_t{1} << length);
    for (size_t j = 0; j < all.size(); ++j) {
      if (i == j) continue;
      const std::string other = all[j].substr(0, all[j].find('/'));
      if (urnw::Ipv6PrefixContains(all[i], other)) {
        UR_FAIL(all[i] + " overlaps " + all[j]);
      }
    }
  }
  UR_EXPECT_TRUE_MSG("the v6 capture set and the local destinations cover the space once",
                     covered == 1.0);
}

// The root cause: before 2026-12-05 the capture set claimed link-local,
// multicast and the broadcast address.
UR_TEST(noLocalDestinationIsCaptured) {
  const char* const local[] = {
      "10.0.0.1",        "10.255.255.255",  "172.16.0.1",      "172.31.255.254",
      "192.168.1.1",     "169.254.1.1",     "169.254.169.254", "169.254.255.255",
      "224.0.0.1",       "224.0.0.251",     "224.0.0.252",     "239.255.255.250",
      "239.255.255.255", "255.255.255.255",
  };
  for (const char* address : local) {
    if (urnw::CaptureV4Claims(address)) {
      UR_FAIL(std::string("the tunnel captures the local destination ") + address);
    }
  }
  const char* const local6[] = {"fe80::1", "fd00::1", "fd00:7572:6e65:ffff::2", "ff02::fb",
                                "ff05::c", "ff0e::1"};
  for (const char* address : local6) {
    if (urnw::CaptureV6Claims(address)) {
      UR_FAIL(std::string("the tunnel captures the local destination ") + address);
    }
  }
}

// Everything that is not local is still captured: public addresses, the shared
// address space 100.64.0.0/10, the tunnel's DNS stand-ins (so DNS still goes to
// the tunnel's resolver), the egress witness's probe address and the neighbors
// of every local range.
UR_TEST(everyOtherDestinationIsCaptured) {
  const char* const captured[] = {
      "8.8.8.8",         "1.1.1.1",         "100.64.0.1",      "100.127.255.254",
      "65.49.70.65",     "192.0.2.1",       "9.255.255.255",   "11.0.0.0",
      "169.253.255.255", "169.255.0.0",     "172.15.255.255",  "172.32.0.0",
      "192.167.255.255", "192.169.0.0",     "223.255.255.255", "240.0.0.1",
      "255.255.255.254",
  };
  for (const char* address : captured) {
    if (!urnw::CaptureV4Claims(address)) {
      UR_FAIL(std::string("the tunnel no longer captures ") + address);
    }
  }
  const char* const captured6[] = {"2001:db8::65:49:70:65", "2606:4700:4700::1111", "fec0::1",
                                   "fbff:ffff::1"};
  for (const char* address : captured6) {
    if (!urnw::CaptureV6Claims(address)) {
      UR_FAIL(std::string("the tunnel no longer captures ") + address);
    }
  }
}

// ---- the firewall ---------------------------------------------------------------

// The lan permits are the tables, rendered: the destination permit of the output
// and forward chains, and the input chain's source permit and its multicast and
// broadcast destination permit.
UR_TEST(lanPermitsAreTheLocalDestinations) {
  const std::string v4 =
      "{ 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16, 169.254.0.0/16, 224.0.0.0/4, "
      "255.255.255.255/32 }";
  const std::string v6 = "{ fe80::/10, fc00::/7, ff00::/8 }";
  const auto expectText = [](const char* what, const std::string& expected,
                             const std::string& actual) {
    if (expected != actual) {
      UR_FAIL(std::string(what) + ": expected \"" + expected + "\", got \"" + actual + "\"");
    }
  };
  expectText("LanAcceptRule(v4)", "ip daddr " + v4 + " counter accept", urnw::LanAcceptRule(false));
  expectText("LanSourceAcceptRule(v4)", "ip saddr " + v4 + " counter accept",
             urnw::LanSourceAcceptRule(false));
  expectText("LanDestinationOnlyAcceptRule(v4)",
             "ip daddr { 224.0.0.0/4, 255.255.255.255/32 } counter accept",
             urnw::LanDestinationOnlyAcceptRule(false));
  expectText("LanAcceptRule(v6)", "ip6 daddr " + v6 + " counter accept", urnw::LanAcceptRule(true));
  expectText("LanSourceAcceptRule(v6)", "ip6 saddr " + v6 + " counter accept",
             urnw::LanSourceAcceptRule(true));
  expectText("LanDestinationOnlyAcceptRule(v6)", "ip6 daddr { ff00::/8 } counter accept",
             urnw::LanDestinationOnlyAcceptRule(true));
}

// The input chain matches no unicast local destination by destination: those
// would let an internet host reach a lan address through a port forward.
UR_TEST(destinationOnlyPrefixesAreMulticastAndBroadcastOnly) {
  for (const auto& prefix : urnw::ExcludedV4DestinationOnlyPrefixes()) {
    const std::string network = prefix.substr(0, prefix.find('/'));
    UR_EXPECT_TRUE_MSG(prefix + " is multicast or broadcast",
                       urnw::Ipv4PrefixContains("224.0.0.0/4", network) ||
                           network == "255.255.255.255");
  }
  for (const auto& prefix : urnw::ExcludedV6DestinationOnlyPrefixes()) {
    UR_EXPECT_TRUE_MSG(prefix + " is multicast",
                       urnw::Ipv6PrefixContains("ff00::/8", prefix.substr(0, prefix.find('/'))));
  }
  ExpectList("ExcludedV4DestinationOnlyPrefixes", {"224.0.0.0/4", "255.255.255.255/32"},
             urnw::ExcludedV4DestinationOnlyPrefixes());
  ExpectList("ExcludedV6DestinationOnlyPrefixes", {"ff00::/8"},
             urnw::ExcludedV6DestinationOnlyPrefixes());
}

// BuildNftRuleset renders every lan permit from the table and none by hand: in
// the output and forward chains by destination, in the input chain by source
// plus the multicast and broadcast destinations, and the cloud metadata drop
// stays above all of them.
UR_TEST(buildNftRulesetPermitsTheLanFromTheTables) {
  const std::string tunnel = ReadSource("Tunnel.cpp");
  const std::string body = WithoutLineComments(FunctionBody(
      ReadSource("NftRuleset.cpp"), "std::string BuildNftRuleset(const FilterConfig& cfg) {"));
  if (body.empty()) {
    UR_FAIL("could not read BuildNftRuleset in NftRuleset.cpp");
    return;
  }
  // no hand-written lan set or v6 permit is left
  for (const char* literal : {"kLanV4Set", "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16",
                              "224.0.0.0/24", "fe80::/10", "fc00::/7", "ff02::/16",
                              "ff05::1:3"}) {
    if (Contains(body, literal)) {
      UR_FAIL(std::string("BuildNftRuleset still writes ") + literal + " by hand");
    }
  }
  if (Contains(tunnel, "{ 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16 }")) {
    UR_FAIL("Tunnel.cpp still carries the private-networks-only lan set");
  }

  const size_t out = body.find("kNftOutChainName");
  const size_t in = body.find("kNftInChainName");
  const size_t fwd = body.find("kNftFwdChainName");
  if (out == std::string::npos || in == std::string::npos || fwd == std::string::npos) {
    UR_FAIL("BuildNftRuleset no longer names its three filter chains");
    return;
  }
  const std::string outChain = body.substr(out, in - out);
  const std::string inChain = body.substr(in, fwd - in);
  const std::string fwdChain = body.substr(fwd);
  UR_EXPECT_TRUE_MSG("the output chain permits the v4 lan",
                     Contains(outChain, "LanAcceptRule(/*ipv6=*/false)"));
  UR_EXPECT_TRUE_MSG("the output chain permits the v6 lan",
                     Contains(outChain, "LanAcceptRule(/*ipv6=*/true)"));
  UR_EXPECT_TRUE_MSG("the input chain permits the v4 lan by source",
                     Contains(inChain, "LanSourceAcceptRule(/*ipv6=*/false)") &&
                         Contains(inChain, "LanDestinationOnlyAcceptRule(/*ipv6=*/false)"));
  UR_EXPECT_TRUE_MSG("the input chain permits the v6 lan by source",
                     Contains(inChain, "LanSourceAcceptRule(/*ipv6=*/true)") &&
                         Contains(inChain, "LanDestinationOnlyAcceptRule(/*ipv6=*/true)"));
  UR_EXPECT_TRUE_MSG("the input chain never permits the lan by destination alone",
                     !Contains(inChain, "LanAcceptRule("));
  UR_EXPECT_TRUE_MSG("the forward chain permits the v4 lan",
                     Contains(fwdChain, "LanAcceptRule(/*ipv6=*/false)"));
  UR_EXPECT_TRUE_MSG("the forward chain permits the v6 lan",
                     Contains(fwdChain, "LanAcceptRule(/*ipv6=*/true)"));

  // the v4 lan permits stay behind allow_lan, the v6 ones behind the v6 block
  UR_EXPECT_TRUE_MSG("the v4 lan permits need allow_lan",
                     Contains(body, "if (cfg.allow_lan) {\n    line(\"\\t\\t\" + "
                                    "LanAcceptRule(/*ipv6=*/false));") &&
                         Contains(body, "if (cfg.allow_lan) {\n    line(\"\\t\\t\" + "
                                        "LanSourceAcceptRule(/*ipv6=*/false));"));
  UR_EXPECT_TRUE_MSG("the v6 lan permits need the v6 block",
                     Contains(body, "if (d.block_v6) {\n    line(\"\\t\\t\" + "
                                    "LanAcceptRule(/*ipv6=*/true));") &&
                         Contains(body, "if (d.block_v6) {\n    line(\"\\t\\t\" + "
                                        "LanSourceAcceptRule(/*ipv6=*/true));"));

  // 169.254.169.254 is inside a local destination now, so its drop must come
  // before any permit that would let it through
  const size_t metadata = body.find("ip daddr 169.254.169.254 counter drop");
  const size_t firstLanPermit = body.find("LanAcceptRule(");
  UR_EXPECT_TRUE_MSG("the metadata drop precedes the lan permits",
                     metadata != std::string::npos && firstLanPermit != std::string::npos &&
                         metadata < firstLanPermit && out < metadata);
}

// ---- the routes -------------------------------------------------------------------

// Tunnel::Open installs the capture sets from the pure table, and Tunnel.cpp
// keeps no copy of its own: the copy it kept captured link-local and multicast.
UR_TEST(tunnelInstallsTheCaptureSetsFromTheTable) {
  const std::string tunnel = ReadSource("Tunnel.cpp");
  const std::string header = ReadSource("Tunnel.hpp");
  if (tunnel.empty() || header.empty()) {
    UR_FAIL("could not read Tunnel.cpp and Tunnel.hpp");
    return;
  }
  UR_EXPECT_TRUE_MSG("Tunnel.cpp defines no capture set of its own",
                     !Contains(tunnel, "const std::vector<std::string>& CaptureV4Prefixes() {"));
  UR_EXPECT_TRUE_MSG("Tunnel.hpp declares no capture set of its own",
                     !Contains(header, "const std::vector<std::string>& CaptureV4Prefixes();"));

  const std::string install = FunctionBody(tunnel, "bool Tunnel::InstallRoutes(TunnelError* err) {");
  UR_EXPECT_TRUE_MSG("InstallRoutes installs the v4 capture set",
                     Contains(install, "install(\"-4\", CaptureV4Prefixes());"));
  UR_EXPECT_TRUE_MSG("InstallRoutes installs the v6 capture set",
                     Contains(install, "install(\"-6\", CaptureV6Prefixes());"));
  const std::string configure =
      FunctionBody(tunnel, "bool Tunnel::Configure(const TunnelConfig& cfg, TunnelError* err) {");
  UR_EXPECT_TRUE_MSG("Configure installs the routes", Contains(configure, "InstallRoutes(err)"));
  const std::string open = FunctionBody(
      tunnel, "std::unique_ptr<Tunnel> Tunnel::Open(const TunnelConfig& cfg, TunnelError* err) {");
  UR_EXPECT_TRUE_MSG("Open configures the tunnel", Contains(open, "t->Configure(cfg, err)"));
}
