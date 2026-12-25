// What the Bot's screens say to each other, for one sign-in: the run on T1, which the
// sessions (T9), an agent's card (T8) and the picker (T4) change. T1 takes it as it is
// made and leaves it as it goes; with no T1 there is nobody to tell, and the screen
// that asks opens it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "sidecar/Navigation.hpp"

namespace urnw::sidecar::bot {

class Plans;  // compute/Plans.hpp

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

  // The reviewer (T69), opened for a template that isn't installed: nothing is saved
  // there, and the accepted choice comes back with the quote it was accepted for.
  std::function<void(const std::string& model, const std::string& quote)> takesReviewer;

  // The feed (T5) while it stands beside the run: it writes to one agent there.
  std::function<void(const std::string& agent)> writeTo;

  // What is typed to the agents (T6), which the feed's page and its pane beside the run
  // share.
  std::string feedDraft;

  // The plans and their sheets (T63 to T68), made with the first page that uses them.
  std::shared_ptr<Plans> plans;

  // The machine that a cloud account's setup is making (CL6), for a page that is opened on
  // it again: for the sign-in it was asked in, and for what.
  struct Made {
    std::optional<uint64_t> signIn;
    std::string purpose;
    std::string key;
  };
  Made cloudMade;
  std::string CloudMade(const std::optional<uint64_t>& signIn, const std::string& purpose) const {
    return cloudMade.signIn == signIn && cloudMade.purpose == purpose ? cloudMade.key : "";
  }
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
// The person's draft of a file there (T44).
inline Route FileDraftRoute(const std::string& agent, const std::string& draft,
                            const std::string& path) {
  return {"T44", agent + "/" + draft + "/" + path};
}
// The files that the person's own words may mean (T46).
inline Route FilesRoute(const std::string& agent, const std::string& words) {
  return {"T46", agent + "/" + words};
}
// The plans' own pages (T63 to T66), by the SidecarComputeSheet* that asks for one, and
// the setup of a cloud account of the person's own (CL1).
inline Route PlansRoute(const std::string& sheet) { return {"T63", sheet}; }
inline Route CloudSetupRoute(const std::string& purpose = {}, const std::string& machine = {}) {
  return {"CL1", machine.empty() ? purpose : purpose + "/" + machine};
}
// The machines that were made there (CL10), at one of them.
inline Route CloudMachinesRoute(const std::string& machine = {}) { return {"CL10", machine}; }
// A session that an agent has open on another harness (T2): by the harness's key, "device:"
// and an id or "enclave:" and a name. The two names are what the page says before it was read.
struct RemoteSession {
  std::string harness;
  std::string agent;
  std::string run;
  std::string name;
  std::string label;
};
inline Route RemoteRoute(const RemoteSession& session) {
  std::string argument;
  for (const std::string* part :
       {&session.harness, &session.agent, &session.run, &session.name, &session.label}) {
    if (part != &session.harness) argument += '\n';
    // a name is other people's text, and a line's end parts these
    for (const char letter : *part) argument += letter == '\n' ? ' ' : letter;
  }
  return {"session", argument};
}
inline RemoteSession RemoteSessionOf(const Route& route) {
  RemoteSession session;
  size_t from = 0;
  for (std::string* part :
       {&session.harness, &session.agent, &session.run, &session.name, &session.label}) {
    if (from > route.argument.size()) break;
    const size_t end = std::min(route.argument.find('\n', from), route.argument.size());
    *part = route.argument.substr(from, end - from);
    from = end + 1;
  }
  return session;
}
// An agent's card (T8), its reviewer (T69) and its amplifiers (T31).
inline Route AgentRoute(const std::string& name) { return {"T8", name}; }
inline Route ReviewerRoute(const std::string& agent) { return {"T69", "agent/" + agent}; }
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
// Settings' page of what was kept from checked runs (T30).
inline Route MemoryRoute() { return {"memory"}; }
// The person's own instructions (T34).
inline Route InstructionsRoute() { return {"T34"}; }
// Where calls leave from (T24), for one provider or "" for all; `away` is the way of it
// that a call found away.
inline Route ExitsRoute(const std::string& provider = {}, const std::string& away = {}) {
  return {"T24", away.empty() ? provider : provider + "/" + away};
}
// The runs that were sent to harnesses open elsewhere (T19), at one of them.
inline Route AttachedRunsRoute(const std::string& run = {}) { return {"T19", run}; }
// The picker (T4) on a type of task, the settings of the models (T49), the providers and one
// of them (T60), and the plans of other companies, one of them to connect at once (A6, T61).
inline Route ModelsRoute(const std::string& task = {}) { return {"T4", task}; }
inline Route ModelSettingsRoute() { return {"T49"}; }
inline Route ProvidersRoute(const std::string& provider = {}) { return {"T60", provider}; }
inline Route PersonalPlansRoute(const std::string& plan = {}) { return {"A6", plan}; }
// Which settings of a model solve more for less (B9): every model, or one of them.
inline Route TuningRoute(const std::string& model = {}) { return {"B9", model}; }
// One of the person's own provider keys; without one the list of them, under the plans.
inline Route ProviderKeyRoute(const std::string& key) {
  return key.empty() ? PersonalPlansRoute() : Route{"A8", key};
}
// The keys' section there, where Git and sign-ins leads for them.
constexpr const char* kKeysSection = "keys";
inline Route ProviderKeysRoute() { return PersonalPlansRoute(kKeysSection); }
// Git and the other sign-ins (T78), at the name on the person's commits (T79) where it is
// what is asked for.
constexpr const char* kGitPerson = "person";
inline Route GitRoute(bool person = false) { return {"T78", person ? kGitPerson : ""}; }
// The folders of sessions whose work isn't saved, which this device keeps (T85).
inline Route KeptRoute() { return {"T85"}; }
// The picker for a version of a program: "program/<id>/<version>/<task>/<pick>", where the
// pick is the model it has now, whose name may have a slash.
struct ProgramModel {
  std::string program;  // "" for a route of something else
  std::string version;
  std::string task;
  std::string pick;
};
inline ProgramModel ProgramModelOf(const Route& route) {
  ProgramModel model;
  constexpr const char* kProgram = "program/";
  if (route.argument.rfind(kProgram, 0) != 0) return model;
  std::string rest = route.argument.substr(std::char_traits<char>::length(kProgram));
  for (std::string* part : {&model.program, &model.version, &model.task}) {
    const size_t slash = rest.find('/');
    *part = rest.substr(0, slash);
    rest = slash == std::string::npos ? "" : rest.substr(slash + 1);
  }
  model.pick = rest;
  return model;
}
// Every program, one of them over the list, and what is done with it (T13 to T18, T25).
inline Route ProgramsRoute() { return {"T13"}; }
inline Route ProgramRoute(const std::string& program) { return {"T14", program}; }
inline Route ProgramPlanRoute(const std::string& program, const std::string& run) {
  return {"T25", "program/" + program + "/" + run};
}
inline Route ProgramExportRoute(const std::string& program) { return {"T15", program}; }
inline Route ProgramShareRoute(const std::string& program) { return {"T16", program}; }
inline Route ProgramImportRoute() { return {"T17"}; }
inline Route ProgramScheduleRoute(const std::string& program) { return {"T18", program}; }
// Its model, mentor and fallback, picked together for one version of it (T4), as the
// page's `models` name it. And who reviews what it delivers (T69).
inline Route ProgramModelRoute(const std::string& program, const std::string& version,
                               const std::string& task, const std::string& pick) {
  // last the model it has, whose name may hold a slash
  return {"T4", "program/" + program + "/" + version + "/" + task + "/" + pick};
}
inline Route ProgramReviewerRoute(const std::string& program) { return {"T69", program}; }
// To choose one for a template and hand it to BotLink::takesReviewer. `model` is the one it
// has now, "" for none chosen.
inline Route TemplateReviewerRoute(const std::string& model) {
  return {"T69", "template/" + model};
}
// Templates to start from (T50, T51); the update and the drafts of a program that was
// made from one, its checks (T52) and what the template's evaluation found (T53).
inline Route TemplatesRoute() { return {"T50"}; }
inline Route TemplateUpdateRoute(const std::string& program) { return {"T51", "update/" + program}; }
inline Route TemplateDraftsRoute(const std::string& program) { return {"T51", "drafts/" + program}; }
inline Route TemplateChecksRoute(const std::string& program) { return {"T52", program}; }
inline Route TemplateReportRoute(const std::string& program) { return {"T53", program}; }
// Skills to add (T54); one of the release's, one from a link, or a copy of either whose
// values can be changed (T55, T56); and one that was imported (T57, T58).
inline Route SkillsRoute() { return {"T54"}; }
inline Route SkillRoute(const std::string& skill) { return {"T55", "skill/" + skill}; }
inline Route SkillLinkRoute(const std::string& link = {}) { return {"T56", "link/" + link}; }
inline Route SkillCopyRoute(const std::string& name, bool featured) {
  return {"T56", (featured ? "copy-featured/" : "copy/") + name};
}
inline Route SkillImportRoute(const std::string& name) { return {"T57", name}; }
// Go apps (T13's second group, T73 to T77): one of them over the list by its key, and the
// list alone, where a hundred programs stand over it. Its source and build, by its key, its
// folder or a file in that. And the log of one device it runs on, "" for this one.
inline Route GoAppRoute(const std::string& key) { return {"T76", key}; }
inline Route GoAppsRoute() { return {"go_apps"}; }
inline Route GoAppBuildRoute(const std::string& key) { return {"T73", key}; }
struct GoAppLogOf {
  std::string key;
  std::string device;
  std::string device_name;  // from outside
};
inline Route GoAppLogRoute(const GoAppLogOf& log) {
  // a name is other people's text, and the last of the three
  return {"go_app_log", log.key + "\n" + log.device + "\n" + log.device_name};
}
inline GoAppLogOf GoAppLogOfRoute(const Route& route) {
  GoAppLogOf log;
  const size_t device = route.argument.find('\n');
  log.key = route.argument.substr(0, device);
  if (device == std::string::npos) return log;
  const size_t name = route.argument.find('\n', device + 1);
  const size_t length = name == std::string::npos ? name : name - device - 1;
  log.device = route.argument.substr(device + 1, length);
  if (name != std::string::npos) log.device_name = route.argument.substr(name + 1);
  return log;
}
// A file of a Go app's source in the editor (T44), at one of its lines from 1, or 0 for none.
inline Route FileLineRoute(const std::string& path, int64_t line) {
  return {"file_line", std::to_string(line) + "/" + path};
}

}  // namespace urnw::sidecar::bot
