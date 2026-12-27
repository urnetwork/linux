// The sign-out the sdk reports when the server rejects this app's sign-in
// (Api.addAuthLogoutListener, and the bound DeviceRemote's), as the app follows
// it: one sign-out for one rejection, and on the sign-in page the notice its
// cause allows (REVOKE-UI-FINAL.md §5). Also the account's sign-in needed
// while this device stays signed in (AccountSignInStep), whose notice says what
// its cause allows the same way.
//
// The cause. The sdk sets it before its listeners run (Api.getAuthLogoutCause,
// Device.getAuthLogoutCause) and a new sign-in clears it, so each listener
// reads it on the sdk thread it runs on and carries it in its report.
// kSessionRevoked is the server's confirmation that this sign-in session was
// revoked: signed out from another device. Every other sign-out reports "",
// this app's own included: an explicit sign-out fires no listener at all, and
// the sdk reports revoking this session from the Sessions list without a
// cause.
//
// Once. Each listener that hears a rejection reports it: the GUI's Api, and
// then the DeviceRemote bound to that same Api, which signs out because its
// Api did (it may report after the app has already signed out on the first
// report). The daemon's DeviceLocal is another process, and its sign-out
// reaches nothing here; the GUI's own requests carry the GUI's credential, so
// the server refuses the next of them with the same cause. A report names the
// sign-in it was heard in, and only a report heard while signed in, whose
// sign-in is still the one signed in, signs out: the first report of a
// rejection does, and the others, a report heard while signed out, and one
// that lands after any sign-out or a new sign-in, do nothing.
//
// Pure C++17, no GTK or sdk (tests/AuthLogoutTest.cpp). SdkHost keeps the
// Tracker and MainWindow the SignInNotice.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace urnw::auth_logout {

// The sdk's AuthLogoutCauseSessionRevoked; SdkHost.cpp asserts the two equal.
inline constexpr const char* kSessionRevoked = "session_revoked";
// The sdk's AuthLogoutCauseNetworkDeleted, asserted there too: the account or the team is gone,
// deleted from another device or by somebody else.
inline constexpr const char* kNetworkDeleted = "network_deleted";

// The sdk's SidecarErrorErasePending, asserted there too: the erase after a deletion goes on by
// itself, and what it leaves goes at `ur`'s next start.
inline constexpr const char* kErasePending = "erase_pending";

// One sign-out the sdk reported: the cause its listener read, and the sign-in
// it was heard in (Tracker; 0 when heard while signed out).
struct Report {
  std::string cause;
  uint64_t signIn = 0;
};

// Whether the sign-in page says "This session was signed out from another
// device.": for the trusted cause only. Any other cause, "" included, keeps
// the generic sign-out.
inline bool SignedOutRemotely(const std::string& cause) { return cause == kSessionRevoked; }

// The sign-in that reports are heard in and checked against. Hear runs on the
// sdk's threads, the rest where SdkHost changes the sign-in; safe for
// concurrent use.
class Tracker {
 public:
  // A listener heard a sign-out, with the cause it read.
  Report Hear(std::string cause) const { return Report{std::move(cause), signedIn_.load()}; }

  // Whether the report signs the app out: it was heard while signed in, and
  // that sign-in is still the one signed in.
  bool SignsOut(const Report& report) const {
    return report.signIn != 0 && report.signIn == signedIn_.load();
  }

  // A new sign-in: a fresh one, or the one a launch or a server switch finds
  // stored. Every report heard before it is spent.
  void SignedIn() { signedIn_.store(next_.fetch_add(1) + 1); }

  // A sign-out of any kind. Every report heard before it is spent, and one
  // heard until the next sign-in signs nothing out.
  void SignedOut() { signedIn_.store(0); }

 private:
  std::atomic<uint64_t> next_{0};
  std::atomic<uint64_t> signedIn_{0};  // the sign-in now; 0 while signed out
};

