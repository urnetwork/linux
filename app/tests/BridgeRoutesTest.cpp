// The network's own devices: their prefixes go into the tunnel or nowhere, a
// network without them keeps the ruleset it had, and what this machine's own
// network is stays out of them.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include "NativeDns.hpp"
#include "Tunnel.hpp"
#include "TunnelPolicy.hpp"

#include <string>
#include <vector>

namespace {

using urnw::FilterConfig;
using urnw::FilterState;

const std::vector<std::string> kPrefixes = {"10.77.1.9/16", "10.77.3.4/32", "100.64.8.1/32",
                                            "fd12:3456:789a::1/48", "not a prefix"};

FilterConfig ConfigFor(FilterState state, bool floor) {
  FilterConfig cfg;
  cfg.state = state;
  cfg.floor = floor;
  cfg.tun_name = "urnet0";
  cfg.tunnel_resolvers = {"192.0.2.53"};
  cfg.bridge_routes = kPrefixes;
  return cfg;
}

UR_TEST(BridgeRoutes_LeaveThroughTheTunnelOrNotAtAll) {
  const std::string refuse4 =
      urnw::BridgeRoutesRefuseRule(false, "{ 10.77.0.0/16, 100.64.8.1 }");
  const std::string refuse6 = urnw::BridgeRoutesRefuseRule(true, "{ fd12:3456:789a::/48 }");
  for (const FilterState state :
       {FilterState::Connecting, FilterState::Armed, FilterState::Connected}) {
    for (const bool floor : {false, true}) {
      if (state == FilterState::Armed && !floor) continue;
      const std::string rules = urnw::BuildNftRuleset(ConfigFor(state, floor));
      const size_t out = rules.find(std::string("chain ") + urnw::kNftOutChainName);
      const size_t at = rules.find(refuse4, out);
      UR_EXPECT_TRUE_MSG(urnw::ToString(state), out != std::string::npos && at != std::string::npos);
      UR_EXPECT_TRUE(rules.find(refuse6, at) != std::string::npos);
      // before the permits that let the lan out, and after the tunnel's own
      UR_EXPECT_TRUE(at < rules.find(urnw::LanAcceptRule(false), out));
      UR_EXPECT_TRUE(rules.find(refuse6, out) < rules.find(urnw::LanAcceptRule(true), out));
      if (state != FilterState::Armed)
        UR_EXPECT_TRUE(rules.find("oifname \"urnet0\" counter accept", out) < at);
      // and what this machine forwards for others
      const size_t forward = rules.find(std::string("chain ") + urnw::kNftFwdChainName);
      UR_EXPECT_TRUE(rules.find(refuse4, forward) != std::string::npos);
    }
  }
}

UR_TEST(BridgeRoutes_NoneLeaveTheRulesetAsItWas) {
  FilterConfig cfg = ConfigFor(FilterState::Connected, true);
  cfg.bridge_routes.clear();
  FilterConfig unread = cfg;
  unread.bridge_routes = {"not a prefix", ""};
  UR_EXPECT_EQ(urnw::BuildNftRuleset(cfg), urnw::BuildNftRuleset(unread));
}

UR_TEST(BridgeRoutes_AnArmedFloorLetsTheNetworkOneIsOnOut) {
  const std::vector<std::string> kept =
      urnw::WithoutOwnAddresses(kPrefixes, {"10.77.200.4", "fe80::1"});
  UR_EXPECT_EQ(size_t{3}, kept.size());
  UR_EXPECT_EQ(std::string("10.77.3.4/32"), kept.front());
}

UR_TEST(BridgeRoutes_ResolversOffThisMachineOnly) {
  urnw::native_dns::Sources sources;
  sources.resolvConf = "nameserver 127.0.0.53\n";
  UR_EXPECT_TRUE(urnw::native_dns::OutsideResolvers(sources, {}).empty());
  sources.resolvedUplinks = "nameserver 192.0.2.1\nnameserver 192.0.2.53\nnameserver fe80::1%eth0\n";
  const auto told = urnw::native_dns::OutsideResolvers(sources, {"192.0.2.53"});
  UR_EXPECT_EQ(size_t{2}, told.size());
  UR_EXPECT_EQ(std::string("fe80::1"), told.back());
}

}  // namespace
