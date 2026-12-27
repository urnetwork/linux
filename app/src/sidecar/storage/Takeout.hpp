// What Storage's row says of the readable copy (ST21).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

// How it stands, or what it is. Null is not known.
std::string TakeoutLine(const urnet::SidecarTakeoutSnapshot* now);

}  // namespace urnw::sidecar::storage
