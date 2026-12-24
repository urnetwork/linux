// The SDK's secret store for the one-tap Top 200 spot on Linux (sdk
// SnFleetClaimStore): the spot's hotkey seed, one Secret Service item per
// network id, through libsecret, beside the payout key's (BittensorKeyStore.hpp)
// and protected the same way, under a schema of its own.
//
// A sign-out leaves the item, so the network's spot is renewed again when it
// signs back in, and another network asks for another item and finds none. It
// goes with the account (SnFleetKeyForgetNetwork). Deleting the recovery phrase
// leaves it: the spot stays the network's.
//
// No Secret Service at all answers BittensorLocalKeyStoreAbsent, and one that
// can't answer now BittensorLocalKeyStoreUnavailable. Never a plain file, and
// never "" unless a search ran and found nothing: the SDK makes a new key on ""
// (SnFleetKeyRules.hpp holds the rules). Nothing here logs.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include <urnetwork_sdk.hpp>

namespace urnw {

// The store the claim controller takes. Its calls may come on any thread, and
// are taken one at a time. `mayAskToUnlock` is asked at each call: the claim
// also looks by itself while the app is in the tray, where a keyring prompt
// would come out of nowhere, so the desktop is asked to unlock a collection only
// while it says true, and never on the GTK main loop. The recovery phrase is the
// payout key's own store's answer, unchanged.
urnet::SnFleetClaimStore NewSnFleetClaimStore(std::function<bool()> mayAskToUnlock);

// After an account deletion: the spot's key goes. True once a search shows none.
// Off the main loop: it may ask the desktop to unlock the collection.
bool SnFleetKeyForgetNetwork(const std::string& networkId);

}  // namespace urnw
