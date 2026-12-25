// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunComposer.hpp"

#include <optional>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

// one line of text in the middle of the field, and the buttons beside it
constexpr int kFieldLine = 44;
constexpr int kFieldEdge = 12;
// six lines of the field's text, and then it scrolls
constexpr int kFieldMaxHeight = 132;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string NoticeWords(const urnet::SidecarBotRunNotice& notice) {
  const std::string& id = notice.id;
  if (id == urnet::SidecarBotNoticeUnknownCommand) {
    return Format(T_("bot_run_unknown_command", "{} isn’t a command here"),
                  InSentence(notice.text));
  }
  if (id == urnet::SidecarBotNoticeUnknownModel) {
    return Format(T_("bot_run_unknown_model", "No model is named {}"), InSentence(notice.text));
  }
  if (id == urnet::SidecarBotNoticeNextModel) {
    return Format(T_("bot_run_next_model", "The next session starts on {}"),
                  InSentence(notice.text));
  }
  if (id == urnet::SidecarBotNoticeNoSession)
    return T_("bot_run_no_session", "Start a session first");
  if (id == urnet::SidecarBotNoticeSendOffline) {
    return JoinFacts({T_("bot_run_send_failed", "Your message wasn’t sent"),
                      T_("bot_agent_status_offline", "Offline")});
  }
  if (id == urnet::SidecarBotNoticeSendUnsure)
    return T_("bot_agents_send_unsure",
              "Your message may have arrived. Look "
              "for it here before you send it again.");
  if (id == urnet::SidecarBotNoticeStopFailed)
    return T_("something_went_wrong", "Something went wrong.");
  // the text of a failed send is the core's own, for a log
  return JoinFacts(
      {T_("bot_run_send_failed", "Your message wasn’t sent"), BotFailedWords(notice.failed_id)});
}

bool Failed(const std::string& notice) {
  return notice == urnet::SidecarBotNoticeSendFailed ||
         notice == urnet::SidecarBotNoticeSendOffline ||
         notice == urnet::SidecarBotNoticeSendUnsure || notice == urnet::SidecarBotNoticeStopFailed;
}

// Why the chosen model can't be sent to. "" for nothing in the way.
std::string HoldWords(const std::string& reason) {
  if (reason == urnet::SidecarBotHoldReview) return T_("attached_title", "Attached sessions");
  if (reason == urnet::SidecarBotHoldTeam)
    return T_("models_team_tee_floor",
              "Your team allows models in a TEE or on "
              "your device");
  if (reason == urnet::SidecarBotHoldTeamTierOff)
    return T_("model_tiers_model_off_team", "Your team turned its privacy tier off");
  if (reason == urnet::SidecarBotHoldTierOff)
    return T_("model_tiers_model_off", "Its privacy tier is off");
  if (reason == urnet::SidecarBotHoldRefused) return T_("models_not_allowed", "Not allowed");
  return {};
}

std::string CommandWords(const std::string& command) {
  if (command == urnet::SidecarBotCommandNew) return T_("bot_run_new_session", "New session");
  if (command == urnet::SidecarBotCommandCompact)
    return T_("bot_run_compact_title", "Compact this session");
  if (command == urnet::SidecarBotCommandModel) return T_("bot_run_models_title", "Model");
  if (command == urnet::SidecarBotCommandTemplates) return T_("templates", "Templates");
  return {};
}

void Quiet(Gtk::Label& label, const char* style = "ur-sc-detail") {
  label.add_css_class(style);
  label.set_xalign(0);
  label.set_wrap(true);
  label.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  label.set_visible(false);
}

}  // namespace

// ---- the field -----------------------------------------------------------------------

