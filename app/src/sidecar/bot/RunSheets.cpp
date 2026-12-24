// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunSheets.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

// ---- compacting ------------------------------------------------------------------------

CompactSheet::CompactSheet(Gtk::Widget& over, std::function<void(const std::string&)> compact,
                           std::function<void()> left)
    : LiveSheet(over, T_("bot_run_compact_title", "Compact this session"), std::move(left)) {
  column().append(*(context_ = MakeWords({}, "ur-sc-detail")));
  field_ = Gtk::make_managed<AnswerField>(
      T_("bot_run_compact_focus", "What to keep in focus (optional)"),
      [this](const std::string& text) { focus_ = text; });
  column().append(*field_);
  column().append(
      *MakeWords(T_("bot_run_compact_kept", "The full session is kept."), "ur-sc-detail"));
  column().append(*(
      offline_ = MakeWords(T_("sidecar_state_offline", "Offline. Reconnecting…"), "ur-sc-warned")));
  column().append(failed_);
  SetFoot({T_("bot_run_compact", "Compact"),
           [this, compact = std::move(compact)] { compact(focus_); }});
  act_ = primary();
}

void CompactSheet::Show(const urnet::SidecarBotRunCompact& compact) {
  if (!filled_) {
    filled_ = true;
    focus_ = compact.focus;
    field_->Set(compact.focus);
  }
  std::string context;
  if (compact.state == urnet::SidecarBotCompactEmpty) {
    context = T_("bot_run_compact_nothing", "Nothing to compact");
  } else if (compact.state == urnet::SidecarBotCompactBusy) {
    context = T_("bot_work_working", "Working");
  } else if (compact.context_window > 0) {
    context = Format(T_("bot_run_compact_context", "Context in use: {0} of {1} tokens"),
                     CountText(compact.context_tokens), CountText(compact.context_window));
  }
  SetWords(*context_, context);
  context_->set_visible(!context.empty());
  offline_->set_visible(compact.offline);
  // failed_text, here and below, is the core's own, for a log
  failed_.Show(!compact.failed ? ""
               : compact.failed_id == urnet::SidecarBotFailedNothingToCompact
                   ? BotFailedWords(compact.failed_id)
                   : JoinFacts({T_("bot_run_compact_failed", "The context wasn’t compacted"),
                                BotFailedWords(compact.failed_id)}));
  const bool busy = compact.state == urnet::SidecarBotCompactCompacting;
  field_->set_sensitive(!busy);
  SetButtonBusy(*act_, busy);
  act_->set_sensitive(compact.state == urnet::SidecarBotCompactReady && !compact.offline);
}

// ---- another model --------------------------------------------------------------------------

ModelChangeSheet::ModelChangeSheet(Gtk::Widget& over, std::function<void(int64_t)> confirm,
                                   std::function<void()> left)
    : LiveSheet(over, T_("bot_run_models_title", "Model"), std::move(left)) {
  auto* group = Gtk::make_managed<Group>();
  model_ = Gtk::make_managed<Row>();
  model_->ShowWhole();
  group->Add(*model_);
  column().append(*group);
  column().append(*(reading_ = MakeSkeletonRows(1)));
  column().append(*(cost_ = MakeWords({})));
  column().append(failed_);
  SetFoot({T_("continue_txt", "Continue"),
           [this, confirm = std::move(confirm)] { confirm(version_); }});
  act_ = primary();
}

