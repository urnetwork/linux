// The sessions that the Team shares, by the harness and the device they are on: what this
// person may do with each, the sheet that asks for one, and a teammate's session while it is
// used. Whoever a session belongs to answers, and reads its answer before it goes out. Names,
// reasons and answers come from others: text alone. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/AgentAccessWords.hpp"
#include "sidecar/account/RepoAccessWords.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamAgentsViewController;
using Snapshot = urnet::SidecarTeamAgentsSnapshot;
using Agent = urnet::SidecarTeamAgent;
using Asking = urnet::SidecarTeamAgentAsk;
using Use = urnet::SidecarTeamAgentUse;

constexpr int64_t kNanoUsd = 1'000'000'000;

std::string WorkText(const std::string& id) {
  if (id == urnet::SidecarAgentWorkWorks) return T_("agent_access_works", "Working");
  if (id == urnet::SidecarAgentWorkWaits) return T_("agent_access_waits", "Waiting for a task");
  if (id == urnet::SidecarAgentWorkAway) return T_("agent_access_away", "Can't be reached");
  return {};
}

// What the person has there: how much, until when and, for tasks, up to which cost.
std::string GivenText(const Agent& agent) {
  return JoinFacts({AgentLevelText(agent.level_id), AgentUntil(agent.until_millis),
                    agent.level_id == urnet::SidecarAgentLevelPrompt ? AgentUpTo(agent.limit_text)
                                                                     : std::string()});
}

std::string StateText(const Agent& agent) {
  const std::string& id = agent.state_id;
  if (id == urnet::SidecarTeamAgentOwn) return T_("bot_file_yours", "Yours");
  if (id == urnet::SidecarTeamAgentWaiting) {
    const std::string asked = Format(
        T_("repo_access_waiting", "You asked. It can be answered until {}."),
        InSentence(DayAndTime(agent.answer_until_millis)));
    // who asks for more keeps what they have until the answer
    const std::string given = agent.can_open ? GivenText(agent) : std::string();
    return given.empty() ? asked : given + "\n" + asked;
  }
  if (id == urnet::SidecarTeamAgentApproved)
    return T_("repo_access_approved", "Approved. It opens here in a moment.");
  if (id == urnet::SidecarTeamAgentAllowed) return GivenText(agent);
  if (id == urnet::SidecarTeamAgentDenied)
    return T_("repo_access_denied", "Your request was denied.");
  if (id == urnet::SidecarTeamAgentExpired)
    return T_("repo_access_expired", "Nobody answered your request in time.");
  if (id == urnet::SidecarTeamAgentEnded) return T_("repo_access_ended", "Your access ended.");
  return agent.closed ? std::string(T_("repo_access_closed", "Takes no requests")) : "";
}

// Why the session did nothing more for this person. One that this version doesn't know is
// said too: it stopped.
std::string HeldText(const std::string& id, const std::string& harness) {
  if (id.empty()) return {};
  if (id == urnet::SidecarAgentHeldLimit)
    return T_("agent_access_held_limit",
              "The spending limit for your tasks is reached, so it does no more for you.");
  if (id == urnet::SidecarAgentHeldEnded)
    return T_("agent_access_held_ended",
              "Your access ended while it was working, so it stopped.");
  if (id == urnet::SidecarAgentHeldModel)
    return T_("agent_access_held_model",
              "It uses an AI model on a plan that may serve only the person it belongs to. Ask "
              "them to choose another model.");
  if (id == urnet::SidecarAgentHeldTool)
    return T_("agent_access_held_tool",
              "It needed something that it can't do for you, for example a shell command.");
  if (id == urnet::SidecarAgentHeldTasks)
    return T_("agent_access_held_tasks",
              "All tasks of your access are used. Ask again if you need more.");
  if (id == urnet::SidecarAgentHeldTime)
    return T_("agent_access_held_time", "The task took longer than it may, so it was ended.");
  if (id == urnet::SidecarAgentHeldProgram && !harness.empty())
    return Format(T_("agent_access_held_program",
                     "{} couldn't be started there in a way that keeps the limits, so nothing "
                     "was done."),
                  InSentence(OneLineOf(harness)));
  if (id == urnet::SidecarAgentHeldTerms)
    return T_("agent_access_held_terms",
              "The person it belongs to has to look at how this session is shared first.");
  return T_("agent_access_held", "It stopped and does no more for you now.");
}

// The sessions of one harness on one device under its heading, group after group.
class AgentGroups : public Gtk::Box {
 public:
  AgentGroups() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {}

