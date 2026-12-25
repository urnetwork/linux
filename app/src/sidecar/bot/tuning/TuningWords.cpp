// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/tuning/TuningWords.hpp"

#include <glib.h>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/Sentence.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/tuning/TuningRules.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string RunsWords(int64_t runs, int64_t likelyAll) {
  return Format(T_("tuning_runs", "Runs: {0} of about {1}"), CountText(runs), CountText(likelyAll));
}

std::string StateWords(const urnet::SidecarTuningRow& row, const std::string& device) {
  if (row.state == urnet::SidecarTuningRunning) return RunsWords(row.runs, row.likely_all);
  if (row.state == urnet::SidecarTuningPaused)
    return TuningPauseWords(row.pause_id, row.until_millis, device);
  if (row.state == urnet::SidecarTuningCannot)
    return TuningWhyNotWords(row.why_not_id, row.why_not, row.pays);
  return TuningVerdictWords(row.state);
}

}  // namespace

std::string TuningDeviceName(const std::string& name) {
  return name.empty() ? std::string(T_("remote_harnesses_unnamed", "Unnamed device"))
                      : Shown(name);
}

std::string TuningDeviceWords(const urnet::SidecarTuningDevice& device) {
  std::string state;
  if (device.status == urnet::SidecarHarnessDenied)
    state = T_("bot_run_denied", "Denied");
  else if (device.status == urnet::SidecarHarnessNotAnswering)
    state = T_("remote_harnesses_state_not_answering", "Not answering");
  else if (device.status == urnet::SidecarHarnessStopped)
    state = T_("bot_harnesses_not_ready", "Not ready");
  return JoinFacts({TuningDeviceName(device.name), state});
}

std::string TuningUnreadWords(const std::string& errorId, const std::string& device,
                              const std::string& failed) {
  if (device.empty()) return failed;
  const std::string on = InSentence(device);
  if (errorId == urnet::SidecarTuningOldDevice)
    return Format(T_("tuning_old_device", "Update URnetwork on {} to tune models there."), on);
  if (errorId == urnet::SidecarThreadLinkNotAnswering) return TuningAwayWords(device);
  if (errorId == urnet::SidecarThreadLinkStopped)
    return Format(T_("sidecar_thread_link_stopped", "{} is stopped."), on);
  if (errorId == urnet::SidecarThreadLinkDenied)
    return Format(T_("sidecar_thread_link_denied", "This device may not open sessions on {}."),
                  on);
  const std::string denied = DeniedWords(errorId, device);
  return denied.empty() ? failed : denied;
}

std::string TuningAwayWords(const std::string& device) {
  return Format(T_("sidecar_thread_link_not_answering", "{} isn’t answering."),
                InSentence(device));
}

std::string TuningGroupWords(const std::string& group, const std::string& plan,
                             const std::string& device) {
  if (group == urnet::SidecarTuningGroupActive) return T_("tuning_group_active", "Under way");
  if (group == urnet::SidecarTuningGroupYours)
    return T_("tuning_group_yours", "With your settings");
  if (group == urnet::SidecarTuningGroupPlan)
    return plan.empty() ? std::string(T_("picker_group_plans", "On your plans")) : Shown(plan);
  if (group == urnet::SidecarTuningGroupKey) return T_("tuning_group_key", "With your keys");
  if (group == urnet::SidecarTuningGroupComputer)
    return device.empty() ? std::string(T_("picker_group_device", "On this device")) : device;
  if (group == urnet::SidecarTuningGroupCannot) return T_("tuning_group_cannot", "Can’t be tuned");
  return T_("tuning_group_balance", "From your compute balance");
}

std::string TuningRowWords(const urnet::SidecarTuningRow& row, const std::string& device) {
  std::string used;
  if (!row.in_use_day.empty())
    used = row.stale_id.empty() ? TuningYoursWords(row.in_use_day)
                                : TuningStaleWords(row.stale_id, row.name);
  return JoinFacts({StateWords(row, device), used, Shown(row.provider_name)});
}

