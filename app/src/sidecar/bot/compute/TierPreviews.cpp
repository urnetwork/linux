// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include <memory>

#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/compute/ComputePreviews.hpp"
#include "sidecar/bot/compute/ModelSettingsScreen.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "sidecar/settings/DisclosureView.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = TiersSheet::Snapshot;

urnet::SidecarModelTierCompanyRow CompanyOf(const char* name, const char* kind,
                                            bool isNew = false) {
  urnet::SidecarModelTierCompanyRow row;
  row.key = std::string(kind) + ":" + name;
  row.name = name;
  row.kind_id = kind;
  row.is_new = isNew;
  row.can_open = true;
  return row;
}

urnet::SidecarModelTierRow TierOf(const char* tierId, const char* text,
                                  urnet::SidecarModelTierCompanyRowList companies) {
  urnet::SidecarModelTierRow tier;
  tier.key = tier.tier_id = tierId;
  tier.version = 1;
  tier.text = text;
  tier.on = tier.can_change = true;
  tier.companies = std::move(companies);
  return tier;
}

// `asks`: before the first use, over what waits for it.
Snapshot TiersOf(bool asks) {
  Snapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.title = "Who can read your work";
  sample.note =
      "A model can read what you send it, and what your agents open for it: mail, calendar and "
      "files too.";
  sample.text_version = 3;
  sample.accepted = !asks;
  sample.can_accept = asks;
  auto enterprise = TierOf(
      urnet::SidecarModelTierEnterprise,
      "Nobody but you can read it. It runs on your own device, or in hardware that your devices "
      "checked.",
      {CompanyOf("", urnet::SidecarModelTierCompanyOwnDevice),
       CompanyOf("Tinfoil", urnet::SidecarModelTierCompanyModel)});
  auto light = TierOf(
      urnet::SidecarModelTierLight,
      "It runs in hardware that keeps it closed, on a machine of a company we don’t know "
      "well.",
      {CompanyOf("Hippius", urnet::SidecarModelTierCompanyEnclave, true),
       CompanyOf("NEAR AI", urnet::SidecarModelTierCompanyModel)});
  light.companies->front().off_id = urnet::SidecarModelTierCompanyOffRegion;
  light.on = light.can_change = false;
  light.lock_id = urnet::SidecarModelTierLockNetwork;
  light.lock_by_name = "Dana";
  auto open = TierOf(urnet::SidecarModelTierNotPrivate,
                     "The company that runs it can read it, and keeps it as its own terms say.",
                     {CompanyOf("Anthropic", urnet::SidecarModelTierCompanyModel),
                      CompanyOf("ChatGPT", urnet::SidecarModelTierCompanyPlan),
                      CompanyOf("Codex", urnet::SidecarModelTierCompanyHarness),
                      CompanyOf("Brave", urnet::SidecarModelTierCompanySearch),
                      CompanyOf("Parallel", urnet::SidecarModelTierCompanySearch),
                      CompanyOf("", urnet::SidecarModelTierCompanyKey)});
  sample.tiers = urnet::SidecarModelTierRowList{enterprise, light, open};
  sample.tiers_off_count = 1;
  return sample;
}

Snapshot TierCompanyOf() {
  Snapshot sample = TiersOf(true);
  auto& company = sample.company.emplace();
  company.key = "search:Brave";
  company.name = "Brave";
  company.kind_id = urnet::SidecarModelTierCompanySearch;
  company.tier_id = urnet::SidecarModelTierNotPrivate;
  company.read = SampleRead<urnet::SidecarReadState>("content");
  company.text = SampleDisclosure<urnet::SidecarDisclosureText>();
  return sample;
}

void AddTiers(Areas& areas, const char* name, bool overAct, Snapshot (*sample)()) {
  areas.AddPreview(
      name, {Section::Bot, {}, [overAct, sample](const ScreenContext& context) -> Screen* {
               auto* screen =
                   Gtk::make_managed<ModelSettingsScreen>(context, std::make_shared<BotLink>());
               // a sheet stands over the window that the page is in
               const auto tiers = std::make_shared<std::unique_ptr<TiersTask>>();
               screen->signal_map().connect([screen, tiers, &host = context.host, overAct, sample] {
                 if (*tiers) return;
                 *tiers = std::make_unique<TiersTask>(*screen, host, overAct, [] {});
                 (*tiers)->ShowSample(sample());
               });
               return screen;
             }});
}

}  // namespace

void AddTierPreviews(Areas& areas) {
  AddTiers(areas, "compute-tiers", true, [] { return TiersOf(true); });
  AddTiers(areas, "compute-tiers-settings", false, [] { return TiersOf(false); });
  AddTiers(areas, "compute-tiers-company", true, TierCompanyOf);
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
