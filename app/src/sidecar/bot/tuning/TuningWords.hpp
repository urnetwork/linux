// The words of tuning (B9), by the ids that the sdk's two controllers have. An amount and a
// change are the core's own figures, never worked out here.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "sidecar/Kit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// In all of these `device` names the other computer of the person whose tuning it is, ""
// for this one.

// What a computer is called.
std::string TuningDeviceName(const std::string& name);
// The same with why it can't be opened now, where it can't.
std::string TuningDeviceWords(const urnet::SidecarTuningDevice& device);
// Why another computer's tunings couldn't be read, `failed` for a reason without words here.
std::string TuningUnreadWords(const std::string& errorId, const std::string& device,
                              const std::string& failed);
// Another computer that doesn't answer now: the page shows what it said last.
std::string TuningAwayWords(const std::string& device);

// The name over the models that stand together. A plan's is its own.
std::string TuningGroupWords(const std::string& group, const std::string& plan,
                             const std::string& device);
// A model's line in the list: how its tuning stands, then whose settings it uses.
std::string TuningRowWords(const urnet::SidecarTuningRow& row, const std::string& device);
// "Runs: 84 of about 300 · Used $4.10 of $25 · about 90m left".
std::string TuningProgressWords(const urnet::SidecarTuningProgress& progress, bool running);
// Why a tuning stands still, and when it goes on where that is known.
std::string TuningPauseWords(const std::string& pause, int64_t untilMillis,
                             const std::string& device);
// Why a model can't be tuned; the core's own words where a reason has none here.
std::string TuningWhyNotWords(const std::string& id, const std::string& whyNot,
                              const std::string& pays);
// Why the person's settings don't count now.
std::string TuningStaleWords(const std::string& stale, const std::string& model);
// What pays, said before it starts and on the model's page. "" for one unknown here.
std::string TuningPaysWords(const std::string& pays, const std::string& plan,
                            const std::string& device);
// What a finished tuning says.
std::string TuningVerdictWords(const std::string& state);
// What one setting is called; its id where this build has no words for it.
std::string TuningSettingName(const std::string& name);
std::string TuningSettingValue(const urnet::SidecarTuningSetting& setting);
// Why the last act wasn't done.
std::string TuningFailedWords(const urnet::SidecarModelTuningSnapshot& now);
// What a limit has to be: money is written with a point in every language, as the sdk reads
// it.
std::string TuningLimitWords(bool charged);
// "Your settings from 24 Dec 2026".
std::string TuningYoursWords(const std::string& day);
std::string TuningDayText(const std::string& day);
// "−25%", "+13%": a change always has its sign.
std::string TuningChangeText(int64_t percent);

}  // namespace urnw::sidecar::bot
