// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ModelWords.hpp"

#include <glibmm.h>

#include <cmath>
#include <cstdio>
#include <utility>

#include "ConnectionRegionSheet.hpp"
#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/compute/SearchPrice.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

const std::vector<std::string>& ModelTasks() {
  static const std::vector<std::string> kTasks = {
      urnet::SidecarModelTaskChat,    urnet::SidecarModelTaskQuickFix,
      urnet::SidecarModelTaskHardBug, urnet::SidecarModelTaskBuild,
      urnet::SidecarModelTaskFiles,   urnet::SidecarModelTaskOps,
      urnet::SidecarModelTaskResearch};
  return kTasks;
}

std::string ModelTaskWords(const std::string& task) {
  if (task == urnet::SidecarModelTaskQuickFix) return T_("picker_quick_fix", "Quick fixes");
  if (task == urnet::SidecarModelTaskHardBug) return T_("picker_hard_bug", "Hard bugs");
  if (task == urnet::SidecarModelTaskBuild) return T_("picker_build", "Big builds");
  if (task == urnet::SidecarModelTaskFiles) return T_("picker_files", "Files and data");
  if (task == urnet::SidecarModelTaskOps) return T_("picker_ops", "Operations");
  if (task == urnet::SidecarModelTaskResearch) return T_("picker_research", "Research");
  return T_("picker_chat", "Chat");
}

std::string ModelTaskExample(const std::string& task) {
  if (task == urnet::SidecarModelTaskQuickFix)
    return T_("picker_quick_fix_example", "Fix a routine software issue");
  if (task == urnet::SidecarModelTaskHardBug)
    return T_("picker_hard_bug_example", "Trace a difficult defect");
  if (task == urnet::SidecarModelTaskBuild)
    return T_("picker_build_example", "Build a large software project");
  if (task == urnet::SidecarModelTaskFiles)
    return T_("picker_files_example", "Process large files and datasets");
  if (task == urnet::SidecarModelTaskOps)
    return T_("picker_ops_example", "Maintain software and services");
  if (task == urnet::SidecarModelTaskResearch)
    return T_("picker_research_example", "Gather evidence and write a report");
  return T_("picker_chat_example", "Answer a short question");
}

std::string ModelGroupWords(const std::string& group) {
  // a tier's group is headed by the words of its pill
  if (group == urnet::SidecarModelGroupEnterprise || group == urnet::SidecarModelGroupLight ||
      group == urnet::SidecarModelGroupNotPrivate) {
    const auto pill = TierPill(group);
    return pill ? pill->text.raw() : std::string();
  }
  // the groups of a device that knows no tiers yet
  if (group == urnet::SidecarModelGroupDevice) return T_("picker_group_device", "On this device");
  if (group == urnet::SidecarModelGroupTee) return T_("picker_group_tee", "In verified hardware");
  if (group == urnet::SidecarModelGroupPlans) return T_("picker_group_plans", "On your plans");
  if (group == urnet::SidecarModelGroupProviders)
    return T_("picker_group_providers", "From providers");
  if (group == urnet::SidecarModelGroupKeys)
    return T_("provider_keys_title", "Your provider keys");
  if (group == urnet::SidecarModelGroupSessions) return T_("models_harnesses", "In your harnesses");
  return T_("picker_group_gone", "No longer offered");
}

std::string ModelWhyWords(const std::string& whyId) {
  if (whyId == urnet::SidecarModelWhyBest)
    return T_("picker_why_best", "Most work for your money and time");
  if (whyId == urnet::SidecarModelWhyPrivateDevice)
    return T_("picker_why_device", "Stays on this device");
  if (whyId == urnet::SidecarModelWhyPrivateTee)
    return T_("picker_group_tee", "In verified hardware");
  if (whyId == urnet::SidecarModelWhyPlans)
    return T_("picker_why_plans", "Paid by a plan you have");
  return {};
}

