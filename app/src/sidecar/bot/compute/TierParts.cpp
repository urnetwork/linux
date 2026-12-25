// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/TierParts.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"

namespace urnw::sidecar::bot {

std::optional<Pill> TierPill(const std::string& tierId) {
  if (tierId == urnet::SidecarModelTierEnterprise)
    return Pill{T_("model_tier_enterprise", "Enterprise privacy"), PillTone::Good};
  if (tierId == urnet::SidecarModelTierLight)
    return Pill{T_("model_tier_light", "Privacy light"), PillTone::Plain};
  if (tierId == urnet::SidecarModelTierNotPrivate)
    return Pill{T_("model_tier_not_private", "Not private"), PillTone::Quiet};
  return std::nullopt;
}

std::string WithoutTier(const std::string& tierId, const std::string& words) {
  return TierPill(tierId) ? std::string() : words;
}

std::string TierCompanyWords(const std::string& name, const std::string& kindId) {
  if (kindId == urnet::SidecarModelTierCompanyPlan)
    return Format(T_("model_tiers_company_plan", "Your {} plan"), InSentence(name));
  if (kindId == urnet::SidecarModelTierCompanyHarness)
    return Format(T_("model_tiers_company_harness", "Your connected {}"), InSentence(name));
  if (kindId == urnet::SidecarModelTierCompanySearch)
    return Format(T_("model_tiers_company_search", "Web search by {}"), InSentence(name));
  if (kindId == urnet::SidecarModelTierCompanyOwnCloud)
    return Format(T_("model_tiers_company_own_cloud", "Your own {}"), InSentence(name));
  if (kindId == urnet::SidecarModelTierCompanyOwnDevice)
    return T_("model_tiers_company_own_device", "Local models");
  if (kindId == urnet::SidecarModelTierCompanyKey)
    return T_("model_tiers_company_key", "Your own provider keys");
  return SanitizeExternalDisplayText(name);
}

std::string TierLockWords(const urnet::SidecarModelTierRow& tier) {
  if (tier.lock_id == urnet::SidecarModelTierLockNone) return {};
  if (tier.lock_id == urnet::SidecarModelTierLockLast)
    return T_("model_tiers_last", "At least one stays on.");
  if (tier.lock_by_name.empty())
    return T_("model_tiers_admin_off_unnamed", "An admin turned this off for your team.");
  return Format(T_("model_tiers_admin_off", "{} turned this off for your team."),
                InSentence(tier.lock_by_name));
}

std::string TiersOffWords(int64_t count) {
  if (count <= 0) return {};
  return Format(TN_("model_tiers_off_count", "{} tier is off", "{} tiers are off",
                    static_cast<unsigned long>(count)),
                CountText(count));
}

std::string TierOffWords(bool off) {
  return off ? T_("model_tiers_enclave_off", "Its privacy tier is off, so it gets no new work.")
             : std::string();
}

}  // namespace urnw::sidecar::bot