Composer::Composer() : Gtk::Box(Gtk::Orientation::HORIZONTAL, 8), scroller_(kFieldMaxHeight) {
  text_.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
  text_.set_accepts_tab(false);
  text_.set_top_margin(kFieldEdge);
  text_.set_bottom_margin(kFieldEdge);
  text_.set_left_margin(12);
  text_.set_right_margin(12);
  text_.add_css_class("ur-sc-body");
  text_.add_css_class("ur-bot-field");
  text_.get_buffer()->signal_changed().connect([this] {
    hint_.set_visible(text_.get_buffer()->get_char_count() == 0);
    if (!setting_ && onDraft) onDraft(text());
  });
  text_.get_buffer()->property_cursor_position().signal_changed().connect([this] {
    if (!setting_ && onCursor) onCursor();
  });
  // a word half typed by an input method isn't in the buffer yet
  OnHalfTyped(text_, [this](bool typing) {
    hint_.set_visible(!typing && text_.get_buffer()->get_char_count() == 0);
  });
  keys_ = Gtk::EventControllerKey::create();
  keys_->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  keys_->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType state) { return Pressed(key, state); }, false);
  text_.add_controller(keys_);

  scroller_.set_child(text_);
  scroller_.GiveWay();
  hint_.add_css_class("ur-sc-body");
  hint_.add_css_class("ur-bot-muted");
  hint_.set_ellipsize(Pango::EllipsizeMode::END);
  hint_.set_halign(Gtk::Align::START);
  hint_.set_valign(Gtk::Align::START);
  hint_.set_margin_top(kFieldEdge);
  hint_.set_margin_start(12);
  hint_.set_margin_end(12);
  hint_.set_can_target(false);
  kit::MarkDecorative(hint_);  // the field is named by the same words
  field_.set_child(scroller_);
  field_.add_overlay(hint_);
  field_.add_css_class("ur-sc-field");
  field_.set_overflow(Gtk::Overflow::HIDDEN);
  field_.set_hexpand(true);
  append(field_);

  send_ = MakeButton(ButtonKind::Primary, {T_("send", "Send"), [this] {
                                             if (onSend) onSend();
                                           }});
  send_->set_valign(Gtk::Align::END);
  send_->set_margin_bottom((kFieldLine - 36) / 2);
  append(*send_);
  sending_.set_size_request(36, 36);
  sending_.set_visible(false);
  sending_.set_valign(Gtk::Align::END);
  sending_.set_margin_bottom((kFieldLine - 36) / 2);
  kit::SetAccessibleLabel(sending_, T_("bot_work_working", "Working"));
  append(sending_);
  menu_.set_valign(Gtk::Align::END);
  menu_.set_margin_bottom((kFieldLine - 32) / 2);
  menu_.set_visible(false);
  append(menu_);
}

std::string Composer::text() const { return text_.get_buffer()->get_text(); }

void Composer::SetText(const std::string& text) {
  if (this->text() == text) return;
  setting_ = true;
  text_.get_buffer()->set_text(text);
  setting_ = false;
}

int64_t Composer::cursor() {
  const auto buffer = text_.get_buffer();
  int64_t units = 0;
  const auto to = buffer->get_iter_at_mark(buffer->get_insert());
  for (auto at = buffer->begin(); at != to; ++at) units += at.get_char() > 0xFFFF ? 2 : 1;
  return units;
}

void Composer::SetCursor(int64_t units) {
  const auto buffer = text_.get_buffer();
  auto at = buffer->begin();
  while (units > 0 && !at.is_end()) {
    units -= at.get_char() > 0xFFFF ? 2 : 1;
    ++at;
  }
  setting_ = true;
  buffer->place_cursor(at);
  setting_ = false;
}

void Composer::Show(const State& state) {
  if (hint_.get_text() != state.placeholder) {
    hint_.set_text(state.placeholder);
    kit::SetAccessibleLabel(text_, state.placeholder);
  }
  const Glib::ustring name = state.sendName.empty() ? T_("send", "Send") : state.sendName;
  send_->set_tooltip_text(name);
  kit::SetAccessibleLabel(*send_, name);
  send_->set_sensitive(state.canSend && text_.get_sensitive());
  send_->set_visible(!state.sending);
  sending_.set_visible(state.sending);
  sending_.set_spinning(state.sending);
  // what is on its way stays as it was sent
  text_.set_editable(!state.sending);
  state_ = state;
}

void Composer::SetTakes(bool takes) {
  if (text_.get_sensitive() == takes) return;
  text_.set_sensitive(takes);
  send_->set_sensitive(takes && state_.canSend);
  menu_.set_sensitive(takes);
}

void Composer::SetMenu(const std::vector<Action>& actions) {
  std::string id;
  for (const Action& action : actions) {
    id += action.label.raw() + (action.enabled ? "+" : "-");
  }
  if (id == menuId_) return;
  menuId_ = id;
  while (auto* child = menu_.get_first_child()) menu_.remove(*child);
  if (!actions.empty()) menu_.append(*MakeMenuButton(actions));
  menu_.set_visible(!actions.empty());
}

