// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/AttachedParts.hpp"

#include <algorithm>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/bot/BotLink.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarAttachedRunsViewController;
using Run = urnet::SidecarAttachedRun;
using Send = urnet::SidecarAttachedSend;

// the rows of the chat's card before it says how many more there are
constexpr size_t kCardRuns = 3;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

Dot DotOf(const Run& run) {
  if (run.state == "failed") return Dot::Failed;
  if (run.state == "waiting" || run.away) return Dot::Caution;
  if (run.state == "working") return Dot::Working;
  return Dot::Idle;
}

Gtk::Button* FootButtonOf(Gtk::Box& foot, ButtonKind kind, const Glib::ustring& label,
                          std::function<void()> run) {
  auto* button = MakeButton(kind, {label, std::move(run)});
  button->set_hexpand(true);
  foot.append(*button);
  return button;
}

}  // namespace

std::string AttachedStateWords(const Run& run) {
  if (run.state == "queued") return T_("attached_queued", "Queued");
  if (run.state == "working") return T_("bot_agent_status_working", "Working");
  if (run.state == "waiting") return T_("bot_agent_status_waiting", "Waiting");
  if (run.state == "finished") return T_("bot_work_step_done", "Done");
  if (run.state == "failed") return T_("bot_run_tool_failed", "Failed");
  if (run.state == "stopped") return T_("bot_run_stopped", "Stopped");
  return T_("bot_agent_status_unknown", "Unknown");
}

std::string AttachedFailureWords(const std::string& reason) {
  if (reason.empty()) return {};
  if (reason == "offline") return T_("bot_thr_offline", "You’re offline. Nothing was done.");
  if (reason == "changed") return T_("bot_thr_changed",
                                     "It changed since this was shown, and nothing was done. "
                                     "Read it again.");
  if (reason == "unsure") return T_("attached_failed",
                                    "The request couldn’t be confirmed. Check the session "
                                    "before trying again.");
  return T_("bot_thr_refused", "This couldn’t be done. Read it again.");
}

bool AttachedAsks(const Run& run) { return run.prompt && run.prompt->state == "answer"; }

void DrawAttachedRow(Row& row, const Run& run, std::function<void()> open) {
  row.SetTitle(Shown(run.task.empty() ? run.session : run.task));
  row.SetNote(JoinFacts({Shown(run.device), Shown(run.harness),
                         run.state == "working" ? Shown(run.tool) : std::string()}));
  row.SetStatus(DotOf(run), AttachedStateWords(run));
  row.OnPress(std::move(open));
}

// ---- a harness's prompt (T21) ------------------------------------------------------------

void AttachedAsk::Set(const Run& run) {
  const urnet::SidecarAttachedPrompt none;
  const auto& prompt = run.prompt ? *run.prompt : none;
  const auto answer = [this, key = run.key, id = prompt.id](bool allow) {
    return [this, key, id, allow] {
      act_([=](const Controller& c) { c.answer(key, id, allow); });
    };
  };
  Show(JoinFacts({Shown(run.harness), Shown(prompt.device), Shown(run.session)}), "", prompt.text,
       {{T_("hotspot_proxy_allow", "Allow"), answer(true), false, prompt.can_answer},
        {T_("bot_run_deny", "Deny"), answer(false), false, prompt.can_answer}});
}

// ---- what a send needs first (T20, T22) --------------------------------------------------

bool AttachedSendSheet::Shows(const std::optional<Send>& send) {
  return send && !send->step.empty() && send->step != "reading" && send->step != "sending";
}

std::string AttachedSendSheet::Title(const Send& send) {
  if (send.step == "disclosure" && send.session) return Shown(send.session->harness);
  // more than are listed: the search finds the others
  if (send.has_more) {
    return Format(T_("bot_sessions_group_count", "{0} ({1})"), T_("attached_title",
                                                                  "Attached sessions"),
                  CountText(send.session_count));
  }
  return T_("attached_title", "Attached sessions");
}

AttachedSendSheet::AttachedSendSheet(Gtk::Widget& over, const Send& send, AttachedAct act)
    : LiveSheet(over, Title(send), [act] { act([](const Controller& c) { c.cancelSend(); }); }),
      act_(std::move(act)),
      query_(send.query),
      notice_([this] { act_([](const Controller& c) { c.retryDisclosure(); }); }) {
  column().append(failed_);
  search_ = MakeSearch(T_("bot_sessions_search_action", "Search"), [this](const std::string& query) {
    if (query == query_) return;
    query_ = query;
    act_([query](const Controller& c) { c.searchSessions(query); });
  });
  column().append(*search_);
  column().append(none_);
  column().append(sessions_);
  column().append(harnesses_);
  column().append(notice_);
  task_ = MakeOutside({}, "ur-sc-detail");
  column().append(*task_);
  foot_.set_homogeneous(true);
  FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] {
    act_([](const Controller& c) { c.cancelSend(); });
  });
  go_ = FootButtonOf(foot_, ButtonKind::Primary, T_("bot_run_understand", "I understand"), [this] {
    if (onGo_) onGo_();
  });
  SetFoot(foot_);
}