// What follows when the sdk reports the account's sign-in needed while this
// device's client stays signed in (Api.addAccountSignInRequiredListener). The
// server refused the account's credential and the sdk cleared it, but this
// device's client is not of that sign-in's session, so the sdk kept it and the
// tunnel carries on (REVOKE-FINAL.md §10). Its report names the sign-in it was
// heard in, as a sign-out's does, and carries the cause its listener read
// (Api.getAccountSignInRequiredCause, set before the listeners run):
// kSessionRevoked when the server confirmed the account's sign-in session was
// revoked, signed out from another device; "" otherwise.
enum class AccountSignInStep {
  // heard in a sign-in that has ended: nothing
  None,
  // this app signed its own session out from Sessions in this sign-in, and the
  // confirmation said the app signs out (REVOKE-UI-FINAL.md §4): its sign-out.
  // The sdk reports that sign-out as AuthLogout since d0b457f7, so this only
  // runs with an older sdk; it stays as the fallback
  SignOut,
  // the account was signed out from elsewhere: nothing disconnects or signs
  // out by itself, and the window says the account needs a sign-in again
  // (AccountSignInNotice)
  Notice,
};

// `current`: the report's sign-in is the one signed in now (Tracker::SignsOut).
// `ownSignOut`: the sign-in in which this app confirmed signing its own session
// out (Tracker::Hear as it was sent); signIn 0 when it has not.
inline AccountSignInStep AccountSignInStepFor(bool current, const Report& report,
                                              const Report& ownSignOut) {
  if (!current) return AccountSignInStep::None;
  if (ownSignOut.signIn != 0 && ownSignOut.signIn == report.signIn) {
    return AccountSignInStep::SignOut;
  }
  return AccountSignInStep::Notice;
}

// A line the window shows: a store key and its English (the gettext msgid).
struct Text {
  const char* key;
  const char* english;
};

inline constexpr Text kSignedOutRemotelyText{"sessions_signed_out_remotely",
                                             "This session was signed out from another device."};
inline constexpr Text kSignInRequiredText{"sessions_sign_in_required",
                                          "Sign in again to manage sessions."};

inline constexpr Text kNetworkDeletedText{"deleted_network_either",
                                          "Your account or team was deleted"};
// After a deletion confirmed on this computer, where something of it stayed here.
inline constexpr Text kEraseFailedText{
    "deleted_network_failed", "Something couldn’t be erased. You can’t open it any more."};
// ...and where that goes by itself.
inline constexpr Text kEraseWaitsText{
    "deleted_network_waits",
    "Something couldn’t be erased yet. It goes the next time URnetwork starts."};

// The Notice step's words (REVOKE-UI-FINAL.md §5): "Sign in again to manage
// sessions.", after "This session was signed out from another device." only
// for the trusted cause (SignedOutRemotely); any other cause, "" included,
// names no other device. `lookup` is the catalog's (T_).
inline std::string AccountSignInNotice(const Report& report,
                                       const std::function<std::string(const Text&)>& lookup) {
  if (SignedOutRemotely(report.cause)) {
    return lookup(kSignedOutRemotelyText) + " " + lookup(kSignInRequiredText);
  }
  return lookup(kSignInRequiredText);
}

// The sign-in page's notice for the sign-out a report made: set as the report
// signs out, shown once as the sign-out reaches the sign-in page, dropped by a
// sign-in before then. Main loop only.
class SignInNotice {
 public:
  void Arm(const std::string& cause) {
    text_ = SignedOutRemotely(cause) ? &kSignedOutRemotelyText
            : cause == kNetworkDeleted ? &kNetworkDeletedText
                                       : nullptr;
  }
  // The deletion was confirmed here, and not all of it was erased, by the erase's own code.
  void ArmEraseFailed(const std::string& code) {
    text_ = code == kErasePending ? &kEraseWaitsText : &kEraseFailedText;
  }

  // What to say now, or none; never again for the same sign-out.
  std::optional<Text> Take() {
    const Text* text = std::exchange(text_, nullptr);
    return text ? std::optional<Text>(*text) : std::nullopt;
  }

  void Drop() { text_ = nullptr; }

 private:
  const Text* text_ = nullptr;
};

}  // namespace urnw::auth_logout
