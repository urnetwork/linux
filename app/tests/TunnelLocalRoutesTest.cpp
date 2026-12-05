// The local destinations stay off the tunnel, in the routes and in the firewall:
// the tables.
//
// By the owner's decision of 2026-12-05 the tunnel never captures a local
// destination, in any mode: the private networks, the shared address space,
// link-local, multicast and the limited broadcast address for v4, and
// link-local, unique local and multicast for v6, the sdk's one list (sdk
// tunnel_local_routes.go). These tests hold TunnelPolicy.hpp's tables to the
// sdk's list (LocalDestinations.hpp, and the sibling sdk's source when it is
// there), check that each capture set is the exact complement of its local
// destinations, and read NftRuleset.cpp and the route install to prove both
// are built from the one table. LocalRoutesMatrixTest runs the real routes and
// ruleset of every mode, and holds the regression tests.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include "LocalDestinations.hpp"
#include "TunnelPolicy.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

// The capture set's verdicts are compile-time facts too.
static_assert(urnw::CaptureV4Claims("192.0.2.1"));
static_assert(!urnw::CaptureV4Claims("100.64.0.1"));
static_assert(urnw::CaptureV4Claims("100.128.0.0"));
static_assert(!urnw::CaptureV4Claims("169.254.1.1"));
static_assert(!urnw::CaptureV4Claims("224.0.0.251"));
static_assert(!urnw::CaptureV4Claims("255.255.255.255"));
static_assert(urnw::Ipv4PrefixContains("224.0.0.0/4", "239.255.255.250"));
static_assert(!urnw::Ipv4PrefixContains("224.0.0.0/4", "240.0.0.0"));
static_assert(urnw::Ipv4PrefixContains("0.0.0.0/0", "203.0.113.7"));
static_assert(!urnw::Ipv4PrefixContains("192.0.2.0/33", "192.0.2.1"));

using urnw::testing::localroutes::kSdkCaptureV4;
using urnw::testing::localroutes::kSdkCaptureV6;
using urnw::testing::localroutes::kSdkExcludedV4;
using urnw::testing::localroutes::kSdkExcludedV6;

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

// The sibling sdk's tunnel_local_routes.go: URNETWORK_SDK_SOURCE (a directory),
// or the sdk checkout beside this repository; "" without one.
std::string ReadSdkRoutesSource() {
  std::vector<std::string> candidates;
  if (const char* dir = std::getenv("URNETWORK_SDK_SOURCE")) {
    candidates.push_back(std::string(dir) + "/tunnel_local_routes.go");
  }
  candidates.push_back(std::string(UR_SRC_DIR) + "/../../../sdk/tunnel_local_routes.go");
  for (const auto& path : candidates) {
    std::ifstream in(path, std::ios::binary);
    if (!in) continue;
    std::ostringstream out;
    out << in.rdbuf();
    if (!out.str().empty()) return out.str();
  }
  return std::string();
}