void ModelChangeSheet::Show(const urnet::SidecarBotRunModelChange& change) {
  version_ = change.version;
  model_->SetTitle(NameOfModel(change.to_model_name, change.to_model));
  model_->SetNote(NameOfModel(change.from_model_name, change.from_model));
  const bool ready = change.state == urnet::SidecarBotModelChangeReady;
  const bool changing = change.state == urnet::SidecarBotModelChangeChanging;
  const bool reading = change.state == urnet::SidecarBotModelChangeReading;
  reading_->set_visible(reading);
  cost_->set_visible(ready || changing);
  if (ready || changing) {
    // each digit of what is charged: the person agrees to it here
    SetWords(
        *cost_,
        Format(T_("compute_tier_switch",
                  "Switching writes {0} tokens for {1}. Reading the current cache "
                  "costs {2}. Cached so far · {3}"),
               CountText(change.context_tokens), MoneyText(change.write_nano_usd, Money::Exact),
               MoneyText(change.read_nano_usd, Money::Exact), PercentText(change.cached_percent)));
  }
  failed_.Show(ready || changing || reading
                   ? ""
                   : JoinFacts({T_("bot_run_model_failed", "The model didn’t change"),
                                change.offline ? T_("bot_agent_status_offline", "Offline")
                                               : BotFailedWords(change.failed_id)}));
  SetButtonBusy(*act_, changing);
  act_->set_sensitive(ready);
}

// ---- a notice ------------------------------------------------------------------------------

NoticeSheet::NoticeSheet(Gtk::Widget& over, const Glib::ustring& title, Actions actions,
                         std::function<void()> left)
    : LiveSheet(over, title, std::move(left)),
      actions_(std::move(actions)),
      text_([this] { actions_.retry(); }) {
  column().append(text_);
  column().append(failed_);
  foot_.set_homogeneous(true);
  later_ = FootButtonOf(foot_, ButtonKind::Secondary, T_("bot_run_not_now", "Not now"), [this] {
    if (onLater_) onLater_();
  });
  const Glib::ustring understand = T_("bot_run_understand", "I understand");
  accept_ = FootButtonOf(foot_, ButtonKind::Primary, understand, [this] {
    if (onAccept_ && isRead()) onAccept_();
  });
  SetFoot(foot_);
}

// Every line whole: this is what the person accepts.
void NoticeText::AddLines(const Glib::ustring& title, const std::vector<std::string>& lines) {
  if (lines.empty()) return;
  auto* heading = MakeSectionTitle(title);
  heading->set_margin_top(8);
  append(*heading);
  auto* group = Gtk::make_managed<Group>();
  for (const std::string& line : lines) {
    auto* words = MakeWords(line, "ur-sc-body", true);
    words->set_valign(Gtk::Align::CENTER);
    group->AddBlock(*words);
  }
  append(*group);
}

NoticeText::NoticeText(std::function<void()> retry)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), retry_(std::move(retry)) {}

void NoticeText::Show(const std::optional<urnet::SidecarDisclosureText>& notice,
                      const std::optional<urnet::SidecarReadState>& read,
                      const Glib::ustring& heading) {
  const bool loading = !notice && read && read->state == urnet::SidecarReadLoading;
  const std::string digest = notice ? nlohmann::json(*notice).dump(
                                          -1, ' ', false, nlohmann::json::error_handler_t::replace)
                             : loading ? "loading"
                                       : "none";
  if (digest == digest_) return;
  digest_ = digest;
  while (auto* child = get_first_child()) remove(*child);
  if (notice) {
    // the label is a word of the notice, and the heading only where no
    // subject is known
    if (!notice->label_text.empty() && heading.raw() != notice->label_text)
      append(*MakeWords(notice->label_text, "ur-sc-detail"));
    append(*MakeWords(notice->summary));
    AddLines(T_("bot_run_exposed", "Could be exposed"), ValuesOf(notice->exposed));
    AddLines(T_("bot_run_private", "Private"), ValuesOf(notice->private_));
    if (!notice->asks_text.empty()) append(*MakeWords(notice->asks_text));
  } else if (loading) {
    append(*MakeSkeletonRows(3));
  } else {
    append(*MakeWords(T_("bot_run_notice_unread", "This notice couldn’t be read here")));
    auto* again = MakeButton(ButtonKind::Text, {T_("retry", "Retry"), retry_});
    again->set_halign(Gtk::Align::START);
    append(*again);
  }
}

