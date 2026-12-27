// The words of a network's name: what its page, a claim on it and a case about it say for
// the sdk's ids. A day is the person's own form of it, and a name or a mark is somebody's
// text. GTK-free.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

namespace urnet {
struct SidecarNameAddress;
struct SidecarNameCaseSnapshot;
struct SidecarNameClaim;
struct SidecarNameDecision;
struct SidecarNameNotice;
struct SidecarNameOffer;
}  // namespace urnet

namespace urnw::sidecar::account {

// What went wrong, "" for nothing. An id that this app doesn't know is `failed`.
std::string NameErrorText(const std::string& id, int64_t retryAtMillis = 0);
// Why a name does or doesn't move, "" for none.
std::string NameReasonText(const std::string& id, int64_t retryAtMillis = 0);
std::string NameClaimText(const urnet::SidecarNameClaim& claim);
std::string NameOfferText(const urnet::SidecarNameOffer& offer);
std::string NameAddressText(const urnet::SidecarNameAddress& address);
// Where a claim on our own name stands, and how long there is to answer.
std::string NameNoticeText(const urnet::SidecarNameNotice& notice);
// The name's next one, and what stays: under it, in sentences.
std::string NameNoticeStays(const urnet::SidecarNameNotice& notice);
std::string NameCaseKind(const std::string& kindId);
// `byMillis` is the day that the state names: until when to answer, or the decision's.
std::string NameCaseStateText(const std::string& stateId, const std::string& roleId,
                              int64_t byMillis);
std::string NameCaseGround(const urnet::SidecarNameCaseSnapshot& snapshot);
std::string NameCaseBy(const std::string& byId);
std::string NameCaseStage(const std::string& stageId);
// "" for a message, which has words of its own.
std::string NameCaseEntryText(const std::string& kindId);
std::string NameDecisionText(const urnet::SidecarNameDecision& decision);
std::string NameReportWords(const std::string& categoryId);
// The name went to another network within the last 90 days, "" for one that didn't.
std::string NameChangedHands(int64_t changedMillis);

}  // namespace urnw::sidecar::account
