// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/BotWords.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

std::string ModelSeenWords(const std::string& label) {
  if (label == "local") return T_("bot_run_badge_local", "on this device");
  if (label == "A1" || label == "A2") return T_("bot_run_badge_tee", "in a TEE");
  if (label == "AP") return T_("bot_run_badge_provider", "provider trusted");
  if (label == "none") return T_("bot_run_badge_none", "not in a TEE: the provider can read this");
  return {};
}

std::string EvidenceWords(const std::string& label) {
  const std::string words = ModelSeenWords(label);
  return words.empty() ? SanitizeExternalDisplayText(label) : words;
}

std::string ModelPickSeenWords(const std::string& seen) {
  if (seen == urnet::SidecarBotModelSeenDevice) return ModelSeenWords("local");
  if (seen == urnet::SidecarBotModelSeenTee) return ModelSeenWords("A1");
  return {};
}

std::string PriceText(int64_t nanoUsd) { return MoneyText(nanoUsd, Money::Price); }

std::string SeverityWord(const std::string& severity) {
  if (severity == urnet::SidecarReviewSeverityMinor)
    return T_("delivery_review_minor", "Minor note");
  if (severity == urnet::SidecarReviewSeverityMajor)
    return T_("delivery_review_major", "Major issue");
  if (severity == urnet::SidecarReviewSeverityBlocker)
    return T_("delivery_review_blocker", "Blocking issue");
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
  if (reason == "changed")
    return T_("bot_thr_changed",
              "It changed since this was shown, and nothing was done. "
              "Read it again.");
  return T_("bot_run_answer_failed", "Your answer wasn’t taken");
}

std::string BotFailedWords(const std::string& failedId) {
  if (failedId == urnet::SidecarBotFailedNotReady || failedId == urnet::SidecarBotFailedNoVault)
    return T_("storage_being_set_up",
              "Your private storage is still being set up. Try again in a moment.");
  if (failedId == urnet::SidecarBotFailedPickModel)
    return T_("bot_run_pick_model", "Pick a model to start.");
  if (failedId == urnet::SidecarBotFailedNothingToCompact)
    return T_("bot_run_compact_nothing", "Nothing to compact");
  return {};
}

std::string ThreadFailedWords(const std::string& failedId) {
  if (failedId == urnet::SidecarThreadFailedPlanNotAllowed ||
      failedId == urnet::SidecarThreadFailedModelRefused)
    return T_("bot_run_failed_model", "This model can’t be used here. Choose another one.");
  if (failedId == urnet::SidecarThreadFailedPlanLimit)
    return T_("bot_run_failed_plan_limit",
              "Your plan with the model’s "
              "company is used up until its "
              "limit resets.");
  if (failedId == urnet::SidecarThreadFailedInsufficientQuota)
    return T_("bot_run_failed_credit", "The balance or a budget doesn’t cover this.");
  if (failedId == urnet::SidecarThreadFailedCapacity)
    return T_("bot_run_failed_busy",
              "The model has no room right "
              "now. Try again in a few "
              "minutes.");
  if (failedId == urnet::SidecarThreadFailedPaused)
    return T_("bot_run_failed_paused",
              "Paid model calls are paused for "
              "everyone right now.");
  if (failedId == urnet::SidecarThreadFailedContextLength)
    return T_("bot_run_failed_long",
              "The session is too long "
              "for this model. Compact "
              "it or choose another "
              "model.");
  if (failedId == urnet::SidecarThreadFailedEngineFailed ||
      failedId == urnet::SidecarThreadFailedEgressUnavailable)
    return T_("bot_run_failed_engine", "The model stopped or couldn’t be reached. Try again.");
  if (failedId == urnet::SidecarThreadFailedDisclosureRequired)
    return T_("bot_run_failed_disclosure", "First accept who sees what is sent to this model.");
  if (failedId == urnet::SidecarThreadFailedServiceModel)
    return T_("bot_run_failed_limited",
              "This session read a Google calendar, which this model may not get. Use a model on "
              "this device, or one that may get it: with your own API key, or from a seller.");
  if (failedId == urnet::SidecarThreadFailedTeeUnverified)
    return T_("bot_run_failed_unproved",
              "The model’s machine couldn’t prove what it runs, so nothing was sent.");
  return {};
}

std::string OfText(int64_t done, int64_t total) {
  return Format(T_("bot_work_of", "{0} of {1}"), done, total);
}

std::string NameOfModel(const std::string& name, const std::string& id) {
  return SanitizeExternalDisplayText(name.empty() ? id : name);
}

