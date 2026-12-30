// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RemoteScreen.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include <nlohmann/json.hpp>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/settings/RecordErase.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string NameOf(const RemoteSession& session) {
  return session.name.empty() ? std::string(T_("bot_sessions_another_device", "Another device"))
                              : SanitizeExternalDisplayText(session.name);
}

std::string LabelOf(const RemoteSession& session) {
  constexpr size_t kIdLength = 8;
  if (!session.label.empty()) return SanitizeExternalDisplayText(session.label);
  if (session.run.empty()) return T_("bot_sessions_title", "Sessions");
  return Format(T_("bot_sessions_run_id", "Session {}"),
                InSentence(session.run.substr(0, kIdLength)));
}

// Why the other side isn't followed. "" for no reason that is to be said.
std::string LinkWords(const std::string& errorId, const std::string& name) {
  const std::string on = InSentence(name);
  if (errorId == urnet::SidecarThreadLinkOlder)
    return Format(
        T_("sidecar_thread_link_older", "Update URnetwork on {} to open this session here."), on);
  if (errorId == urnet::SidecarThreadLinkSessionEnded)
    return Format(T_("sidecar_thread_link_ended", "This session has ended on {}."), on);
  const std::string unread = LinkUnreadWords(errorId, name);
  return unread.empty() ? DeniedWords(errorId, name) : unread;
}

bool IsBlank(const std::string& text) {
  return text.find_first_not_of(" \t\r\n") == std::string::npos;
}

bool IsHeld(const urnet::SidecarThreadSnapshot& snapshot) {
  return snapshot.read && snapshot.read->state == urnet::SidecarReadContent;
}

}  // namespace

RemoteScreen::RemoteScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, LabelOf(RemoteSessionOf(context.route)), std::move(link)),
      session_(RemoteSessionOf(context.route)) {
  auto* holder = MakeWords(
      Format(T_("bot_sessions_join_holder", "In use on {}"), InSentence(NameOf(session_))),
      "ur-sc-detail");
  for (Gtk::Label* line : {&work_, &files_}) {
    line->add_css_class("ur-sc-detail");
    line->set_xalign(0);
    line->set_wrap(true);
    line->set_visible(false);
  }
  auto* over = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  over->set_margin_top(12);
  over->set_margin_bottom(8);
  over->append(*holder);
  over->append(work_);
  over->append(files_);
  body_.append(*InColumn(*over));

  auto links = std::make_shared<ThreadLinks>();
  links->device = session_.name;
  links->link = [](const std::string& url) {
    // a page of the web alone, in the person's own browser
    if (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0) ext_launch::OpenUri(url);
  };
  links->output = [this](const std::string& key) { ReadOutput(key, 0); };
  links->review = [this](const std::string& entries) {
    review_.Open(*this, this->context().host, entries);
  };
  links->erase = [this](const std::string& run, const std::string& entries) {
    this->context().open(settings::RecordEraseMessageRoute(run, entries));
  };
  links->call = [this](const std::string& callId) -> std::function<bool()> {
    if (callId.empty()) return {};
    const auto* row = list_->rows().FindIf([&callId](const urnet::SidecarThreadRow& held) {
      return held.tool && held.tool->call_id == callId;
    });
    if (!row) return {};
    return [this, key = row->key] { return list_->rows().GoTo(key); };
  };
  links->job = [this](const std::string& id) {
    ThreadLinks::Job job;
    job.stopping = IsStoppingJob(rest_.acts, id);
    if (can_.stop_job) job.stop = [this, id] { Act([id](const auto& c) { c.stopJob(id); }); };
    return job;
  };
  list_ = Gtk::make_managed<ThreadList>(links);
  list_->set_vexpand(true);
  list_->rows().onOlder = [this] { Act([](const auto& c) { c.loadOlder(); }); };
  list_->rows().onNewer = [this] { Act([](const auto& c) { c.loadNewer(); }); };
  list_->rows().onAtNewest = [this](bool at) {
    list_->ShowNewest(!at);
    Act([at](const auto& c) { c.setAtNewest(at); });
  };
  body_.append(*list_);

  // it scrolls in the half that the rows leave
  waitingRoom_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  waitingRoom_.set_propagate_natural_height(true);
  waitingRoom_.set_child(cards_);
  waitingRoom_.set_visible(false);
  under_.append(waitingRoom_);
  under_.append(link_);
  under_.append(waits_);
  unsent_.Show("");
  under_.append(unsent_);
  prompt_.set_visible(false);
  prompt_.onDraft = [this](const std::string&) { DrawComposer(); };
  prompt_.onPage = [this](bool up) { list_->rows().ScrollPage(up); };
  prompt_.onSend = [this] {
    const std::string text = prompt_.text();
    sent_.Send(text);
    // while the agent works it waits for its turn, as the page says
    const std::string how = rest_.running && can_.steer ? urnet::SidecarThreadSayFollowUp
                                                        : urnet::SidecarThreadSayPrompt;
    Act([how, text](const auto& c) { c.say(how, text); });
  };
  under_.append(prompt_);
  under_.set_margin_top(8);
  under_.set_margin_bottom(12);
  under_.set_visible(false);
  body_.append(*InColumn(under_));
  watched_.onSize = [this] {
    waitingRoom_.set_max_content_height(std::max(watched_.get_height() / 2, LinesHigh(2)));
  };
  SetBody(watched_);
  auto* bar = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
  stop_ = MakeButton(ButtonKind::Text, {T_("bot_run_stop", "Stop"),
                                        [this] { Act([](const auto& c) { c.stopTurn(); }); }});
  stop_->set_visible(false);
  bar->append(*stop_);
  bar->append(*MakeButton(ButtonKind::Text,
                          {T_("bot_sessions_leave", "Leave"), [this] { this->context().back(); }}));
  SetBarAction(bar);
  Open([session = session_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openHarnessThreadViewController(api, session.harness, session.agent,
                                                   session.run);
  });
}

