// A review in Bridge concerns only the current personal listeners:publish
// text. The sdk checks this exact version, revision and locale on acceptance.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace urnw::networkpage {

// The first review can precede the desktop's overlay address. Keep the
// actual protocol and port visible in the app without creating a copy target.
inline std::string ReviewEndpoint(const nlohmann::json& entry) {
  const auto address = entry.value("address", "");
  if (!address.empty()) return address;
  auto label = entry.value("name", "");
  if (label.empty()) label = entry.value("proto", "");
  if (label.empty()) label = entry.at("kind").get<std::string>();
  if (entry.contains("port")) label += ":" + std::to_string(entry.at("port").get<uint32_t>());
  return label;
}

struct Publication {
  int64_t version;
  int64_t revision;
  std::string locale;
  std::string label;
  std::string summary;
  std::string asks;
  std::vector<std::string> exposed;
  std::vector<std::string> privateItems;
};

inline std::optional<Publication> PublicationOf(const nlohmann::json& list, const nlohmann::json& policy) {
  try {
    const auto state = list.at("disclosure").get<std::string>();
    if ((state != "required" && state != "grace") || list.at("v") != 1 ||
        policy.value("policy_version", int64_t{0}) <= 0 || !policy.value("unavailable", "").empty()) return {};
    for (const auto& text : policy.at("disclosures")) {
      if (text.at("id") != "listeners:publish") continue;
      if (text.at("scope") != "person" || text.at("asks") != true ||
          !text.at("exposed").is_array() || !text.at("private").is_array()) return {};
      Publication shown{};
      shown.version = text.at("version");
      shown.revision = text.at("revision");
      shown.locale = text.at("locale");
      shown.summary = text.at("summary");
      shown.asks = text.at("asks_text");
      shown.label = text.value("label_text", "");
      for (const auto& part : text.at("exposed")) shown.exposed.push_back(part.get<std::string>());
      for (const auto& part : text.at("private")) shown.privateItems.push_back(part.get<std::string>());
      if (shown.version <= 0 || shown.revision < 0 || shown.locale.empty() || shown.summary.empty() ||
          shown.asks.empty() || shown.version != list.at("disclosure_version")) return {};
      return shown;
    }
  } catch (const nlohmann::json::exception&) {
  }
  return {};
}

// Acknowledging the disclosure does not itself approve the desktop's
// first list. A peer's or a network administrator's choice is never ours.
inline bool MayPublish(const nlohmann::json& list, const nlohmann::json& device) {
  return list.value("v", 0) == 1 && list.value("disclosure", "") == "acknowledged" &&
         device.value("whose", "") == "this_device" && device.contains("withheld") &&
         device.at("withheld") == "device" && device.contains("entries") && device.at("entries").is_array();
}

}  // namespace urnw::networkpage