std::string ModelErrorWords(const std::string& act, const std::string& error) {
  if (error.empty()) return {};
  if (error == urnet::SidecarModelErrorChanged)
    return T_("models_changed",
              "This model changed. Check it and "
              "choose again.");
  if (error == urnet::SidecarModelErrorRefused) return T_("models_not_allowed", "Not allowed");
  if (act == urnet::SidecarModelActDownload)
    return T_("models_pull_failed", "The download stopped. Try again.");
  if (act == urnet::SidecarModelActRemove)
    return T_("models_remove_failed", "The model wasn’t removed. Try again.");
  return T_("models_change_failed", "The change wasn’t saved. Try again.");
}

std::string SearchEngineName(const urnet::SidecarModelSearchEngineRow& row) {
  if (row.id == urnet::SidecarModelSearchEngineAuto)
    return T_("models_search_engine_auto", "Automatic");
  return SanitizeExternalDisplayText(row.name.empty() ? row.id : row.name);
}

std::string SearchEngineNote(const std::vector<urnet::SidecarModelSearchEngineRow>& rows,
                             size_t at) {
  const auto& row = rows[at];
  const auto alone = [](const std::string& name) {
    return Format(T_("models_search_engine_one_note",
                     "Searches go to {} alone. If it can't take one, there is no search."),
                  InSentence(name));
  };
  const std::string name = SearchEngineName(row);
  if (row.state_id == urnet::SidecarModelSearchEngineTeamOff)
    return Format(
        T_("models_search_engine_team_off", "Your team doesn't allow searches with {}."),
        InSentence(name));
  // the person's own switch, or their Team's, which is on another page
  if (const auto tier = TierPill(row.tier_id);
      tier && row.state_id == urnet::SidecarModelSearchEngineTierOff)
    return Format(T_("models_search_engine_tier_off",
                     "Off while {} is off. The setting is in Who can read your work."),
                  InSentence(tier->text));
  // nor can one be chosen that is off for a reason this version doesn't know
  if (!row.state_id.empty())
    return Format(T_("models_search_engine_not_offered", "{} isn't offered now."),
                  InSentence(name));
  if (row.id == urnet::SidecarModelSearchEngineAuto) {
    std::vector<std::string> names;
    for (const auto& each : rows) {
      if (each.id != urnet::SidecarModelSearchEngineAuto && each.state_id.empty())
        names.push_back(SearchEngineName(each));
    }
    if (names.empty()) return {};
    if (names.size() == 1) return alone(names.front());
    return Format(T_("models_search_engine_auto_note",
                     "{0} first. {1} gets a search that {0} can't take, and then both may have "
                     "read it."),
                  InSentence(names[0]), InSentence(names[1]));
  }
  const std::optional<int64_t> price = NanoUsdOf(row.usd_per_search);
  const std::string costs = price && *price > 0
                                ? Format(T_("models_search_engine_price", "{} a search"),
                                         MoneyText(*price, Money::Exact))
                                : std::string();
  return (costs.empty() ? "" : costs + "\n") + alone(name);
}

std::string SearchPassedWords(const urnet::SidecarThreadSearchPassed& passed,
                              const std::string& next) {
  const std::string first = InSentence(SanitizeExternalDisplayText(passed.provider_name));
  const std::string then = InSentence(SanitizeExternalDisplayText(next));
  const std::string& reason = passed.reason_id;
  if (reason == urnet::SidecarThreadSearchPassedRefused)
    return Format(T_("thread_search_passed_refused",
                     "{0} refused the search, so {1} answered it. {0} may have read it too."),
                  first, then);
  if (reason == urnet::SidecarThreadSearchPassedRateLimited)
    return Format(T_("thread_search_passed_busy",
                     "{0} had too many searches at once, so {1} answered this one. {0} may have "
                     "read it too."),
                  first, then);
  if (reason == urnet::SidecarThreadSearchPassedPrice ||
      reason == urnet::SidecarThreadSearchPassedPayee)
    return Format(T_("thread_search_passed_payment",
                     "{0} asked for a payment that isn't allowed, so nothing was paid to it and "
                     "{1} answered. {0} may have read the search too."),
                  first, then);
  if (reason == urnet::SidecarThreadSearchPassedClosed)
    return Format(T_("thread_search_passed_closed",
                     "Searches with {0} are turned off, so {1} answered this one. {0} may have "
                     "read it too."),
                  first, then);
  return Format(T_("thread_search_passed_unavailable",
                   "{0} didn't answer, so {1} did. {0} may have read the search too."),
                first, then);
}

