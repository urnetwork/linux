// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramNotices.hpp"

#include <string>

#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarProgramNoticesViewController;

std::string EndWords(const std::string& reason) {
  if (reason == urnet::SidecarProgramNoticeDone) return T_("program_status_completed", "Done");
  if (reason == urnet::SidecarProgramNoticeStopped) return T_("program_status_stopped", "Stopped");
  // of a schedule, which has no run of its own to open
  if (reason == urnet::SidecarProgramNoticeScheduleFailed)
    return T_("programs_schedule_notice_failed", "A scheduled run failed. The schedule goes on.");
  if (reason == urnet::SidecarProgramNoticeSchedulePaused)
    return T_("programs_schedule_notice_paused",
              "The schedule is paused. Open the program to see what to do.");
  return T_("program_status_failed", "Failed");
}

}  // namespace

ProgramNotices::ProgramNotices(Host& host, Notices& notices)
    : notices_(notices),
      following_(
          host,
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openProgramNoticesViewController(api);
          },
          [this](const urnet::SidecarProgramNoticesSnapshot* snapshot) {
            if (snapshot) Tell(*snapshot);
          }) {}

// One that no desktop took stays with the controller, for one that does.
void ProgramNotices::Tell(const urnet::SidecarProgramNoticesSnapshot& snapshot) {
  for (const auto& notice : ValuesOf(snapshot.notices)) {
    const std::string title =
        notice.name.empty() ? std::string(T_("bot_programs_title", "Programs")) : Within(notice.name);
    if (!notices_.Post(notice.key, title, EndWords(notice.reason), Section::Bot,
                       ProgramRoute(notice.program_id)))
      continue;
    following_.Act([key = notice.key](const Controller& c) { c.told(key); });
  }
}

}  // namespace urnw::sidecar::bot
