// What the Bot's screens say to each other, for one sign-in: the run on T1, which the
// sessions (T9), an agent's card (T8) and the picker (T4) change. T1 takes it as it is
// made and leaves it as it goes; with no T1 there is nobody to tell, and the screen
// that asks opens it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "sidecar/Navigation.hpp"

namespace urnw::sidecar::bot {

struct BotLink {
  // T1, while it is there.
  class Run {
   public:
    // The session of `agent` shows; "" for none.
    virtual void ShowAgent(const std::string& agent) = 0;
    virtual void NewSession() = 0;
    virtual void OpenCompact() = 0;
    // The model that is tried where the next session's own fails.
    virtual void SetFallback(const std::string& model) = 0;
    // What the next session is for, by the picker's task.
    virtual void SetTask(const std::string& task) = 0;
    virtual std::string agentId() const = 0;

   protected:
    ~Run() = default;
  };

  Run* run = nullptr;
  // For a T1 that isn't made yet, which is told as it is: the caller goes there next.
  std::function<void(Run&)> ask;

  void Ask(std::function<void(Run&)> act) {
    if (run) {
      act(*run);
    } else {
      ask = std::move(act);
    }
  }
  std::string agentId() const { return run ? run->agentId() : std::string(); }

  // The picker (T4), opened to choose one model for something else than the session on
  // T1: it hands the choice over and goes back. Who opens it says what for.
  std::function<void(const std::string& model)> takesModel;

  // The feed (T5) while it stands beside the run: it writes to one agent there.
  std::function<void(const std::string& agent)> writeTo;

  // What is typed to the agents (T6), which the feed's page and its pane beside the run
  // share.
  std::string feedDraft;
};

using BotLinkPtr = std::shared_ptr<BotLink>;

// ---- routes with more than one part ----------------------------------------------

// The plan of a run that this device's harness holds (T25).
inline Route PlanRoute(const std::string& agent, const std::string& run) {
  return {"T25", agent + "/" + run};
}
// The picker, to choose one model and hand it to BotLink::takesModel.
inline Route ModelChoiceRoute() { return {"T4", "choice"}; }
// A file of a run's agent, in the editor (T43).
inline Route FileRoute(const std::string& agent, const std::string& path) {
  return {"T43", agent + "/" + path};
}
// The plans' own pages (T63 to T66), by the SidecarComputeSheet* that asks for one, and
// the setup of a cloud account of the person's own (CL1).
inline Route PlansRoute(const std::string& sheet) { return {"T63", sheet}; }
inline Route CloudRoute() { return {"CL1"}; }
// An agent's card (T8), its reviewer (T72) and its amplifiers (T31).
inline Route AgentRoute(const std::string& name) { return {"T8", name}; }
inline Route ReviewerRoute(const std::string& agent) { return {"T72", agent}; }
inline Route AmplifiersRoute(const std::string& agentId) { return {"T31", agentId}; }
// The feed (T5), and to write to one agent there.
inline Route FeedRoute(const std::string& to = {}) { return {"T5", to}; }
// One thing that is left open, over the list of all (T35, T36): work that a run left, by
// the run and its agent, or a problem that a program's runs reported.
struct LeftOpenItem {
  std::string run;
  std::string agent;
  std::string program;
  std::string item;
};
inline Route LeftOpenWorkRoute(const std::string& run, const std::string& agent,
                               const std::string& item) {
  return {"T36", "work/" + run + "/" + agent + "/" + item};
}
inline Route LeftOpenProblemRoute(const std::string& program, const std::string& item) {
  return {"T36", "problem/" + program + "/" + item};
}
inline LeftOpenItem LeftOpenItemOf(const Route& route) {
  std::string rest = route.argument;
  // an id has no slash; what is after the last one that is looked for is the item, whole
  const auto next = [&rest] {
    const size_t slash = rest.find('/');
    const std::string part = rest.substr(0, slash);
    rest = slash == std::string::npos ? "" : rest.substr(slash + 1);
    return part;
  };
  LeftOpenItem item;
  const std::string kind = next();
  if (kind == "work") {
    item.run = next();
    item.agent = next();
  } else if (kind == "problem") {
    item.program = next();
  }
  item.item = rest;
  return item;
}
// Settings' page of the secrets that were found and saved (T40, T41).
inline Route PrivacyRoute() { return {"privacy"}; }
// The person's own instructions (T34).
inline Route InstructionsRoute() { return {"T34"}; }
// Where calls leave from (T24), for one provider or "" for all; `away` is the way of it
// that a call found away.
inline Route ExitsRoute(const std::string& provider = {}, const std::string& away = {}) {
  return {"T24", away.empty() ? provider : provider + "/" + away};
}
// The runs that were sent to harnesses open elsewhere (T19), at one of them.
inline Route AttachedRunsRoute(const std::string& run = {}) { return {"T19", run}; }

}  // namespace urnw::sidecar::bot
