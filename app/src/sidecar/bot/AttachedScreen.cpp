// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/AttachedScreen.hpp"

#include <set>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarAttachedRunsViewController;
using Snapshot = urnet::SidecarAttachedRunsSnapshot;
using Run = urnet::SidecarAttachedRun;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

bool HasEnded(const Run& run) {
  return run.state == "finished" || run.state == "failed" || run.state == "stopped";
}

// Why the run waits or ended as it did, and what can't be done from here.
std::vector<std::string> NotesOf(const Run& run) {
  const bool ended = HasEnded(run);
  std::vector<std::string> notes;
  if (run.state == "queued" && run.position > 0) {
    notes.push_back(Format(T_("attached_position", "Position {}"), run.position));
  }
  if (run.away)
    notes.push_back(Format(T_("attached_away", "{} is away"), InSentence(Shown(run.device))));
  if (run.after_turn && !ended) notes.push_back(T_("attached_turn", "Goes in after this turn"));
  notes.push_back(Shown(run.reason_text));
  notes.push_back(Shown(run.stop_reason));
  if (run.prompt) {
    const std::string& state = run.prompt->state;
    if (state == "answered") notes.push_back(T_("bot_run_request_answered", "Answered"));
    if (state == "elsewhere")
      notes.push_back(T_("bot_run_request_elsewhere", "This can be answered on another device"));
    if (state == "there") {
      notes.push_back(Format(T_("attached_wait", "Waiting at the prompt on {}"),
                             InSentence(Shown(run.prompt->device))));
    }
  }
  notes.push_back(AttachedFailureWords(run.failed_reason));
  if (!ended && !run.can_stop && run.sending.empty() && run.failed_reason.empty()) {
    notes.push_back(T_("attached_no_stop", "Can’t be stopped from here"));
  }
  std::vector<std::string> said;
  for (std::string& note : notes) {
    if (note.find_first_not_of(" \t\r\n") != std::string::npos) said.push_back(std::move(note));
  }
  return said;
}

}  // namespace

AttachedScreen::AttachedScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("attached_title", "Connected harnesses"), std::move(link)),
      opened_(context.route.argument.empty()),
      rows_(ListWindow::Newest::Top, T_("attached_title", "Connected harnesses")),
      ask_([this](std::function<void(const Controller&)> act) { Act(std::move(act)); }) {
  head_.SetUnder(12);
  search_ =
      MakeSearch(T_("bot_sessions_search_action", "Search"), [this](const std::string& query) {
        if (query == query_) return;
        query_ = query;
        Act([filter = filter_, query](const Controller& c) { c.search(filter, query); });
      });
  search_->set_visible(false);
  head_.AddBlock(*search_);
  filters_ = Gtk::make_managed<Filters>(
      T_("attached_title", "Connected harnesses"), [this](const std::string& id) {
        filter_ = id == filter_ ? std::string() : id;
        Act([filter = filter_, query = query_](const Controller& c) { c.search(filter, query); });
      });
  filters_->set_visible(false);
  head_.AddBlock(*filters_);
  head_.AddCard(none_);
  head_.AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });

  rows_.failed = T_("something_went_wrong", "Something went wrong.");
  rows_.MakeCards([this](Row& row, const RunT& run) {
    DrawAttachedRow(row, run,
                    [this, key = run.key] { Act([key](const Controller& c) { c.openRun(key); }); });
    row.SetSelected(!openKey().empty() && openKey() == run.key);
  });
  rows_.SetHead(head_);
  rows_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  rows_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  rows_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
  SetBody(rows_);

  inner().AddCard(ask_);
  task_ = MakeOutside({});
  inner().AddBlock(*task_);
  inner().AddCard(facts_);
  inner().AddBlock(notes_);
  untrusted_ = MakeChip(T_("bot_run_untrusted_text", "Untrusted text"), Tone::Caution);
  untrusted_->set_halign(Gtk::Align::START);
  inner().AddBlock(*untrusted_);
  said_ = MakeOutside({});
  inner().AddBlock(*said_);

  words_.onSend = [this] {
    if (!run_) return;
    Act([key = run_->key, text = words_.text()](const Controller& c) { c.steer(key, text); });
    // it comes back where it wasn't taken, also the second time
    run_->unsent_text.clear();
    words_.SetText("");
    DrawFoot();
  };
  words_.onDraft = [this](const std::string&) { DrawFoot(); };
  foot_.append(words_);
  foot_.append(acts_);

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openAttachedRunsViewController(api);
  });
}

void AttachedScreen::Draw(const Snapshot* snapshot) {
  if (snapshot) {
    rows_.Show(*snapshot);
    if (!opened_) {
      opened_ = true;
      Act([key = route().argument](const Controller& c) { c.openRun(key); });
    }
  }
  DrawHead(snapshot);
  run_ = snapshot ? snapshot->run : std::nullopt;
  if (run_) {
    DrawRun();
  } else {
    CloseInner();
  }
  DrawFoot();
}

