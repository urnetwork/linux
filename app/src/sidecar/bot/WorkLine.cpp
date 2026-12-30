// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/WorkLine.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "RunCounts.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

using Status = urnet::SidecarWorkStatus;

std::string OutcomeWord(const std::string& outcome) {
  if (outcome == urnet::SidecarWorkOutcomeDone) return T_("program_status_completed", "Done");
  if (outcome == urnet::SidecarWorkOutcomeStopped) return T_("program_status_stopped", "Stopped");
  if (outcome == urnet::SidecarWorkOutcomeFailed) return T_("program_status_failed", "Failed");
  if (outcome == urnet::SidecarWorkOutcomeEnded) return T_("program_status_ended", "Ended");
  return {};
}

bool Over(const Status& status) { return status.outcome != urnet::SidecarWorkOutcomeNone; }

}  // namespace

std::optional<Dot> WorkDot(const std::string& activity) {
  if (activity == urnet::SidecarWorkActivityWorking) return Dot::Working;
  if (activity == urnet::SidecarWorkActivityWaiting) return Dot::Waiting;
  if (activity == urnet::SidecarWorkActivityIdle) return Dot::Idle;
  if (activity == urnet::SidecarWorkActivityOffline) return Dot::Offline;
  return std::nullopt;
}

std::string WorkActivityWord(const std::string& activity) {
  if (activity == urnet::SidecarWorkActivityWorking) return T_("program_status_working", "Working");
  if (activity == urnet::SidecarWorkActivityWaiting) return T_("program_status_waiting", "Waiting");
  if (activity == urnet::SidecarWorkActivityIdle) return T_("program_status_idle", "Idle");
  if (activity == urnet::SidecarWorkActivityOffline) return T_("program_status_offline", "Offline");
  return {};
}

std::optional<ProgressBar> WorkBar(const Status& status) {
  if (status.bar == urnet::SidecarWorkBarFilled) {
    return ProgressBar{ProgressBar::Form::Filled, {{status.fraction, status.failed_fraction}}};
  }
  if (status.bar == urnet::SidecarWorkBarSegments) {
    ProgressBar bar{ProgressBar::Form::Segments, {}};
    for (const auto& step : ValuesOf(status.segments)) {
      const bool failed = step.state == urnet::SidecarWorkStepFailed;
      bar.parts.push_back({step.fraction, failed ? step.fraction : 0});
    }
    return bar;
  }
  if (status.bar == urnet::SidecarWorkBarStriped) return ProgressBar{};
  return std::nullopt;
}

std::string WorkCountsWords(const std::optional<urnet::SidecarWorkCounts>& counts, bool page) {
  std::vector<std::string> facts;
  if (counts) {
    for (const RunCountPart& part : RunCountParts(RunCountsOf(*counts), page)) {
      facts.push_back(Format(CountedText(part.key, part.one, part.other,
                                         static_cast<unsigned long>(part.count)),
                             CountText(part.count)));
    }
  }
  return JoinFacts(facts);
}

bool HasNoPlan(const Status& status) {
  return status.state == urnet::SidecarWorkRun && status.kind == urnet::SidecarWorkKindNoGoal;
}

bool ShowsWork(const Status& status) {
  if (!HasNoPlan(status)) return status.state == urnet::SidecarWorkRun;
  return status.activity == urnet::SidecarWorkActivityWorking ||
         status.activity == urnet::SidecarWorkActivityWaiting ||
         !WorkCountsWords(status.counts).empty();
}

std::string WorkProgressWords(const Status& status, bool page) {
  if (status.state == urnet::SidecarWorkLoading)
    return T_("program_status_loading", "Loading program status");
  if (status.state == urnet::SidecarWorkNoRuns) return T_("program_status_no_runs", "No runs yet");
  if (status.state != urnet::SidecarWorkRun)
    return T_("program_status_unavailable", "Program status unavailable");
  const std::string outcome = OutcomeWord(status.outcome);
  const std::string failed =
      status.failed > 0
          ? Format(T_("program_status_failed_count", "{} failed"), CountText(status.failed))
          : "";
  if (status.kind == urnet::SidecarWorkKindSteps || status.kind == urnet::SidecarWorkKindCount) {
    std::string count = Format(T_("program_status_progress_count", "{0} of {1}"),
                               CountText(status.finished), CountText(status.total));
    if (!status.unit.empty()) {
      count =
          Format(T_("program_status_count_with_unit", "{0} {1}"), count, InSentence(status.unit));
    }
    if (!outcome.empty()) {
      count = status.outcome == urnet::SidecarWorkOutcomeDone
                  ? outcome
                  : Format(T_("program_status_outcome_at_count", "{0} at {1}"), outcome, count);
    }
    return JoinFacts({count, failed,
                      status.added > 0 ? Format(TN_("bot_work_added", "{} added", "{} added",
                                                    static_cast<unsigned long>(status.added)),
                                                status.added)
                                       : "",
                      !Over(status) && status.time_left_seconds > 0
                          ? Format(T_("program_status_time_left", "about {} left"),
                                   WaitText(status.time_left_seconds * 1000))
                          : ""});
  }
  if (status.kind == urnet::SidecarWorkKindNoGoal) {
    // how it ended comes first, and no agent of it runs any more
    return JoinFacts(
        {outcome, WorkCountsWords(status.counts, page),
         outcome.empty() && status.has_agents_running && status.agents_running > 0
             ? Format(TN_("program_status_agents_running", "{} agent running", "{} agents running",
                          static_cast<unsigned long>(status.agents_running)),
                      status.agents_running)
             : ""});
  }
  if (!outcome.empty()) return outcome;
  if (status.kind == urnet::SidecarWorkKindOpenEnded) {
    const std::string facts = JoinFacts(
        {status.has_open
             ? Format(T_("program_status_open_steps", "{} open"), CountText(status.open))
             : "",
         status.has_done_24h ? Format(T_("program_status_recent_steps", "{0} done in {1} h"),
                                      CountText(status.done_24h), CountText(24))
                             : ""});
    return facts.empty() ? T_("program_status_no_end", "no end set") : facts;
  }
  return T_("program_status_progress_unavailable", "Progress unavailable");
}

