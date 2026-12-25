// Who can read what a model is given, in three tiers (T86): the pill that every model and
// provider has, and the words of the page that explains the three. A tier is the core's to
// say: where it says none there is no pill, and nothing here works one out. GTK main loop
// only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Kit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// The pill of a SidecarModelTier*; none for any other.
std::optional<Pill> TierPill(const std::string& tierId);
// The same on a row that shows a model or a provider.
inline void SetTier(Row& row, const std::string& tierId) { row.SetPill(TierPill(tierId)); }
// What the core says of who sees a model's work, where it says no tier: the pill has it.
std::string WithoutTier(const std::string& tierId, const std::string& words);

// A company as its tier names it: alone, or by what it has of the person's.
std::string TierCompanyWords(const std::string& name, const std::string& kindId);
// Why a tier's switch can't be moved; "" while it can.
std::string TierLockWords(const urnet::SidecarModelTierRow& tier);
// "2 tiers are off"; "" for none.
std::string TiersOffWords(int64_t count);
// That an enclave's tier is off, so that it gets no new work; "" while it isn't.
std::string TierOffWords(bool off);

}  // namespace urnw::sidecar::bot
