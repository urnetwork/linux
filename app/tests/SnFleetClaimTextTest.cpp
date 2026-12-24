// The Top 200 screen's words (src/SnFleetClaimText.hpp): the SDK names a text by
// its id and hands the numbers beside it, so a row that is missing draws nothing
// where the user has to read what a tap costs, and a row that takes the wrong
// number shows a brace. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#include <set>
#include <string>
#include <string_view>

#include "SnFleetClaimText.hpp"
#include "TestHarness.hpp"

namespace {

namespace claim = urnw::fleet_claim;

bool Has(std::string_view text, std::string_view part) {
  return text.find(part) != std::string_view::npos;
}

}  // namespace

// Every id the claim snapshot can name (sdk SnFleetClaimViewController), but the
// two that count devices.
UR_TEST(SnFleetClaimText_EveryIdHasItsWords) {
  for (const char* id : {
           // titles
           "earnings_top200_claiming_soon", "top200_claim_owner_title",
           "top200_claim_no_payout_title", "top200_claim_not_yet_title", "claim_your_spot",
           "top200_claim_again_title", "top200_claim_new_key_title",
           "top200_claim_wallet_sign_title", "top200_claim_wallet_register_title",
           "top200_claim_window_title", "top200_claim_cost_title", "top200_claim_top_up_title",
           "top200_claim_convert_all_title", "top200_claim_needs_device_title",
           "top200_claim_converting_title", "top200_claim_funds_title",
           "top200_claim_registering_title", "top200_claim_choosing_title",
           "top200_claim_publishing_title", "top200_claim_devices_title",
           "top200_claim_done_title", "top200_claim_elsewhere_title",
           "top200_claim_failed_title",
           // bodies, details and the warning
           "earnings_top200_claiming_soon_body", "top200_claim_owner_body",
           "top200_claim_no_payout_body", "top200_claim_not_yet_body", "top200_claim_ready_body",
           "top200_claim_ready_cost", "top200_claim_ready_cost_wallet",
           "leaderboard_protocol_claim_warning", "top200_claim_again_body",
           "top200_claim_new_key_body", "top200_claim_wallet_sign_body",
           "top200_claim_wallet_register_body", "top200_claim_window_body",
           "top200_claim_cost_body", "top200_claim_top_up_body", "top200_claim_convert_all_body",
           "top200_claim_needs_device_update", "top200_claim_needs_device_online",
           "top200_claim_needs_device_stopped", "top200_claim_converting_body",
           "top200_claim_funds_body", "top200_claim_registering_body",
           "top200_claim_choosing_body", "top200_claim_publishing_body",
           "top200_claim_devices_body", "top200_claim_done_renew", "top200_claim_elsewhere_body",
           // a claim that stopped
           "bittensor_key_failure_keychain", "top200_claim_error_no_store",
           "top200_claim_error_server", "top200_claim_error_chain", "top200_claim_error_refused",
           "bittensor_error_message_mismatch", "top200_claim_error_list",
           "top200_claim_error_top_up", "top200_claim_error_closed", "top200_claim_error_old_key",
           // this device's row
           "top200_claim_device_joining", "top200_claim_device_in", "top200_claim_device_left",
           "top200_claim_device_left_now", "top200_claim_device_stopped",
           "top200_claim_leave_failed",
           // buttons, links and the notification
           "bittensor_key_set_up", "earnings_top200_see_board", "continue_txt",
           "top200_claim_convert_all_confirm", "bittensor_choose_wallet",
           "bittensor_manual_copy_command", "try_again", "top200_claim_leave",
           "top200_claim_rejoin", "top200_claim_reminder_title", "top200_claim_reminder_body"}) {
    const claim::Text* text = claim::TextFor(id);
    UR_EXPECT_TRUE_MSG(id, text != nullptr && std::string_view(text->key) == id);
    UR_EXPECT_TRUE_MSG(id, text != nullptr && !std::string_view(text->english).empty());
  }
}

UR_TEST(SnFleetClaimText_AnUnknownIdDrawsNothing) {
  UR_EXPECT_TRUE(claim::TextFor("") == nullptr);
  UR_EXPECT_TRUE(claim::TextFor("top200_claim_of_a_newer_sdk") == nullptr);
  // the two plurals are gettext's, worded in SnFleetClaimWords.cpp
  UR_EXPECT_TRUE(claim::TextFor(claim::kBoundBodyId) == nullptr);
  UR_EXPECT_TRUE(claim::TextFor("top200_claim_still_to_update") == nullptr);
}

// A text has exactly the places the values given to it fill.
UR_TEST(SnFleetClaimText_EachTextTakesItsOwnValues) {
  std::set<std::string_view> keys;
  for (const claim::Text& text : claim::kTexts) {
    const std::string_view english = text.english;
    UR_EXPECT_TRUE_MSG(std::string("twice: ") + text.key, keys.insert(text.key).second);
    bool fits = false;
    switch (text.arg) {
      case claim::Arg::None:
        fits = !Has(english, "{");
        break;
      case claim::Arg::Date:
      case claim::Arg::Amount:
        fits = Has(english, "{}") && !Has(english, "{0}");
        break;
      case claim::Arg::ReadyOfChosen:
        fits = Has(english, "{0}") && Has(english, "{1}") && !Has(english, "{2}");
        break;
      case claim::Arg::ConvertAll:
        fits = Has(english, "{0}") && Has(english, "{1}") && Has(english, "{2}");
        break;
    }
    UR_EXPECT_TRUE_MSG(text.key, fits);
  }
  UR_EXPECT_TRUE(claim::TextFor("top200_claim_funds_body")->arg == claim::Arg::Amount);
  UR_EXPECT_TRUE(claim::TextFor("top200_claim_wallet_register_body")->arg == claim::Arg::Amount);
  UR_EXPECT_TRUE(claim::TextFor("top200_claim_window_body")->arg == claim::Arg::Date);
  // what is sold, what it brings, and what to send instead, in this order
  UR_EXPECT_TRUE(Has(claim::TextFor("top200_claim_convert_all_body")->english,
                     "all {0} into about {1}."));
  UR_EXPECT_TRUE(Has(claim::TextFor("top200_claim_convert_all_body")->english,
                     "send about {2} TAO"));
}