std::string ModelLocalNoneWords(const std::string& none) {
  if (none.empty()) return {};
  if (none == urnet::SidecarModelLocalNoneEngineMissing)
    return T_("models_local_none_missing",
              "The part of the app that runs AI models is missing. Install the app again.");
  if (none == urnet::SidecarModelLocalNoneSystem)
    return T_("models_local_none_system",
              "AI models can’t run here, because this computer’s system can’t keep them away "
              "from your files.");
  // the read failed, and the next one may work
  if (none == urnet::SidecarModelLocalNoneUnread)
    return T_("models_local_none_unread",
              "Couldn’t check whether AI models can run on this device.");
  return T_("models_local_none", "AI models can’t run on this device.");
}

std::string ModelFileErrorWords(const std::string& error) {
  if (error == "download_corrupt")
    return T_("models_pull_corrupt", "The download was damaged. Try again.");
  if (error == "download_unavailable")
    return T_("models_pull_unavailable", "The model’s files can’t be reached right now.");
  if (error == "download_absent")
    return T_("models_pull_absent", "This model isn’t available yet. Try again later.");
  if (error == "download_no_space")
    return T_("models_pull_no_space_computer", "There isn’t enough space on this computer.");
  if (error == "model_refused")
    return T_("models_pull_refused_computer", "This model can’t run on this computer.");
  return T_("models_pull_failed", "The download stopped. Try again.");
}

std::string ModelSessionWords(const urnet::SidecarModelSession& session) {
  const std::string& state = session.state;
  if (state == urnet::SidecarModelSessionIdle) return T_("bot_agent_status_idle", "Idle");
  if (state == urnet::SidecarModelSessionBusy) return T_("attached_busy", "Busy");
  if (state == urnet::SidecarModelSessionClosed) return T_("bot_agent_status_offline", "Offline");
  if (state == urnet::SidecarModelSessionTeamTeeOnly)
    return T_("models_team_tee_floor",
              "Your team allows models in a "
              "TEE or on your device");
  if (state == urnet::SidecarModelSessionTeamTierOff)
    return T_("model_tiers_model_off_team", "Your team turned its privacy tier off");
  if (state == urnet::SidecarModelSessionTierOff)
    return T_("model_tiers_model_off", "Its privacy tier is off");
  if (state == urnet::SidecarModelSessionTeamNotAllowed) {
    return Format(T_("models_team_unsupported_harness", "Your team doesn’t allow {}"),
                  InSentence(session.harness));
  }
  if (state == urnet::SidecarModelSessionNotAllowed) return T_("models_not_allowed", "Not allowed");
  return T_("sidecar_state_unavailable", "Not available right now");
}

std::string ModelTagWords(const std::optional<urnet::SidecarModelTag>& tag) {
  if (!tag || tag->state.empty() || tag->state == urnet::SidecarModelTagNone) {
    return T_("picker_no_tag", "No tag yet");
  }
  if (tag->state == urnet::SidecarModelTagProjected) {
    return JoinFacts({Shown(tag->text), T_("picker_projected", "projected")});
  }
  return Shown(tag->text);
}

std::string ModelPriceWords(const urnet::SidecarModelRow& row) {
  if (row.local && row.free) return T_("picker_free", "Local · free");
  if (row.input_nano_usd_per_million >= 0 && row.output_nano_usd_per_million >= 0) {
    return Format(T_("models_price", "In {0} · Out {1} per million tokens"),
                  PriceText(row.input_nano_usd_per_million),
                  PriceText(row.output_nano_usd_per_million));
  }
  return Shown(row.price);
}

