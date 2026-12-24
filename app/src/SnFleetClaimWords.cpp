// SPDX-License-Identifier: MPL-2.0
#include "SnFleetClaimWords.hpp"

#include <cstdint>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "SnFleetClaimText.hpp"

namespace urnw {
namespace {

std::string MomentText(int64_t millis) { return LocalDateTime(millis / 1000); }

std::string Fill(const fleet_claim::Text& text, const urnet::SnFleetClaimSnapshot& snapshot,
                 int64_t dateMillis) {
  const char* words = g_dpgettext2(GETTEXT_PACKAGE, text.key, text.english);
  switch (text.arg) {
    case fleet_claim::Arg::None:
      break;
    case fleet_claim::Arg::Date:
      return Format(words, MomentText(dateMillis));
    case fleet_claim::Arg::Amount:
      return Format(words, snapshot.amount_text);
    case fleet_claim::Arg::ReadyOfChosen:
      return Format(words, snapshot.ready, snapshot.chosen);
    case fleet_claim::Arg::ConvertAll:
      return Format(words, snapshot.sold_text, snapshot.received_text, snapshot.amount_text);
  }
  return words;
}

}  // namespace

std::string FleetClaimText(const std::string& id, const urnet::SnFleetClaimSnapshot& snapshot) {
  if (id == fleet_claim::kBoundBodyId) {
    const int64_t bound = snapshot.bound < 0 ? 0 : snapshot.bound;
    return Format(TN_("top200_claim_done_body", "{} device is in it.", "{} devices are in it.",
                      static_cast<unsigned long>(bound)),
                  bound);
  }
  const fleet_claim::Text* text = fleet_claim::TextFor(id);
  return text ? Fill(*text, snapshot, snapshot.date_millis) : std::string();
}

std::string FleetClaimLabel(const std::string& id) {
  return FleetClaimText(id, urnet::SnFleetClaimSnapshot{});
}

std::string FleetClaimDeviceText(const urnet::SnFleetClaimSnapshot& snapshot) {
  const fleet_claim::Text* text = fleet_claim::TextFor(snapshot.device_text_id);
  return text ? Fill(*text, snapshot, snapshot.device_date_millis) : std::string();
}

std::string FleetClaimStillToUpdateText(const urnet::SnFleetClaimSnapshot& snapshot) {
  if (snapshot.still_to_update <= 0) return {};
  return Format(TN_("top200_claim_still_to_update",
                    "{} device can't be picked yet. It may need an update.",
                    "{} devices can't be picked yet. They may need an update.",
                    static_cast<unsigned long>(snapshot.still_to_update)),
                snapshot.still_to_update);
}

std::string FleetClaimLeaveBody(const urnet::SnFleetClaimSnapshot& snapshot) {
  return Format(T_("top200_claim_leave_body",
                   "When the next epoch starts, on {}, it's out of the spot and in the pool. Your "
                   "other devices stay in the spot."),
                MomentText(snapshot.device_date_millis));
}

}  // namespace urnw
