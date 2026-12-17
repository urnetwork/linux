// The armed floor lets URnetwork's own provider traffic through and nothing of
// the user's (owner decisions 2026-12-16, fourth round: providing keeps working
// under lockdown, like the app's operator-service calls). The provider-only
// device is a socket of the daemon, so it leaves by the floor's first rules,
// the daemon's cgroup and its mark, and its replies come back through the input
// chain's established permit; everything else meets the floor's reject. Read
// from the pure ruleset builder (NftRuleset.cpp), for every floored state.
//
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "NftRuleset.hpp"
#include "Tunnel.hpp"

namespace {

urnw::FilterConfig ArmedLockdown() {
  urnw::FilterConfig cfg;
  cfg.state = urnw::FilterState::Armed;
  cfg.floor = true;
  cfg.cgroup.valid = true;
  cfg.cgroup.path = "system.slice/urnetworkd.service";
  cfg.cgroup.level = 2;
  cfg.socket_mark_proven = true;
  cfg.cgroup_socket_match_supported = true;
  return cfg;
}

// The text of one chain of the ruleset, from its header to its closing brace.
std::string Chain(const std::string& ruleset, const std::string& name) {
  const size_t start = ruleset.find("chain " + name + " {");
  if (start == std::string::npos) return std::string();
  const size_t end = ruleset.find("\n\t}", start);
  return ruleset.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool Before(const std::string& text, const std::string& first, const std::string& second) {
  const size_t a = text.find(first);
  const size_t b = text.find(second);
  return a != std::string::npos && b != std::string::npos && a < b;
}

}  // namespace

UR_TEST(HoldTrafficRuleset_TheArmedFloorLetsTheDaemonsProviderThrough) {
  for (const urnw::FilterState state :
       {urnw::FilterState::Armed, urnw::FilterState::Connecting}) {
    urnw::FilterConfig cfg = ArmedLockdown();
    cfg.state = state;
    if (state == urnw::FilterState::Connecting) cfg.tun_name = "urnet0";
    const std::string ruleset = urnw::BuildNftRuleset(cfg);
    UR_EXPECT_TRUE(urnw::RulesetHasBlockFloor(cfg));
    const std::string out = Chain(ruleset, urnw::kNftOutChainName);
    UR_EXPECT_TRUE_MSG(urnw::ToString(state), out.find("policy drop") != std::string::npos);
    // the daemon's cgroup and its mark are accepted ahead of the floor
    UR_EXPECT_TRUE_MSG(urnw::ToString(state),
                       Before(out, urnw::CgroupMatch(cfg.cgroup) + " counter accept",
                              "counter reject"));
    UR_EXPECT_TRUE_MSG(urnw::ToString(state),
                       Before(out, "meta mark " + urnw::MarkHex(cfg.mark) + " counter accept",
                              "counter reject"));
    // and their replies come back
    const std::string in = Chain(ruleset, urnw::kNftInChainName);
    UR_EXPECT_TRUE_MSG(urnw::ToString(state),
                       Before(in, "ct state established,related counter accept", "counter drop"));
  }
}
