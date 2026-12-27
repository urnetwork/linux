// The Team's words: a role, a person, and why a thing can't be done now. The sdk gives
// the ids (sidecar_team_view.go), and decides all that they stand for.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "sidecar/ReadState.hpp"

namespace urnw::sidecar::account {

// An address, a name or a key somebody else wrote.
std::string Outside(const std::string& text);

// A role; one that no device has verified is said to be unavailable, never guessed.
std::string TeamRole(const std::string& id);
// A plan's name, "" for one that is not known.
std::string TeamTier(const std::string& id);

// A person's name: their address, else that there is none. It is never an id, which
// stands in the second line.
std::string PersonName(const std::string& email);
// The start of an id, which tells two without an address apart: "ID 1a2b3c4d".
std::string ShortId(const std::string& id);
// The same for a person without an address, "" for one with an address.
std::string PersonId(const std::string& email, const std::string& id);

// How the Team's admins stand (SidecarTeamAdmins*), each "" for any other standing: that one
// more loss leaves too few of them, for the removals to sign, and that too few are left.
std::string AdminsOneLeft(const std::string& standingId);
std::string AdminsShort(const std::string& standingId);

// Why a thing can't be done now, "" where nothing is in the way.
std::string TeamReason(const std::string& id);
// Where the URnetwork program behind the app is older than what the page asks of it. It isn't
// still to come: that is another answer.
std::string NewerVersion();
// What a refusal says: the server's words where it gave some, else the app's own. "" for
// none.
// Why an invitation doesn't let anybody in, "" for every other refusal.
std::string InvitationRefusal(const std::string& errorId);
std::string RefusalText(const std::string& errorId, const std::string& message);

// The words of a page over the Team's own read, which failed for `errorId`.
ReadWords TeamReadWords(const std::string& errorId, const std::string& empty = {});
template <typename Read>
ReadWords TeamReadWords(const Read& read, const std::string& empty = {}) {
  return TeamReadWords(read ? read->error_id : std::string(), empty);
}

// A safety number: three lines of four groups, read left to right in every language and
// never in other digits. The person compares them with the ones on the other device.
std::string NumberLines(const std::vector<std::string>& groups);

// A day and a time, "" for 0.
std::string DayAndTime(int64_t atMillis);

// That a yes to the first device of a person who was invited lets the person into the Team
// too, and as what (decision 1575).
std::string LetsPersonIn(const std::string& email, const std::string& roleId);
// Of a request; "" where the person is in the Team already, and for any other device.
template <class Asked>
std::string LetsPersonIn(const Asked& asked) {
  return asked.invited && !asked.in_team ? LetsPersonIn(asked.invited_email, asked.gives_role_id)
                                         : std::string();
}

}  // namespace urnw::sidecar::account
