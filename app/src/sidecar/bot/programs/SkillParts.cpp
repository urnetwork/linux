// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/SkillParts.hpp"

#include <cstdlib>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/bot/programs/ScheduleParts.hpp"
#include "sidecar/settings/DisclosureView.hpp"

namespace urnw::sidecar::bot {
namespace {

std::optional<Dot> PhaseDot(const std::string& phase) {
  if (phase == urnet::SidecarSkillPhaseRunning) return Dot::Working;
  if (phase == urnet::SidecarSkillPhaseReady) return Dot::Good;
  if (phase == urnet::SidecarSkillPhaseFailed) return Dot::Failed;
  if (phase == urnet::SidecarSkillPhaseStopped) return Dot::Idle;
  for (const char* waits :
       {urnet::SidecarSkillPhaseApproval, urnet::SidecarSkillPhaseFetch,
        urnet::SidecarSkillPhaseSetup, urnet::SidecarSkillPhaseInstall,
        urnet::SidecarSkillPhaseSnapshot, urnet::SidecarSkillPhaseWaking,
        urnet::SidecarSkillPhaseStopping}) {
    if (phase == waits) return Dot::Waiting;
  }
  return std::nullopt;
}

// Which sites it may use while it runs, in a word; "" where they are listed beside it.
std::string EgressWords(const std::string& egress) {
  if (egress == "hosts") return {};
  if (egress == "none") return T_("none", "None");
  if (egress == "default") return T_("models_default", "Default");
  return Shown(egress);
}

}  // namespace

std::string PhaseWords(const std::string& phase) {
  if (phase == urnet::SidecarSkillPhaseApproval)
    return T_("bot_run_approval_title", "Approval needed");
  if (phase == urnet::SidecarSkillPhaseFetch) return T_("skills_phase_fetch", "Reading its files");
  if (phase == urnet::SidecarSkillPhaseSetup || phase == urnet::SidecarSkillPhaseInstall)
    return T_("skills_phase_setup", "Setting up");
  if (phase == urnet::SidecarSkillPhaseSnapshot)
    return T_("skills_phase_snapshot", "Keeping its setup");
  if (phase == urnet::SidecarSkillPhaseReady) return T_("bot_harnesses_ready", "Ready");
  if (phase == urnet::SidecarSkillPhaseRunning) return T_("programs_section_running", "Running");
  if (phase == urnet::SidecarSkillPhaseWaking) return T_("skills_phase_waking", "Starting");
  if (phase == urnet::SidecarSkillPhaseStopping) return T_("skills_phase_stopping", "Stopping");
  if (phase == urnet::SidecarSkillPhaseStopped) return T_("program_status_stopped", "Stopped");
  if (phase == urnet::SidecarSkillPhaseFailed) return T_("program_status_failed", "Failed");
  return T_("templates_unavailable", "Unavailable");
}

void ShowPhase(Row& row, const urnet::SidecarSkillImport& item) {
  const std::string words = PhaseWords(item.phase);
  const auto dot = PhaseDot(item.phase);
  if (item.warning) {
    row.SetChip(words, Tone::Danger);
  } else if (dot) {
    row.SetStatus(*dot, words);
  } else {
    row.SetGo(words);
  }
}

std::string PerHourText(int64_t nanoUsd) {
  return Format(T_("skills_an_hour", "{} an hour"), MoneyText(nanoUsd, Money::Price));
}

std::string SourceDayText(const std::string& day) {
  const std::string written = PlainDayText(day);
  return written.empty() ? Shown(day) : written;
}

std::string CategoryWords(const std::string& name) {
  if (name == "Engineering") return T_("skills_category_engineering", "Engineering");
  if (name == "Apps and media") return T_("skills_category_media", "Apps and media");
  if (name == "Documents and data") return T_("skills_category_data", "Documents and data");
  if (name == "Business and writing") return T_("skills_category_writing", "Business and writing");
  if (name == "Infrastructure and security")
    return T_("skills_category_security", "Infrastructure and security");
  return Shown(name);
}

std::string ItemKindWords(const std::string& kind) {
  if (kind == "skill") return T_("skills_kind_skills", "Skills");
  if (kind == "plugin") return T_("skills_kind_plugins", "Plugins");
  if (kind == "setup") return T_("skills_kind_setup", "Setup");
  if (kind == "hooks") return T_("skills_kind_hooks", "Hooks");
  if (kind == "server") return T_("skills_kind_servers", "Servers");
  if (kind == "commands") return T_("skills_commands", "Commands");
  if (kind == "file") return T_("templates_new_files", "Files");
  return Shown(kind);
}

std::string FieldWords(const std::string& key) {
  if (key == urnet::SidecarSkillFieldName) return T_("name_label", "Name");
  if (key == urnet::SidecarSkillFieldHarness) return T_("skills_harness", "Agent program");
  if (key == urnet::SidecarSkillFieldModel) return T_("bot_run_models_title", "Model");
  if (key == urnet::SidecarSkillFieldSize) return T_("skills_size", "Machine size");
  if (key == urnet::SidecarSkillFieldSetupHosts) return T_("skills_setup", "Setup download sites");
  if (key == urnet::SidecarSkillFieldEgress) return T_("skills_egress", "Sites it may use");
  if (key == urnet::SidecarSkillFieldRuntimeHosts)
    return T_("skills_runtime", "Sites used while running");
  if (key == urnet::SidecarSkillFieldEnv) return T_("skills_variables", "Variables");
  if (key == urnet::SidecarSkillFieldRepository) return T_("programs_repository", "Repository");
  if (key == urnet::SidecarSkillFieldIdleStop)
    return T_("skills_idle", "Stop after idle minutes");
  if (key == urnet::SidecarSkillFieldSetupMinutes)
    return T_("skills_setup_minutes", "Setup time limit in minutes");
  if (key == urnet::SidecarSkillFieldBudget) return T_("skills_limit", "Monthly limit");
  if (key == urnet::SidecarSkillChangePrice)
    return T_("skills_hour", "Per hour while running. Nothing while stopped.");
  if (key == urnet::SidecarSkillChangeCommit) return T_("skills_commit", "Version");
  return Shown(key);
}

std::string ChangeText(const std::string& key, const std::string& value) {
  if (key == urnet::SidecarSkillChangePrice && !value.empty()) {
    char* end = nullptr;
    const int64_t nanoUsd = std::strtoll(value.c_str(), &end, 10);
    if (end && *end == '\0') return PerHourText(nanoUsd);
  }
  return Shown(value);
}

// ---- the sections ------------------------------------------------------------------------------

void AddFacts(Column& into, const std::string& title,
              const std::vector<urnet::SidecarSkillFact>& facts) {
  if (facts.empty()) return;
  into.AddTitle(title);
  auto* card = into.AddGroup();
  for (const auto& fact : facts) AddRow(*card, Shown(fact.name), Shown(fact.text));
}

// Each licence with what it asks to be shown, whole.
void AddLicences(Column& into, const std::vector<urnet::SidecarSkillLicence>& licences) {
  if (licences.empty()) return;
  into.AddTitle(T_("skills_licence", "License"));
  auto* card = into.AddGroup();
  for (const auto& licence : licences) {
    AddRow(*card, Shown(licence.licence),
           // "." is the whole source
           JoinFacts({licence.folder == "." ? std::string() : Shown(licence.folder),
                      licence.before.empty()
                          ? std::string()
                          : Format(T_("skills_before", "was {}"), Within(licence.before)),
                      Shown(licence.attribution), Shown(licence.notice)}));
  }
}

void AddReachRow(Group& card, const urnet::SidecarSkillValues& values) {
  AddRow(card, T_("skills_runtime", "Sites used while running"),
         NamesText(ValuesOf(values.runtime_hosts)), EgressWords(values.egress));
}

void AddValueRows(Group& card, const urnet::SidecarSkillPreview& preview) {
  if (!preview.values) return;
  const auto& values = *preview.values;
  AddRow(card, T_("bot_run_models_title", "Model"),
         JoinFacts({Shown(values.harness),
                    values.harness == "claude"
                        ? T_("skills_claude",
                             "Anthropic does not support this model in Claude Code. URnetwork "
                             "tests it each release.")
                        : ""}),
         Shown(values.model));
  AddRow(card, T_("skills_size", "Machine size"), {}, Shown(values.size));
  AddReachRow(card, values);
  const auto& env = ValuesOf(values.env);
  if (!env.empty()) {
    std::vector<std::string> set;
    for (const auto& each : env) set.push_back(each.name + "=" + each.text);
    AddRow(card, T_("skills_variables", "Variables"), NamesText(set));
  }
  if (!values.repository.empty()) {
    AddRow(card, T_("programs_repository", "Repository"), {}, Shown(values.repository));
  }
  AddRow(card, T_("skills_idle", "Stop after idle minutes"), {},
         MinutesText(values.idle_stop_minutes));
  AddRow(card, T_("skills_setup_minutes", "Setup time limit in minutes"), {},
         MinutesText(values.setup_minutes));
}

void AddOfferRows(Group& card, const urnet::SidecarSkillPreview& preview) {
  if (!preview.offer || !preview.values) return;
  const auto& offer = *preview.offer;
  AddRow(card, PerHourText(offer.price_per_hour_nano_usd),
         JoinLines({T_("skills_hour", "Per hour while running. Nothing while stopped."),
                    JoinFacts({Shown(offer.provider), EvidenceWords(offer.label)})}));
  std::vector<std::string> prices = {
      Format(T_("skills_model_price", "{0} in, {1} out per million tokens"),
             MoneyText(offer.input_nano_usd_per_million, Money::Price),
             MoneyText(offer.output_nano_usd_per_million, Money::Price))};
  if (offer.cached_input_nano_usd_per_million != 0) {
    prices.push_back(std::string(T_("skills_cached", "Cached input per million tokens")) + " " +
                     MoneyText(offer.cached_input_nano_usd_per_million, Money::Price));
  }
  AddRow(card, Shown(offer.model), JoinFacts(prices));
  AddRow(card, T_("skills_limit", "Monthly limit"), {},
         MoneyText(preview.values->budget_month_nano_usd, Money::Exact));
}

void AddReach(Column& into, const urnet::SidecarDisclosureText& reach) {
  into.AddTitle(T_("skills_reach", "What an import can reach"));
  auto* text = Gtk::make_managed<DisclosureView>();
  text->SetUnder(0);
  text->Show(reach);
  into.AddBlock(*text);
}

}  // namespace urnw::sidecar::bot