std::string TuningProgressWords(const urnet::SidecarTuningProgress& progress, bool running) {
  const auto amount = [&](int64_t value) {
    return progress.charged ? MoneyText(value, Money::Balance) : CountText(value);
  };
  return JoinFacts(
      {RunsWords(progress.runs, progress.runs + progress.likely_runs),
       // a run that was cut off counts as used too
       Format(T_("tuning_used", "Used {0} of {1}"), amount(progress.used), amount(progress.limit)),
       running && progress.likely_seconds > 0
           ? Format(T_("program_status_time_left", "about {} left"),
                    WaitText(progress.likely_seconds * 1000))
           : std::string()});
}

std::string TuningPauseWords(const std::string& pause, int64_t untilMillis,
                             const std::string& device) {
  if (pause == "stopped") return T_("tuning_pause_stopped", "You stopped it");
  if (pause == "away") return T_("tuning_pause_away", "Paused while you were away");
  if (pause == "restarted") return T_("tuning_pause_restarted", "Paused when the app closed");
  if (pause == "limit") return T_("tuning_pause_limit", "Reached your limit");
  if (pause == "plan_limit") {
    if (untilMillis <= 0) return T_("tuning_pause_plan", "Waiting for your plan’s limit");
    return Format(T_("tuning_pause_plan_until", "Waiting for your plan’s limit until {}"),
                  ClockText(untilMillis));
  }
  if (pause == "balance") return T_("tuning_pause_balance", "Your compute balance is used up");
  if (pause == "key_limit") return T_("tuning_pause_key_limit", "Your key reached its limit");
  if (pause == "refused")
    return T_("tuning_pause_refused", "The provider refused the model or the key");
  if (pause == "outage") return T_("tuning_pause_outage", "The model doesn’t answer");
  if (pause == "lost")
    return T_("tuning_pause_lost", "The last try was lost and may have been charged");
  if (pause == "turn") return T_("tuning_pause_turn", "Waiting for the other tuning to finish");
  if (pause == "computer")
    return device.empty()
               ? std::string(T_("tuning_pause_computer", "This device is full or locked"))
               : Format(T_("tuning_pause_device", "{} is full or locked"), InSentence(device));
  return T_("burner_paused", "Paused");
}

std::string TuningWhyNotWords(const std::string& id, const std::string& whyNot,
                              const std::string& pays) {
  if (id == urnet::SidecarTuningWhyNotProgram)
    return T_("tuning_why_program", "Runs in its own program, which these settings don’t reach");
  if (id == urnet::SidecarTuningWhyNotTools) return T_("tuning_why_tools", "Can’t use tools");
  if (id == urnet::SidecarTuningWhyNotPrice)
    return pays == urnet::SidecarTuningPaysKey
               ? T_("tuning_why_price_key", "Enter its price on the key’s page first")
               : T_("tuning_why_price", "Nobody knows what its calls cost");
  if (id == urnet::SidecarTuningWhyNotGone) return T_("picker_group_gone", "No longer offered");
  return whyNot.empty() ? std::string(T_("sidecar_state_unavailable", "Not available right now"))
                        : Shown(whyNot);
}

std::string TuningStaleWords(const std::string& stale, const std::string& model) {
  if (stale == "device")
    return Format(T_("tuning_stale_device",
                     "Your settings for {} were last changed on a device that can no longer change "
                     "them, so the release’s are used."),
                  InSentence(Shown(model)));
  if (stale == "other")
    return T_("tuning_stale_other",
              "Your settings were last changed by something other than your devices, so the "
              "release’s are used.");
  return T_("tuning_stale",
            "Your settings don’t fit this version, so the release’s are used.");
}

std::string TuningPaysWords(const std::string& pays, const std::string& plan,
                            const std::string& device) {
  if (pays == urnet::SidecarTuningPaysPlan)
    return Format(T_("tuning_pays_plan", "Each call counts toward the limits of {}."),
                  InSentence(Shown(plan)));
  if (pays == urnet::SidecarTuningPaysKey)
    return T_("tuning_pays_key", "Each call is billed to your key by its provider.");
  if (pays == urnet::SidecarTuningPaysBalance)
    return T_("tuning_pays_balance", "Each call is billed to your compute balance.");
  if (pays == urnet::SidecarTuningPaysComputer)
    return device.empty()
               ? std::string(T_("tuning_pays_computer",
                                "The model runs on this device, so its calls cost nothing."))
               : Format(T_("tuning_pays_device",
                           "The model runs on {}, so its calls cost nothing."),
                        InSentence(device));
  return {};
}

