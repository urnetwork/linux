// The ST18 actions possible from one Storage().State() reading. The menu
// carries none of these, even when its destination is this page.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <string>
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

// The sdk's Storage controller projects the available controls and
// retires them when the window expires. Absence always means no buttons.
inline bool CanPair(const nlohmann::json& state) {
  return state.contains("pairing_controls") && state.at("pairing_controls").is_object();
}

inline bool PairingOpen(const nlohmann::json& state) {
  return CanPair(state) && state.at("pairing_controls").value("open", false);
}

// Match the action on the button to the latest sdk reading. A redraw
// may be queued behind the click, even when the number has changed.
inline bool Permitted(const nlohmann::json& state, const PairAction& action) {
  if (!CanPair(state)) return false;
  const auto& controls = state.at("pairing_controls");
  if (action.kind == PairAct::Open) return controls.contains("open") && !PairingOpen(state);
  if (action.peer.empty()) return false;
  if (action.kind == PairAct::Start && action.pairing.empty()) {
    const auto& candidates = controls.at("candidates");
    return std::find(candidates.begin(), candidates.end(), action.peer) != candidates.end();
  }
  if (action.pairing.empty() || !state.contains("pairings")) return false;
  const auto choice = controls.at("actions").value(action.pairing, "");
  for (const auto& row : state.at("pairings")) {
    if (row.value("peer_id", "") != action.peer || row.value("pairing_id", "") != action.pairing) continue;
    if (action.kind == PairAct::Unpair) return choice == "unpair";
    if (action.kind == PairAct::Start) return choice == "start";
    return choice == "compare" && SafetyNumber(action.number) && action.number == row.value("number", "");
  }
  return false;
}

}  // namespace urnw::networkpage