void AttachedScreen::DrawHead(const Snapshot* snapshot) {
  const bool searches = snapshot && snapshot->can_search;
  search_->set_visible(searches || !query_.empty());
  if (snapshot) filter_ = snapshot->filter;
  std::vector<Option> options;
  if (searches) {
    if (snapshot->needs_you_count > 0) {
      options.push_back({"needs_you", Format(T_("program_status_needs_you", "Needs you ({})"),
                                             CountText(snapshot->needs_you_count))});
    }
    const auto add = [&options](const char* id, const char* name, int64_t count) {
      if (count > 0) {
        options.push_back(
            {id, Format(T_("bot_sessions_group_count", "{0} ({1})"), name, CountText(count))});
      }
    };
    add("working", T_("bot_agent_status_working", "Working"), snapshot->working_count);
    add("queued", T_("attached_queued", "Queued"), snapshot->queued_count);
    add("ended", T_("bot_work_step_done", "Done"), snapshot->ended_count);
  }
  filters_->set_visible(!options.empty());
  filters_->Show(options, {filter_});
  none_.Show(snapshot && snapshot->no_match ? T_("bot_agents_no_match", "Nothing here matches.")
                                            : "");
  read_.Show(ReadViewFor(
      snapshot, ReadWords{T_("attached_none", "Nothing has been sent to an open session yet."),
                          T_("something_went_wrong", "Something went wrong.")}));
}

void AttachedScreen::DrawRun() {
  const Run& run = *run_;
  const bool ended = HasEnded(run);
  OpenInner(run.key, JoinFacts({Shown(run.harness), Shown(run.device)}),
            [this] { Act([](const Controller& c) { c.closeRun(); }); });
  ask_.set_visible(AttachedAsks(run));
  if (AttachedAsks(run)) ask_.Set(run);
  SetWords(*task_, Shown(run.task));
  task_->set_visible(!run.task.empty());

  FactsCard::Facts facts;
  const auto add = [&facts](const char* label, const std::string& value) {
    if (!value.empty()) facts.emplace_back(label, value);
  };
  add(T_("bot_agent_status", "Status"),
      JoinFacts({AttachedStateWords(run), ended ? std::string() : Shown(run.tool)}));
  add(T_("bot_wait_holds_session", "Session"), JoinFacts({Shown(run.session), Shown(run.project)}));
  add(T_("bot_agent_model", "Model"),
      JoinFacts({NameOfModel(run.model_name, run.model), Shown(run.effort)}));
  add(T_("claim_sent", "Sent"), ClockText(run.sent_millis));
  facts_.Show(facts);

  std::string digest;
  const std::vector<std::string> notes = NotesOf(run);
  for (const std::string& note : notes) digest += note + "\n";
  if (digest != notesDigest_) {
    notesDigest_ = digest;
    while (auto* child = notes_.get_first_child()) notes_.remove(*child);
    for (const std::string& note : notes) notes_.append(*MakeNote(note));
  }
  notes_.set_visible(!notes.empty());

  // another program's text: no link in it opens
  const std::string said = Shown(ended ? run.result : run.last_words);
  SetWords(*said_, said);
  said_->set_visible(!said.empty());
  untrusted_->set_visible(!said.empty());
}

// Only what the fields allow.
void AttachedScreen::DrawFoot() {
  const bool ended = !run_ || HasEnded(*run_);
  const bool steers = !ended && !run_->steer.empty();
  words_.set_visible(steers);
  if (steers) {
    const std::string from = run_->key + " " + run_->unsent_text;
    if (from != wordsFor_) {
      const bool same = wordsFor_.rfind(run_->key + " ", 0) == 0;
      wordsFor_ = from;
      // what wasn't taken comes back, and never over what was typed since
      if (!same || (words_.text().empty() && !run_->unsent_text.empty())) {
        words_.SetText(run_->unsent_text);
      }
    }
    Composer::State state;
    state.placeholder = T_("bot_run_placeholder", "Message the agent");
    state.canSend = words_.text().find_first_not_of(" \t\r\n") != std::string::npos;
    state.sending = run_->sending == "steer";
    words_.Show(state);
  }
  std::vector<FootButton> buttons;
  if (!ended && !run_->switch_to.empty()) {
    buttons.push_back({ButtonKind::Secondary,
                       {run_->switch_to == "queue" ? T_("attached_switch_queue", "Queue instead")
                                                   : T_("attached_switch_now", "Start now instead"),
                        [this, key = run_->key, to = run_->switch_to] {
                          Act([=](const Controller& c) { c.switchTo(key, to); });
                        },
                        false, run_->sending.empty()},
                       run_->sending == "switch"});
  }
  if (!ended && (run_->can_stop || run_->sending == "stop")) {
    buttons.push_back(
        {ButtonKind::Secondary,
         {run_->state == "queued" ? T_("attached_withdraw", "Withdraw")
                                  : T_("bot_run_stop", "Stop"),
          [this, key = run_->key] { Act([key](const Controller& c) { c.stopRun(key); }); }, true,
          run_->sending.empty()},
         run_->sending == "stop"});
  }
  acts_.Show(buttons);
  acts_.set_visible(!buttons.empty());
  const bool shows = steers || !buttons.empty();
  if (shows == footShown_) return;
  footShown_ = shows;
  SetFoot(shows ? &foot_ : nullptr);
}

}  // namespace urnw::sidecar::bot