std::string ModelFileWords(const urnet::SidecarModelLocal& file) {
  std::vector<std::string> facts;
  if (file.byte_count > 0) facts.push_back(StoredSize(file.byte_count));
  if (file.min_memory_byte_count > 0) {
    facts.push_back(
        Format(T_("picker_memory", "Needs {} of memory"), StoredSize(file.min_memory_byte_count)));
  }
  if (file.tokens_per_second > 0) {
    facts.push_back(Format(
        TN_("models_speed", "About {0} token a second on {1}", "About {0} tokens a second on {1}",
            static_cast<unsigned long>(file.tokens_per_second)),
        CountText(file.tokens_per_second), InSentence(file.rate_device)));
  }
  return JoinFacts(facts);
}

std::string ModelMemberWords(const urnet::SidecarModelMember& member, bool named) {
  std::string strength;
  if (member.harness == "strong") strength = T_("picker_strong", "Strong harness");
  if (member.harness == "weak") strength = T_("picker_weak", "Weak harness");
  std::string from;
  if (!strength.empty()) {
    from = member.harness_measured ? DayOf(member.harness_measured_on)
                                   : T_("bot_harness_unmeasured", "Not yet measured");
  }
  return JoinFacts({named ? Shown(member.name) : std::string(), Shown(member.provider_name),
                    WithoutTier(member.tier_id, Shown(member.label)),
                    member.label_signed ? ""
                                        : T_("models_unsigned",
                                             "Not vouched for by a "
                                             "signed source"),
                    strength, from, Shown(member.disclosure)});
}

std::string ModelFiguresWords(const urnet::SidecarModelFigures& figures) {
  return Format(T_("picker_parts", "{0} per finished task · {1} success · {2} min"),
                PriceText(figures.nano_usd_per_task),
                PercentText(std::lround(figures.success * 100)),
                DecimalText(figures.minutes_per_task, 2));
}

std::string ModelSellersWords(const urnet::SidecarModelSellers& sellers) {
  return Format(TN_("models_seller_prices", "From {0} in / {1} out per M at {2} verified seller",
                    "From {0} in / {1} out per M at {2} verified sellers",
                    static_cast<unsigned long>(sellers.count)),
                PriceText(sellers.from_input_nano_usd_per_million),
                PriceText(sellers.from_output_nano_usd_per_million), CountText(sellers.count));
}

std::string ModelPickWords(const urnet::SidecarModelPickRow& pick) {
  if (pick.uses == urnet::SidecarModelUsesNone) return T_("models_allow_none", "No model");
  return JoinFacts({Shown(pick.worker), Shown(pick.mentor),
                    pick.local ? T_("picker_free", "Local · free") : "",
                    pick.uses == urnet::SidecarModelUsesPick ? "" : T_("models_default", "Default"),
                    pick.unavailable ? T_("picker_group_gone", "No longer offered") : ""});
}

std::string ModelRuleWords(const std::string& rule) {
  if (rule == urnet::SidecarModelResidencyCustodian)
    return T_("models_residency_custodian",
              "Only on machines a named "
              "company holds");
  if (rule == urnet::SidecarModelResidencyAllow) return T_("hotspot_proxy_allow", "Allow");
  if (rule == urnet::SidecarModelResidencyDeny) return T_("bot_run_deny", "Deny");
  return T_("models_residency_anywhere", "Anywhere");
}

std::string ModelPlaceName(const std::string& place) {
  if (place == urnet::SidecarModelPlaceEurope) return place;
  const std::string name = CountryDisplayName(place);
  return name.empty() ? Shown(place) : name;
}

std::string ModelResidencyWords(const urnet::SidecarModelResidency& residency) {
  std::string places;
  for (const std::string& place : ValuesOf(residency.places)) {
    places += (places.empty() ? "" : ", ") + ModelPlaceName(place);
  }
  return JoinFacts({ModelRuleWords(residency.rule), places});
}

