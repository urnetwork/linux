// The SDK's secret store for the one-tap Bittensor key on Linux (sdk
// BittensorLocalKeyStore; apple BittensorLocalKeyStore.swift): one Secret
// Service item per network id, through libsecret, as the RPC session's
// credentials already are (SecretServiceRpcSessionStore.cpp). The item lives
// in the user's default collection ("login" on GNOME and KDE), which the
// desktop unlocks at sign-in; in the Flatpak, libsecret keeps it in the app's
// own keyring file, encrypted with a key the secret portal holds in the
// host's Secret Service. A sign-out of this app leaves the item, so the key
// comes back when its network signs in again, and another network asks for
// another item and finds none.
//
// The address is an attribute of the item, so the Earnings card names the key
// without reading the secret. The non-secret notes the SDK keeps (addresses
// and numbers, never a phrase) are a file beside app_prefs.json
// (BittensorKeyPlatform.hpp), which a sign-out leaves too.
//
// No Secret Service at all (no provider on the session bus, or in the Flatpak
// no secret portal): every read answers BittensorLocalKeyStoreAbsent, and the
// flow offers no key here, only the wallet the user already has. A collection
// that stays locked, or any other failure, answers
// BittensorLocalKeyStoreUnavailable. Never a plain file.
//
// This holds no decisions: the SDK reads back what it writes before it signs,
// checks a deletion by reading again, and never replaces an item (AddKey
// refuses while one is there). The desktop is asked to unlock a collection only
// after the person's own press (owner decision 1233; BittensorKeyHost), and never
// on the GTK main loop, so the window never waits on a keyring prompt. Nothing
// here logs.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <urnetwork_sdk.hpp>

namespace urnw {

// The store the SDK's flow takes. Its calls may come on any thread, and are
// taken one at a time. While `mayAskToUnlock` says no, a read doesn't ask the
// desktop to unlock a collection, and a locked one answers that it can't be read
// now (which the sign-out's question takes for no warning, as the SDK has it).
// In a sandbox, where a read itself may ask, it answers the last address it read.
urnet::BittensorLocalKeyStore NewBittensorKeyStore(std::function<bool()> mayAskToUnlock);

// That last address goes with a deleted network, after its flow has closed.
void ForgetLastBittensorKeyAddress(const std::string& networkId);

}  // namespace urnw
