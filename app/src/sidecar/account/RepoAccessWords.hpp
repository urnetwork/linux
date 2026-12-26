// What the pages about a teammate's repository say for the sdk's ids: Repositories in the
// Team, one repository in Storage, and the request in Pending approvals.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnet {
struct SidecarTeamProjectNotice;
}  // namespace urnet

namespace urnw::sidecar::account {

// "Read". "" for an access that this version doesn't know, which nothing may guess.
std::string RepoAccessText(const std::string& accessId);
// "Until May 3, 14:00", or that it stays until it is taken back.
std::string RepoAccessEnd(int64_t untilMillis);
// "24 hours".
std::string RepoAccessHours(int64_t hours);
// Who answers for a repository. "" where no device is named.
std::string RepoAnsweredOn(const std::string& device);
// Why it was not done, or that nobody knows yet. "" for "".
std::string RepoAccessError(const std::string& errorId, const std::string& answeredOn);
// What came of one act.
std::string RepoAccessNotice(const urnet::SidecarTeamProjectNotice& notice);

}  // namespace urnw::sidecar::account