std::string AgentsText(int64_t count) {
  return Format(
      TN_("bot_harnesses_agents", "{} agent", "{} agents", static_cast<unsigned long>(count)),
      CountText(count));
}

std::string SessionsText(int64_t count, const std::string& status) {
  if (count > 0)
    return Format(TN_("bot_harnesses_sessions", "{} session", "{} sessions",
                      static_cast<unsigned long>(count)),
                  CountText(count));
  const bool answers =
      status == urnet::SidecarHarnessReady || status == urnet::SidecarHarnessWorking;
  return answers ? T_("bot_harnesses_no_sessions", "No sessions") : "";
}

std::string KeptWords(const std::string& keptId) {
  if (keptId == urnet::SidecarLeftOpenKeptWork) return T_("kept_title", "Unsaved work");
  if (keptId == urnet::SidecarLeftOpenKeptUnread)
    return T_("bot_thr_kept_unread", "Couldn’t check for unsaved work");
  return {};
}

std::string AnswerOn(const std::vector<std::string>& devices, bool more) {
  std::vector<std::string> names;
  for (const auto& device : devices)
    names.push_back(InSentence(SanitizeExternalDisplayText(device)));
  if (names.empty())
    return T_("bot_run_request_elsewhere", "This can be answered on another device");
  if (names.size() == 1) return Format(T_("bot_run_answer_on_one", "Answer on {}"), names[0]);
  if (more)
    return Format(T_("bot_run_answer_on_more", "Answer on {0}, {1} or another of your devices"),
                  names[0], names[1]);
  if (names.size() == 2)
    return Format(T_("bot_run_answer_on_two", "Answer on {0} or {1}"), names[0], names[1]);
  return Format(T_("bot_run_answer_on_three", "Answer on {0}, {1} or {2}"), names[0], names[1],
                names[2]);
}

std::string ComputeHoldWords() {
  return T_("compute_hold",
            "Compute is paused for this network. Your cloud computers were stopped, and what was "
            "synced is still there. Contact support.");
}

std::string LinkUnreadWords(const std::string& errorId, const std::string& device) {
  const std::string on = InSentence(device);
  if (errorId == urnet::SidecarThreadLinkNotAnswering)
    return Format(T_("sidecar_thread_link_not_answering", "{} isn’t answering."), on);
  if (errorId == urnet::SidecarThreadLinkStopped)
    return Format(T_("sidecar_thread_link_stopped", "{} is stopped."), on);
  if (errorId == urnet::SidecarThreadLinkStoppedCredit)
    return Format(T_("sidecar_thread_link_stopped_credit", "{} is stopped until credit is added."),
                  on);
  if (errorId == urnet::SidecarThreadLinkStoppedHold) return ComputeHoldWords();
  if (errorId == urnet::SidecarThreadLinkDenied)
    return Format(T_("sidecar_thread_link_denied", "This device may not open sessions on {}."), on);
  return {};
}

std::string DeniedWords(const std::string& errorId, const std::string& device) {
  if (errorId == urnet::SidecarHarnessDeniedByFeature)
    return T_("bot_harnesses_denied_feature",
              "Your network has this turned off. An Owner or Admin can change it.");
  if (errorId == urnet::SidecarHarnessDeniedByPolicy)
    return T_("bot_harnesses_denied_policy",
              "This isn’t available in your "
              "network.");
  if (errorId == urnet::SidecarErrorUnsupported)
    return T_("ur_older_than_app",
              "ur on this computer is older than "
              "this app. Update ur to use this.");
  if (errorId == urnet::SidecarReadNotAllowed && !device.empty())
    return Format(T_("sidecar_thread_link_denied", "This device may not open sessions on {}."),
                  InSentence(SanitizeExternalDisplayText(device)));
  // the unlock's own words, but for those that speak of a saved login
  if (errorId == urnet::SidecarUnlockNoAgent)
    return T_("unlock_unsupported",
              "URnetwork can’t ask for an unlock on "
              "this computer, so it can’t show this "
              "here.");
  const std::string kind = urnet::sidecarUnlockKindOf(errorId);
  if (kind == urnet::SidecarUnlockKindCannotAsk || errorId == urnet::SidecarUnlockStillOpen ||
      errorId == urnet::SidecarUnlockTooMany) {
    const Words why = burner::UnlockWords(errorId);
    if (why.key) return T_(why.key, why.english);
  }
  return {};
}

}  // namespace urnw::sidecar::bot