void AttachedSendSheet::Show(const Send& send) {
  const bool chooses = send.step == "choose";
  const bool discloses = send.step == "disclosure";
  const bool none = send.step == "no_session";
  failed_.Show(AttachedFailureWords(send.failed_reason));

  search_->set_visible(chooses && send.can_search);
  const std::vector<urnet::SidecarAttachedSession> noSessions;
  const auto& sessions = chooses ? ValuesOf(send.sessions) : noSessions;
  none_.Show(none                             ? T_("attached_no_session",
                                                   "No session is open for this model.")
             : chooses && sessions.empty() ? T_("bot_agents_no_match", "Nothing here matches.")
                                           : "");
  std::vector<std::string> keys;
  for (const auto& session : sessions) keys.push_back(session.key);
  sessions_.Show(keys, [&](Row& row, size_t index) {
    const auto& session = sessions[index];
    row.SetTitle(JoinFacts({Shown(session.device),
                            Shown(session.project.empty() ? session.session : session.project)}));
    row.ShowWhole();
    // what the run may do there is part of the choice: all of it, always
    row.SetNote(JoinFacts({Shown(session.harness), Shown(session.model), Shown(session.effort),
                           Shown(session.permission)}));
    row.SetNoteLines(-1);
    if (session.busy) {
      row.SetStatus(Dot::Working, T_("attached_busy", "Busy"));
    } else {
      row.SetStatus(Dot::Idle, T_("bot_agent_status_idle", "Idle"));
    }
    row.OnPress([this, version = send.version, key = session.key] {
      act_([=](const Controller& c) { c.chooseSession(version, key); });
    });
  });
  const auto harnesses = none ? ValuesOf(send.harnesses) : std::vector<std::string>();
  harnesses_.Show(harnesses, [&](Row& row, size_t index) { row.SetTitle(Shown(harnesses[index])); });

  notice_.set_visible(discloses);
  if (discloses) notice_.Show(send.disclosure, send.disclosure_read, get_title());
  const bool failed = !chooses && !discloses && !none;
  SetWords(*task_, failed ? Shown(send.task) : "");
  task_->set_visible(failed);

  go_->set_visible(discloses || failed);
  go_->set_label(discloses ? T_("bot_run_understand", "I understand") : T_("try_again",
                                                                           "Try again"));
  go_->set_sensitive(discloses ? send.disclosure.has_value() : send.can_resend);
  onGo_ = [this, discloses, version = send.version] {
    act_([=](const Controller& c) {
      if (discloses) {
        c.understand(version);
      } else {
        c.resend(version);
      }
    });
  };
}

// ---- in the chat (T19) -------------------------------------------------------------------

AttachedCards::AttachedCards(Gtk::Widget& over, const ScreenContext& context)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 12), over_(over), context_(context) {
  append(asks_);
  append(runs_);
  set_visible(false);
  holder_ = std::make_unique<AttachedRunsHolder>(
      context_.host.loops(), [this](const AttachedRunsHolder::SnapshotPtr& snapshot) {
        shown_ = snapshot ? std::optional(*snapshot) : std::nullopt;
        Draw();
      });
  // with nothing to show this is hidden, so the page says when it is in sight
  holder_->SetShown(over_.get_mapped());
  connections_.push_back(over_.signal_map().connect([this] { holder_->SetShown(true); }));
  connections_.push_back(over_.signal_unmap().connect([this] { holder_->SetShown(false); }));
  connections_.push_back(context_.host.signal_sidecar().connect([this] { Attach(); }));
  Attach();
}

AttachedCards::~AttachedCards() {
  for (sigc::connection& connection : connections_) connection.disconnect();
}

void AttachedCards::Attach() {
  shown_.reset();
  Draw();
  const Attached& attached = context_.host.attached();
  if (!attached.sidecar) {
    holder_->Close();
    return;
  }
  holder_->Open(
      [attached] { return attached.sidecar->openAttachedRunsViewController(*attached.api); });
}

