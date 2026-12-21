// The words of a client limit body (ClientLimitNotice.hpp, and
// SessionLimitNotice.hpp's, which share its Text), in the user's language.
// Every surface that shows one renders it here: the Connect page's notice, the
// desktop notification, the sign-in screens and the device list a refused
// sign-in opens.
//
// The free plan's body names the free plan's limit, so it is a plural (owner
// 2026-12-21: "Your free plan connects 2 devices at once."), looked up with TN_
// and its two English forms, the catalog's msgid and msgid_plural byte for byte
// (CatalogLookupTest). Every other body is T_ of its key and English.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstring>
#include <string>

#include "ClientLimitNotice.hpp"
#include "I18n.hpp"

namespace urnw {
namespace client_limit {

inline std::string BodyText(const Text& body) {
  if (std::strcmp(body.key, kUpgradeBody.key) == 0) {
    return Format(TN_("client_limit_upgrade_message_count",
                      "Your free plan connects {} device at once. Upgrade to UR Pro to connect "
                      "more, or disconnect URnetwork on another device.",
                      "Your free plan connects {} devices at once. Upgrade to UR Pro to connect "
                      "more, or disconnect URnetwork on another device.",
                      static_cast<unsigned long>(kFreePlanDeviceLimit)),
                  kFreePlanDeviceLimit);
  }
  return T_(body.key, body.english);
}

}  // namespace client_limit
}  // namespace urnw