  void Show(const std::vector<Agent>& agents, std::function<void(Row&, const Agent&)> draw) {
    struct Run {
      std::string key;
      size_t from = 0;
      size_t to = 0;
    };
    std::vector<Run> runs;
    std::map<std::string, int> seen;
    for (size_t at = 0; at < agents.size(); ++at) {
      if (at > 0 && agents[at].group_key == agents[at - 1].group_key) {
        runs.back().to = at + 1;
        continue;
      }
      const std::string& key = agents[at].group_key;
      runs.push_back({key + "#" + std::to_string(seen[key]++), at, at + 1});
    }
    std::map<std::string, Part> parts = std::exchange(parts_, {});
    Gtk::Widget* before = nullptr;
    for (const Run& run : runs) {
      auto held = parts.extract(run.key);
      Part part = held ? held.mapped() : MakePart();
      const Agent& first = agents[run.from];
      const std::string where = AgentWhere(first.harness_name, first.device_name);
      const std::string whose = OneLineOf(first.person_name);
      part.where->set_text(where);
      part.where->set_visible(!where.empty());
      part.whose->set_text(whose);
      part.whose->set_visible(!whose.empty());
      std::vector<std::string> keys;
      for (size_t at = run.from; at < run.to; ++at) keys.push_back(agents[at].key);
      part.rows->Show(keys, [&](Row& row, size_t at) { draw(row, agents[run.from + at]); });
      if (before) {
        reorder_child_after(*part.box, *before);
      } else {
        reorder_child_at_start(*part.box);
      }
      before = part.box;
      parts_.emplace(run.key, part);
    }
    for (auto& [key, part] : parts) remove(*part.box);
  }

 private:
  struct Part {
    Gtk::Box* box = nullptr;
    Gtk::Label* where = nullptr;
    Gtk::Label* whose = nullptr;
    KeyedGroup* rows = nullptr;
  };
  Part MakePart() {
    Part part;
    part.box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    part.where = MakeSectionTitle({});
    part.whose = MakeNote({});
    part.rows = Gtk::make_managed<KeyedGroup>();
    part.box->append(*part.where);
    part.box->append(*part.whose);
    part.box->append(*part.rows);
    append(*part.box);
    return part;
  }

  std::map<std::string, Part> parts_;
};

class TeamAgentsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamAgentsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("agent_access_title", "Shared sessions")),
        ask_(*this),
        giveUp_(*this) {
    column().AddCard(notice_);
    column().AddNote(T_("agent_access_line",
                        "AI sessions that your teammates share. You can ask to use one, and the "
                        "person it belongs to decides."));
    rules_ = column().AddNote({});
    search_ = MakeSearch(T_("bot_harnesses_search", "Search harnesses and sessions"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setQuery(query); });
                         });
    column().AddBlock(*search_);
    column().AddBlock(read_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    noMatch_ = column().AddNote({});
    column().AddBlock(agents_);
    column().AddCard(more_);
    MakeUse();
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamAgentsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    // not for this person, or not on this network any more
    if (now.read && (now.read->state == urnet::SidecarReadUnavailable ||
                     now.read->state == urnet::SidecarReadNotAllowed) &&
        !std::exchange(leaves_, true))
      Glib::signal_idle().connect_once(sigc::track_object([this] { context().back(); }, *this));
    const std::string told = now.notice ? AgentAccessNotice(*now.notice) : std::string();
    const Action gotIt{T_("got_it", "Got it"),
                       [this] { Act([](const Controller& c) { c.dismissNotice(); }); }};
    notice_.Show(told, gotIt);
    useNotice_.Show(told, gotIt);
    const std::string rules =
        now.rules_id != urnet::SidecarTeamAgentRulesClosed ? std::string()
        : now.can_change_rules
            ? std::string(T_("agent_access_rules_closed_admin",
                             "Your team's rules don't allow asking for sessions yet. You can "
                             "allow it in the team's access rules."))
            : AgentAccessError(urnet::SidecarTeamAgentErrorRules, {});
    rules_->set_text(rules);
    rules_->set_visible(!rules.empty());
    const std::string empty =
        std::string(T_("agent_access_empty", "Nobody shares a session yet")) + "\n" +
        T_("agent_access_empty_line",
           "To share one of yours, open it and turn on “Show this session to the team”.");
    read_.Show(ReadViewFor(
        snapshot, ReadWords{empty, T_("something_went_wrong", "Something went wrong.")}));
    search_->set_visible(!now.query.empty() ||
                         (now.agent_count > 0 && now.size_id != urnet::SidecarSizeSmall));
    noMatch_->set_text(Format(T_("search_none_found", "Nothing matches “{}”."),
                              InSentence(OneLineOf(now.query))));
    noMatch_->set_visible(!now.query.empty() && now.match_count == 0 && now.agent_count > 0);
    agents_.Show(ValuesOf(now.agents), [this](Row& row, const Agent& agent) {
      DrawAgent(row, agent);
    });
    more_.Show(now.more_agents ? std::vector<std::string>{"more"} : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("bot_run_show_more", "Show more"));
                 row.OnPress([this] { Act([](const Controller& c) { c.loadMore(); }); });
               });
    ShowUse(now.use && now.use->agent ? &*now.use : nullptr);
    ShowAsk(now.ask ? &*now.ask : nullptr);
    ShowGiveUp(now.end && now.end->is_own_access ? &*now.end : nullptr);
  }
  void OnInner() override {
    if (const Snapshot* now = lastSnapshot())
      agents_.Show(ValuesOf(now->agents), [this](Row& row, const Agent& agent) {
        DrawAgent(row, agent);
      });
  }

 private:
  void DrawAgent(Row& row, const Agent& agent) {
    const std::string& id = agent.state_id;
    row.ShowWhole();
    row.SetTitle(OneLineOf(agent.name));
    row.SetNoteLines(-1);
    row.SetNote(JoinFacts({WorkText(agent.work_id), StateText(agent)}));
    row.SetSelected(!openKey().empty() && agent.key == useKey_);
    // only the session's own page and a teammate's open, and only by the person's press
    std::function<void()> opens;
    if (id == urnet::SidecarTeamAgentOwn) {
      if (!agent.name.empty())
        opens = [this, name = agent.name] { context().open(bot::AgentRoute(name)); };
    } else if (agent.can_open) {
      opens = [this, key = agent.key] { Act([key](const Controller& c) { c.openUse(key); }); };
    }
    if (agent.can_take_back || agent.is_taking_back) {
      row.SetAction({T_("approvals_lasting_take_back", "Take back"),
                     [this, key = agent.key] {
                       Act([key](const Controller& c) { c.takeBack(key); });
                     },
                     false, !agent.is_taking_back});
    } else if (opens) {
      row.SetGo();
    } else if (agent.can_ask) {
      row.SetAction({T_("agent_access_ask", "Ask to use it"),
                     [this, key = agent.key] { StartAsk(key); }});
    } else {
      row.SetValue({});
    }
    row.OnPress(std::move(opens));
    row.SetBusy(agent.is_taking_back);
  }

  void StartAsk(const std::string& key) {
    ask_.Close();
    Act([key](const Controller& c) { c.startAsk(key); });
  }

  // ---- asking for one ----

  void ShowAsk(const Asking* ask) {
    if (!ask || !ask->agent) {
      ask_.Close();
      askId_ = 0;
      return;
    }
    if (ask->id != askId_) ask_.Close();
    askId_ = ask->id;
    const int64_t id = ask->id;
    const Agent& agent = *ask->agent;
    const std::string title =
        agent.person_name.empty()
            ? std::string(T_("agent_access_ask_title_unnamed", "Ask to use this session"))
            : Format(T_("agent_access_ask_title", "Ask to use {}'s session"),
                     AgentPerson(agent.person_name, {}));
    if (ask_.Open(title, [this] { Act([](const Controller& c) { c.closeAsk(); }); }))
      MakeAsk(*ask);
    const bool sends = ask->state_id == urnet::SidecarTeamStepSending;
    form_->set_sensitive(!sends);
    const auto& levels = ValuesOf(ask->level_ids);
    levels_->Show(levels, [&](Row& row, size_t at) {
      const std::string words = AgentLevelText(levels[at]);
      row.ShowWhole();
      row.SetTitle(words.empty() ? OneLineOf(levels[at]) : words);
      // one that stands alone is no choice
      if (levels.size() < 2) {
        row.SetValue({});
        return;
      }
      row.SetChoice(levels[at] == ask->level_id);
      row.OnPress([this, id, level = levels[at]] {
        Act([id, level](const Controller& c) { c.setAskLevel(id, level); });
      });
    });
    ShowNumbers(*hours_, ValuesOf(ask->hour_choices), ask->hours, RepoAccessHours,
                [this, id](int64_t hours) {
                  Act([id, hours](const Controller& c) { c.setAskHours(id, hours); });
                });
    const auto& limits = ValuesOf(ask->limit_choices);
    limit_->set_visible(!limits.empty());
    asked_->set_visible(agent.other_harness);
    ShowNumbers(*limits_, limits, ask->limit_usd,
                [](int64_t usd) { return MoneyText(usd * kNanoUsd, Money::Exact); },
                [this, id](int64_t usd) {
                  Act([id, usd](const Controller& c) { c.setAskLimit(id, usd); });
                });
    reason_->Set(ask->reason);
    tooLong_->Show(ask->reason_too_long ? T_("repo_access_reason_long", "This is too long.") : "");
    const std::string replaces =
        ask->replaces ? Format(T_("agent_access_replaces_yours",
                                  "You have access until {}. If they approve, the new access "
                                  "replaces it."),
                               InSentence(DayAndTime(ask->replaces_until_millis)))
                      : std::string();
    replaces_->set_text(replaces);
    replaces_->set_visible(!replaces.empty());
    // of every level but the one that gives nothing to do
    const std::string cant = ask->level_id == urnet::SidecarAgentLevelLook
                                 ? std::string()
                                 : AgentCant(agent.person_name, agent.device_name);
    cant_->set_text(cant);
    cant_->set_visible(!cant.empty());
    const std::string why = ask->state_id == urnet::SidecarTeamStepFailed
                                ? AgentAccessError(ask->error_id, agent.device_name)
                                : std::string();
    if (!why.empty() && why != why_->get_text().raw()) Announce(ask_.sheet(), why);
    why_->Show(why);
    ask_.ShowAct(ask->can_send, sends,
                 [this, id] { Act([id](const Controller& c) { c.sendAsk(id); }); },
                 // what they lose, and what they won't get, is seen before it is asked for
                 replaces + (replaces.empty() || cant.empty() ? "" : "\n") + cant);
  }

  // Numbers to choose one of, each in its words.
  static void ShowNumbers(KeyedGroup& rows, const std::vector<int64_t>& numbers, int64_t chosen,
                          const std::function<std::string(int64_t)>& words,
                          const std::function<void(int64_t)>& choose) {
    std::vector<std::string> keys;
    for (const int64_t number : numbers) keys.push_back(std::to_string(number));
    rows.Show(keys, [&](Row& row, size_t at) {
      row.SetTitle(words(numbers[at]));
      row.SetChoice(numbers[at] == chosen);
      row.OnPress([choose, number = numbers[at]] { choose(number); });
    });
  }

  void MakeAsk(const Asking& ask) {
    const int64_t id = ask.id;
    const Agent& agent = *ask.agent;
    const auto addTo = [](Gtk::Box& box, const Glib::ustring& title) {
      box.append(*MakeSectionTitle(title));
      auto* rows = Gtk::make_managed<KeyedGroup>();
      box.append(*rows);
      return rows;
    };
    ask_.column().append(*MakeParagraph(OneLineOf(agent.name)));
    if (const std::string where = AgentWhere(agent.harness_name, agent.device_name);
        !where.empty())
      ask_.column().append(*MakeNote(where));
    if (!agent.person_name.empty())
      ask_.column().append(
          *MakeNote(Format(T_("agent_access_answered_by", "{} decides on your request."),
                           AgentPerson(agent.person_name, {}))));
    form_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    levels_ = addTo(*form_, T_("approval_field_access", "Access"));
    hours_ = addTo(*form_, T_("repo_access_how_long", "For how long"));
    limit_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    limits_ = addTo(*limit_, T_("agent_access_limit", "Spending limit"));
    limit_->append(*MakeNote(T_("agent_access_limit_note",
                                "The most that your tasks may cost the person it belongs to, "
                                "until your access ends.")));
    // with another maker's harness, who answers sees what limits the tasks
    asked_ = MakeNote(Format(T_("agent_access_way_asked",
                                "{} chose how tasks are worked on in this session, and sees "
                                "what limits yours before approving."),
                             AgentPerson(agent.person_name, agent.device_name)));
    limit_->append(*asked_);
    form_->append(*limit_);
    const Glib::ustring reason = T_("repo_access_reason", "Why you need it (they read this)");
    form_->append(*MakeSectionTitle(reason));
    reason_ = Gtk::make_managed<bot::AnswerField>(reason, [this, id](const std::string& text) {
      Act([id, text](const Controller& c) { c.setAskReason(id, text); });
    });
    form_->append(*reason_);
    tooLong_ = Gtk::make_managed<Why>();
    form_->append(*tooLong_);
    ask_.column().append(*form_);
    replaces_ = bot::MakeWords({}, "ur-sc-warned");
    ask_.column().append(*replaces_);
    cant_ = bot::MakeWords({});
    ask_.column().append(*cant_);
    why_ = Gtk::make_managed<Why>();
    ask_.column().append(*why_);
    ask_.SetAct(T_("send", "Send"), false);
  }

  // ---- a teammate's session ----

  void MakeUse() {
    inner().AddCard(useNotice_);
    where_ = inner().AddNote({});
    inner().AddCard(given_);
    inner().AddBlock(useRead_);
    inner().AddCard(state_);
    answerTitle_ = inner().AddTitle(T_("agent_access_answer", "Answer"));
    inner().AddCard(answer_);
    inner().AddCard(copy_);
    answerSaid_ = inner().AddNote({});
    held_ = bot::MakeWords({}, "ur-sc-warned");
    inner().AddBlock(*held_);
    const Glib::ustring task = T_("bot_agent_task", "Task");
    taskTitle_ = inner().AddTitle(task);
    task_ = Gtk::make_managed<bot::AnswerField>(task, [this](const std::string&) {
      ShowSend();
    });
    inner().AddBlock(*task_);
    useCant_ = inner().AddNote({});
    inner().AddCard(askMore_);
    inner().AddCard(leave_);
  }

  void ShowUse(const Use* use) {
    use_ = use ? std::optional<Use>(*use) : std::nullopt;
    useKey_ = use ? use->agent->key : std::string();
    if (!use) {
      useId_ = 0;
      ShowFoot({});
      CloseInner();
      return;
    }
    const Agent& agent = *use->agent;
    const int64_t id = use->id;
    const std::string& now = use->state_id;
    // emptied once the task was taken, and never at the press: one that nobody answered for
    // may have arrived, and only the person sends it again
    if (id != useId_) {
      task_->Replace("");
    } else if (use->sent_count > sentCount_) {
      task_->Replace("");
    }
    useId_ = id;
    sentCount_ = use->sent_count;
    const std::string where = AgentWhere(agent.harness_name, agent.device_name);
    const std::string whose = OneLineOf(agent.person_name);
    where_->set_text(where + (where.empty() || whose.empty() ? "" : "\n") + whose);
    where_->set_visible(!where_->get_text().empty());
    const bool prompts = agent.level_id == urnet::SidecarAgentLevelPrompt;
    FactsCard::Facts facts;
    const auto add = [&facts](const char* name, const std::string& value) {
      if (!value.empty()) facts.emplace_back(name, value);
    };
    add(T_("approval_field_access", "Access"), AgentLevelText(agent.level_id));
    add(T_("approval_field_until", "Until"),
        agent.until_millis > 0 ? InSentence(DayAndTime(agent.until_millis)) : std::string());
    if (prompts) {
      const std::string tasks = use->way ? AgentTasksYours(*use->way) : std::string();
      const std::string limit =
          use->way && use->way->bound_id == urnet::SidecarAgentBoundTime
              ? std::string()
              : Outside(agent.limit_text);
      if (limit.empty()) {
        add(T_("bot_agent_task", "Task"), tasks);
      } else {
        add(T_("agent_access_limit", "Spending limit"),
            limit + (tasks.empty() ? "" : "\n") + tasks);
      }
    }
    given_.Show(facts);
    ReadView view;
    view.body = now == urnet::SidecarAgentUseLoading ? ReadBody::Loading : ReadBody::Content;
    useRead_.Show(view);
    ShowState(*use, prompts);
    ShowAnswer(use->answer ? &*use->answer : nullptr, agent);
    const std::string held =
        HeldText(use->held_id, use->way ? use->way->harness_name : agent.harness_name);
    if (!held.empty() && held != held_->get_text().raw()) Announce(*this, held);
    held_->set_text(held);
    held_->set_visible(!held.empty());
    const bool tasks = prompts && (now == urnet::SidecarAgentUseWorks ||
                                   now == urnet::SidecarAgentUseWaits);
    taskTitle_->set_visible(tasks);
    task_->set_visible(tasks);
    useCant_->set_text(tasks ? AgentCant(agent.person_name, agent.device_name) : std::string());
    useCant_->set_visible(tasks);
    askMore_.Show(agent.can_ask ? std::vector<std::string>{"ask"} : std::vector<std::string>{},
                  [&](Row& row, size_t) {
                    row.SetTitle(T_("agent_access_ask", "Ask to use it"));
                    row.SetGo();
                    row.OnPress([this, key = agent.key] { StartAsk(key); });
                  });
    leave_.Show(now == urnet::SidecarAgentUseEnded ? std::vector<std::string>{}
                                                   : std::vector<std::string>{"leave"},
                [&](Row& row, size_t) {
                  row.SetTitle(T_("agent_access_give_up", "Give up access"));
                  row.SetDanger(true);
                  row.OnPress([this, key = agent.key] {
                    giveUp_.Close();
                    Act([key](const Controller& c) { c.askGiveUp(key); });
                  });
                });
    ShowSend();
    OpenInner("use/" + std::to_string(id), OneLineOf(agent.name),
              [this] { Act([](const Controller& c) { c.closeUse(); }); });
  }

  // What it does, with Stop beside it while the core offers that.
  void ShowState(const Use& use, bool prompts) {
    const std::string words =
        use.state_id == urnet::SidecarAgentUseWorks ? WorkText(urnet::SidecarAgentWorkWorks)
        : use.state_id == urnet::SidecarAgentUseWaits
            ? WorkText(urnet::SidecarAgentWorkWaits)
        : use.state_id == urnet::SidecarAgentUseAway
            ? std::string(T_("agent_access_away_line",
                             "The device it runs on can't be reached now. Try again when "
                             "that device is on."))
        : use.state_id == urnet::SidecarAgentUseEnded
            ? std::string(T_("agent_access_ended_line", "Your access to this session has ended."))
            : std::string();
    state_.Show(words.empty() ? std::vector<std::string>{} : std::vector<std::string>{"state"},
                [&](Row& row, size_t) {
                  row.ShowWhole();
                  row.SetTitle(words);
                  if (prompts && (use.can_stop || use.is_stopping)) {
                    row.SetAction({T_("bot_run_stop", "Stop"),
                                   [this, id = use.id] {
                                     Act([id](const Controller& c) { c.stopTask(id); });
                                   },
                                   false, !use.is_stopping});
                  } else {
                    row.SetValue({});
                  }
                  row.SetBusy(use.is_stopping);
                });
  }

  // Of the newest task alone. Another person's session wrote it: whole, and only text.
  void ShowAnswer(const urnet::SidecarTeamAgentAnswer* answer, const Agent& agent) {
    const std::string state = answer ? answer->state_id : std::string();
    const bool sent = state == urnet::SidecarAgentAnswerSent;
    const std::string text = sent ? Outside(answer->text) : std::string();
    const std::string person = AgentPerson(agent.person_name, agent.device_name);
    answerTitle_->set_visible(sent);
    answer_.Show(text);
    copy_.Show(text.empty() ? std::vector<std::string>{} : std::vector<std::string>{"copy"},
               [&](Row& row, size_t) {
                 row.SetTitle(T_("copy", "Copy"));
                 row.OnPress([this, text] { CopyText(*this, text); });
               });
    const std::string said =
        state == urnet::SidecarAgentAnswerWaiting
            ? Format(T_("agent_access_answer_waiting", "Waiting for {} to send the answer"), person)
        : state == urnet::SidecarAgentAnswerNotSent
            ? Format(T_("agent_access_answer_not_sent", "{} didn't send the answer"), person)
        : state == urnet::SidecarAgentAnswerNone
            ? std::string(T_("agent_access_answer_none", "It ended without an answer"))
            : std::string();
    answerSaid_->set_text(said);
    answerSaid_->set_visible(!said.empty());
  }

  // One press sends one task. Nothing here sends it again.
  void ShowSend() {
    if (!use_ || !use_->agent || !task_->get_visible()) {
      ShowFoot({});
      return;
    }
    const bool written = task_->text().find_first_not_of(" \t\r\n") != std::string::npos;
    ShowFoot({{ButtonKind::Primary,
               {T_("send", "Send"),
                [this, id = use_->id] {
                  const std::string text = task_->text();
                  Act([id, text](const Controller& c) { c.sendTask(id, text); });
                },
                false, use_->can_send && written},
               use_->is_sending}});
  }

  void ShowGiveUp(const urnet::SidecarTeamAgentEnd* end) {
    if (!end) {
      giveUp_.Close();
      giveUpId_ = 0;
      return;
    }
    const int64_t id = end->id;
    if (id != giveUpId_) giveUp_.Close();
    giveUpId_ = id;
    if (!giveUp_.Open(T_("agent_access_give_up_title", "Give up your access to this session?"),
                      [this] { Act([](const Controller& c) { c.cancelEnd(); }); }))
      return;
    giveUp_.column().append(*MakeParagraph(
        T_("agent_access_give_up_line",
           "You can't give it tasks any more. To use it again, you have to ask again.")));
    giveUp_.SetAct(T_("agent_access_give_up", "Give up access"), true);
    giveUp_.ShowAct(true, false,
                    [this, id] { Act([id](const Controller& c) { c.confirmEnd(id); }); });
  }

  bool leaves_ = false;
  MessageCard notice_;
  Gtk::Label* rules_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead read_;
  Gtk::Label* noMatch_ = nullptr;
  AgentGroups agents_;
  KeyedGroup more_;
  // the sheet that asks
  StepSheet ask_;
  int64_t askId_ = 0;
  Gtk::Box* form_ = nullptr;
  KeyedGroup* levels_ = nullptr;
  KeyedGroup* hours_ = nullptr;
  Gtk::Box* limit_ = nullptr;
  Gtk::Label* asked_ = nullptr;
  KeyedGroup* limits_ = nullptr;
  bot::AnswerField* reason_ = nullptr;
  Why* tooLong_ = nullptr;
  Gtk::Label* replaces_ = nullptr;
  Gtk::Label* cant_ = nullptr;
  Why* why_ = nullptr;
  // a teammate's session
  std::optional<Use> use_;
  std::string useKey_;
  int64_t useId_ = 0;
  int64_t sentCount_ = 0;
  MessageCard useNotice_;
  Gtk::Label* where_ = nullptr;
  FactsCard given_;
  HeadRead useRead_;
  KeyedGroup state_;
  Gtk::Label* answerTitle_ = nullptr;
  TextCard answer_;
  KeyedGroup copy_;
  Gtk::Label* answerSaid_ = nullptr;
  Gtk::Label* held_ = nullptr;
  Gtk::Label* taskTitle_ = nullptr;
  bot::AnswerField* task_ = nullptr;
  Gtk::Label* useCant_ = nullptr;
  KeyedGroup askMore_;
  KeyedGroup leave_;
  StepSheet giveUp_;
  int64_t giveUpId_ = 0;
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kSampleUntil = 1'798'300'000'000;