void AttachedCards::Draw() {
  std::vector<const Run*> asking;
  std::vector<const Run*> others;
  if (shown_) {
    for (const Run& run : ValuesOf(shown_->open)) (AttachedAsks(run) ? asking : others).push_back(&run);
  }
  // a prompt's card stays the same widget while it waits, and the focus with it; another
  // prompt of the same run is another card
  std::vector<std::pair<std::string, AttachedAsk*>> kept;
  bool came = false;
  for (const Run* run : asking) {
    const std::string key = run->key + " " + run->prompt->id;
    const auto held = std::find_if(cards_.begin(), cards_.end(),
                                   [&key](const auto& card) { return card.first == key; });
    AttachedAsk* card = nullptr;
    if (held == cards_.end()) {
      card = Gtk::make_managed<AttachedAsk>(
          [this](std::function<void(const Controller&)> act) { holder_->Act(std::move(act)); });
      asks_.append(*card);
      came = true;
    } else {
      card = held->second;
      cards_.erase(held);
    }
    if (!kept.empty()) asks_.reorder_child_after(*card, *kept.back().second);
    card->Set(*run);
    kept.emplace_back(key, card);
  }
  for (const auto& [key, card] : cards_) asks_.remove(*card);
  cards_ = std::move(kept);
  asks_.set_visible(!cards_.empty());

  const size_t first = others.size() > kCardRuns ? others.size() - kCardRuns : 0;
  std::vector<std::string> keys;
  for (size_t i = first; i < others.size(); ++i) keys.push_back(others[i]->key);
  if (first > 0) keys.emplace_back("");
  runs_.Show(keys, [&](Row& row, size_t index) {
    if (keys[index].empty()) {
      row.SetTitle(T_("bot_agents_show_all", "Show all"));
      row.SetGo(CountText(static_cast<int64_t>(ValuesOf(shown_->open).size())));
      row.OnPress([this] { context_.open(AttachedRunsRoute()); });
      return;
    }
    DrawAttachedRow(row, *others[first + index],
                    [this, key = keys[index]] { context_.open(AttachedRunsRoute(key)); });
  });
  set_visible(!cards_.empty() || !keys.empty());
  if (came) {
    const Run& run = *asking.front();
    Announce(*this, JoinFacts({Format(T_("program_status_needs_you", "Needs you ({})"),
                                      CountText(static_cast<int64_t>(cards_.size()))),
                               Shown(run.harness), Shown(run.prompt->text)}));
  }
}

void AttachedCards::ShowSample(const urnet::SidecarAttachedRunsSnapshot& sample) {
  shown_ = sample;
  Draw();
}

// ---- a task for an open session ----------------------------------------------------------

AttachedTask::AttachedTask(Gtk::Widget& over, const ScreenContext& context, std::string offer,
                           std::function<void()> done)
    : over_(over),
      offer_(std::move(offer)),
      done_(std::move(done)),
      act_([this](std::function<void(const Controller&)> act) {
        if (holder_) holder_->Act(std::move(act));
      }) {
  foot_.set_homogeneous(true);
  cancel_ = FootButtonOf(foot_, ButtonKind::Secondary, T_("cancel", "Cancel"), [this] {
    act_([](const Controller& c) { c.cancelSend(); });
    Finish();
  });
  go_ = FootButtonOf(foot_, ButtonKind::Primary, T_("send", "Send"), [this] {
    // the model and its effort are the session's own
    act_([offer = offer_, task = typed_](const Controller& c) { c.send(offer, "", "", "", task); });
  });
  task_ = std::make_unique<LiveSheet>(over_, T_("attached_title", "Attached sessions"), [this] {
    // one that is on its way goes on
    act_([](const Controller& c) { c.cancelSend(); });
    Finish();
  });
  field_ = Gtk::make_managed<AnswerField>(T_("bot_run_ask", "What would you like to do?"), [this](const std::string& text) {
    typed_ = text;
    Draw();
  });
  task_->column().append(*field_);
  task_->SetFoot(foot_);
  const Attached attached = context.host.attached();
  if (attached.sidecar) {
    holder_ = std::make_unique<AttachedRunsHolder>(
        context.host.loops(), [this](const AttachedRunsHolder::SnapshotPtr& snapshot) {
          send_ = snapshot ? snapshot->send : std::nullopt;
          const bool goes = send_ && !send_->step.empty();
          // it was given to the controller, which says nothing more of it once the
          // session took it
          if (!goes && given_) {
            Finish();
            return;
          }
          given_ = given_ || goes;
          Draw();
        });
    holder_->Open(
        [attached] { return attached.sidecar->openAttachedRunsViewController(*attached.api); });
    holder_->SetShown(true);
  }
  Draw();
  task_->present();
}

AttachedTask::~AttachedTask() = default;

void AttachedTask::Finish() {
  // it can't let itself go from within
  Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) done_();
  });
}

void AttachedTask::Draw() {
  if (AttachedSendSheet::Shows(send_)) {
    const std::string title = AttachedSendSheet::Title(*send_);
    const bool opens = !needs_ || title != needsTitle_;
    if (opens) {
      needsTitle_ = title;
      needs_ = std::make_unique<AttachedSendSheet>(over_, *send_, act_);
    }
    needs_->Show(*send_);
    task_->set_visible(false);
    if (opens) needs_->present();
    return;
  }
  needs_.reset();
  const bool busy = send_ && !send_->step.empty();
  field_->set_sensitive(!busy);
  cancel_->set_sensitive(!busy || send_->step != "sending");
  SetButtonBusy(*go_, busy);
  go_->set_sensitive(!busy && holder_ && typed_.find_first_not_of(" \t\r\n") != std::string::npos);
  if (given_ && !task_->get_visible()) task_->present();
}

void AttachedTask::ShowSample(const Send& send) {
  send_ = send;
  Draw();
}

}  // namespace urnw::sidecar::bot
