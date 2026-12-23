// The Bot's words for the ids and numbers of its controllers' snapshots, which more
// than one of its screens says.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnw::sidecar::bot {

// How a model's answer was protected, from its attestation's label. "" for not known.
std::string ModelSeenWords(const std::string& label);
// The same, of a model that a secret went to (T38): a label this build has no words for
// stands as it is, since something is known and only its name isn't.
std::string EvidenceWords(const std::string& label);
// The same, of a model that is chosen (SidecarBotRunModel.seen).
std::string ModelPickSeenWords(const std::string& seen);
// USD of a price, to the cent and to four places under one.
std::string PriceText(int64_t nanoUsd);
// "minor", "major", "blocker"; "" for none.
std::string SeverityWord(const std::string& severity);
// A step of a plan.
std::string StepWord(const std::string& state);
// Why an answer was not taken (SidecarRunQuestion*, SidecarRunRequest*). "" for none.
std::string FailedWords(const std::string& reason);
// "3 of 12".
std::string OfText(int64_t done, int64_t total);

}  // namespace urnw::sidecar::bot