void RemoteScreen::Draw(const urnet::SidecarThreadSnapshot* snapshot) {
  if (!snapshot) {
    digest_.clear();
    list_->Empty();
    list_->ShowRead({}, {});
    list_->ShowNote("");
    cards_.Begin();
    cards_.End();
    under_.set_visible(false);
    stop_->set_visible(false);
    work_.set_visible(false);
    files_.set_visible(false);
    output_.reset();
    rest_ = {};
    can_ = {};
    told_ = {};
    typed_.clear();
    // it may be another person's from here on; and one that opens again counts from nothing
    prompt_.SetText("");
    sent_.Begin(0);
    return;
  }
  list_->rows().Show(*snapshot);
  // a streamed answer changes the rows alone, many times a second
  urnet::SidecarThreadSnapshot rest = *snapshot;
  rest.version = 0;
  rest.list.reset();
  rest.rows.reset();
  rest.texts.reset();
  const std::string digest =
      nlohmann::json(rest).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (digest == digest_) return;
  digest_ = digest;
  rest_ = std::move(rest);
  can_ = rest_.can.value_or(urnet::SidecarThreadCan{});
  told_ = rest_.told.value_or(urnet::SidecarThreadTold{});
  if (sent_.Empties(told_.sent_count, prompt_.text())) prompt_.SetText("");
  DrawHead(rest_);
  DrawWaiting(rest_);
  DrawFoot(rest_);
  DrawOutput(rest_);
}

// ---- what is told from here ------------------------------------------------------------------

void RemoteScreen::Answer(const std::string& requestId, const std::string& responseJson) {
  Act([requestId, responseJson](const auto& c) { c.answerDialog(requestId, responseJson); });
}

CardActions RemoteScreen::Answers() {
  // a card's key here is its request's id
  const auto say = [this](const std::string& key, const char* what, nlohmann::json answer) {
    Answer(key, nlohmann::json{{what, std::move(answer)}}.dump(
                    -1, ' ', false, nlohmann::json::error_handler_t::replace));
  };
  CardActions actions;
  actions.choose = [say](const std::string& key, const std::string& option) {
    say(key, "value", option);
  };
  actions.confirm = [say](const std::string& key, bool yes) { say(key, "confirmed", yes); };
  actions.cancel = [say](const std::string& key) { say(key, "cancelled", true); };
  actions.setText = [this](const std::string& key, const std::string& text) {
    std::string& typed = typed_[key];
    if (typed == text) return;
    const bool wasBlank = IsBlank(typed);
    typed = text;
    // whether it can be sent
    if (wasBlank != IsBlank(text)) DrawWaiting(rest_);
  };
  actions.sendText = [this, say](const std::string& key) { say(key, "value", typed_[key]); };
  return actions;
}