Agent SampleAgent(const std::string& name, const char* state, const std::string& device) {
  Agent agent;
  agent.key = "019b5a10-0000-0000-0000-" + name;
  agent.name = name;
  agent.group_key = device;
  agent.harness_name = "ur";
  agent.device_name = device;
  agent.member_id = "ben";
  agent.person_name = "ben@example.com";
  agent.state_id = state;
  return agent;
}

// One of each state on two devices, and then as many as asked for.
Snapshot SampleAgents(size_t count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>(count == 0 ? "empty" : "content");
  std::vector<Agent> all;
  for (const char* state :
       {urnet::SidecarTeamAgentNone, urnet::SidecarTeamAgentWaiting,
        urnet::SidecarTeamAgentApproved, urnet::SidecarTeamAgentAllowed,
        urnet::SidecarTeamAgentAllowed, urnet::SidecarTeamAgentDenied,
        urnet::SidecarTeamAgentExpired, urnet::SidecarTeamAgentEnded,
        urnet::SidecarTeamAgentOwn}) {
    all.push_back(SampleAgent(std::string("site-") + std::to_string(all.size()), state,
                              all.size() < 5 ? "Ben’s laptop" : "office-desktop"));
  }
  for (const size_t at : {0, 5, 6, 7}) all[at].can_ask = true;
  all[1].answer_until_millis = kSampleUntil;
  all[1].can_take_back = true;
  for (const size_t at : {3, 4}) {
    all[at].until_millis = kSampleUntil;
    all[at].can_open = all[at].can_ask = true;
    all[at].level_id = at == 3 ? urnet::SidecarAgentLevelLook : urnet::SidecarAgentLevelPrompt;
    all[at].work_id = at == 3 ? urnet::SidecarAgentWorkWorks : urnet::SidecarAgentWorkWaits;
  }
  all[4].limit_text = "$10.00";
  Agent closed = SampleAgent("a-session-with-a-very-long-name-of-its-own",
                             urnet::SidecarTeamAgentNone, "");
  closed.closed = true;
  closed.person_name = closed.harness_name = closed.group_key = {};
  all.push_back(closed);
  while (all.size() < count) {
    all.push_back(SampleAgent("site-" + std::to_string(all.size()), urnet::SidecarTeamAgentNone,
                              "device-" + std::to_string(all.size() / 5)));
    all.back().can_ask = true;
  }
  if (count == 1) all.resize(1);
  if (count == 0) all.clear();
  snapshot.agent_count = snapshot.match_count = static_cast<int64_t>(all.size());
  snapshot.size_id = all.size() < 13 ? urnet::SidecarSizeSmall : "medium";
  snapshot.more_agents = all.size() > 50;
  if (all.size() > 50) all.resize(50);
  snapshot.agents = std::move(all);
  return snapshot;
}

