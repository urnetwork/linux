// What the pages of skills (T54 to T58) say in the same way: where an import stands, what
// a source is made of, what it runs on and what each part costs. All of a source's own
// text is untrusted. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// A SidecarSkillPhase* value in words, and with its mark at the end of a row.
std::string PhaseWords(const std::string& phase);
void ShowPhase(Row& row, const urnet::SidecarSkillImport& item);
// "$0.12 an hour", a price and not a balance.
std::string PerHourText(int64_t nanoUsd);
// A day of a source, "2026-11-30", as the locale writes one; what is none as it stands.
std::string SourceDayText(const std::string& day);
// One of the release's categories, and what a source calls its parts. One this version
// has no word for keeps its own.
std::string CategoryWords(const std::string& name);
std::string ItemKindWords(const std::string& kind);
// The name of a value that can be typed or changed (SidecarSkillField*, -Change*).
std::string FieldWords(const std::string& key);
// Such a value: a price from its number, all else as its own text.
std::string ChangeText(const std::string& key, const std::string& value);

// Each adds its section, with its title, and nothing for an empty one.
void AddFacts(Column& into, const std::string& title,
              const std::vector<urnet::SidecarSkillFact>& facts);
void AddLicences(Column& into, const std::vector<urnet::SidecarSkillLicence>& licences);
// What it runs on and may reach; then the machine by the hour, the model by the token and
// the most a month, each its own price.
void AddValueRows(Group& card, const urnet::SidecarSkillPreview& preview);
void AddOfferRows(Group& card, const urnet::SidecarSkillPreview& preview);
void AddReachRow(Group& card, const urnet::SidecarSkillValues& values);
// What an import can reach, the policy's own words whole.
void AddReach(Column& into, const urnet::SidecarDisclosureText& reach);

}  // namespace urnw::sidecar::bot
