// The ST18 actions possible from one Storage().State() reading. The menu
// carries none of these, even when its destination is this page.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace urnw::networkpage {

enum class PairAct { Open, Start, Match, Mismatch, Unpair };

struct PairAction {
  PairAct kind;
  std::string peer;
  std::string pairing;
  std::string number;

  bool operator==(const PairAction& other) const {
    return kind == other.kind && peer == other.peer && pairing == other.pairing && number == other.number;
  }
};

// SDK FormatSafetyNumber prints twelve groups of five digits in three
// lines. Never put malformed data in the number's place.
inline bool SafetyNumber(const std::string& number) {
  if (number.size() != 71) return false;
  for (size_t index = 0; index < number.size(); ++index) {
    if (index % 6 == 5) {
      if (number[index] != (index % 24 == 23 ? '\n' : ' ')) return false;
    } else if (number[index] < '0' || number[index] > '9') {
      return false;
    }
  }
  return true;
}

inline bool Available(const nlohmann::json& state, const std::string& part) {
  if (state.contains("unavailable")) {
    for (const auto& failed : state.at("unavailable")) {
      if (failed.value("part", "") == part) return false;
    }
  }
  return true;
}

inline bool CanPair(const nlohmann::json& state) {
  return state.contains("status") && state.at("status").is_object() &&
         state.at("status").value("mode", "") == "island" &&
         state.at("status").value("holder_this", false) &&
         Available(state, "status") && Available(state, "pairings");
}

// Reject clicks after expiry even if no state change has arrived yet.
inline bool PairingOpen(const nlohmann::json& state) {
  using namespace std::chrono;
  const auto now = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
  return state.value("pairing_open", false) && now < state.value("pairing_open_until_millis", int64_t{0});
}

// Bind the click to the current opening, peer, pairing and exact number.
// Incoming offers need a separate choice of peer. A local match alone
// never says a pairing is standing.
inline bool Permitted(const nlohmann::json& state, const PairAction& action) {
  if (!CanPair(state)) return false;
  if (action.kind == PairAct::Open) return !PairingOpen(state);
  if (action.peer.empty()) return false;
  const bool open = PairingOpen(state);
  if (action.kind == PairAct::Start && action.pairing.empty() && open && state.contains("candidates")) {
    for (const auto& row : state.at("candidates")) {
      if (row.value("sidecar_id", "") == action.peer && row.value("state", "") == "live") return true;
    }
  }
  if (!state.contains("pairings")) return false;
  for (const auto& row : state.at("pairings")) {
    if (row.value("peer_id", "") != action.peer || row.value("pairing_id", "") != action.pairing ||
        action.pairing.empty()) continue;
    const std::string phase = row.value("state", "");
    if (action.kind == PairAct::Unpair) return phase == "paired";
    if (action.kind == PairAct::Start) return open && phase == "incoming";
    return open && phase == "confirming" && !row.value("confirmed", false) &&
           SafetyNumber(action.number) && action.number == row.value("number", "");
  }
  return false;
}

}  // namespace urnw::networkpage