std::optional<urnet::SidecarRunRequest> RemoteScreen::Offered(
    const urnet::SidecarThreadRow& row) const {
  const urnet::SidecarThreadRequestView& asked = *row.request;
  const bool failed =
      told_.failed == urnet::SidecarThreadToldAnswer && told_.request_id == asked.request_id;
  // an answer goes once: where nobody knows whether it arrived, there is no second one here.
  // A notice, a connection and a delivery's review are answered on the agent's own device
  if (!can_.answer || asked.is_delivery_review ||
      (failed && told_.failed_id != urnet::SidecarThreadTellNotSent) ||
      (asked.method != urnet::SidecarRunRequestSelect &&
       asked.method != urnet::SidecarRunRequestConfirm &&
       asked.method != urnet::SidecarRunRequestInput)) {
    return std::nullopt;
  }
  urnet::SidecarRunRequest request;
  request.key = asked.request_id;
  request.version = row.version;
  request.kind = asked.method;
  request.untrusted = row.untrusted;
  request.title = asked.title;
  request.message = asked.message;
  request.maybe_charged = asked.maybe_charged;
  request.placeholder = asked.placeholder;
  urnet::SidecarRunRequestOptionList options;
  for (const std::string& option : ValuesOf(asked.options)) {
    urnet::SidecarRunRequestOption one;
    one.option = option;
    options.push_back(std::move(one));
  }
  request.options = std::move(options);
  const auto typed = typed_.find(asked.request_id);
  if (typed != typed_.end()) request.text = typed->second;
  request.sending = told_.answering_id == asked.request_id;
  request.can_cancel = true;
  // one answer at a time is on its way
  request.can_answer = told_.answering_id.empty() &&
                       (asked.method != urnet::SidecarRunRequestInput || !IsBlank(request.text));
  if (failed) request.failed_reason = urnet::SidecarRunRequestFailed;
  return request;
}

// What helps, where something here does.
std::optional<Action> RemoteScreen::LinkAction(const std::string& errorId) {
  if (errorId == urnet::SidecarThreadLinkStoppedCredit)
    return Action{T_("compute_add_credit", "Add credit"), [this] { context().open({"T7"}); }};
  if (errorId == urnet::SidecarThreadLinkStoppedHold)
    return Action{T_("storage_move_support", "Contact Support"),
                  [this] { context().follow(Section::Support, {}); }};
  if (errorId == urnet::SidecarThreadLinkOlder || errorId == urnet::SidecarThreadLinkNotAnswering ||
      errorId == urnet::SidecarUnlockStillOpen || errorId == urnet::SidecarUnlockTooMany) {
    return Action{T_("retry", "Retry"), [this] { Act([](const auto& c) { c.refresh(); }); }};
  }
  return std::nullopt;
}

void RemoteScreen::DrawHead(const urnet::SidecarThreadSnapshot& snapshot) {
  const std::string gone =
      T_("bot_sessions_history_unavailable", "Session history is unavailable on this device.");
  // where nothing of it is held here, why it can't be read is the page
  const std::string why = snapshot.read && snapshot.read->state == urnet::SidecarReadUnavailable
                              ? LinkWords(snapshot.read->error_id, NameOf(session_))
                              : "";
  PasswordRefused(snapshot.link_error_id == urnet::SidecarUnlockNotInstalled ||
                  (snapshot.read && snapshot.read->error_id == urnet::SidecarUnlockNotInstalled));
  list_->ShowRead(ReadViewFor(&snapshot, ReadWords{gone, gone, why.empty() ? gone : why}),
                  [this] { Act([](const auto& c) { c.refresh(); }); });
  list_->ShowNote(
      snapshot.older_unavailable ? T_("bot_run_trimmed", "Earlier output isn’t kept here")
      : snapshot.incomplete      ? T_("bot_run_incomplete", "Earlier messages aren’t here yet")
      // until the person has sent one
      : can_.prompt && told_.sent_count == 0
          ? T_("bot_sessions_join_scope",
               "Watch messages and send prompts. If the session is busy, your prompt waits.")
          : "");
  SetWords(files_,
           session_.name.empty()
               ? std::string(T_("bot_session_files_elsewhere_unnamed",
                                "The files of this session are on the other device. Open them "
                                "there."))
               : Format(T_("bot_session_files_elsewhere",
                           "The files of this session are on {}. Open them there."),
                        InSentence(NameOf(session_))));
  files_.set_visible(snapshot.files_elsewhere);
  // its plan too, and whether there is one isn't known here
  SetWords(work_, session_.name.empty()
                      ? std::string(T_("bot_work_on_other_device",
                                       "Any plan for this session is on another device."))
                      : Format(T_("bot_work_on_device", "Any plan for this session is on {}."),
                               InSentence(NameOf(session_))));
  work_.set_visible(snapshot.follow == urnet::SidecarThreadLive);
  stop_->set_visible(snapshot.running && can_.stop);
  stop_->set_sensitive(!told_.stopping);
}

