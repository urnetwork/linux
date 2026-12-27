// The price of one web search as the core writes it: an exact decimal number of dollars.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace urnw::sidecar::bot {

// "0.005" in billionths of a dollar. None for anything that is no such number, or that has more
// places than can be shown: a price is never rounded, and one that isn't known is not said.
inline std::optional<int64_t> NanoUsdOf(const std::string& usd) {
  constexpr size_t kMostWhole = 6, kPlaces = 9;
  const size_t point = usd.find('.');
  const std::string whole = usd.substr(0, point);
  std::string part = point == std::string::npos ? std::string() : usd.substr(point + 1);
  const auto isNumber = [](const std::string& text) {
    return !text.empty() && text.find_first_not_of("0123456789") == std::string::npos;
  };
  if (!isNumber(whole) || whole.size() > kMostWhole) return std::nullopt;
  if (point != std::string::npos && !isNumber(part)) return std::nullopt;
  while (!part.empty() && part.back() == '0') part.pop_back();
  if (part.size() > kPlaces) return std::nullopt;
  part.append(kPlaces - part.size(), '0');
  return std::stoll(whole) * 1'000'000'000 + std::stoll(part);
}

}  // namespace urnw::sidecar::bot
