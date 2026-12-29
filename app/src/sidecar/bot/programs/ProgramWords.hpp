// What the programs' pages (T13 to T18, T25, T27) say for the ids and numbers of their
// controllers' snapshots.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/Kit.hpp"
#include "sidecar/bot/programs/ArchiveStep.hpp"

namespace urnet {
struct SidecarProgramEdge;
struct SidecarProgramNode;
struct SidecarProgramPlace;
struct SidecarProgramReviewAgent;
struct SidecarProgramRow;
struct SidecarProgramRunRefusal;
struct SidecarProgramTimes;
struct SidecarTemplateRepositoryProblem;
struct SidecarWorkStatus;
struct SidecarWorkWait;
}  // namespace urnet

namespace urnw::sidecar::bot {

// Text from outside this app, for a line of its own and for a sentence of ours.
std::string Shown(const std::string& text);
std::string Within(const std::string& text);
// A device that was removed, inside a sentence: its name, or that it was one.
std::string RemovedDevice(const std::string& name);
// One to a line, without the empty ones.
std::string JoinLines(const std::vector<std::string>& lines);
// The rest of a route's argument that begins with `mark`; nothing where it begins otherwise.
std::optional<std::string> After(const std::string& argument, const std::string& mark);
// "Running (2)".
std::string Counted(const std::string& name, int64_t count);

// A group of the list: a section of a short one (SidecarProgramSection*), what the
// programs do in a longer one (SidecarProgramNeedsYou and those beside it).
std::string ProgramGroupWords(const std::string& id);
// "From a prompt", "Imported", or a source's own words after its kind. "" for neither.
std::string ProgramFromWords(const std::string& kind, const std::string& source);
std::string ProgramPlaceWords(const urnet::SidecarProgramPlace& place);
// When its schedule runs it next, or that the schedule is paused. "" for no schedule.
std::string ProgramNextWords(bool paused, int64_t nextRunAtMillis);
// What came of the schedule's last time, or what paused it and what to do. "" for a run
// that ended well, for none, and for a pause this version has no word for.
std::string ScheduleOutcomeWords(const urnet::SidecarProgramTimes& times);
// The line under a program's name in the list.
std::string ProgramRowWords(const urnet::SidecarProgramRow& row);
// Whether its run has a bar and a plan to open (T26); else its words stand in the line.
bool ShowsWork(const urnet::SidecarWorkStatus& status);

// "Waited 4 min for an approval".
std::string WaitedWords(const urnet::SidecarWorkWait& wait);
// Whom an agent launches and sends messages, a fact for each.
std::string EdgeWords(const std::vector<urnet::SidecarProgramEdge>& edges, const std::string& from);
// An agent's role, its model and where it runs.
std::string NodeWords(const urnet::SidecarProgramNode& node);

// Who reviews what the program delivers: off, automatic, or the model; and what two
// checks reserve.
std::string ReviewerWords(const urnet::SidecarProgramReviewAgent& reviewer);
std::string ReviewerPriceWords(const urnet::SidecarProgramReviewAgent& reviewer);

// "1.8 s": a measured time, no finer than a tenth of a second; a minute and more as
// WaitText says it.
std::string MeasuredText(int64_t millis);

// Whom a program's link is for. "" while nothing says it that this version knows.
std::string LinkForWords(LinkFor audience);
// Why a share's link may not answer (SidecarShareNone and those beside it); "" for nothing.
std::string ShareWarningWords(const std::string& warning);

// A template check's state (SidecarTemplateCheck*), and a pull request's.
std::string TemplateCheckWords(const std::string& state);
std::string PullWords(const std::string& ci);

// A step's or an item's state at the end of its row.
void ShowStepState(Row& row, const std::string& state);

// Why a run didn't start, and what its button does about it: "" where the form itself has it.
std::string RunRefusedWords(const urnet::SidecarProgramRunRefusal& refusal);
std::string RunWayWords(const std::string& wayId);
// Why a template gets no plan for its repository, "" for a reason that has no sentence here,
// and what its button does about it, "" for none.
std::string RepositoryProblemWords(const urnet::SidecarTemplateRepositoryProblem& problem);
std::string RepositoryWayWords(const std::string& wayId);

}  // namespace urnw::sidecar::bot