bool Composer::Pressed(guint key, Gdk::ModifierType state) {
  const bool plain = (state & (Gdk::ModifierType::SHIFT_MASK | Gdk::ModifierType::CONTROL_MASK |
                               Gdk::ModifierType::ALT_MASK)) == Gdk::ModifierType{};
  if (!plain) return false;
  if (key == GDK_KEY_Page_Up || key == GDK_KEY_Page_Down) {
    if (onPage) onPage(key == GDK_KEY_Page_Up);
    return true;
  }
  if (key != GDK_KEY_Return && key != GDK_KEY_KP_Enter) return false;
  // an input method's own Enter comes first
  GdkEvent* event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(keys_->gobj()));
  if (event && gtk_text_view_im_context_filter_keypress(text_.gobj(), event)) return true;
  if (state_.canSend && !state_.sending && onSend) onSend();
  return true;
}

// ---- over the field ----------------------------------------------------------------------

RunFoot::RunFoot(Actions actions)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), actions_(std::move(actions)) {
  Quiet(offline_);
  offline_.set_text(T_("sidecar_state_offline", "Offline. Reconnecting…"));
  g_object_set(offline_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  append(offline_);
  append(cutOff_);
  NoModelView::Acts ways;
  ways.models = actions_.models;
  ways.plans = actions_.plans;
  ways.computers = actions_.computers;
  noModel_ = Gtk::make_managed<NoModelView>(std::move(ways), false);
  append(*noModel_);

  Quiet(noticeWords_);
  noticeWords_.set_visible(true);
  notice_.set_child(noticeWords_);
  notice_.add_css_class("ur-bot-line");
  notice_.set_tooltip_text(T_("dismiss", "Dismiss"));
  notice_.signal_clicked().connect([this] { actions_.dismissNotice(); });
  notice_.set_visible(false);
  append(notice_);
  auto* models = Gtk::make_managed<Row>(T_("models_title", "Models"));
  models->SetGo();
  models->OnPress([this] { actions_.models(); });
  pick_.Add(*models);
  pick_.set_visible(false);
  append(pick_);

  Quiet(hold_);
  append(hold_);
  localRow_ = Gtk::make_managed<Row>(T_("bot_run_this_device", "This device"));
  localRow_->SetGo();
  localRow_->OnPress([this] { actions_.chooseLocalModel(localModel_); });
  local_.Add(*localRow_);
  local_.set_visible(false);
  append(local_);

  waiting_.set_visible(false);
  append(waiting_);
  commands_.set_visible(false);
  append(commands_);
  Quiet(tooLong_, "ur-sc-warned");
  tooLong_.set_text(T_("bot_run_too_long", "This message is too long to send."));
  append(tooLong_);
  Quiet(charged_);
  charged_.set_text(T_("bot_run_stop_charged",
                       "If you stop an answer, the model may still finish it, and you pay for all "
                       "it writes."));
  append(charged_);
  append(composer_);
}

void RunFoot::Show(const urnet::SidecarBotRunSnapshot& snapshot) {
  std::optional<Action> goOn;
  if (snapshot.can_go_on) {
    const std::string words = T_("bot_session_go_on", "Go on");
    goOn = Action{words, [this, words] { actions_.goOn(words); }};
  }
  cutOff_.Show(snapshot.session && snapshot.session->cut_off
                   ? T_("bot_session_cut_off", "This stopped when the app closed.")
                   : Glib::ustring(),
               goOn);
  noModel_->Show(snapshot.no_model);
  ShowNotice(snapshot);
  ShowHold(snapshot);
  ShowCommands(ValuesOf(snapshot.commands));
  tooLong_.set_visible(snapshot.draft_over_byte_count > 0);
  const std::string name = snapshot.session ? snapshot.session->name : "";
  // a message steers the work under way; the menu has it wait for all of it, and stops
  // the turn
  composer_.Show({name.empty() ? T_("bot_run_placeholder", "Message the agent")
                               : Format(T_("bot_run_reply_to", "Reply to {}"), InSentence(name)),
                  snapshot.can_queue ? T_("bot_run_steer", "Send now to steer") : "",
                  snapshot.can_send, !snapshot.sending_mode.empty()});
  run_ = snapshot.session ? snapshot.session->run_id : "";
  canQueue_ = snapshot.can_queue;
  canSend_ = snapshot.can_send;
  canStop_ = snapshot.can_stop;
  charged_.set_visible(canStop_ && snapshot.model && snapshot.model->stop_charged);
  // asked for, Stop is on its way until the run itself ends, or it is known that it failed
  if (!canStop_ || run_ != stopping_ ||
      (snapshot.notice && snapshot.notice->id == urnet::SidecarBotNoticeStopFailed)) {
    stopping_.clear();
  }
  ShowMenu();
}

void RunFoot::ShowMenu() {
  std::vector<Action> more;
  if (canQueue_) more.push_back({T_("bot_run_queue", "Queue"), actions_.queue, false, canSend_});
  if (canStop_) {
    more.push_back({T_("bot_run_stop", "Stop"),
                    [this] {
                      stopping_ = run_;
                      actions_.stop();
                      // once the menu that this came from has closed
                      menuDue_ = Glib::signal_idle().connect([this] {
                        ShowMenu();
                        return false;
                      });
                    },
                    true, stopping_.empty()});
  }
  composer_.SetMenu(more);
}

void RunFoot::ShowNotice(const urnet::SidecarBotRunSnapshot& snapshot) {
  notice_.set_visible(snapshot.notice.has_value());
  // a person without a model has the ways to one over it already
  pick_.set_visible(snapshot.notice && !snapshot.no_model &&
                    snapshot.notice->failed_id == urnet::SidecarBotFailedPickModel);
  const std::string id = snapshot.notice ? snapshot.notice->id + " " + snapshot.notice->failed_id +
                                               " " + snapshot.notice->text
                                         : "";
  if (id == noticeId_) return;
  noticeId_ = id;
  if (!snapshot.notice) return;
  const bool failed = Failed(snapshot.notice->id);
  noticeWords_.remove_css_class(failed ? "ur-sc-detail" : "ur-sc-error");
  noticeWords_.add_css_class(failed ? "ur-sc-error" : "ur-sc-detail");
  const std::string words = NoticeWords(*snapshot.notice);
  noticeWords_.set_text(words);
  Announce(*this, words);
}

void RunFoot::ShowHold(const urnet::SidecarBotRunSnapshot& snapshot) {
  const std::string words =
      snapshot.model && !snapshot.no_model ? HoldWords(snapshot.model->hold_reason) : "";
  localModel_ = words.empty() ? "" : snapshot.model->local_model;
  if (!words.empty() && hold_.get_text().raw() != words) Announce(*this, words);
  SetWords(hold_, words);
  hold_.set_visible(!words.empty());
  local_.set_visible(!localModel_.empty());
  if (!localModel_.empty()) localRow_->SetNote(Shown(localModel_));
}

void RunFoot::ShowCommands(const std::vector<std::string>& commands) {
  if (commands == commandIds_) return;
  commandIds_ = commands;
  commands_.Clear();
  commands_.set_visible(!commands.empty());
  for (const std::string& command : commands) {
    auto* row = Gtk::make_managed<Row>("/" + command);
    row->SetNote(CommandWords(command));
    row->OnPress([this, command] { actions_.command(command); });
    commands_.Add(*row);
  }
}

void RunFoot::ShowThread(const urnet::SidecarThreadSnapshot* thread) {
  const bool away = thread && thread->follow == urnet::SidecarThreadReconnecting;
  if (away && !offline_.get_visible()) Announce(*this, offline_.get_text());
  offline_.set_visible(away);
  std::vector<std::string> waits;
  if (thread) {
    waits = ValuesOf(thread->steering);
    const auto& later = ValuesOf(thread->follow_up);
    waits.insert(waits.end(), later.begin(), later.end());
  }
  if (waits == waits_) return;
  waits_ = waits;
  while (auto* child = waiting_.get_first_child()) waiting_.remove(*child);
  waiting_.set_visible(!waits.empty());
  for (const std::string& text : waits) {
    auto* line = MakeWords(Format(T_("bot_run_waiting_to_go", "Waiting to go: {}"), Shown(text)),
                           "ur-sc-detail");
    line->add_css_class("ur-bot-faint");
    line->set_ellipsize(Pango::EllipsizeMode::END);
    line->set_lines(1);
    line->set_tooltip_text(Shown(text));
    waiting_.append(*line);
  }
}

}  // namespace urnw::sidecar::bot