// What waits on the person there, whole, to be answered here or where it can be.
void RemoteScreen::DrawWaiting(const urnet::SidecarThreadSnapshot& snapshot) {
  cards_.Begin();
  for (const auto& row : ValuesOf(snapshot.waiting)) {
    if (row.approval) {
      cards_.Show(*row.approval);
    } else if (row.request && !row.request->closed) {
      if (const auto request = Offered(row)) {
        cards_.Show(*request);
      } else {
        cards_.Show(*row.request);
      }
    }
  }
  if (cards_.End()) {
    Announce(*this, Format(T_("program_status_needs_you", "Needs you ({})"),
                           CountText(static_cast<int64_t>(cards_.count()))));
  }
  waitingRoom_.set_visible(cards_.count() > 0);
}

void RemoteScreen::DrawFoot(const urnet::SidecarThreadSnapshot& snapshot) {
  // said once: over the rows where there are none
  std::string words;
  std::optional<Action> action;
  if (IsHeld(snapshot)) {
    words = LinkWords(snapshot.link_error_id, NameOf(session_));
    if (!words.empty()) {
      action = LinkAction(snapshot.link_error_id);
    } else if (snapshot.follow == urnet::SidecarThreadEnded) {
      words = T_("bot_agents_live_unavailable", "Live updates stopped");
    } else if (snapshot.follow == urnet::SidecarThreadReconnecting) {
      words = T_("sidecar_state_offline", "Offline. Reconnecting…");
    }
  }
  link_.Show(words, action);
  waits_.Show(snapshot.queued, snapshot.acts);
  // the text comes back into the composer, beside what is typed there
  const int64_t returned = snapshot.acts ? snapshot.acts->returned_count : 0;
  if (returned > returned_) {
    prompt_.SetText(urnet::sidecarReturnedDraft(snapshot.acts->returned_text, prompt_.text()));
    prompt_.FocusField();
  }
  returned_ = returned;
  std::vector<std::string> stops;
  if (snapshot.acts) stops = ValuesOf(snapshot.acts->stopping_job_ids);
  if (stops != jobStops_) {
    jobStops_ = std::move(stops);
    list_->rows().RedrawRows();
  }
  DrawTelling(snapshot);
  under_.set_visible(waitingRoom_.get_visible() || !words.empty() || waits_.get_visible() ||
                     unsent_.get_visible() || prompt_.get_visible());
}

// What the person said and what became of it. An answer's failure stands on its card.
void RemoteScreen::DrawTelling(const urnet::SidecarThreadSnapshot& snapshot) {
  const bool unsure = told_.failed_id == urnet::SidecarThreadTellUnsure;
  std::string failed;
  if (told_.failed == urnet::SidecarThreadToldSay) {
    failed = unsure ? T_("bot_agents_send_unsure",
                         "Your message may have arrived. Look for it here before you send it "
                         "again.")
                    : T_("bot_run_send_failed", "Your message wasn’t sent");
  } else if (told_.failed == urnet::SidecarThreadToldStop && snapshot.running) {
    // an agent that is no longer at work has nothing to stop
    failed = T_("bot_session_stop_unsure",
                "The session may not have stopped. If it’s still working, stop it again.");
  }
  unsent_.Show(failed);
  // where it takes no message now, what was typed stays to be read and copied
  prompt_.set_visible(can_.prompt || !prompt_.text().empty());
  prompt_.SetTakes(can_.prompt);
  DrawComposer();
}

void RemoteScreen::DrawComposer() {
  prompt_.Show({Format(T_("bot_run_reply_to", "Reply to {}"), InSentence(LabelOf(session_))), "",
                can_.prompt && !IsBlank(prompt_.text()) && !told_.sending, told_.sending});
}

void RemoteScreen::DrawOutput(const urnet::SidecarThreadSnapshot& snapshot) {
  outputKey_ = snapshot.output ? snapshot.output->key : "";
  Keep(
      output_, snapshot.output.has_value(),
      [this] {
        return std::make_unique<OutputSheet>(
            *this, [this](int64_t offset) { ReadOutput(outputKey_, offset); },
            [this] { Act([](const auto& c) { c.closeOutput(); }); });
      },
      [&](OutputSheet& sheet) { sheet.Show(*snapshot.output); });
}

void RemoteScreen::ReadOutput(const std::string& key, int64_t offset) {
  Act([key, offset](const auto& c) { c.readOutput(key, offset); });
}

}  // namespace urnw::sidecar::bot
