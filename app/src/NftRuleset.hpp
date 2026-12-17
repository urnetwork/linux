// The pure half of the daemon's nftables policy: BuildNftRuleset, what it
// derives from a FilterConfig and the small helpers it shares with Tunnel.cpp.
// NftRuleset.cpp is free of every syscall, so the unit tests render and read
// the real ruleset of every state on any machine, while Tunnel.cpp's NetFilter
// applies it. The FilterConfig, the states and the rest of the public surface
// stay in Tunnel.hpp.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "Tunnel.hpp"

namespace urnw {

// A tun or link name the kernel accepts and nft can match by name.
bool ValidInterfaceName(const std::string& name);

// A mark as nft and ip-rule spell it, "0x%08x".
std::string MarkHex(uint32_t mark);

// Whether a cgroup ref can be written into a rule at all (the pure half of
// CgroupInstallable, Tunnel.cpp).
bool CgroupQuotable(const CgroupRef& ref);

// The `socket cgroupv2 level N "path"` match for a ref.
std::string CgroupMatch(const CgroupRef& ref);

}  // namespace urnw
