// The words of the Top 200 screen (SnFleetClaimScreen) by the ids the SDK's
// claim snapshot names (sdk SnFleetClaimSnapshot): the id is the localization
// key, and this gives it its English and says which of the snapshot's values its
// placeholder takes. The SDK decides which text shows when; nothing here does.
//
// Free of GTK, gettext and the SDK (tests/SnFleetClaimTextTest.cpp). The two
// texts that count devices are plurals, which gettext looks up from literals, so
// they are not in the table: SnFleetClaimWords.cpp words them (kBoundBodyId, and
// top200_claim_still_to_update, which has a field of its own).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string_view>

namespace urnw::fleet_claim {

// What fills a text's placeholder.
enum class Arg {
  None,
  Date,           // the snapshot's date (or the device row's, for its texts)
  Amount,         // amount_text
  ReadyOfChosen,  // ready, then chosen
  ConvertAll,     // sold_text, received_text, then amount_text
};

// the claimed spot's body: how many devices are in it (the snapshot's bound)
inline constexpr std::string_view kBoundBodyId = "top200_claim_done_body";

struct Text {
  const char* key;
  const char* english;
  Arg arg = Arg::None;
};

inline constexpr Text kTexts[] = {
    // titles
    {"earnings_top200_claiming_soon", "Claiming opens soon"},
    {"top200_claim_owner_title", "Ask the network owner"},
    {"top200_claim_no_payout_title", "Set up payouts first"},
    {"top200_claim_not_yet_title", "Not ready to claim"},
    {"claim_your_spot", "Claim your spot"},
    {"top200_claim_again_title", "You lost your spot"},
    {"top200_claim_new_key_title", "Approve new payout key"},
    {"top200_claim_wallet_sign_title", "Approve in your wallet"},
    {"top200_claim_wallet_register_title", "Register from a computer"},
    {"top200_claim_window_title", "Registering opens later"},
    {"top200_claim_cost_title", "Waiting for lower cost"},
    {"top200_claim_top_up_title", "Waiting for the TAO"},
    {"top200_claim_convert_all_title", "Convert all your SN25α?"},
    {"top200_claim_needs_device_title", "No device ready yet"},
    {"top200_claim_converting_title", "Converting SN25α to TAO"},
    {"top200_claim_funds_title", "Not enough TAO"},
    {"top200_claim_registering_title", "Registering your spot"},
    {"top200_claim_choosing_title", "Choosing your devices"},
    {"top200_claim_publishing_title", "Publishing your devices"},
    {"top200_claim_devices_title", "Your devices are signing"},
    {"top200_claim_done_title", "Your spot is claimed"},
    {"top200_claim_elsewhere_title", "Claimed on another device"},
    {"top200_claim_failed_title", "Something went wrong"},
    // bodies, details and warnings
    {"earnings_top200_claiming_soon_body",
     "We'll let you know when you can claim your spot. A claimed fleet that ranks 201 or lower "
     "earns nothing."},
    {"top200_claim_owner_body",
     "Only the network owner can claim a spot. If that's you, sign in as the owner."},
    {"top200_claim_no_payout_body",
     "A spot needs a payout key, and your network doesn't have one yet."},
    {"top200_claim_not_yet_body",
     "You can claim while your network is measured and projected in the top 200. The leaderboard "
     "shows where it stands."},
    {"top200_claim_ready_body",
     "One tap claims a spot for your whole network. URnetwork picks the devices that add score. "
     "They leave the pool when the spot starts, and the rest stay in it. Open the app again a day "
     "or more later to finish."},
    {"top200_claim_ready_cost",
     "Registering costs a little TAO and isn't refunded. If your key has too little TAO, the app "
     "converts some of its SN25α, or URnetwork may cover the cost once. The app asks before it "
     "converts all your SN25α."},
    {"top200_claim_ready_cost_wallet",
     "Registering costs a little TAO and isn't refunded. You'll sign one message in your wallet, "
     "then run one btcli command on a computer."},
    {"leaderboard_protocol_claim_warning",
     "A claimed fleet that ranks 201 or lower earns nothing."},
    {"top200_claim_again_body",
     "Another miner's registration replaced yours. Claiming again pays the registration cost "
     "again, and it isn't refunded."},
    {"top200_claim_new_key_body",
     "Your network's payout key changed. One tap lets the new key keep this spot going. Anything "
     "the spot earns still goes to the earlier key."},
    {"top200_claim_wallet_sign_body",
     "Sign one message with the wallet that holds your payout key. It approves this device's key "
     "for the spot and moves no funds."},
    {"top200_claim_wallet_register_body",
     "Run this btcli command on the computer that holds your payout key. It costs about {} TAO, "
     "which isn't refunded. The app goes on by itself once it's registered.",
     Arg::Amount},
    {"top200_claim_window_body",
     "Open the app after {} and it goes on by itself. Registering earlier could lose the spot "
     "before it starts. The registration cost isn't paid yet.",
     Arg::Date},
    {"top200_claim_cost_body",
     "Registering costs more than usual right now. It usually drops within hours, and the app "
     "goes on by itself while it's open."},
    {"top200_claim_top_up_body",
     "URnetwork is covering the registration cost. This can take up to an hour."},
    {"top200_claim_convert_all_body",
     "Registering needs TAO, and your SN25α balance is too small to convert only part of it. The "
     "app would convert all {0} into about {1}. Registering uses part of that, and the rest stays "
     "on your key. Or send about {2} TAO to the address below, then open this screen again.",
     Arg::ConvertAll},
    {"top200_claim_needs_device_update",
     "None of your devices can join the spot yet. Update URnetwork on a device that provides, and "
     "keep it online. The registration cost isn't paid until one is ready."},
    {"top200_claim_needs_device_online",
     "None of your devices can join the spot yet. Turn on providing on a device with the latest "
     "URnetwork, and keep it online. The registration cost isn't paid until one is ready."},
    {"top200_claim_needs_device_stopped",
     "Your payout key or spot key changed, so your devices stopped signing. If you changed it, "
     "let each device join again, in the app on that device. The registration cost isn't paid "
     "until one is ready."},
    {"top200_claim_converting_body",
     "This pays the registration cost. Any TAO left over stays on your key."},
    {"top200_claim_funds_body",
     "Your payout key needs about {} TAO more to register. Send it to the address below, then try "
     "again.",
     Arg::Amount},
    {"top200_claim_registering_body",
     "Bittensor is confirming it. This usually takes about a minute."},
    {"top200_claim_choosing_body",
     "This takes about 12 hours after you claim. Your devices check in, then URnetwork picks one "
     "for each IP prefix. Open the app again after that to finish."},
    {"top200_claim_publishing_body",
     "The list of picked devices is being recorded on Bittensor. This goes on by itself."},
    {"top200_claim_devices_body",
     "Signed: {0} of {1}. Each device signs by itself while it's online.", Arg::ReadyOfChosen},
    {"top200_claim_done_renew",
     "It renews by itself if you open the app on this device at least once a week."},
    {"top200_claim_elsewhere_body",
     "The key for this spot is on another device in your network. Open the app there at least "
     "once a week to keep the spot renewed."},
    // why a claim stopped
    {"bittensor_key_failure_keychain",
     "Couldn't read this device's secure storage. Unlock your device and try again."},
    {"top200_claim_error_no_store",
     "This device has no secure storage for the spot's key. Claim on another device in your "
     "network."},
    {"top200_claim_error_server",
     "Couldn't finish this step with URnetwork. The app tries again by itself."},
    {"top200_claim_error_chain",
     "Couldn't finish this step on Bittensor. The app tries again by itself."},
    {"top200_claim_error_refused", "URnetwork didn't accept this key's approval. Try again."},
    {"bittensor_error_message_mismatch", "The wallet signed a different request. Start again."},
    {"top200_claim_error_list",
     "The device list didn't pass this device's checks, so nothing was signed. The app tries "
     "again by itself."},
    {"top200_claim_error_top_up",
     "URnetwork can't cover the registration cost right now. Try again later."},
    {"top200_claim_error_closed",
     "Bittensor isn't taking registrations right now, so the registration cost wasn't paid. Try "
     "again later."},
    {"top200_claim_error_old_key",
     "This spot belongs to your earlier payout key, so the new one can't register it. The "
     "registration cost wasn't paid."},
    // this device's row
    {"top200_claim_device_joining",
     "This device joins the spot on {}. Until then it stays in the pool.", Arg::Date},
    {"top200_claim_device_in", "This device is in the spot, so it isn't in the pool."},
    {"top200_claim_device_left", "This device left the spot. It's back in the pool from {}.",
     Arg::Date},
    {"top200_claim_device_left_now", "This device left the spot. It's in the pool."},
    {"top200_claim_device_stopped",
     "Your network's payout key or spot key changed, so this device stopped signing. If you "
     "changed it, let it join again."},
    {"top200_claim_leave_failed",
     "Couldn't take this device out yet. It won't sign anything new. Try again."},
    // buttons and links
    {"bittensor_key_set_up", "Set up payouts"},
    {"earnings_top200_see_board", "See the Protocol leaderboard"},
    {"continue_txt", "Continue"},
    {"top200_claim_convert_all_confirm", "Convert all and claim"},
    {"bittensor_choose_wallet", "Choose your Bittensor wallet"},
    {"bittensor_manual_copy_command", "Copy btcli command"},
    {"try_again", "Try again"},
    {"top200_claim_leave", "Take this device out"},
    {"top200_claim_rejoin", "Let it join again"},
    // the one notification
    {"top200_claim_reminder_title", "Continue your Top 200 claim"},
    {"top200_claim_reminder_body", "Open URnetwork on this device for the next step."},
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

}  // namespace urnw::fleet_claim
