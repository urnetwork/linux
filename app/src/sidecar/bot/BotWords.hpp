// The Bot's words for the ids and numbers of its controllers' snapshots, which more
// than one of its screens says.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <vector>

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
// Why the Bot didn't take a message, a change of model or a compacting (SidecarBotFailed*).
// "" for a cause this build doesn't know: the core's own text of it is for a log.
std::string BotFailedWords(const std::string& failedId);
// Why a run or a compacting ended on an error (SidecarThreadFailed*), as BotFailedWords.
std::string ThreadFailedWords(const std::string& failedId);
// "3 of 12".
std::string OfText(int64_t done, int64_t total);

// A model as every screen names it; its full id where the sdk has no name for it.
std::string NameOfModel(const std::string& name, const std::string& id);
// "2 agents": those inside one session.
std::string AgentsText(int64_t count);
// "3 sessions" of a harness, by how it stands (SidecarHarness*). That there are none is known
// only of one that answers: "" for every other.
std::string SessionsText(int64_t count, const std::string& status);
// Whether this computer keeps folders whose work isn't saved, or couldn't be asked
// (SidecarLeftOpenKept*). "" where there is nothing to say of it.
std::string KeptWords(const std::string& keptId);

// Where an approval that this device may not decide can be answered. It names no more
// devices than the sdk gives, and never says that one of them is on.
std::string AnswerOn(const std::vector<std::string>& devices, bool more);

// Why this device can't open what runs on the person's other devices, by the id that a list,
// one device or a link that didn't open has: the network's settings, the computer's own
// unlock, or an older ur. "" for none that is to be said. `device` is the name of the one
// asked, "" where there is no single one.
std::string DeniedWords(const std::string& errorId, const std::string& device = {});
// An operator's hold stopped the network's cloud computers. Why isn't known, and never guessed.
std::string ComputeHoldWords();
// Why another device doesn't answer on the link to it: a SidecarThreadLink* id, "" for any other.
std::string LinkUnreadWords(const std::string& errorId, const std::string& device);

}  // namespace urnw::sidecar::bot
