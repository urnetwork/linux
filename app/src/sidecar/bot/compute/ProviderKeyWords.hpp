// The words of the person's own provider keys (A7 to A9), from the values and the ids that
// the sdk's controller gives. Amounts are "about", and one that isn't known is never told
// as $0.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// "Anthropic key"
std::string KeyTitle(const std::string& name);
// "About $4.10 of $20 this month", or the limit alone. "" for a key that isn't connected.
std::string KeyMonthWords(const urnet::SidecarProviderKeyRow& key);
std::string KeyLimitWords(bool noLimit, int64_t limitNanoUsd);
// A key's most urgent state in few words, "" for one that works.
std::string KeyStateWords(const urnet::SidecarProviderKeyRow& key);
std::string KeyPriceWords(const urnet::SidecarProviderKeyModelRow& model);
// Why an act wasn't done or a field wasn't taken: `name` is the provider's, `other` the one
// that a key turned out to be of, and `most` the end of a count.
std::string KeyErrorWords(const std::string& error, const std::string& name,
                          const std::string& other = {}, int64_t most = 0);
// Who reads what is sent there: an address by its host, where it has a name of the person's.
std::string KeyReader(const urnet::SidecarProviderKeyStep& step);

}  // namespace urnw::sidecar::bot