std::string WorkActivityWords(const Status& status) {
  const std::string word = WorkActivityWord(status.activity);
  if (word.empty()) return {};
  // since when it does nothing, or isn't seen: at work, the last thing it did is now
  std::string since;
  if (status.last_active_at_millis > 0) {
    if (status.activity == urnet::SidecarWorkActivityIdle) {
      since = Format(T_("program_status_active_time", "active {}"),
                     AgoText(status.last_active_at_millis));
    } else if (status.activity == urnet::SidecarWorkActivityOffline) {
      since =
          Format(T_("bot_work_seen_ago", "last seen {}"), AgoText(status.last_active_at_millis));
    }
  }
  return JoinFacts({word, SanitizeExternalDisplayText(status.activity_text), since,
                    status.extra_runs > 0
                        ? Format(TN_("program_status_extra_runs", "+{} run", "+{} runs",
                                     static_cast<unsigned long>(status.extra_runs)),
                                 status.extra_runs)
                        : ""});
}

WorkLine::WorkLine(std::function<void()> open, bool page) : page_(page) {
  add_css_class("ur-bot-line");
  set_tooltip_text(T_("bot_work_open_plan", "Open the plan"));
  words_.add_css_class("ur-sc-detail");
  words_.set_xalign(0);
  words_.set_wrap(true);
  column_.set_margin_top(4);
  column_.set_margin_bottom(4);
  column_.append(progress_);
  column_.append(words_);
  column_.append(activity_);
  set_child(column_);
  signal_clicked().connect([open = std::move(open)] {
    if (open) open();
  });
  set_visible(false);
}

void WorkLine::Show(const Status* status) {
  shown_ = status ? std::optional(*status) : std::nullopt;
  Draw();
}

void WorkLine::SetLow(bool low) {
  if (std::exchange(low_, low) != low) Draw();
}

void WorkLine::Draw() {
  const Status* status = shown_ ? &*shown_ : nullptr;
  const bool shows = status && ShowsWork(*status);
  set_visible(shows);
  if (!shows) return;
  std::string words = WorkProgressWords(*status, page_);
  // how it ended, or an activity that isn't known: no dot says either
  const auto dot = WorkDot(status->activity);
  std::string activity = Over(*status) || !dot ? "" : WorkActivityWords(*status);
  // what a run without a plan did stands on its one line, after what it does now
  const bool planless = HasNoPlan(*status);
  if (planless && !activity.empty()) {
    activity = JoinFacts({activity, std::exchange(words, {})});
  }
  const bool activityAlone = (low_ || planless) && !activity.empty();
  const auto bar = planless ? std::nullopt : WorkBar(*status);
  progress_.set_visible(bar.has_value());
  words_.set_visible(!bar && !activityAlone);
  if (bar) {
    progress_.Show(*bar, activityAlone ? "" : words);
  } else {
    SetWords(words_, words);
  }
  activity_.set_visible(!activity.empty());
  auto* line = dynamic_cast<Gtk::Box*>(activity_.get_first_child());
  auto* said = line ? dynamic_cast<Gtk::Label*>(line->get_last_child()) : nullptr;
  if (!activity.empty()) {
    // the dot keeps its pulse while only the words change
    if (said && activityId_ == status->activity) {
      SetWords(*said, activity);
    } else {
      if (line) activity_.remove(*line);
      activity_.append(*MakeStatus(*dot, activity));
      activityId_ = status->activity;
    }
  }
  kit::SetAccessibleLabel(*this, JoinFacts({words, activity}));
}

}  // namespace urnw::sidecar::bot