std::string ModelWayWords(const std::string& kind, const std::string& target) {
  if (kind == urnet::SidecarModelExitDevice) return T_("models_exits_device", "This device");
  if (kind == urnet::SidecarModelExitAuto) {
    if (target.empty()) return T_("models_exits_auto", "URnetwork");
    return Format(T_("models_exits_auto_country", "URnetwork in {}"), ModelPlaceName(target));
  }
  if (kind == urnet::SidecarModelExitNamed) {
    return Format(T_("models_exits_exit", "{}, an exit of your network"), InSentence(target));
  }
  if (kind == urnet::SidecarModelExitEnclave) {
    return Format(T_("models_exits_enclave", "{}, your enclave"), InSentence(target));
  }
  return T_("models_exits_unknown", "A way this app can’t show yet");
}

std::string ModelWaySeesWords(const std::string& kind) {
  if (kind == urnet::SidecarModelExitDevice)
    return T_("models_exits_sees_device",
              "The company sees this device’s address, "
              "through your VPN while it is on");
  if (kind == urnet::SidecarModelExitEnclave)
    return T_("models_exits_sees_enclave", "The company sees your enclave’s address");
  if (kind == urnet::SidecarModelExitAuto || kind == urnet::SidecarModelExitNamed) {
    return T_("models_exits_sees_exit", "The company sees an exit’s address, not this device’s");
  }
  return {};
}

std::string ModelWayRefusalWords(const urnet::SidecarModelExitRow& row) {
  if (row.away) {
    return Format(T_("models_exits_away", "{} is away. Calls never leave another way: choose one."),
                  InSentence(ModelWayWords(row.kind, row.target)));
  }
  if (row.can_choose || row.chosen) return {};
  if (row.refused_by == "page")
    return T_("models_exits_refused_page", "Not on ur.io: a page opens no connection of its own");
  if (row.refused_by == "egress_mode")
    return T_("models_exits_refused_egress_mode", "Your network offers no automatic exit");
  if (row.refused_by == "policy" || row.refusal.empty()) {
    return T_("models_exits_refused_policy", "Your Team’s policy doesn’t allow this");
  }
  return Shown(row.refusal);
}

std::vector<std::string> ShownNames(const std::optional<urnet::StringList>& names) {
  std::vector<std::string> shown;
  for (const std::string& name : ValuesOf(names)) shown.push_back(Shown(name));
  return shown;
}

std::string LinesOf(const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) {
    if (line.find_first_not_of(" \t\r\n") == std::string::npos) continue;
    text += (text.empty() ? "" : "\n") + line;
  }
  return text;
}

std::string ModelLines(const std::optional<urnet::StringList>& fullNames,
                       std::vector<std::string> facts) {
  std::vector<std::string> lines = ShownNames(fullNames);
  for (std::string& fact : facts) lines.push_back(std::move(fact));
  return LinesOf(lines);
}

std::string DayOf(const std::string& day) {
  int year = 0, month = 0, date = 0;
  if (std::sscanf(day.c_str(), "%4d-%2d-%2d", &year, &month, &date) != 3) return Shown(day);
  // the middle of that day where the person is, so that it is the same day there
  GDateTime* at = g_date_time_new_local(year, month, date, 12, 0, 0);
  if (!at) return Shown(day);
  const int64_t millis = g_date_time_to_unix(at) * 1000;
  g_date_time_unref(at);
  return DayText(millis);
}

std::string DecimalText(double number, int places) {
  char buffer[64];
  std::snprintf(buffer, sizeof buffer, "%.*f", places, number);
  std::string text = buffer;
  if (places == 0) return InOwnDigits(text);
  while (text.back() == '0') text.pop_back();
  // the decimal mark is the machine's, and of no digit
  while (!text.empty() && (text.back() < '0' || text.back() > '9')) text.pop_back();
  return InOwnDigits(text);
}

}  // namespace urnw::sidecar::bot
