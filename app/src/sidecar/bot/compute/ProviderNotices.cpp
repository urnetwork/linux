// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ProviderNotices.hpp"

#include <algorithm>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar::bot {
namespace {

using Notice = urnet::SidecarModelProviderNotice;
using Snapshot = urnet::SidecarModelProvidersSnapshot;

// One for each provider: a later one stands in its place, also in that of an earlier start.
std::string IdOf(const std::string& provider) { return "model-provider-" + provider; }

std::string NameOf(const Notice& notice) {
  return InSentence(SanitizeExternalDisplayText(notice.name));
}

std::string TitleOf(const Notice& notice) {
  return Format(notice.again    ? T_("overrun_again", "{} charged past a budget again")
                : notice.paused ? T_("overrun_pause_title", "{} is paused for your network")
                : notice.can_answer
                    ? T_("overrun_title_admin", "{} charged past a budget")
                    : T_("overrun_title_member", "{} charged past your budget"),
                NameOf(notice));
}

// What is asked, and of whom. Not what it cost, nor whose budget it was: a locked screen may
// show these words, and the page has the rest.
std::string BodyOf(const Notice& notice) {
  if (!notice.can_answer)
    return Format(T_("overrun_asked",
                     "Your network’s admins were asked whether to keep using {}."),
                  NameOf(notice));
  if (notice.can_stop) return Format(T_("overrun_stop_ask", "Stop using {}?"), NameOf(notice));
  // it was answered already, and there is nothing to stop from here
  if (notice.again) return {};
  return Format(T_("overrun_question", "Keep using {}?"), NameOf(notice));
}

// Whether what was told still holds. A sidecar that comes back has no notices of before.
bool Holds(const Snapshot& snapshot, const std::string& provider) {
  const auto& rows = ValuesOf(snapshot.rows);
  return std::any_of(rows.begin(), rows.end(), [&](const urnet::SidecarModelProviderRow& row) {
    return row.key == provider &&
           (row.question ||
            (row.state == urnet::SidecarModelProviderKept && 0 < row.since_answer_count));
  });
}

}  // namespace

ProviderNotices::ProviderNotices(Host& host, Notices& notices)
    : notices_(notices),
      following_(
          host,
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openModelProvidersViewController(api);
          },
          [this](const Snapshot* snapshot) {
            if (snapshot) Tell(*snapshot);
          }) {}

void ProviderNotices::Tell(const Snapshot& snapshot) {
  for (const Notice& notice : ValuesOf(snapshot.notices)) {
    const auto told = told_.find(notice.provider);
    if (told != told_.end() && told->second == notice.key) continue;
    // where no desktop took it, it is told with the next answer
    if (notices_.Post(IdOf(notice.provider), TitleOf(notice), BodyOf(notice), Section::Account,
                      ProvidersRoute(notice.provider)))
      told_[notice.provider] = notice.key;
  }
  if (!snapshot.read || snapshot.read->state != urnet::SidecarReadContent) return;
  for (auto told = told_.begin(); told != told_.end();) {
    if (Holds(snapshot, told->first)) {
      ++told;
      continue;
    }
    notices_.Withdraw(IdOf(told->first));
    told = told_.erase(told);
  }
}

}  // namespace urnw::sidecar::bot
