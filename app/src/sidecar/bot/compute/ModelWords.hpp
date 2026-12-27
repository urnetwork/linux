// The words and figures of models (T4, T47 to T49, T62): what a type of task is called,
// what a tag, a price or a file says, and why a change wasn't made, by the ids that the
// controllers' snapshots have. A model's name, a price line and a reason without an id
// are the catalog's own words and stand as they are.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// The types of task, in the order they show.
const std::vector<std::string>& ModelTasks();
std::string ModelTaskWords(const std::string& task);
// What a type of task covers.
std::string ModelTaskExample(const std::string& task);
std::string ModelGroupWords(const std::string& group);
// Why a row is recommended; "" for one that isn't.
std::string ModelWhyWords(const std::string& whyId);
// Why a change wasn't made; "" for none.
std::string ModelErrorWords(const std::string& act, const std::string& error);

// Who web searches go to, as one of the choices: a company's own name, or "Automatic".
std::string SearchEngineName(const urnet::SidecarModelSearchEngineRow& row);
// What the choice at `at` means, or why it can't be chosen, and its price where it is known.
std::string SearchEngineNote(const std::vector<urnet::SidecarModelSearchEngineRow>& rows,
                             size_t at);
// That a search was sent to one company and `next` answered it: the first may have read it.
std::string SearchPassedWords(const urnet::SidecarThreadSearchPassed& passed,
                              const std::string& next);
// Why a download ended.
std::string ModelFileErrorWords(const std::string& error);
// Why this computer has no model of its own to pick, "" where it has one.
std::string ModelLocalNoneWords(const std::string& none);
std::string ModelSessionWords(const urnet::SidecarModelSession& session);

// "20× · projected", or the words of a tag that has no number.
std::string ModelTagWords(const std::optional<urnet::SidecarModelTag>& tag);
// "Local · free", its prices for a million tokens, or the catalog's own words for a plan
// or a pair.
std::string ModelPriceWords(const urnet::SidecarModelRow& row);
// A file's size, the memory it needs, and its speed on the device the release measured.
std::string ModelFileWords(const urnet::SidecarModelLocal& file);
// A member's company, label, harness and disclosure line, whole.
std::string ModelMemberWords(const urnet::SidecarModelMember& member, bool named);
// "$0.04 per finished task · 83% success · 12 min".
std::string ModelFiguresWords(const urnet::SidecarModelFigures& figures);
// The lowest offer among the sellers that a run may start at.
std::string ModelSellersWords(const urnet::SidecarModelSellers& sellers);

// What a type of task runs on now.
std::string ModelPickWords(const urnet::SidecarModelPickRow& pick);
std::string ModelRuleWords(const std::string& rule);
// "Germany", or the bloc by its code.
std::string ModelPlaceName(const std::string& place);
// "Allow · Germany, France", or the rule alone.
std::string ModelResidencyWords(const urnet::SidecarModelResidency& residency);

// "This device", "URnetwork in Germany", "office, an exit of your network".
std::string ModelWayWords(const std::string& kind, const std::string& target);
// What the company would see of a way; "" for one that this app doesn't know.
std::string ModelWaySeesWords(const std::string& kind);
// Why a way can't be chosen, in the app's words where it has them, else the core's own.
std::string ModelWayRefusalWords(const urnet::SidecarModelExitRow& row);

// The names of a list, other people's words made fit to show.
std::vector<std::string> ShownNames(const std::optional<urnet::StringList>& names);
// Each on a line of its own, those without words left out.
std::string LinesOf(const std::vector<std::string>& lines);
// A model's full names, a line each, then the lines of facts.
std::string ModelLines(const std::optional<urnet::StringList>& fullNames,
                       std::vector<std::string> facts);
// "2026-12-08" as this machine's locale writes a day. "" for none.
std::string DayOf(const std::string& day);
// A number with at most `places` decimals, those that are zero left out.
std::string DecimalText(double number, int places);

}  // namespace urnw::sidecar::bot
