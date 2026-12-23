// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/BotWords.hpp"

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

std::string ModelSeenWords(const std::string& label) {
  if (label == "local") return T_("bot_run_badge_local", "on this device");
  if (label == "A1" || label == "A2") return T_("bot_run_badge_tee", "in a TEE");
  if (label == "AP") return T_("bot_run_badge_provider", "provider trusted");
  if (label == "none") return T_("bot_run_badge_none",
                                 "not in a TEE: the provider can read this");
  return {};
}

std::string ModelPickSeenWords(const std::string& seen) {
  if (seen == urnet::SidecarBotModelSeenDevice) return ModelSeenWords("local");
  if (seen == urnet::SidecarBotModelSeenTee) return ModelSeenWords("A1");
  return {};
}

std::string PriceText(int64_t nanoUsd) { return MoneyText(nanoUsd, Money::Price); }

std::string SeverityWord(const std::string& severity) {
  if (severity == urnet::SidecarReviewSeverityMinor) return T_("delivery_review_minor",
                                                               "Minor note");
  if (severity == urnet::SidecarReviewSeverityMajor) return T_("delivery_review_major",
                                                               "Major issue");
  if (severity == urnet::SidecarReviewSeverityBlocker) return T_("delivery_review_blocker",
                                                                 "Blocking issue");
  return {};
}

std::string StepWord(const std::string& state) {
  if (state == "doing") return T_("bot_work_step_doing", "Doing");
  if (state == "done") return T_("bot_work_step_done", "Done");
  if (state == "failed") return T_("bot_work_step_failed", "Failed");
  if (state == "skipped") return T_("bot_work_step_skipped", "Skipped");
  if (state == "blocked") return T_("bot_work_step_blocked", "Blocked");
  return T_("bot_work_step_todo", "To do");
}

std::string FailedWords(const std::string& reason) {
  if (reason.empty()) return {};
  if (reason == "offline") return T_("bot_thr_offline", "You’re offline. Nothing was done.");
  if (reason == "changed") return T_("bot_thr_changed",
                                     "It changed since this was shown, and nothing was done. "
                                     "Read it again.");
  return T_("bot_run_answer_failed", "Your answer wasn’t taken");
}

std::string OfText(int64_t done, int64_t total) {
  return Format(T_("bot_work_of", "{0} of {1}"), done, total);
}

}  // namespace urnw::sidecar::bot
