// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/ToConfirm.hpp"

#include <algorithm>
#include <vector>

#include <nlohmann/json.hpp>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/bot/programs/ScheduleParts.hpp"

namespace urnw::sidecar::settings {
namespace {

std::string Named(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string None() { return T_("settings_confirm_list_none", "None"); }
std::string OnOff(bool on) { return on ? T_("on", "On") : T_("off", "Off"); }

// The removed device inside a sentence. Its name is the word of whoever had it.
std::string Device(const std::string& name) {
  return name.empty() ? std::string(T_("settings_confirm_no_device", "a device that was removed"))
                      : InSentence(Named(name));
}

// What holds where nothing is set: the core's defaults (models_member_unconfirmed.go).
std::string Unset(const std::string& key) {
  if (key == urnet::SidecarSettingApprovals)
    return T_("settings_auto_approval_ask", "Ask every time");
  if (key == urnet::SidecarSettingModelsAllow || key == urnet::SidecarSettingModelsTiers)
    return T_("models_allow_every", "Every model");
  if (key == urnet::SidecarSettingModelsTeeOnly || key == urnet::SidecarSettingModelsSignInMail)
    return OnOff(false);
  if (key == urnet::SidecarSettingModelsMcpMail || key == urnet::SidecarSettingCacheLonger)
    return OnOff(true);
  if (key == urnet::SidecarSettingModelsResidency)
    return bot::ModelRuleWords(urnet::SidecarModelResidencyAnywhere);
  if (key == urnet::SidecarSettingModelsSearchEngine)
    return T_("models_search_engine_auto", "Automatic");
  if (key == urnet::SidecarSettingModelsAnySeller || key == urnet::SidecarSettingDisclosures ||
      key == urnet::SidecarSettingIndexerGrant || key == urnet::SidecarSettingPrograms ||
      key == urnet::SidecarSettingInstructions)
    return None();
  return T_("models_default", "Default");
}

// One of a setting's own words, as it is where this version has none for it.
std::string Word(const std::string& key, const std::string& word) {
  if (key == urnet::SidecarSettingApprovals) {
    if (word == "ask") return Unset(key);
    if (word == "auto") return T_("auto", "Auto");
  }
  if (key == urnet::SidecarSettingModelsResidency &&
      word == urnet::SidecarModelResidencyCustodian)
    return bot::ModelRuleWords(word);
  if (key == urnet::SidecarSettingModelsSignInMail && (word == "withhold" || word == "allow"))
    return OnOff(word == "allow");
  if (key == urnet::SidecarSettingCacheLonger && (word == "off" || word == "auto"))
    return OnOff(word == "auto");
  if (key == urnet::SidecarSettingModelsSearchEngine) {
    if (word == urnet::SidecarModelSearchEngineAuto) return Unset(key);
    // the companies' own names
    if (word == urnet::SidecarModelSearchEngineBrave) return "Brave";
    if (word == urnet::SidecarModelSearchEngineParallel) return "Parallel";
  }
  return Named(word);
}

// The places of a rule, which cross as a list in JSON; "" where that is none.
std::string Places(const std::string& set) {
  const auto places = nlohmann::json::parse(set, nullptr, false);
  std::string names;
  if (!places.is_array()) return {};
  for (const auto& place : places) {
    if (!place.is_string()) return {};
    names += (names.empty() ? "" : ", ") + bot::ModelPlaceName(place.get<std::string>());
  }
  return names;
}

std::string Deadline(const std::string& name, const std::string& set) {
  if (name == "notify_first_pass" && (set == "true" || set == "false"))
    return JoinFacts({T_("bot_deadline_notify", "Tell me when the first pass is ready"),
                      OnOff(set == "true")});
  const bool isNumber = !set.empty() && set.size() < 10 &&
                        std::all_of(set.begin(), set.end(),
                                    [](unsigned char c) { return '0' <= c && c <= '9'; });
  const int64_t minutes = isNumber ? std::stoll(set) : 0;
  if (minutes <= 0) return {};
  if (name == "default_minutes")
    return JoinFacts(
        {T_("bot_deadline_default", "Default deadline"), bot::MinutesText(minutes)});
  if (name == "proposal_cap_minutes")
    return JoinFacts({T_("bot_deadline_maximum", "Longest deadline an agent may propose"),
                      bot::MinutesText(minutes)});
  return {};
}

std::string FieldLine(const std::string& key, const urnet::SidecarSettingField& field) {
  std::string line;
  if (key == urnet::SidecarSettingModelsEgress) {
    const size_t end = field.value.find(':');
    line = JoinFacts({field.name == "default" ? std::string(T_("models_exits_all", "All models"))
                                              : Named(field.name),
                      bot::ModelWayWords(field.value.substr(0, end),
                                         end == std::string::npos
                                             ? std::string()
                                             : Named(field.value.substr(end + 1)))});
  } else if (key == urnet::SidecarSettingModelsResidency &&
             (field.name == urnet::SidecarModelResidencyAllow ||
              field.name == urnet::SidecarModelResidencyDeny)) {
    const std::string places = Places(field.value);
    if (!places.empty()) line = JoinFacts({bot::ModelRuleWords(field.name), places});
  } else if (key == urnet::SidecarSettingDeadlines) {
    line = Deadline(field.name, field.value);
  }
  return line.empty() ? JoinFacts({Named(field.name), Named(field.value)}) : line;
}

// Whose value it is and the value, under that where it has several lines.
std::string Whose(const std::string& whose, const std::string& value) {
  return value.find('\n') == std::string::npos ? JoinFacts({whose, value}) : whose + "\n" + value;
}

}  // namespace

std::string ToConfirmLabel(const std::string& key) {
  if (key == urnet::SidecarSettingApprovals)
    return T_("settings_auto_approval_title", "Automatic approvals");
  if (key == urnet::SidecarSettingModelsAllow) return T_("models_allow", "Allowed models");
  if (key == urnet::SidecarSettingModelsTiers)
    return T_("model_tiers_title", "Who can read your work");
  if (key == urnet::SidecarSettingModelsTeeOnly) return T_("models_tee_only", "TEE only");
  if (key == urnet::SidecarSettingModelsResidency)
    return T_("models_residency", "Where models may run");
  if (key == urnet::SidecarSettingModelsEgress)
    return T_("settings_confirm_name_egress", "How providers are reached");
  if (key == urnet::SidecarSettingModelsAnySeller)
    return T_("models_any_seller", "Any verified seller");
  if (key == urnet::SidecarSettingModelsMcpMail)
    return T_("settings_confirm_name_mcp_mail", "Your mail in MCP sessions");
  if (key == urnet::SidecarSettingModelsSignInMail)
    return T_("settings_confirm_name_sign_in_mail", "Sign-in mail for agents");
  if (key == urnet::SidecarSettingCacheLonger)
    return T_("models_cache_longer", "Longer cache where it pays");
  if (key == urnet::SidecarSettingModelsSearchEngine)
    return T_("models_search_engine", "Web search engine");
  if (key == urnet::SidecarSettingDeadlines)
    return T_("settings_confirm_name_deadlines", "Deadlines");
  if (key == urnet::SidecarSettingDisclosures)
    return T_("settings_confirm_name_disclosures", "Acknowledged disclosures");
  if (key == urnet::SidecarSettingIndexerGrant)
    return T_("settings_confirm_name_indexer", "Indexer access");
  if (key == urnet::SidecarSettingPrograms)
    return T_("settings_confirm_name_programs", "Programs a model improves");
  if (key == urnet::SidecarSettingInstructions)
    return T_("agent_prefs_instructions", "Instructions");
  return Named(key);
}

std::string ToConfirmValue(const std::string& key,
                           const std::optional<urnet::SidecarSettingValue>& value) {
  if (!value || value->kind == urnet::SidecarSettingValueDefault) return Unset(key);
  if (value->kind == urnet::SidecarSettingValueOn) return OnOff(true);
  if (value->kind == urnet::SidecarSettingValueOff) return OnOff(false);
  if (value->kind == urnet::SidecarSettingValueWord) return Word(key, value->text);
  std::string shown;
  if (value->kind == urnet::SidecarSettingValueList) {
    for (const std::string& item : ValuesOf(value->items)) {
      const auto tier =
          key == urnet::SidecarSettingModelsTiers ? bot::TierPill(item) : std::nullopt;
      shown += (shown.empty() ? "" : ", ") + (tier ? std::string(tier->text) : Named(item));
    }
    return shown.empty() ? None() : shown;
  }
  if (value->kind == urnet::SidecarSettingValueFields) {
    for (const auto& field : ValuesOf(value->fields))
      shown += (shown.empty() ? "" : "\n") + FieldLine(key, field);
    return shown.empty() ? None() : shown;
  }
  return value->text.empty() ? None() : Named(value->text);
}

std::string ToConfirmTheirs(const urnet::SidecarSettingToConfirm& setting) {
  return Format(T_("settings_confirm_theirs", "Set on {}"), Device(setting.device_name));
}

std::string ToConfirmReason(const urnet::SidecarSettingToConfirm& setting) {
  const std::string device = Device(setting.device_name);
  if (setting.reason == urnet::SidecarSettingWritten)
    return Format(T_("settings_confirm_reason_written",
                     "Set on {}, which was removed. It holds until you confirm it."),
                  device);
  if (setting.reason == urnet::SidecarSettingReset)
    return Format(T_("settings_confirm_reason_reset",
                     "Your settings were last saved on {}, which was removed, so this is back at "
                     "its strict value, even if it wasn’t changed there."),
                  device);
  if (setting.reason == urnet::SidecarSettingUnread)
    return T_("settings_confirm_reason_unread",
              "Not all older versions of your settings could be read, so a stricter value may be "
              "missing here.");
  if (setting.reason == urnet::SidecarSettingUnclear)
    return Format(T_("settings_confirm_reason_unclear",
                     "Set differently on {}, which was removed, and neither value is clearly the "
                     "stricter one."),
                  device);
  if (setting.reason == urnet::SidecarSettingOther)
    return Format(
        T_("settings_confirm_reason_other", "Written differently on {}, which was removed."),
        device);
  return {};
}

std::string ToConfirmLines(const urnet::SidecarSettingToConfirm& setting) {
  const std::string value = ToConfirmValue(setting.key, setting.value);
  const std::string why = ToConfirmReason(setting);
  std::string lines = setting.theirs ? Whose(T_("settings_confirm_yours", "In use now"), value)
                                     : value;
  if (setting.theirs)
    lines += "\n" + Whose(ToConfirmTheirs(setting), ToConfirmValue(setting.key, setting.theirs));
  return why.empty() ? lines : lines + "\n" + why;
}

std::string ToConfirmModels(bool models, bool remoteModels) {
  if (models)
    return T_("settings_confirm_models_wait",
              "The Bot can’t use any model until you confirm these.");
  if (remoteModels)
    return T_("settings_confirm_remote_wait",
              "Until you confirm these, the Bot uses only models on your devices.");
  return {};
}

// ---- on other pages --------------------------------------------------------------------

ToConfirmFollower::ToConfirmFollower(Host& host)
    : host_(host),
      following_(
          host,
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openSettingsToConfirmViewController(api);
          },
          [this](const urnet::SidecarSettingsToConfirmSnapshot* snapshot) {
            Host::ToConfirm waits;
            if (snapshot) {
              waits.count = static_cast<int64_t>(ValuesOf(snapshot->settings).size());
              waits.models = snapshot->models_wait;
              waits.remoteModels = snapshot->remote_models_wait;
              waits.any = 0 < waits.count || !ValuesOf(snapshot->not_used).empty();
            }
            host_.SetToConfirm(waits);
          }) {
  // what another sidecar's member left open, or none's, is not this one's
  attached_ = host_.signal_sidecar().connect([this] { host_.SetToConfirm({}); });
}

ToConfirmFollower::~ToConfirmFollower() { attached_.disconnect(); }

ToConfirmRow::ToConfirmRow(const ScreenContext& context, bool forModels)
    : context_(context), forModels_(forModels) {
  changed_ = context_.host.signal_to_confirm().connect([this] { Draw(); });
  Draw();
}

ToConfirmRow::~ToConfirmRow() { changed_.disconnect(); }

void ToConfirmRow::Draw() {
  const Host::ToConfirm& waits = context_.host.toConfirm();
  const bool shows = 0 < waits.count && (!forModels_ || waits.models || waits.remoteModels);
  Show(shows ? std::vector<std::string>{"open"} : std::vector<std::string>{},
       [&](Row& row, size_t) {
         row.SetTitle(T_("settings_confirm_title", "Settings to confirm"));
         row.ShowWhole();
         row.SetNoteLines(-1);
         row.SetNote(ToConfirmModels(waits.models, waits.remoteModels));
         row.SetGo(CountText(waits.count));
         row.OnPress([this] { context_.open(Route{kToConfirm}); });
       });
}

}  // namespace urnw::sidecar::settings
