// The words of a payment, a plan and an enclave's start (T63 to T67), from the ids that
// the sdk's controller gives. A charge is never told as a read that failed, and a sheet
// that the person closed is never told as a fault. Each answers "" where there is nothing
// to say.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Why a payment, a request or a start didn't go on; `other` where the id has no words.
std::string PlanErrorWords(const std::string& error, const std::string& other);
// Why the button is off, but for a reason that the sheet says already.
std::string PlanReasonWords(const std::string& reason);
// Where the plan in force is changed or ended.
std::string PlanMarketWords(const std::string& market);
// What a plan or credit is asked for.
std::string PlanForWords(const std::string& action);
// What a plan that is bought here does to the one that another store bills.
std::string TakesOverWords(const urnet::SidecarComputeOtherPlan& plan);
std::string ProRenewalWords(const urnet::SidecarComputeProRenewal& renewal);
// A plan's price: only Community is free, and one that the service didn't say isn't 0.
std::string PlanPriceWords(const urnet::SidecarComputePlanRow& plan);
// "100 compute credits each month"
std::string PlanCreditsWords(int64_t credits);
// The storage with URnetwork that a plan includes without credit, empty for none: the
// service may say none, or nothing.
std::string PlanStorageWords(const urnet::SidecarComputePlanRow& plan);
std::string SeatStorageWords(int64_t byteCount);
// Said once below them: what more than that costs.
std::string StorageBeyondWords();

// What is said of a payment: first whether it took money, then why it stands there.
struct PlanSays {
  std::string money;
  std::string why;
};
PlanSays PlanSaysOf(const urnet::SidecarComputePurchase& purchase);

// Whole dollars as money. A credit is a dollar.
std::string DollarsText(int64_t credits);
// The plan of a snapshot by its id, or null.
const urnet::SidecarComputePlanRow* PlanOf(const urnet::SidecarComputePlansSnapshot& snapshot,
                                           const std::string& plan);

}  // namespace urnw::sidecar::bot
