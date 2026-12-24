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
  if (errorId == urnet::SidecarThreadLinkNotAnswering)
    return Format(T_("sidecar_thread_link_not_answering", "{} isn’t answering."), on);
  if (errorId == urnet::SidecarThreadLinkStopped)
    return Format(T_("sidecar_thread_link_stopped", "{} is stopped."), on);
  if (errorId == urnet::SidecarThreadLinkStoppedCredit)
    return Format(T_("sidecar_thread_link_stopped_credit", "{} is stopped until credit is added."),
                  on);
  if (errorId == urnet::SidecarThreadLinkDenied)
    return Format(T_("sidecar_thread_link_denied", "This device may not open sessions on {}."), on);
  if (errorId == urnet::SidecarThreadLinkSessionEnded)
    return Format(T_("sidecar_thread_link_ended", "This session has ended on {}."), on);
  return DeniedWords(errorId, name);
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
  holder->set_margin_top(12);
  holder->set_margin_bottom(8);
  body_.append(*InColumn(*holder));

  auto links = std::make_shared<ThreadLinks>();
  links->link = [](const std::string& url) {
    // a page of the web alone, in the person's own browser
    if (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0) ext_launch::OpenUri(url);
  };
  links->output = [this](const std::string& key) { ReadOutput(key, 0); };
  links->call = [this](const std::string& callId) -> std::function<bool()> {
    if (callId.empty()) return {};
    const auto* row = list_->rows().FindIf([&callId](const urnet::SidecarThreadRow& held) {
      return held.tool && held.tool->call_id == callId;
    });
    if (!row) return {};
    return [this, key = row->key] { return list_->rows().GoTo(key); };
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

  // what waits there is only read here, so it scrolls in the half that the rows leave
  waitingRoom_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  waitingRoom_.set_propagate_natural_height(true);
  waitingRoom_.set_child(cards_);
  waitingRoom_.set_visible(false);
  waits_.add_css_class("ur-sc-detail");
  waits_.set_xalign(0);
  waits_.set_wrap(true);
  waits_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  waits_.set_visible(false);
  under_.append(waitingRoom_);
  under_.append(link_);
  under_.append(waits_);
  under_.set_margin_top(8);
  under_.set_margin_bottom(12);
  under_.set_visible(false);
  body_.append(*InColumn(under_));
  watched_.onSize = [this] {
    waitingRoom_.set_max_content_height(std::max(watched_.get_height() / 2, LinesHigh(2)));
  };
  SetBody(watched_);
  SetBarAction(MakeButton(ButtonKind::Text,
                          {T_("bot_sessions_leave", "Leave"), [this] { this->context().back(); }}));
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
    output_.reset();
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
  DrawHead(rest);
  DrawWaiting(rest);
  DrawFoot(rest);
  DrawOutput(rest);
}

// What helps, where something here does.
std::optional<Action> RemoteScreen::LinkAction(const std::string& errorId) {
  if (errorId == urnet::SidecarThreadLinkStoppedCredit)
    return Action{T_("compute_add_credit", "Add credit"), [this] { context().open({"T7"}); }};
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
  list_->ShowRead(ReadViewFor(&snapshot, ReadWords{gone, gone, why.empty() ? gone : why}),
                  [this] { Act([](const auto& c) { c.refresh(); }); });
  list_->ShowNote(
      snapshot.older_unavailable ? T_("bot_run_trimmed", "Earlier output isn’t kept here")
      : snapshot.incomplete      ? T_("bot_run_incomplete", "Earlier messages aren’t here yet")
                                 : "");
}

// What waits on the person there, whole, and where it can be answered.
void RemoteScreen::DrawWaiting(const urnet::SidecarThreadSnapshot& snapshot) {
  cards_.Begin();
  for (const auto& row : ValuesOf(snapshot.waiting)) {
    if (row.approval) {
      cards_.Show(*row.approval);
    } else if (row.request && !row.request->closed) {
      cards_.Show(*row.request);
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
  std::string waits;
  for (const auto* list : {&snapshot.steering, &snapshot.follow_up}) {
    for (const std::string& text : ValuesOf(*list)) {
      waits +=
          (waits.empty() ? "" : "\n") + Format(T_("bot_run_waiting_to_go", "Waiting to go: {}"),
                                               InSentence(SanitizeExternalDisplayText(text)));
    }
  }
  SetWords(waits_, waits);
  waits_.set_visible(!waits.empty());
  under_.set_visible(waitingRoom_.get_visible() || !words.empty() || !waits.empty());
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
