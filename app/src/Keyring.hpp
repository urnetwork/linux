// When the desktop's keyring may be touched at all (owner decision 1233).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <glib.h>

#include <atomic>

namespace urnw {

// Set once a call has gone through: the key is then in this process.
inline std::atomic<bool> keyringOpened{false};

inline bool KeyringInSandbox() { return g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS); }

// Whether any call may bring the desktop's password window, one that unlocks nothing
// included. In a sandbox libsecret keeps a file of the app's own, and its first call
// that succeeds in a process has the desktop's secret portal fetch the key to it
// (secret-file-backend.c); with a locked keyring the portal asks. Until then the app
// leaves the keyring alone there, unless the person's press needs it.
inline bool KeyringAsksAtOnce() { return !keyringOpened && KeyringInSandbox(); }

}  // namespace urnw