void NoticeSheet::Show(const urnet::SidecarRunRequest& request) {
  if (request.disclosure) {
    SetHeading(DisclosureTitle(request.disclosure->id, request.disclosure->label_text));
  }
  text_.Show(request.disclosure, request.disclosure_read, get_title());
  failed_.Show(FailedWords(request.failed_reason));
  onLater_ = [this, key = request.key] { actions_.cancel(key); };
  onAccept_ = [this, shown = request] { actions_.acknowledge(shown); };
  later_->set_sensitive(request.can_cancel && !request.sending);
  SetButtonBusy(*accept_, request.sending);
  SetAccept(*accept_, request.disclosure ? request.key + text_.digest() : "",
            request.disclosure && request.can_answer && !request.sending);
}

// ---- an output -----------------------------------------------------------------------------

OutputSheet::OutputSheet(Gtk::Widget& over, std::function<void(int64_t)> read,
                         std::function<void()> left)
    : LiveSheet(over, T_("bot_run_output", "Output"), std::move(left)) {
  column().append(*(loading_ = MakeSkeletonRows(4)));
  column().append(*(text_ = MakeWords({}, "ur-sc-code", true)));
  column().append(
      *(gone_ = MakeWords(T_("bot_run_gone_invalid", "This part can’t be read."), "ur-sc-detail")));
  foot_.set_homogeneous(true);
  const Glib::ustring start = T_("bot_run_output_start", "From the start");
  first_ = FootButtonOf(foot_, ButtonKind::Secondary, start, [read] { read(0); });
  next_ = FootButtonOf(foot_, ButtonKind::Secondary, T_("next", "Next"),
                       [this, read] { read(nextOffset_); });
  SetFoot(foot_);
}

void OutputSheet::Show(const urnet::SidecarThreadOutput& output) {
  const bool loading = output.state == urnet::SidecarReadLoading;
  const bool shows = output.state == urnet::SidecarReadContent;
  loading_->set_visible(loading);
  text_->set_visible(shows);
  gone_->set_visible(!loading && !shows);
  if (shows) {
    SetWords(*text_, Shown(output.text));
    SetCodeTabs(*text_, output.text);
  }
  nextOffset_ = output.next_offset;
  foot_.set_visible(output.offset > 0 || output.next_offset < output.byte_count);
  first_->set_sensitive(!loading && output.offset > 0);
  next_->set_sensitive(!loading && output.next_offset < output.byte_count);
}

// ---- a time for the deadline -----------------------------------------------------------------

TimeOfDay::TimeOfDay(const Glib::ustring& name)
    : Gtk::Box(Gtk::Orientation::HORIZONTAL, 8),
      hour_(Gtk::Adjustment::create(0, 0, 23)),
      minute_(Gtk::Adjustment::create(0, 0, 59)) {
  EnsureBotCss();
  set_halign(Gtk::Align::CENTER);
  set_direction(Gtk::TextDirection::LTR);
  for (Gtk::SpinButton* spin : {&hour_, &minute_}) {
    spin->signal_output().connect(
        [spin] {
          const int value = spin->get_value_as_int();
          spin->set_text(InOwnDigits((value < 10 ? "0" : "") + std::to_string(value)));
          return true;
        },
        false);
    // typed in any language's digits, which GTK's own reading refuses; what is no hour or
    // minute leaves the one before
    spin->signal_input().connect(
        [spin](double& value) -> int {
          const Glib::ustring text = spin->get_text();
          if (text.empty()) return GTK_INPUT_ERROR;
          value = 0;
          for (const gunichar digit : text) {
            if (!g_unichar_isdigit(digit)) return GTK_INPUT_ERROR;
            value = value * 10 + g_unichar_digit_value(digit);
          }
          return true;
        },
        false);
    spin->add_css_class("ur-bot-time");
    spin->set_orientation(Gtk::Orientation::VERTICAL);
    spin->set_wrap(true);
    // digits of one width are wider than GTK counts them
    spin->set_width_chars(3);
    spin->set_update_policy(Gtk::SpinButton::UpdatePolicy::IF_VALID);
    spin->get_adjustment()->set_step_increment(1);
    kit::SetAccessibleLabel(*spin, name);
  }
  append(hour_);
  auto* colon = Gtk::make_managed<Gtk::Label>(":");
  colon->add_css_class("ur-sc-body");
  append(*colon);
  append(minute_);
}

