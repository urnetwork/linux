// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunActs.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"

namespace urnw::sidecar::bot {
namespace {

bool Has(const std::optional<urnet::StringList>& ids, const std::string& id) {
  const auto& all = ValuesOf(ids);
  return std::find(all.begin(), all.end(), id) != all.end();
}

std::string FailedText(const urnet::SidecarRunActs& acts) {
  if (acts.failed.empty()) return {};
  const std::string& id = acts.failed_id;
  if (id == urnet::SidecarRunActTaken) return T_("run_act_failed_taken",
                                                 "The agent has read this message already.");
  if (id == urnet::SidecarRunActOlder) return T_("run_act_failed_older",
                                                 "Update URnetwork on the other device first.");
  if (id == urnet::SidecarRunActNotSent) return T_("run_act_failed_not_sent",
                                                   "The other device wasn’t reached. Nothing "
                                                   "changed.");
  if (id == urnet::SidecarRunActUnsure) return T_("run_act_failed_unsure",
                                                  "No answer came. The session shows what "
                                                  "happened.");
  return acts.failed == urnet::SidecarRunActStopJob
             ? T_("run_act_failed_refused_job", "This job has ended or can’t be stopped.")
             : T_("run_act_failed_refused_message", "This message can’t be taken back.");
}

}  // namespace

bool IsStoppingJob(const std::optional<urnet::SidecarRunActs>& acts, const std::string& jobId) {
  return acts && Has(acts->stopping_job_ids, jobId);
}

QueuedMessages::QueuedMessages(std::function<void(const std::string& id)> takeBack)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), takeBack_(std::move(takeBack)) {
  append(rows_);
  failed_.Show("");
  append(failed_);
  set_visible(false);
}

void QueuedMessages::Show(const std::optional<urnet::SidecarQueuedMessageList>& queued,
                          const std::optional<urnet::SidecarRunActs>& acts) {
  const auto& messages = ValuesOf(queued);
  std::vector<std::string> keys;
  if (!messages.empty()) keys.push_back("");  // the heading's
  for (const auto& message : messages) keys.push_back(message.id);
  rows_.Show(keys, [&](Row& row, size_t at) {
    if (at == 0) {
      row.SetTitle(T_("run_act_queued", "Waiting to be read"));
      return;
    }
    const auto& message = messages[at - 1];
    row.SetTitleLines(3);
    row.SetTitle(SanitizeExternalDisplayText(message.text));
    row.SetNote(message.how == urnet::SidecarThreadSaySteer ? T_("run_act_queued_steer",
                                                                 "Read after this step")
                                                         : T_("run_act_queued_follow_up",
                                                              "Read when the agent is done"));
    if (acts && Has(acts->taking_back_ids, message.id)) {
      row.SetBusy(true);
    } else if (message.can_take_back) {
      row.SetAction({T_("run_act_take_back", "Take back"), [this, id = message.id] { takeBack_(id); }});
    } else {
      row.SetValue({});  // an agent's, a schedule's or another person's
    }
  });
  const std::string failed = acts ? FailedText(*acts) : std::string();
  if (failed != failedShown_) {
    failedShown_ = failed;
    if (!failed.empty()) Announce(*this, failed);
  }
  failed_.Show(failed);
  set_visible(!messages.empty() || !failed.empty());
}

}  // namespace urnw::sidecar::bot
