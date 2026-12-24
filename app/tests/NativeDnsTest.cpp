// Native DNS for apps outside the tunnel (NativeDns.hpp): which resolvers the
// forwarder asks, and the two message checks it makes. Synthetic data only:
// documentation addresses (RFC 5737, RFC 3849) and .example names.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>
#include <vector>

#include "NativeDns.hpp"

namespace {

using urnw::native_dns::NativeResolvers;
using urnw::native_dns::ResolvConfNameservers;
using urnw::native_dns::ResponseMatches;
using urnw::native_dns::ServfailFor;
using urnw::native_dns::Sources;

const std::vector<std::string> kTunnelResolvers = {"65.49.70.65", "2001:db8::65:49:70:65"};

// systemd-resolved's uplink list while the tunnel is up: the physical link's
// servers and the tun's.
const char* const kResolvedUplinks =
    "# This is /run/systemd/resolve/resolv.conf managed by man:systemd-resolved(8).\n"
    "nameserver 192.0.2.53\n"
    "nameserver 65.49.70.65\n"
    "nameserver 2001:db8::53\n"
    "nameserver 2001:db8::65:49:70:65\n"
    "search home.example\n";

std::vector<std::string> V(std::initializer_list<const char*> values) {
  return std::vector<std::string>(values.begin(), values.end());
}

// A query for www.example. A (id 0xbeef, RD).
std::string Query() {
  std::string query("\xbe\xef\x01\x00\x00\x01\x00\x00\x00\x00\x00\x00", 12);
  query += std::string("\x03www\x07" "example\x00", 13);
  query += std::string("\x00\x01\x00\x01", 4);
  return query;
}

}  // namespace

UR_TEST(NativeDns_ResolvConfNameserversReadsOnlyAddresses) {
  const auto servers = ResolvConfNameservers(
      "# comment\n"
      "nameserver 192.0.2.1\n"
      "  nameserver\t198.51.100.1  # trailing\n"
      "nameserver fe80::1%eth0\n"
      "nameserver not-an-address\n"
      "nameservers 203.0.113.1\n"
      "; nameserver 203.0.113.2\n"
      "options edns0\n"
      "nameserver 2001:db8::1");
  UR_EXPECT_TRUE(servers == V({"192.0.2.1", "198.51.100.1", "fe80::1%eth0", "2001:db8::1"}));
}

// The root cause of excluded apps resolving through the tunnel: the system
// resolver's own list names the tunnel's resolvers. The native ones are the
// physical link's, never the tunnel's.
UR_TEST(NativeDns_ResolvedUplinksWithoutTheTunnelResolvers) {
  Sources sources;
  sources.resolvedUplinks = kResolvedUplinks;
  sources.resolvConf = "nameserver 127.0.0.53\n";
  UR_EXPECT_TRUE(NativeResolvers(sources, kTunnelResolvers) == V({"192.0.2.53", "2001:db8::53"}));
}

UR_TEST(NativeDns_TierThreeBackupIsTheMachinesOwnList) {
  Sources sources;
  sources.resolvConfBackup = "nameserver 198.51.100.53\nnameserver 65.49.70.65\n";
  // the file the tunnel wrote names only its own
  sources.resolvConf = "nameserver 65.49.70.65\n";
  UR_EXPECT_TRUE(NativeResolvers(sources, kTunnelResolvers) == V({"198.51.100.53"}));
}

UR_TEST(NativeDns_ResolvconfInterfacesOtherThanTheTun) {
  Sources sources;
  sources.tunName = "urnet0";
  sources.resolvconfInterfaces = {{"urnet0", "nameserver 65.49.70.65\n"},
                                  {"wlan0.dhcp", "nameserver 203.0.113.53\n"}};
  sources.resolvConf = "nameserver 65.49.70.65\n";
  UR_EXPECT_TRUE(NativeResolvers(sources, kTunnelResolvers) == V({"203.0.113.53"}));
}

// A loopback forwarder answers through the tunnel; it is asked only when no
// source names anything else, so an app outside the tunnel still resolves.
UR_TEST(NativeDns_LoopbackOnlyWhenNothingElse) {
  Sources withPublic;
  withPublic.resolvConfBackup = "nameserver 127.0.1.1\nnameserver 192.0.2.53\n";
  UR_EXPECT_TRUE(NativeResolvers(withPublic, kTunnelResolvers) == V({"192.0.2.53"}));

  Sources loopbackOnly;
  loopbackOnly.resolvConfBackup = "nameserver 127.0.1.1\n";
  UR_EXPECT_TRUE(NativeResolvers(loopbackOnly, kTunnelResolvers) == V({"127.0.1.1"}));

  Sources nothing;
  nothing.resolvConf = "nameserver 65.49.70.65\n";
  UR_EXPECT_TRUE(NativeResolvers(nothing, kTunnelResolvers).empty());
}

UR_TEST(NativeDns_AtMostThreeEachOnce) {
  Sources sources;
  sources.resolvedUplinks =
      "nameserver 192.0.2.1\nnameserver 192.0.2.1\nnameserver 192.0.2.2\n"
      "nameserver 192.0.2.3\nnameserver 192.0.2.4\n";
  UR_EXPECT_TRUE(NativeResolvers(sources, kTunnelResolvers) ==
                 V({"192.0.2.1", "192.0.2.2", "192.0.2.3"}));
}

UR_TEST(NativeDns_ResponseMatchesOnlyTheReplyToTheQuery) {
  const std::string query = Query();
  std::string reply = query;
  reply[2] = static_cast<char>(0x81);
  reply[3] = static_cast<char>(0x80);
  UR_EXPECT_TRUE(ResponseMatches(query, reply));
  // another id
  std::string otherId = reply;
  otherId[1] = 0x00;
  UR_EXPECT_FALSE(ResponseMatches(query, otherId));
  // a query, not a response
  UR_EXPECT_FALSE(ResponseMatches(query, query));
  // another question
  std::string otherQuestion = reply;
  otherQuestion[13] = 'x';
  UR_EXPECT_FALSE(ResponseMatches(query, otherQuestion));
  UR_EXPECT_FALSE(ResponseMatches(query, reply.substr(0, 11)));
}

UR_TEST(NativeDns_ServfailKeepsTheIdAndTheQuestion) {
  const std::string query = Query();
  const std::string servfail = ServfailFor(query);
  UR_EXPECT_EQ(query.size(), servfail.size());
  UR_EXPECT_TRUE(ResponseMatches(query, servfail));
  UR_EXPECT_EQ(0x81, static_cast<unsigned char>(servfail[2]));  // QR, RD
  UR_EXPECT_EQ(0x82, static_cast<unsigned char>(servfail[3]));  // RA, SERVFAIL
  UR_EXPECT_EQ(1, static_cast<int>(servfail[5]));
  for (int i = 6; i < 12; ++i) UR_EXPECT_EQ(0, static_cast<int>(servfail[i]));
  // a message without one readable question gets the header alone
  std::string twoQuestions = query;
  twoQuestions[5] = 2;
  UR_EXPECT_EQ(static_cast<size_t>(12), ServfailFor(twoQuestions).size());
  UR_EXPECT_TRUE(ServfailFor(query.substr(0, 5)).empty());
}