std::string TuningVerdictWords(const std::string& state) {
  if (state == urnet::SidecarTuningBetter) return T_("tuning_better", "Found better settings");
  if (state == urnet::SidecarTuningNoBetter)
    return T_("tuning_no_better", "No better than the release’s settings");
  if (state == urnet::SidecarTuningCantTell)
    return T_("tuning_cant_tell", "Can’t tell if any settings are better");
  if (state == urnet::SidecarTuningEnded)
    return T_("tuning_ended", "Something it measured has changed since. Tune again.");
  return {};
}

std::string TuningSettingName(const std::string& name) {
  if (name == "effort") return T_("models_effort", "Effort");
  if (name == "parse_gates")
    return T_("tuning_set_parse_gates", "Refuse edits that break a file");
  if (name == "fresh_retries") return T_("tuning_set_fresh_retries", "Start retries afresh");
  if (name == "guards") return T_("tuning_set_guards", "Stop when it repeats itself");
  if (name == "batch_reminders")
    return T_("tuning_set_batch_reminders", "Remind it to do steps together");
  if (name == "teacher_pack") return T_("tuning_set_teacher_pack", "Worked examples");
  if (name == "tuned_prompt")
    return T_("tuning_set_tuned_prompt", "Instructions written for this model");
  // a new one is never hidden
  return Shown(name);
}

std::string TuningSettingValue(const urnet::SidecarTuningSetting& setting) {
  if (!setting.effort.empty()) return Shown(setting.effort);
  return setting.on ? T_("on", "On") : T_("off", "Off");
}

std::string TuningFailedWords(const urnet::SidecarModelTuningSnapshot& now) {
  if (now.failed_reason == urnet::SidecarTuningOffline)
    return T_("bot_thr_offline", "You’re offline. Nothing was done.");
  if (now.failed_reason == urnet::SidecarTuningChanged)
    return T_("tuning_failed_changed",
              "It has changed in the meantime. Look at it again first.");
  if (now.failed_reason == urnet::SidecarTuningLimitInvalid)
    return TuningLimitWords(now.start ? now.start->charged
                                      : now.progress && now.progress->charged);
  if (now.failed_reason == urnet::SidecarTuningUnreachable)
    return Format(T_("tuning_failed_unreachable",
                     "{} isn’t answering. It may have been done anyway. Look at it again before "
                     "you try once more."),
                  InSentence(TuningDeviceName(now.device_name)));
  if (now.failed_reason == urnet::SidecarTuningBusy && !now.busy_name.empty())
    return Format(T_("tuning_busy", "{} is being tuned. Only one runs at a time."),
                  InSentence(Shown(now.busy_name)));
  return JoinFacts({T_("tuning_failed", "That couldn’t be done."), Shown(now.failed_detail)});
}

std::string TuningLimitWords(bool charged) {
  return charged ? T_("tuning_failed_limit_money",
                      "Enter an amount like 8.50, above what is already used.")
                 : T_("tuning_failed_limit_runs",
                      "Enter a whole number, above the runs already used.");
}

std::string TuningYoursWords(const std::string& day) {
  return Format(T_("tuning_yours", "Your settings from {}"), InSentence(TuningDayText(day)));
}

std::string TuningDayText(const std::string& day) {
  const TuningDate date = TuningDateOf(day);
  if (!date.isDay()) return Shown(day);
  // at noon, so that no time zone makes it another day
  GDateTime* noon = g_date_time_new_local(date.year, date.month, date.day, 12, 0, 0);
  if (!noon) return Shown(day);
  const int64_t millis = g_date_time_to_unix(noon) * 1000;
  g_date_time_unref(noon);
  return DayText(millis);
}

std::string TuningChangeText(int64_t percent) {
  const std::string text = PercentText(percent < 0 ? -percent : percent);
  if (percent == 0) return text;
  return (percent < 0 ? "−" : "+") + text;
}

}  // namespace urnw::sidecar::bot
