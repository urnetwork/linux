// The words of the Convert to TAO screen (BittensorConvertScreen) by the ids the
// SDK's conversion snapshot names (sdk BittensorConvertSnapshot): the id is the
// localization key, and this gives it its English and says which of the
// snapshot's amounts its placeholder takes. The amounts come ready to draw, with
// their unit. The SDK decides which text shows when; nothing here does.
//
// Free of GTK, gettext and the SDK (tests/BittensorConvertTextTest.cpp).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace urnw::bittensor_convert {

// What fills a text's placeholder.
enum class Arg {
  None,
  SoldThenReceived,  // sold_text, then received_text
  Fee,               // fee_text
  Remainder,         // remainder_text
  Error,             // error_text
};

struct Text {
  const char* key;
  const char* english;
  Arg arg = Arg::None;
};

inline constexpr Text kTexts[] = {
    // titles
    {"bittensor_convert_title", "Convert SN25α to TAO"},
    {"bittensor_key_no_longer_here", "This app no longer has the key"},
    {"bittensor_convert_sending_title", "Sending your conversion"},
    {"bittensor_convert_waiting_title", "Waiting for Bittensor"},
    {"bittensor_convert_done_title", "Converted"},
    {"bittensor_convert_failed_title", "Nothing was converted"},
    {"bittensor_convert_unknown_title", "Check your balance"},
    // bodies
    {"bittensor_convert_body",
     "The TAO lands on this same key. To send it, use a Bittensor wallet with your recovery "
     "phrase."},
    {"bittensor_key_deleted_body",
     "Claims keep working. To transfer or convert your SN25α, or to claim a Top 200 spot, use a "
     "Bittensor wallet holding your recovery phrase."},
    {"bittensor_convert_sending_body", "This usually takes a few seconds."},
    {"bittensor_convert_waiting_body",
     "Your conversion was sent. It usually takes about a minute. You can close the app and look "
     "again later."},
    {"bittensor_convert_done_body", "{0} became {1}.", Arg::SoldThenReceived},
    {"bittensor_convert_unknown_body",
     "We couldn't confirm what this conversion did. Check your balance before you convert again."},
    // the form's notes
    {"bittensor_convert_fee_in_alpha",
     "This key has too little TAO for the fee, so it pays about {} instead.", Arg::Fee},
    {"bittensor_convert_remainder",
     "The other {} converts too, because Bittensor doesn't keep a balance that small.",
     Arg::Remainder},
    // errors
    {"bittensor_convert_error_update",
     "Bittensor changed how converting works. The app needs an update before it can convert."},
    {"bittensor_convert_error_nothing", "There's no SN25α on this key yet."},
    {"bittensor_convert_error_too_little",
     "This key holds too little SN25α to convert. It has to cover the fee and Bittensor's "
     "smallest conversion."},
    {"bittensor_convert_error_amount_low", "The smallest conversion is about {}.", Arg::Error},
    {"bittensor_convert_error_amount_high", "You can convert up to {}.", Arg::Error},
    {"bittensor_convert_error_amount", "Enter an amount, like 1.5."},
    {"bittensor_convert_error_impact",
     "That much at once would move the price too far. Convert less at a time."},
    {"bittensor_convert_error_price",
     "The price moved, so nothing was sent. Check the new numbers and try again."},
    {"bittensor_convert_error_pending",
     "Another transaction from this key is still on its way. Try again in a few minutes."},
    {"bittensor_convert_error_refused",
     "Bittensor refused this conversion. Nothing was charged."},
    {"bittensor_convert_error_expired",
     "This conversion didn't go through in time, and now it can't. Nothing was charged."},
    {"bittensor_convert_error_failed",
     "Bittensor couldn't complete this conversion, so nothing was sold. The network fee was still "
     "charged."},
    {"bittensor_key_failure_keychain",
     "Couldn't read this device's secure storage. Unlock your device and try again."},
    {"bittensor_convert_error_chain", "Couldn't reach Bittensor. Try again in a minute."},
    // buttons
    {"bittensor_convert_confirm", "Convert"},
    {"try_again", "Try again"},
    {"done", "Done"},
    {"continue_txt", "Continue"},
};

// The text for an id, null for "" (draw nothing) and for an id this build does
// not know, which draws nothing either.
constexpr const Text* TextFor(std::string_view id) noexcept {
  if (id.empty()) return nullptr;
  for (const Text& text : kTexts) {
    if (id == text.key) return &text;
  }
  return nullptr;
}

}  // namespace urnw::bittensor_convert