Asking SampleAsk(const Agent& agent, const char* level) {
  Asking ask;
  ask.id = 1;
  ask.agent = agent;
  ask.state_id = urnet::SidecarTeamStepEdit;
  ask.level_ids =
      std::vector<std::string>{urnet::SidecarAgentLevelLook, urnet::SidecarAgentLevelPrompt};
  ask.level_id = level;
  ask.hour_choices = std::vector<int64_t>{1, 24, 168, 720};
  ask.hours = 24;
  if (level == std::string(urnet::SidecarAgentLevelPrompt)) {
    ask.limit_choices = std::vector<int64_t>{5, 10, 25, 50, 100};
    ask.limit_usd = 10;
  }
  ask.can_send = true;
  return ask;
}

Use SampleUse(const Agent& agent, const char* state) {
  Use use;
  use.id = 1;
  use.agent = agent;
  use.state_id = state;
  use.can_stop = state == std::string(urnet::SidecarAgentUseWorks);
  use.can_send = use.can_stop || state == std::string(urnet::SidecarAgentUseWaits);
  return use;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamAgentsScreen>(sample)});
  };
  add("team-sessions-none", SampleAgents(0));
  add("team-sessions-one", SampleAgents(1));
  const Snapshot all = SampleAgents(10);
  add("team-sessions", all);
  add("team-sessions-many", SampleAgents(100));
  Snapshot closed = SampleAgents(1);
  closed.agents->front().can_ask = false;
  closed.rules_id = urnet::SidecarTeamAgentRulesClosed;
  add("team-sessions-rules", closed);
  closed.can_change_rules = true;
  add("team-sessions-rules-admin", closed);
  Snapshot old = all;
  old.read = SampleRead<urnet::SidecarReadState>("content", "offline", true);
  add("team-sessions-offline", old);

  Snapshot ask = all;
  ask.ask = SampleAsk(all.agents->front(), urnet::SidecarAgentLevelLook);
  add("team-session-ask", ask);
  ask.ask = SampleAsk(all.agents->front(), urnet::SidecarAgentLevelPrompt);
  add("team-session-ask-tasks", ask);
  ask.ask->state_id = urnet::SidecarTeamStepFailed;
  ask.ask->error_id = urnet::SidecarTeamAgentErrorRules;
  add("team-session-ask-failed", ask);
  ask.ask = SampleAsk(all.agents->at(4), urnet::SidecarAgentLevelPrompt);
  ask.ask->replaces = true;
  ask.ask->replaces_until_millis = kSampleUntil;
  add("team-session-ask-replaces", ask);

  const auto use = [&](const std::string& name, const char* state,
                       const std::function<void(Use&)>& set = {}, size_t of = 4) {
    Snapshot page = all;
    page.use = SampleUse(all.agents->at(of), state);
    if (set) set(*page.use);
    add("team-session-" + name, page);
  };
  use("loading", urnet::SidecarAgentUseLoading);
  use("works", urnet::SidecarAgentUseWorks);
  use("waits", urnet::SidecarAgentUseWaits);
  use("away", urnet::SidecarAgentUseAway);
  use("ended", urnet::SidecarAgentUseEnded);
  use("look", urnet::SidecarAgentUseWorks, {}, 3);
  for (const char* held : {urnet::SidecarAgentHeldLimit, urnet::SidecarAgentHeldEnded,
                           urnet::SidecarAgentHeldModel, urnet::SidecarAgentHeldTool, "newer"})
    use(std::string("held-") + held, urnet::SidecarAgentUseWaits,
        [held](Use& page) { page.held_id = held; });
  const auto answer = [&use](const std::string& name, const char* state, const std::string& text) {
    use("answer-" + name, urnet::SidecarAgentUseWaits, [&](Use& page) {
      page.answer.emplace();
      page.answer->state_id = state;
      page.answer->text = text;
    });
  };
  answer("waiting", urnet::SidecarAgentAnswerWaiting, "");
  answer("not-sent", urnet::SidecarAgentAnswerNotSent, "");
  answer("none", urnet::SidecarAgentAnswerNone, "");
  answer("sent", urnet::SidecarAgentAnswerSent, "The page loads twice. I removed one of them.");
  std::string longer;
  for (int line = 1; line <= 80; ++line)
    longer += std::to_string(line) + ". A line of a long answer, as it was written.\n";
  answer("long", urnet::SidecarAgentAnswerSent, longer);
  Snapshot leave = all;
  leave.use = SampleUse(all.agents->at(4), urnet::SidecarAgentUseWaits);
  leave.end.emplace();
  leave.end->id = 1;
  leave.end->is_own_access = true;
  add("team-session-give-up", leave);
}
#endif

}  // namespace

void AddTeamAgents(Areas& areas) {
  areas.AddScreen(kTeamAgents, MakesScreen<TeamAgentsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
