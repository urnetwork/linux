// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/LeftOpenNotice.hpp"

#include <cstdint>
#include <string>

#include "I18n.hpp"
#include "sidecar/Page.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarLeftOpenNoticeViewController;

// One at a time: a week that is told takes the place of the one before.
constexpr const char* kNotice = "bot-left-open";

unsigned long Many(int64_t count) { return static_cast<unsigned long>(count); }

// "3 new · 2 waiting for over a week"; a count of nothing is left out.
std::string Counts(int64_t fresh, int64_t waiting) {
  const std::string news =
      Format(TN_("bot_thr_weekly_new", "{} new", "{} new", Many(fresh)), CountText(fresh));
  const std::string waits = Format(TN_("bot_thr_weekly_waiting", "{} waiting for over a week",
                                       "{} waiting for over a week", Many(waiting)),
                                   CountText(waiting));
  return JoinFacts({fresh > 0 ? news : "", waiting > 0 ? waits : ""});
}

}  // namespace

LeftOpenNotice::LeftOpenNotice(Host& host, Notices& notices)
    : notices_(notices),
      following_(
          host,
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openLeftOpenNoticeViewController(api);
          },
          [this](const urnet::SidecarLeftOpenNoticeSnapshot* snapshot) {
            if (snapshot) Tell(*snapshot);
          }) {}

// One that no desktop took stays with the controller, which gives it again.
void LeftOpenNotice::Tell(const urnet::SidecarLeftOpenNoticeSnapshot& snapshot) {
  if (!snapshot.notice) return;
  const auto& notice = *snapshot.notice;
  if (!notices_.Post(kNotice, T_("agent_prefs_digest", "Weekly digest of what’s left open"),
                     Counts(notice.new_count, notice.waiting_count), Section::Bot, Route{"T35"}))
    return;
  following_.Act([key = notice.key](const Controller& c) { c.told(key); });
}

}  // namespace urnw::sidecar::bot