void TimeOfDay::Set(int hour, int minute) {
  hour_.set_value(hour);
  minute_.set_value(minute);
}

DueSheet::DueSheet(Gtk::Widget& over, int64_t dueMillis, std::function<void(int64_t)> picked,
                   std::function<void()> left)
    : LiveSheet(
          over,
          Format(T_("bot_deadline_datetime", "Date and time ({})"), InSentence(LocalZone().name)),
          std::move(left)),
      time_(T_("programs_time", "Time")) {
  const int64_t now = g_get_real_time() / G_USEC_PER_SEC;
  const auto at = Glib::DateTime::create_now_local(std::max(dueMillis / 1000, now));
  calendar_.select_day(at);
  kit::SetAccessibleLabel(calendar_, T_("programs_date", "Date"));
  calendar_.add_css_class("ur-bot-day");
  if (TextScale() > 1.5) calendar_.add_css_class(TextScale() > 2 ? "larger" : "large");
  column().append(calendar_);
  time_.Set(at.get_hour(), at.get_minute());
  column().append(time_);
  SetFoot({T_("save", "Save"), [this, picked = std::move(picked)] {
             const auto day = calendar_.get_date();
             const auto due = Glib::DateTime::create_local(day.get_year(), day.get_month(),
                                                           day.get_day_of_month(), time_.hour(),
                                                           time_.minute(), 0);
             picked(due.to_unix() * 1000);
             close();
           }});
}

// ---- the next session --------------------------------------------------------------------------

NextSessionSheet::NextSessionSheet(Gtk::Widget& over, Actions actions, std::function<void()> left)
    : LiveSheet(over, T_("bot_run_new_session", "New session"), std::move(left)),
      actions_(std::move(actions)) {
  auto* group = Gtk::make_managed<Group>();
  ways_ = Gtk::make_managed<Row>(T_("amp_parallel", "Parallel attempts"));
  ways_->ShowWhole();
  ways_->SetNote(T_("amp_parallel_line",
                    "For coding, this model tries a few ways at once and keeps the one that "
                    "passes."));
  group->Add(*ways_);
  fallback_ = Gtk::make_managed<Row>(T_("amp_fallback", "Fallback model"));
  fallback_->ShowWhole();
  fallback_->OnPress([this] { actions_.chooseFallback(); });
  group->Add(*fallback_);
  if (actions_.amplifiers) {
    auto* amplifiers = Gtk::make_managed<Row>(T_("amp_title", "Amplifiers: get more from your AI"));
    amplifiers->SetGo();
    amplifiers->OnPress([this] { actions_.amplifiers(); });
    group->Add(*amplifiers);
  }
  column().append(*group);
}

void NextSessionSheet::Show(const urnet::SidecarBotRunNext* next) {
  ways_->SetSwitch(!next || !next->single_attempt,
                   [this](bool on) { actions_.setSingleAttempt(!on); });
  const std::string model = next ? next->fallback : "";
  if (shown_ == model) return;
  shown_ = model;
  const std::string none = T_("none", "None");
  fallback_->SetNote(model.empty() ? none : Shown(model));
  if (model.empty()) {
    fallback_->SetGo();
  } else {
    fallback_->SetAction({none, actions_.dropFallback});
  }
}

}  // namespace urnw::sidecar::bot
