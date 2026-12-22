// The Convert to TAO screen's words (src/BittensorConvertText.hpp): each id the
// SDK's conversion snapshot names has a text, and each text takes the amounts it
// has places for. Free of GTK and the SDK.
// SPDX-License-Identifier: MPL-2.0
#include <set>
#include <string>
#include <string_view>

#include "BittensorConvertText.hpp"
#include "TestHarness.hpp"

namespace {

namespace convert = urnw::bittensor_convert;

bool Has(std::string_view text, std::string_view part) {
  return text.find(part) != std::string_view::npos;
}

}  // namespace

UR_TEST(BittensorConvertText_EveryIdHasItsWords) {
  for (const char* id : {
           "bittensor_convert_title", "bittensor_key_no_longer_here",
           "bittensor_convert_sending_title", "bittensor_convert_waiting_title",
           "bittensor_convert_done_title", "bittensor_convert_failed_title",
           "bittensor_convert_unknown_title", "bittensor_convert_body",
           "bittensor_key_deleted_body", "bittensor_convert_sending_body",
           "bittensor_convert_waiting_body", "bittensor_convert_done_body",
           "bittensor_convert_unknown_body", "bittensor_convert_fee_in_alpha",
           "bittensor_convert_remainder", "bittensor_convert_error_update",
           "bittensor_convert_error_nothing", "bittensor_convert_error_too_little",
           "bittensor_convert_error_amount_low", "bittensor_convert_error_amount_high",
           "bittensor_convert_error_amount", "bittensor_convert_error_impact",
           "bittensor_convert_error_price", "bittensor_convert_error_pending",
           "bittensor_convert_error_refused", "bittensor_convert_error_expired",
           "bittensor_convert_error_failed", "bittensor_key_failure_keychain",
           "bittensor_convert_error_chain", "bittensor_convert_confirm", "try_again", "done",
           "continue_txt"}) {
    const convert::Text* text = convert::TextFor(id);
    UR_EXPECT_TRUE_MSG(id, text != nullptr && std::string_view(text->key) == id);
    UR_EXPECT_TRUE_MSG(id, text != nullptr && !std::string_view(text->english).empty());
  }
  UR_EXPECT_TRUE(convert::TextFor("") == nullptr);
  UR_EXPECT_TRUE(convert::TextFor("bittensor_convert_of_a_newer_sdk") == nullptr);
}

UR_TEST(BittensorConvertText_EachTextTakesItsOwnAmounts) {
  std::set<std::string_view> keys;
  for (const convert::Text& text : convert::kTexts) {
    const std::string_view english = text.english;
    UR_EXPECT_TRUE_MSG(std::string("twice: ") + text.key, keys.insert(text.key).second);
    bool fits = false;
    switch (text.arg) {
      case convert::Arg::None:
        fits = !Has(english, "{");
        break;
      case convert::Arg::SoldThenReceived:
        fits = Has(english, "{0}") && Has(english, "{1}") && !Has(english, "{2}");
        break;
      case convert::Arg::Fee:
      case convert::Arg::Remainder:
      case convert::Arg::Error:
        fits = Has(english, "{}") && !Has(english, "{0}");
        break;
    }
    UR_EXPECT_TRUE_MSG(text.key, fits);
  }
  UR_EXPECT_TRUE(convert::TextFor("bittensor_convert_fee_in_alpha")->arg == convert::Arg::Fee);
  UR_EXPECT_TRUE(convert::TextFor("bittensor_convert_remainder")->arg == convert::Arg::Remainder);
  UR_EXPECT_TRUE(convert::TextFor("bittensor_convert_error_amount_low")->arg ==
                 convert::Arg::Error);
  UR_EXPECT_TRUE(convert::TextFor("bittensor_convert_error_amount_high")->arg ==
                 convert::Arg::Error);
}