// The prefixes of one `var <name> = []netip.Prefix{...}` list of the sdk's
// source, in order; empty when the list is not there.
std::vector<std::string> SdkPrefixes(const std::string& source, const std::string& name) {
  const std::string open = "var " + name + " = []netip.Prefix{";
  const size_t start = source.find(open);
  if (start == std::string::npos) return {};
  const size_t end = source.find("\n}", start);
  if (end == std::string::npos) return {};
  const std::string block = source.substr(start + open.size(), end - start - open.size());
  std::vector<std::string> prefixes;
  const std::regex entry(R"re(netip\.MustParsePrefix\("([^"]+)"\))re");
  for (auto it = std::sregex_iterator(block.begin(), block.end(), entry);
       it != std::sregex_iterator(); ++it) {
    prefixes.push_back((*it)[1].str());
  }
  return prefixes;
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

// The test's copy of the list, and so the tables, are the sdk's own, in the
// sdk's order, read from the sibling sdk (sdk tunnel_local_routes.go). With
// the excluded lists equal and each capture set the exact, fewest-prefix
// complement of its excluded list (the cover tests below), the capture sets are
// the sdk's GetTunnelCaptureRoutesIpv4/Ipv6 too. Without an sdk beside this
// repository (URNETWORK_SDK_SOURCE names one elsewhere) there is nothing to
// read, and the sdk's own cross-platform test checks this repository instead.
UR_TEST(localDestinationsAreTheSiblingSdks) {
  const std::string source = ReadSdkRoutesSource();
  if (source.empty()) {
    std::printf("        note: no sdk tunnel_local_routes.go beside this repository; set "
                "URNETWORK_SDK_SOURCE to check against one\n");
    return;
  }
  ExpectList("the sdk's tunnelExcludedRoutesIpv4", kSdkExcludedV4,
             SdkPrefixes(source, "tunnelExcludedRoutesIpv4"));
  ExpectList("the sdk's tunnelExcludedRoutesIpv6", kSdkExcludedV6,
             SdkPrefixes(source, "tunnelExcludedRoutesIpv6"));
  ExpectList("ExcludedV4Prefixes against the sdk", SdkPrefixes(source, "tunnelExcludedRoutesIpv4"),
             urnw::ExcludedV4Prefixes());
  ExpectList("ExcludedV6Prefixes against the sdk", SdkPrefixes(source, "tunnelExcludedRoutesIpv6"),
             urnw::ExcludedV6Prefixes());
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

// No local destination is in the capture set, by the pure predicate: the
// private networks, the shared address space, link-local, multicast and the
// broadcast address, and the v6 three. (The regression tests that fail on the
// tables before 2026-12-05 are in LocalRoutesMatrixTest.)
UR_TEST(noLocalDestinationIsCaptured) {
  const char* const local[] = {
      "10.0.0.1",        "10.255.255.255",  "172.16.0.1",      "172.31.255.254",
      "192.168.1.1",     "100.64.0.1",      "100.127.255.254", "169.254.1.1",
      "169.254.169.254", "169.254.255.255", "224.0.0.1",       "224.0.0.251",
      "224.0.0.252",     "239.255.255.250", "239.255.255.255", "255.255.255.255",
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

// Everything that is not local is still captured: public destinations
// (documentation addresses), the tunnel's DNS stand-ins (the sdk's defaults, so
// DNS still goes to the tunnel's resolver), the egress witness's probe address
// and the neighbors of every local range.
UR_TEST(everyOtherDestinationIsCaptured) {
  const char* const captured[] = {
      "192.0.2.1",       "198.51.100.1",    "203.0.113.1",     "65.49.70.65",
      "9.255.255.255",   "11.0.0.0",        "100.63.255.255",  "100.128.0.0",
      "169.253.255.255", "169.255.0.0",     "172.15.255.255",  "172.32.0.0",
      "192.167.255.255", "192.169.0.0",     "223.255.255.255", "240.0.0.1",
      "255.255.255.254",
  };
  for (const char* address : captured) {
    if (!urnw::CaptureV4Claims(address)) {
      UR_FAIL(std::string("the tunnel no longer captures ") + address);
    }
  }
  const char* const captured6[] = {"2001:db8::65:49:70:65", "2001:db8::1", "2001:db8:ffff::1",
                                   "fec0::1", "fbff:ffff::1"};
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
      "{ 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16, 100.64.0.0/10, 169.254.0.0/16, 224.0.0.0/4, "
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
  const std::string ruleset = ReadSource("NftRuleset.cpp");
  const std::string body = WithoutLineComments(
      FunctionBody(ruleset, "std::string BuildNftRuleset(const FilterConfig& cfg) {"));
  if (body.empty()) {
    UR_FAIL("could not read BuildNftRuleset in NftRuleset.cpp");
    return;
  }
  // no hand-written lan set, v6 permit or discovery group is left
  for (const char* literal : {"kLanV4Set", "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16",
                              "100.64.0.0/10", "224.0.0.0/24", "fe80::/10", "fc00::/7",
                              "ff02::/16", "ff05::1:3", "224.0.0.251", "ff02::fb"}) {
    if (Contains(body, literal)) {
      UR_FAIL(std::string("BuildNftRuleset still writes ") + literal + " by hand");
    }
  }
  for (const char* file : {"Tunnel.cpp", "NftRuleset.cpp"}) {
    if (Contains(ReadSource(file), "{ 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16 }")) {
      UR_FAIL(std::string(file) + " still carries the private-networks-only lan set");
    }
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

  const std::string install =
      FunctionBody(tunnel, "bool Tunnel::InstallRoutes(TunnelError* err) {");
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
