// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/ThreadRow.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/ApprovalParts.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/GrowingText.hpp"
#include "sidecar/bot/RunSecrets.hpp"
#include "sidecar/bot/ThreadText.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/bot/files/FileCard.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

using Value = urnet::SidecarThreadRow;

// What a row of one kind draws. It is used again for the next row of that kind.
class RowPart : public Gtk::Box {
 public:
  RowPart() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {}
  virtual void Show(const Value& row, const std::string& text) = 0;
  // all of the text, whose end is new
  virtual void ShowText(const std::string& text) { (void)text; }

 protected:
  void Clear() {
    while (auto* child = get_first_child()) remove(*child);
  }
};

namespace {

constexpr int kFoldedLines = 3;
constexpr int kToggle = 32;
constexpr int kLine = 20;
constexpr int64_t kShownMillis = 1000;  // a quicker call shows no time

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// Redact, in the menu of each of its labels, while the page can.
void OfferRedactOn(GrowingText& text, ThreadLinks& links) {
  if (!links.redact) return;
  text.onLabel = [weak = links.weak_from_this()](Gtk::Label& label) {
    OfferRedact(label, [weak] {
      const auto held = weak.lock();
      return held && held->redact ? held->redact() : nullptr;
    });
  };
}

// The person's own words stand out by their mark and weight; a program's or another
// agent's say what they are by standing back, and a teammate's by the name over them.
// Use columns both here and on ThreadRow. A horizontal box asks how wide the
// words would be at many different heights. With one box inside another, that
// lays out a long message dozens of times before its first frame.
class PromptPart : public RowPart {
 public:
  explicit PromptPart(ThreadLinks& links) : links_(links) {
    line_.set_column_spacing(8);
    mark_.set_valign(Gtk::Align::START);
    for (const char* style : {"ur-sc-body", "ur-bot-mark"}) mark_.add_css_class(style);
    kit::MarkDecorative(mark_);
    line_.attach(mark_, 0, 0);
    append(line_);
  }
  void Show(const Value& row, const std::string& text) override {
    // the same place for text that goes on, without the mark
    mark_.set_text("›");
    mark_.set_opacity(row.continues ? 0 : 1);
    const std::string from = !row.is_guest || row.continues ? std::string()
                             : row.guest_name.empty()
                                 ? std::string(T_("agent_access_from_teammate", "From a teammate"))
                                 : Format(T_("agent_access_from", "From {}"),
                                          InSentence(SanitizeExternalDisplayText(row.guest_name)));
    if (!from_ && !from.empty()) prepend(*(from_ = MakeWords({}, "ur-sc-detail")));
    if (from_) {
      from_->set_text(from);
      from_->set_visible(!from.empty());
    }
    if (!text_ || person_ != row.person) {
      if (text_) line_.remove(*text_);
      person_ = row.person;
      text_ = Gtk::make_managed<GrowingText>(
          std::vector<std::string>{"ur-sc-body", row.person ? "ur-bot-person" : "ur-bot-muted"});
      text_->set_hexpand(true);
      OfferRedactOn(*text_, links_);
      line_.attach(*text_, 1, 0);
    }
    text_->SetWriting(row.writing);
    text_->Set(text);
  }
  void ShowText(const std::string& text) override { text_->Set(text); }

 private:
  ThreadLinks& links_;
  Gtk::Label* from_ = nullptr;  // the teammate who wrote it, for one that did
  Gtk::Grid line_;
  Gtk::Label mark_;
  GrowingText* text_ = nullptr;
  bool person_ = false;
};

class AnswerPart : public RowPart {
 public:
  explicit AnswerPart(ThreadLinks& links) : links_(links) {
    set_spacing(8);
    OfferRedactOn(text_, links);
    append(text_);
    files_.set_visible(false);
    append(files_);
  }
  void Show(const Value& row, const std::string& text) override {
    const bool waits = text.empty() && row.writing;
    if (waits && !working_) {
      append(*(working_ = MakeStatus(Dot::Working, T_("bot_work_working", "Working"))));
    }
    if (working_) working_->set_visible(waits);
    text_.set_visible(!waits);
    text_.SetWriting(row.writing);
    text_.Set(text);
    *showing_ += 1;
    // one that still grows names nothing yet
    ShowFiles(row.writing ? std::string() : text);
  }
  void ShowText(const std::string& text) override {
    if (working_) working_->set_visible(false);
    text_.set_visible(true);
    text_.Set(text);
  }

 private:
  void ShowFiles(const std::string& text) {
    static const ThreadLinks::Files none;
    const ThreadLinks::Files* named = nullptr;
    if (links_.files && !text.empty()) {
      named = links_.files(
          text, [this, text, showing = *showing_, now = std::weak_ptr<int64_t>(showing_)] {
            // the row may show another answer by now, or none
            const auto held = now.lock();
            if (held && *held == showing) ShowFiles(text);
          });
    }
    if (!named) named = &none;
    std::string shown;
    for (const auto& file : *named) {
      shown += file.path + "\n";
      if (file.card) {
        shown += file.card->preview + "\n" + file.card->writer + "\n" +
                 std::to_string(file.card->changed_at_millis) + "\n" + file.card->read_only + "\n" +
                 std::to_string(ValuesOf(file.card->draft_ids).size()) + "\n";
      }
    }
    if (shown == shown_) return;
    shown_ = shown;
    files_.Clear();
    for (const auto& file : *named) {
      auto open = [this, path = file.path] {
        if (links_.openFile) links_.openFile(path);
      };
      if (file.card) {
        FileCard::Acts acts;
        acts.open = open;
        files_.AddBlock(*Gtk::make_managed<FileCard>(*file.card, false, true, acts));
        continue;
      }
      auto* row = Gtk::make_managed<Row>(Shown(file.path));
      row->ShowWhole();
      row->SetGo();
      row->OnPress(open);
      files_.Add(*row);
    }
    files_.set_visible(!named->empty());
  }

  ThreadLinks& links_;
  GrowingText text_{{"ur-sc-body"}};
  Gtk::Widget* working_ = nullptr;
  Group files_;
  std::string shown_;  // the files that show
  const std::shared_ptr<int64_t> showing_ = std::make_shared<int64_t>(0);
};

// A row that shows a part of itself until it is unfolded: by a press on what it shows
// or by the button at its head, which says which way it goes.
class FoldingPart : public RowPart {
 protected:
  explicit FoldingPart(ThreadLinks& links) : links_(links) {
    toggle_ = MakeIconButton("pan-down-symbolic", T_("bot_run_show_more", "Show more"),
                             [this] { Toggle(); });
    toggle_->set_valign(Gtk::Align::START);
  }
  virtual void Draw() = 0;

  bool open() const { return links_.unfolded.count(key_) > 0; }
  void SetKey(const std::string& key) { key_ = key; }
  void SetFolds(bool folds) {
    folds_ = folds;
    toggle_->set_visible(folds);
    toggle_->set_icon_name(open() ? "pan-up-symbolic" : "pan-down-symbolic");
    const Glib::ustring name =
        open() ? T_("bot_run_show_less", "Show less") : T_("bot_run_show_more", "Show more");
    toggle_->set_tooltip_text(name);
    kit::SetAccessibleLabel(*toggle_, name);
    gtk_accessible_update_state(GTK_ACCESSIBLE(toggle_->gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                                open() ? TRUE : FALSE, -1);
  }
  // what is pressed to unfold it, for the pointer
  void TogglesFrom(Gtk::Widget& widget) {
    auto press = Gtk::GestureClick::create();
    press->signal_released().connect([this](int count, double, double) {
      if (count == 1 && folds_) Toggle();
    });
    widget.add_controller(press);
  }
  Gtk::Button& toggle() { return *toggle_; }

  ThreadLinks& links_;
  std::string key_;

 private:
  void Toggle() {
    if (links_.unfolded.erase(key_) == 0) links_.unfolded.insert(key_);
    Draw();
  }

  Gtk::Button* toggle_ = nullptr;
  bool folds_ = false;
};

// What the model thought: its last lines while it writes, its first ones after, and
// the rest when it is asked for.
class ThinkingPart : public FoldingPart {
 public:
  explicit ThinkingPart(ThreadLinks& links) : FoldingPart(links) {
    OfferRedactOn(whole_, links);
    title_.set_text(T_("bot_run_thinking", "Thinking"));
    title_.add_css_class("ur-sc-detail");
    title_.set_xalign(0);
    title_.set_hexpand(true);
    head_.append(title_);
    head_.append(toggle());
    append(head_);
    folded_ = MakeWords({}, "ur-sc-detail");
    folded_->add_css_class("ur-bot-faint");
    append(*folded_);
    append(whole_);
    TogglesFrom(head_);
    TogglesFrom(*folded_);
  }
  void Show(const Value& row, const std::string& text) override {
    SetKey(row.key);
    continues_ = row.continues;
    writing_ = row.writing;
    whole_.SetWriting(writing_);
    ShowText(text);
  }
  void ShowText(const std::string& text) override {
    text_ = text;
    Draw();
  }

 protected:
  void Draw() override {
    const auto folded = FoldLines(text_, kFoldedLines, writing_);
    SetFolds(folded.has_value());
    title_.set_opacity(continues_ ? 0 : 1);
    head_.set_visible(!continues_ || folded);
    const bool all = open() || !folded;
    folded_->set_visible(!all);
    whole_.set_visible(all);
    if (all) {
      whole_.Set(text_);
    } else {
      SetWords(*folded_, Shown(*folded));
    }
  }

 private:
  Gtk::Box head_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label title_;
  Gtk::Label* folded_ = nullptr;
  GrowingText whole_{{"ur-sc-detail", "ur-bot-faint"}};
  std::string text_;
  bool continues_ = false;
  bool writing_ = false;
};

std::string OutcomeWords(const std::string& outcome) {
  if (outcome == "ran") return T_("bot_run_approved", "Approved");
  if (outcome == "changed")
    return T_("bot_run_approval_changed", "What this does changed, so it asks again.");
  if (outcome == "refused" || outcome == "denied") return T_("bot_run_denied", "Denied");
  return T_("bot_run_approval_closed", "No longer waiting");
}

// What a call waits for, or was refused for want of; "" for none that this app knows.
// `device` is the one that runs it, "" for this one.
std::string NeedsWords(const urnet::SidecarThreadToolView& tool, const std::string& device) {
  const std::string& needs = tool.needs;
  if (needs == urnet::SidecarThreadNeedsApproval)
    return T_("bot_run_needs_approval", "Waits for your approval.");
  if (needs == urnet::SidecarThreadNeedsPrivateInput && !device.empty())
    return Format(T_("bot_run_needs_private_input_on",
                     "Waits until you enter something private on {}."),
                  InSentence(Shown(device)));
  if (needs == urnet::SidecarThreadNeedsPrivateInput)
    return T_("bot_run_needs_private_input",
              "Waits until you enter "
              "something private.");
  if (needs == urnet::SidecarThreadNeedsPrivateInputNotHere)
    return T_("bot_run_needs_private_input_not_here",
              "The agent needed something private from you, and the device it runs on can’t ask "
              "for it safely.");
  if (needs == urnet::SidecarThreadNeedsFile)
    return Format(T_("bot_run_needs_file", "Waits until you finish editing {}."),
                  InSentence(tool.needs_of));
  if (needs == urnet::SidecarThreadNeedsDisclosure)
    return T_("bot_run_needs_disclosure",
              "Waits until you have read a "
              "disclosure.");
  if (needs == urnet::SidecarThreadNeedsConnection)
    return T_("bot_run_needs_connection",
              "Waits until you connect a "
              "service.");
  if (needs == urnet::SidecarThreadNeedsConfirmation)
    return T_("bot_run_needs_confirmation", "Waits for your confirmation.");
  return {};
}

// How long a run waited, by what for: a sentence of its own for each cause.
std::string WaitedWords(const std::string& cause, const std::string& time) {
  if (cause == "person") return Format(T_("bot_waited_person", "Waited {} for you"), time);
  if (cause == "approval")
    return Format(T_("bot_waited_approval", "Waited {} for an approval"), time);
  if (cause == "job") return Format(T_("bot_waited_job", "Waited {} for a command"), time);
  if (cause == "agent") return Format(T_("bot_waited_agent", "Waited {} for another agent"), time);
  if (cause == "provider")
    return Format(T_("bot_waited_provider", "Waited {} for a model or service"), time);
  if (cause == "store") return Format(T_("bot_waited_store", "Waited {} for storage"), time);
  if (cause == "session")
    return Format(T_("bot_waited_session", "Waited {} for another session"), time);
  if (cause == "device") return Format(T_("bot_waited_device", "Waited {} for a device"), time);
  if (cause == "key") return Format(T_("bot_waited_key", "Waited {} for other work"), time);
  if (cause == "host") return Format(T_("bot_waited_host", "Waited {} for a busy computer"), time);
  return Format(T_("bot_waited_other", "Waited {}"), time);
}

// Words on one line, whole: what stands beside them gives way.
void KeepOneLine(Gtk::Widget& part) {
  if (auto* label = dynamic_cast<Gtk::Label*>(&part)) label->set_wrap(false);
  for (auto* child = part.get_first_child(); child; child = child->get_next_sibling()) {
    KeepOneLine(*child);
  }
}

// A call's name, what it was called with and how it stands; under that the end of its
// output, or what an edit changed.
class ToolPart : public FoldingPart {
 public:
  explicit ToolPart(ThreadLinks& links) : FoldingPart(links) {
    OfferRedactOn(whole_, links);
    name_.add_css_class("ur-sc-code");
    name_.add_css_class("ur-bot-name");
    name_.set_valign(Gtk::Align::START);
    summary_.add_css_class("ur-sc-code");
    summary_.set_xalign(0);
    summary_.set_hexpand(true);
    summary_.set_valign(Gtk::Align::START);
    summary_.set_wrap(true);
    summary_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
    state_.set_valign(Gtk::Align::START);
    // one line stands in the middle of the button beside it, and more go on under it
    const int over = std::max(0, static_cast<int>(kToggle - kLine * TextScale()) / 2);
    for (Gtk::Widget* part : std::initializer_list<Gtk::Widget*>{&name_, &summary_, &state_}) {
      part->set_margin_top(over);
      head_.append(*part);
    }
    head_.append(toggle());
    for (Gtk::Label* label : {&inbox_, &letter_}) {
      label->add_css_class("ur-sc-code");
      label->set_xalign(0);
      label->set_wrap(true);
      label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
      mail_.append(*label);
    }
    inbox_.add_css_class("ur-bot-faint");
    line_ = MakeWords({}, "ur-sc-detail");
    folded_ = MakeWords({}, "ur-sc-code");
    folded_->add_css_class("ur-bot-muted");
    for (Gtk::Widget* part : std::initializer_list<Gtk::Widget*>{
             &head_, &mail_, line_, &notAdded_, &diff_, folded_, &whole_}) {
      column_.append(*part);
    }
    stopping_.set_text(T_("run_act_stopping", "Stopping…"));
    stopping_.add_css_class("ur-sc-detail");
    stopping_.set_xalign(0);
    stopJob_ = MakeButton(ButtonKind::Text, {T_("run_act_stop_job", "Stop this job"), [this] {
                            if (!links_.job) return;
                            if (const auto job = links_.job(tool_.job_id); job.stop) job.stop();
                          }});
    stopJob_->set_halign(Gtk::Align::START);
    column_.append(stopping_);
    column_.append(*stopJob_);
    card_.AddBlock(column_);
    append(card_);
    TogglesFrom(head_);
    TogglesFrom(*folded_);
  }

  void Show(const Value& row, const std::string& text) override {
    SetKey(row.key);
    tool_ = *row.tool;
    text_ = text;
    SetWords(name_, Shown(tool_.name));
    // a mail that was read stands by its inbox, its sender and its subject, not by its id
    const std::string summary = tool_.mail ? std::string() : Shown(tool_.summary);
    SetWords(summary_, summary);
    summary_.set_tooltip_text(summary);
    ShowMail();
    ShowState();
    const std::string changed = tool_.diff
                                    ? "+" + CountText(tool_.diff->added_count) + " \u2212" +
                                          CountText(tool_.diff->removed_count)
                                    : "";
    const bool parked = tool_.state == urnet::SidecarThreadToolParked;
    kit::SetTextOrCollapse(
        *line_,
        JoinFacts({changed, NeedsWords(tool_, links_.device),
                   parked ? T_("bot_run_carries_on", "The agent is carrying on meanwhile.") : "",
                   tool_.parked_outcome.empty() ? "" : OutcomeWords(tool_.parked_outcome)}));
    whole_.SetWriting(tool_.state == urnet::SidecarThreadToolRunning);
    ShowJob();
    ShowNotAdded();
    ShowSearch();
    Draw();
  }
  void ShowText(const std::string& text) override {
    text_ = text;
    ShowOutput();
  }

 protected:
  void Draw() override {
    summary_.set_lines(open() ? -1 : 1);
    summary_.set_ellipsize(open() ? Pango::EllipsizeMode::NONE : Pango::EllipsizeMode::END);
    ShowDiff();
    ShowOutput();
    ShowAll();
  }

 private:
  void ShowState() {
    std::string id = tool_.state;
    const bool timed =
        tool_.state == urnet::SidecarThreadToolDone && tool_.duration_millis >= kShownMillis;
    if (timed) id += std::to_string(tool_.duration_millis);
    if (stateId_ == id) return;  // the dot goes on with its pulse
    stateId_ = id;
    while (auto* child = state_.get_first_child()) state_.remove(*child);
    if (tool_.state == urnet::SidecarThreadToolRunning) {
      state_.append(*MakeStatus(Dot::Working, T_("bot_run_tool_running", "Running")));
    } else if (tool_.state == urnet::SidecarThreadToolFailed) {
      state_.append(*MakeWords(T_("bot_run_tool_failed", "Failed"), "ur-sc-error"));
    } else if (timed) {
      gchar* seconds = g_strdup_printf("%.1f", static_cast<double>(tool_.duration_millis) / 1000);
      state_.append(
          *MakeWords(Format(T_("bot_run_duration", "{} s"), InOwnDigits(seconds)), "ur-sc-detail"));
      g_free(seconds);
    } else if (tool_.state != urnet::SidecarThreadToolDone) {
      state_.append(*MakeChip(
          tool_.state == urnet::SidecarThreadToolBackground
              ? T_("bot_run_tool_background", "In the background")
          : tool_.state == urnet::SidecarThreadToolQueued ? T_("attached_queued", "Queued")
          : tool_.state == urnet::SidecarThreadToolParked ? T_("bot_wait_parked", "Parked")
                                                          : T_("bot_run_stopped", "Stopped")));
    }
    KeepOneLine(state_);
  }

  void ShowMail() {
    mail_.set_visible(tool_.mail.has_value());
    if (!tool_.mail) return;
    const std::string inbox = Shown(tool_.mail->address);
    kit::SetTextOrCollapse(inbox_, inbox.empty() ? inbox : "ur://mail/" + inbox);
    kit::SetTextOrCollapse(letter_,
                           JoinFacts({Shown(tool_.mail->sender), Shown(tool_.mail->subject)}));
  }

  // The events that the agent proposed and no linked calendar took: the call ended well, so
  // nothing else in the row says that they weren't added. Each has a card with which the
  // person adds it by hand.
  void ShowNotAdded() {
    const std::string offer =
        tool_.calendar_not_added && links_.offers ? tool_.calendar_not_added->offer : std::string();
    // its cards stay as they are while the row does: they follow their own controller
    if (!offer.empty() && offer == offer_) return;
    offer_ = offer;
    while (auto* child = notAdded_.get_first_child()) notAdded_.remove(*child);
    notAdded_.set_visible(tool_.calendar_not_added.has_value());
    if (!tool_.calendar_not_added) return;
    const auto say = [this](const std::string& text, const char* css) {
      notAdded_.append(*MakeWords(text, css));
    };
    say(T_("calendar_not_added",
           "URnetwork didn’t add this to your calendar. No linked calendar allowed it."),
        "ur-sc-body");
    const std::vector<std::string> titles = ValuesOf(tool_.calendar_not_added->titles);
    if (!offer.empty()) {
      notAdded_.append(*links_.offers(offer));
    } else if (!titles.empty()) {
      const size_t shown = std::min<size_t>(titles.size(), 3);
      say(T_("calendar_not_added_proposed", "The agent proposed"), "ur-sc-detail");
      for (size_t i = 0; i < shown; ++i) say(Shown(titles[i]), "ur-sc-body");
      const int64_t more = tool_.calendar_not_added->count - static_cast<int64_t>(shown);
      if (more > 0)
        say(Format(TN_("bridge_holds_more", "{} more", "{} more", more), CountText(more)),
            "ur-sc-detail");
    }
    if (!links_.calendars) return;
    auto* open = MakeButton(ButtonKind::Secondary, {T_("calendar_links_title", "Calendars"),
                                                    [this] { links_.calendars(); }});
    open->set_halign(Gtk::Align::START);
    open->set_margin_top(4);
    notAdded_.append(*open);
  }

  // Lines beside each other of one kind are one label, in their colour.
  void ShowDiff() {
    while (auto* child = diff_.get_first_child()) diff_.remove(*child);
    diff_.set_visible(tool_.diff.has_value());
    if (!tool_.diff) return;
    const auto& lines = ValuesOf(tool_.diff->lines);
    const size_t count = open() ? lines.size() : std::min<size_t>(lines.size(), kFoldedLines);
    for (size_t i = 0; i < count;) {
      std::string text;
      const auto& first = lines[i];
      size_t next = i;
      for (;
           next < count && lines[next].added == first.added && lines[next].removed == first.removed;
           ++next) {
        if (next > i) text += '\n';
        text += lines[next].text;
      }
      auto* label = MakeWords(Shown(text), "ur-sc-code", open());
      SetCodeTabs(*label, text);
      label->add_css_class(first.added     ? "ur-bot-added"
                           : first.removed ? "ur-bot-removed"
                                           : "ur-bot-muted");
      diff_.append(*label);
      i = next;
    }
    if (open() && tool_.diff->omitted_line_count > 0) {
      auto* more = MakeWords("…", "ur-sc-code");
      more->add_css_class("ur-bot-faint");
      diff_.append(*more);
    }
    SetFolds(lines.size() > kFoldedLines);
  }

  void ShowOutput() {
    // the core's own sentence for what is said in the app's words above
    const bool refused = tool_.needs == urnet::SidecarThreadNeedsPrivateInputNotHere;
    const bool shows = !tool_.diff && !tool_.search && !refused && !WithoutEnd(text_).empty();
    const auto folded = shows ? FoldLines(text_, kFoldedLines, true) : std::nullopt;
    if (!tool_.diff) SetFolds(folded.has_value());
    const bool all = open() || !folded;
    folded_->set_visible(shows && !all);
    whole_.set_visible(shows && all);
    if (!shows) return;
    if (all) {
      whole_.Set(text_);
    } else {
      SetWords(*folded_, Shown(*folded));
      SetCodeTabs(*folded_, *folded);
    }
  }

  // Who searched, and who can read what was looked for. What it found shows only under the
  // words the person accepted it with: the page of the tiers, or the search's own.
  void ShowSearch() {
    for (Gtk::Widget* row : found_) card_.remove(*row);
    found_.clear();
    if (!tool_.search) return;
    const auto& search = *tool_.search;
    if (!search.provider_name.empty()) {
      auto* who = Gtk::make_managed<Row>(Shown(search.provider_name));
      SetTier(*who, search.tier_id);
      Found(*who);
      // another company may have read it before: said always, whatever else is folded or shown
      for (const auto& passed : ValuesOf(search.passed_over))
        Tell(SearchPassedWords(passed, search.provider_name));
    }
    const auto disclosure = links_.disclosure && !search.disclosure_id.empty()
                                ? links_.disclosure(search.disclosure_id)
                                : std::nullopt;
    if (!disclosure && !search.disclosure_id.empty() && links_.readDisclosure)
      links_.readDisclosure(search.disclosure_id);
    if (!disclosure && !TierPill(search.tier_id)) return;
    for (const auto& result : ValuesOf(search.results)) {
      auto* row = Gtk::make_managed<Row>(Shown(result.title.empty() ? result.url : result.title));
      std::string note = Shown(result.site);
      if (!result.excerpt.empty()) note += (note.empty() ? "" : "\n") + Shown(result.excerpt);
      row->SetNote(note);
      row->SetNoteLines(3);
      if (!result.url.empty() && links_.link) {
        row->SetGo();
        row->OnPress([this, url = result.url] { links_.link(url); });
      }
      Found(*row);
    }
    const std::string said = JoinFacts(
        {disclosure.value_or(""), search.nano_usd > 0 ? PriceText(search.nano_usd) : ""});
    if (!said.empty()) Tell(said);
  }
  // Small text on the card, whole.
  void Tell(const std::string& said) {
    auto* note = Gtk::make_managed<Gtk::ListBoxRow>();
    auto* words = MakeNote(said);
    words->set_margin_top(8);
    words->set_margin_bottom(8);
    note->set_child(*words);
    note->set_activatable(false);
    note->set_focusable(false);
    Found(*note);
  }
  void Found(Gtk::ListBoxRow& row) {
    card_.append(row);
    found_.push_back(&row);
  }

  // A job that waits or runs in the background. The run itself goes on without it.
  void ShowJob() {
    const bool runs = tool_.state == urnet::SidecarThreadToolQueued ||
                      tool_.state == urnet::SidecarThreadToolBackground;
    const ThreadLinks::Job job = runs && !tool_.job_id.empty() && links_.job
                                     ? links_.job(tool_.job_id)
                                     : ThreadLinks::Job{};
    stopping_.set_visible(job.stopping);
    stopJob_->set_visible(!job.stopping && job.stop);
  }

  // The whole of an output that was cut, on a page of its own.
  void ShowAll() {
    const bool more =
        open() && tool_.can_read_output && tool_.omitted_line_count > 0 && links_.output;
    if (all_ && !more) {
      card_.remove(*all_);
      all_ = nullptr;
    }
    if (!more || all_) return;
    all_ = Gtk::make_managed<Row>(T_("bot_agents_show_all", "Show all"));
    all_->SetGo();
    all_->OnPress([this] { links_.output(key_); });
    card_.Add(*all_);
  }

  Group card_;
  Gtk::Box column_{Gtk::Orientation::VERTICAL, 4};
  Gtk::Box head_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label name_;
  Gtk::Label summary_;
  Gtk::Box state_{Gtk::Orientation::HORIZONTAL, 0};
  std::string stateId_ = "none yet";
  Gtk::Label stopping_;
  Gtk::Button* stopJob_ = nullptr;
  Gtk::Box mail_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box notAdded_{Gtk::Orientation::VERTICAL, 4};
  std::string offer_;  // whose cards stand in it
  Gtk::Label inbox_;
  Gtk::Label letter_;
  Gtk::Label* line_ = nullptr;
  Gtk::Box diff_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Label* folded_ = nullptr;
  GrowingText whole_{{"ur-sc-code", "ur-bot-muted"}};
  std::vector<Gtk::ListBoxRow*> found_;
  Row* all_ = nullptr;
  urnet::SidecarThreadToolView tool_;
  std::string text_;
};

// ---- what the run says of itself ---------------------------------------------------

std::string GoneWords(const Value& row) {
  const std::string& gone = row.gone;
  if (gone == urnet::SidecarThreadGoneHidden && !row.gone_device.empty()) {
    return Format(T_("thread_gone_hidden",
                     "Erased by {}, not checked. The text is hidden, not deleted."),
                  Shown(row.gone_device));
  }
  if (gone == urnet::SidecarThreadGoneErased)
    return T_("bot_run_gone_erased", "This part was erased.");
  if (gone == urnet::SidecarThreadGoneExpired)
    return T_("bot_run_gone_expired", "This part isn’t kept any more.");
  if (gone == urnet::SidecarThreadGoneAway)
    return T_("bot_run_gone_away",
              "This part is on a device that can’t be "
              "reached now.");
  return T_("bot_run_gone_invalid", "This part can’t be read.");
}

// A line this build has no words for shows nothing: a newer sidecar's, whose meaning
// isn't known here.
std::string LineWords(const urnet::SidecarThreadLineView& line) {
  const std::string text = Shown(line.text);
  const std::string& what = line.what;
  if (what == urnet::SidecarThreadLinePickWarning) return text;
  if (what == urnet::SidecarThreadLinePlanCut) {
    return Format(T_("bot_deadline_cut", "{} moved to later"), InSentence(line.text));
  }
  if (what == urnet::SidecarThreadLineCompacting)
    return T_("bot_run_compacting", "Compacting the context…");
  if (what == urnet::SidecarThreadLineCompacted) {
    return Format(T_("bot_run_compacted", "Context compacted from {0} to about {1} tokens"),
                  CountText(line.first), CountText(line.second));
  }
  if (what == urnet::SidecarThreadLineCompactFailed)
    return T_("bot_run_compact_failed", "The context wasn’t compacted");
  if (what == urnet::SidecarThreadLineAborted) return T_("bot_run_stopped", "Stopped");
  if (what == urnet::SidecarThreadLineProblem)
    return T_("bot_run_problem_reported", "Problem reported");
  if (what == urnet::SidecarThreadLineWaited) {
    return WaitedWords(line.wait_cause, WaitText(line.first));
  }
  if (what == urnet::SidecarThreadLineFailed)
    return T_("bot_run_run_failed", "The run ended on an error");
  if (what == urnet::SidecarThreadLineRetrying) {
    return Format(T_("bot_run_retrying", "Trying again: {0} of {1}"), line.first, line.second);
  }
  if (what == urnet::SidecarThreadLineSpawned) {
    // where it runs, if that is elsewhere
    return line.detail.empty()
               ? Format(T_("bot_run_spawned", "Started {}"), InSentence(line.text))
               : Format(T_("bot_run_spawned_on", "Started {0} on {1}"), InSentence(line.text),
                        InSentence(Shown(line.detail)));
  }
  if (what == urnet::SidecarThreadLineExited) {
    return Format(T_("bot_run_exited", "{} finished"), InSentence(line.text));
  }
  if (what == urnet::SidecarThreadLinePlanLimit) {
    return Format(T_("plan_limit_title", "Your {} plan reached its limit"), InSentence(line.text));
  }
  if (what == urnet::SidecarThreadLineNotesNotStored) {
    return line.detail == urnet::SidecarThreadNotesNotRead
               ? T_("bot_run_notes_not_read",
                    "Some notes from this run weren’t saved. Memory took too long to read.")
               : T_("bot_run_notes_unavailable",
                    "Some notes from this run weren’t saved. Memory couldn’t be reached.");
  }
  if (what == urnet::SidecarThreadLineEnded)
    return T_("bot_run_ended",
              "This session ended when the app went to "
              "the background. A new message starts a "
              "new one.");
  return {};
}

// The rows that don't change once they are there, drawn anew where one does.
class SaidPart : public RowPart {
 public:
  explicit SaidPart(ThreadLinks& links) : links_(links) {}

  void Show(const Value& row, const std::string&) override {
    Clear();
    if (!row.gone.empty()) {
      append(*MakeWords(GoneWords(row), "ur-sc-detail"));
      OfferReview(row);
    } else if (row.status) {
      ShowStatus(*row.status);
    } else if (row.approval) {
      ShowApproval(*row.approval);
    } else if (row.request) {
      set_spacing(4);
      append(*MakeOutside(
          JoinFacts({row.request->title,
                     row.request->closed ? T_("bot_run_request_answered", "Answered") : ""}),
          "ur-sc-detail"));
      if (!row.request->message.empty()) Faint(row.request->message, "ur-sc-detail");
    } else if (row.plan) {
      ShowPlan(*row.plan);
    } else if (row.review) {
      ShowReview(*row.review);
    } else if (row.line) {
      ShowLine(*row.line, row.untrusted);
    }
  }

 private:
  // What a removed device erased is hidden, not gone: its sheet has both answers.
  void OfferReview(const Value& row) {
    if (row.gone != urnet::SidecarThreadGoneHidden || !links_.review || row.entry_ids.empty() ||
        row.continues)
      return;
    auto* review = MakeButton(
        ButtonKind::Text,
        {T_("thread_gone_hidden_review", "Review"),
         [weak = links_.weak_from_this(), entries = row.entry_ids] {
           const auto links = weak.lock();
           if (links && links->review) links->review(entries);
         }});
    review->set_halign(Gtk::Align::START);
    append(*review);
  }

  void Faint(const std::string& text, const char* style) {
    auto* label = MakeOutside(text, style);
    label->add_css_class("ur-bot-faint");
    append(*label);
  }

  // After each answer: its model and who could read what it was given, what it cost and
  // what the run did.
  void ShowStatus(const urnet::SidecarThreadStatusView& status) {
    const auto pill = TierPill(status.tier_id);
    const std::string model = NameOfModel(status.model_name, status.model);
    const std::string words = JoinFacts({
        pill ? std::string() : model,
        pill ? std::string() : ModelSeenWords(status.label),
        status.nano_usd > 0
            ? Format(T_("bot_run_cost_answer", "this answer {}"), PriceText(status.nano_usd))
            : "",
        status.run_nano_usd > 0
            ? Format(T_("bot_run_cost_run", "this run {}"), PriceText(status.run_nano_usd))
            : "",
        status.mentor_count > 0 ? Format(T_("amp_mentor_count", "Mentor × {}"), status.mentor_count)
                                : "",
        status.mentor_nano_usd > 0 ? PriceText(status.mentor_nano_usd) : "",
        status.attempt > 1 ? Format(T_("amp_attempt", "Attempt {}"), status.attempt) : "",
    });
    auto* label = MakeWords(words, "ur-sc-detail");
    label->add_css_class("ur-bot-faint");
    label->set_visible(!words.empty());
    if (!pill) {
      append(*label);
      return;
    }
    auto* line = Gtk::make_managed<WrapBox>();
    if (!model.empty()) {
      auto* name = MakeWords(model, "ur-sc-detail");
      name->add_css_class("ur-bot-faint");
      line->Append(*name);
    }
    line->Append(*MakeTold(*pill, JoinFacts({Shown(status.provider_name),
                                             Shown(status.holder_text),
                                             ModelSeenWords(status.label)})));
    line->Append(*label);
    append(*line);
  }

  // A pill that a press tells more of: who ran the model, and on whose machine.
  static Gtk::Widget* MakeTold(const Pill& pill, const std::string& more) {
    if (more.empty()) return MakePill(pill);
    auto* words = MakeWords(more, "ur-sc-body", true);
    words->set_max_width_chars(40);
    auto* told = Gtk::make_managed<Gtk::Popover>();
    told->set_child(*words);
    auto* button = Gtk::make_managed<Gtk::MenuButton>();
    button->add_css_class("ur-bot-told");
    button->set_child(*MakePill(pill));
    button->set_popover(*told);
    button->set_valign(Gtk::Align::CENTER);
    kit::SetAccessibleLabel(
        *button, JoinFacts({pill.text.raw(), T_("model_tiers_see", "See who can read it")}));
    return button;
  }

  // One that was decided, at the place it was asked. The ones that wait stand over the
  // composer.
  void ShowApproval(const urnet::SidecarThreadApprovalView& approval) {
    set_spacing(4);
    const std::string outcome = approval.changed               ? T_("bot_run_approval_changed",
                                                                    "What this does changed, so "
                                                                    "it asks again.")
                                : approval.automatic           ? T_("bot_run_approved_auto",
                                                                    "Approved automatically by "
                                                                    "this device’s check")
                                : approval.state == "approved" ? T_("bot_run_approved", "Approved")
                                : approval.state == "denied"   ? T_("bot_run_denied", "Denied")
                                : approval.state.empty() && approval.answer_unsent
                                    ? T_("bot_run_approval_unsent",
                                         "You answered, but your answer hasn’t been sent yet")
                                : approval.state.empty()
                                    ? T_("bot_run_approval_title", "Approval needed")
                                    : T_("bot_run_approval_closed", "No longer waiting");
    append(*MakeWords(JoinFacts({outcome, Shown(approval.note)}), "ur-sc-detail"));
    if (approval.tainted)
      append(*MakeWords(T_("private_outside",
                           "This run read outside content. Check the "
                           "destination."),
                        "ur-sc-warned"));
    if (const auto parts = PartsOf(approval)) {
      if (!parts->name.empty()) append(*MakeWords(parts->name, "ur-sc-body", true));
      auto* box = Gtk::make_managed<ApprovalPartsBox>();
      box->Show(parts);
      append(*box);
      if (approval.shortened) Faint("…", "ur-sc-code");
      return;
    }
    // it was decided on, so its lines read as they did then
    auto* text = Gtk::make_managed<CodeText>(Shown(approval.text));
    text->label().add_css_class("ur-bot-muted");
    text->set_margin_start(CodeText::kMargin);
    text->set_margin_end(CodeText::kMargin);
    append(*text);
    if (approval.shortened) Faint("…", "ur-sc-code");
  }

  // What changed in the plan, which opens it.
  void ShowPlan(const urnet::SidecarThreadPlanView& plan) {
    auto* card = Gtk::make_managed<Group>();
    auto* head =
        Gtk::make_managed<Row>(plan.new_goal && !plan.goal.empty()
                                   ? Glib::ustring(Shown(plan.goal))
                                   : Glib::ustring(T_("bot_work_plan_updated", "Plan updated")));
    const auto counted = [](int64_t count, const char* text) {
      return count > 0 ? Format(text, count) : std::string();
    };
    head->SetNote(JoinFacts({
        plan.new_goal ? T_("bot_work_new_goal", "New goal") : "",
        plan.total_step_count > 0 ? OfText(plan.done_count, plan.total_step_count) : "",
        counted(plan.added_count, TN_("bot_work_added", "{} added", "{} added",
                                      static_cast<unsigned long>(plan.added_count))),
        counted(plan.failed_count, TN_("bot_work_failed", "{} failed", "{} failed",
                                       static_cast<unsigned long>(plan.failed_count))),
        counted(plan.blocked_count, TN_("bot_work_blocked", "{} blocked", "{} blocked",
                                        static_cast<unsigned long>(plan.blocked_count))),
        counted(plan.skipped_count, TN_("bot_work_skipped", "{} skipped", "{} skipped",
                                        static_cast<unsigned long>(plan.skipped_count))),
        plan.together_count > 1
            ? Format(T_("plan_simultaneous", "{} running at once"), plan.together_count)
            : "",
    }));
    if (links_.plan) {
      head->SetGo();
      head->set_tooltip_text(T_("bot_work_open_plan", "Open the plan"));
      head->OnPress([this] { links_.plan(); });
    }
    card->Add(*head);
    for (const auto& step : ValuesOf(plan.steps)) {
      auto* row = Gtk::make_managed<Row>(Shown(step.title));
      row->SetNote(Shown(step.note));
      row->SetNoteLines(2);
      row->SetValue(StepWord(step.state));
      card->Add(*row);
    }
    append(*card);
  }

  // The independent review of a delivery (T69), whole: only the request that waits can
  // answer it.
  void ShowReview(const urnet::SidecarThreadReviewView& review) {
    set_spacing(8);
    auto* card = Gtk::make_managed<Group>();
    auto* head = Gtk::make_managed<Row>(
        review.passed ? T_("delivery_review_passed", "Reviewed before delivery · passed")
                      : T_("delivery_review_failed", "Didn’t pass review"));
    head->SetNote(
        JoinFacts({NameOfModel(review.model_name, review.model),
                   T_("delivery_review_check", "Reviewer · 1 check"), PriceText(review.nano_usd)}));
    const std::string severity = SeverityWord(review.severity);
    if (!severity.empty()) {
      head->SetChip(severity, review.passed ? Tone::Neutral : Tone::Danger);
    }
    card->Add(*head);
    const auto& reasons = ValuesOf(review.reasons);
    for (const auto& reason : reasons) {
      card->AddBlock(*MakeFinding(reason.finding, reason.criterion, reason.evidence));
    }
    append(*card);
    if (!reasons.empty())
      append(*MakeNote(T_("delivery_review_reading", "The reviewer’s reading of the result")));
  }

  void ShowLine(const urnet::SidecarThreadLineView& line, bool untrusted) {
    const std::string words = LineWords(line);
    if (words.empty()) return;
    const std::string& what = line.what;
    if (what == urnet::SidecarThreadLineWaited) {
      ShowWaited(words, line.detail);
      return;
    }
    const bool failed =
        what == urnet::SidecarThreadLineFailed || what == urnet::SidecarThreadLineCompactFailed;
    const bool warns =
        what == urnet::SidecarThreadLinePickWarning || what == urnet::SidecarThreadLinePlanLimit;
    append(*MakeWords(
        JoinFacts({words, untrusted ? T_("bot_run_untrusted_text", "Untrusted text") : ""}),
        failed  ? "ur-sc-error"
        : warns ? "ur-sc-warned"
                : "ur-sc-detail"));
    // the text of one that failed is the core's own, for a log
    const std::string& text = what == urnet::SidecarThreadLineProblem   ? line.text
                              : what == urnet::SidecarThreadLinePlanCut ? line.detail
                                                                        : std::string();
    if (!text.empty()) append(*MakeOutside(text));
    const std::string why = failed ? ThreadFailedWords(line.failed_id) : "";
    if (!why.empty()) append(*MakeWords(why, "ur-sc-body"));
  }

  // Leads to the call that it waited for, where that is still in the thread.
  void ShowWaited(const std::string& words, const std::string& callId) {
    const auto go = links_.call ? links_.call(callId) : nullptr;
    auto* said = MakeWords(words, "ur-sc-detail");
    if (!go) {
      append(*said);
      return;
    }
    auto* button = Gtk::make_managed<Gtk::Button>();
    button->add_css_class("ur-bot-line");
    button->set_halign(Gtk::Align::START);
    button->set_child(*said);
    kit::SetAccessibleLabel(*button, words);
    button->signal_clicked().connect([button, go] {
      if (!go()) button->set_sensitive(false);
    });
    append(*button);
  }

  ThreadLinks& links_;
};

// What a run came to: whether it was checked, its tries, what it left open and what it
// keeps for later runs.
class ResultPart : public RowPart {
 public:
  explicit ResultPart(ThreadLinks& links) : links_(links) { set_spacing(8); }

  void Show(const Value& row, const std::string&) override {
    Clear();
    more_.clear();
    key_ = row.key;
    const auto& result = *row.result;
    auto* card = Gtk::make_managed<Group>();
    head_ = Gtk::make_managed<Row>(result.check == "passed"   ? T_("amp_checked", "Checked")
                                   : result.check == "failed" ? T_("amp_failed", "Check failed")
                                                              : T_("amp_unchecked", "Not checked"));
    head_->SetNote(Shown(result.check_detail));
    card->Add(*head_);
    for (const auto& attempt : ValuesOf(result.attempts)) {
      auto* line = Gtk::make_managed<Row>(Format(T_("amp_attempt", "Attempt {}"), attempt.index));
      line->SetNote(Shown(attempt.status));
      line->SetValue(PriceText(attempt.nano_usd));
      More(*card, *line);
    }
    for (const auto& kept : ValuesOf(result.remembered)) {
      auto* line = Gtk::make_managed<Row>(Shown(kept.text));
      line->ShowWhole();
      line->SetNote(T_("amp_memory", "Memory"));
      More(*card, *line);
    }
    if (!result.check_detail.empty() || !more_.empty()) {
      head_->OnPress([this] {
        if (links_.unfolded.erase(key_) == 0) links_.unfolded.insert(key_);
        Fold();
      });
    }
    append(*card);
    Fold();
    const auto& leftOpen = ValuesOf(result.left_open);
    if (!leftOpen.empty()) {
      auto* title = MakeSectionTitle(T_("amp_left_open", "Left open"));
      title->set_margin_top(8);
      append(*title);
      auto* items = Gtk::make_managed<Group>();
      for (const auto& item : leftOpen) {
        auto* line = Gtk::make_managed<Row>(Shown(item.title));
        line->ShowWhole();
        line->SetNote(
            JoinFacts({item.untrusted ? T_("bot_run_untrusted_text", "Untrusted text") : "",
                       Shown(item.why)}));
        if (item.can_preview && links_.leftOpen) {
          line->SetGo();
          line->OnPress([this, id = item.id] { links_.leftOpen(id); });
        }
        items->Add(*line);
      }
      append(*items);
    }
    if (result.can_retry && links_.model) {
      auto* retry = MakeButton(ButtonKind::Secondary,
                               {T_("amp_retry_model", "Retry with another model"), links_.model});
      retry->set_halign(Gtk::Align::START);
      append(*retry);
    }
  }

 private:
  void More(Group& card, Row& row) {
    card.Add(row);
    more_.push_back(&row);
  }
  void Fold() {
    const bool open = links_.unfolded.count(key_) > 0;
    head_->SetNoteLines(open ? -1 : 1);
    for (Row* row : more_) row->set_visible(open);
    gtk_accessible_update_state(GTK_ACCESSIBLE(head_->gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                                open ? TRUE : FALSE, -1);
  }

  ThreadLinks& links_;
  std::string key_;
  Row* head_ = nullptr;
  std::vector<Row*> more_;
};

// Which part draws a row.
std::string PartOf(const Value& row) {
  if (!row.gone.empty()) return "said";
  if (row.tool) return "tool";
  if (row.result) return "result";
  if (row.status || row.approval || row.request || row.plan || row.review || row.line)
    return "said";
  if (row.kind == urnet::SidecarThreadUser) return "prompt";
  if (row.kind == urnet::SidecarThreadThinking) return "thinking";
  return "answer";
}

RowPart* MakePart(const std::string& kind, ThreadLinks& links) {
  if (kind == "said") return Gtk::make_managed<SaidPart>(links);
  if (kind == "tool") return Gtk::make_managed<ToolPart>(links);
  if (kind == "result") return Gtk::make_managed<ResultPart>(links);
  if (kind == "prompt") return Gtk::make_managed<PromptPart>(links);
  if (kind == "thinking") return Gtk::make_managed<ThinkingPart>(links);
  return Gtk::make_managed<AnswerPart>(links);
}

}  // namespace

ThreadRow::ThreadRow(std::shared_ptr<ThreadLinks> links) : links_(std::move(links)) {
  add_css_class("ur-bot-row");
  set_margin_start(16);
  set_margin_end(16);
}

ThreadRow::~ThreadRow() = default;

void ThreadRow::Show(const Value& row, const std::string& text) {
  const std::string kind = PartOf(row);
  if (kind != kind_) {
    if (part_) remove(*part_);
    kind_ = kind;
    part_ = MakePart(kind, *links_);
    part_->set_hexpand(true);
    attach(*part_, 0, 0);
    // The menu may still be here when a row is reused. Read the message first.
    if (more_) part_->insert_at_start(*this);
  }
  text_ = text;
  ShowMore(row);
  // no mark on the row: a screen reader alone is told
  g_object_set_data_full(
      G_OBJECT(gobj()), kReadAs,
      row.not_checked ? g_strdup(T_("thread_not_checked_part", "Not checked")) : nullptr, g_free);
  part_->set_margin_top(GapOver(row.kind, row.continues));
  part_->Show(row, text_);
}

// A message's own menu, where the record has something of it to erase. The rows of one that
// go on from another, or tell its cost, are of the message that has it already.
void ThreadRow::ShowMore(const Value& row) {
  const bool offers =
      links_->erase && !row.entry_ids.empty() && !row.writing && !row.continues && !row.status;
  const std::string of = offers ? row.run_id + "/" + row.entry_ids : std::string();
  if (of != moreOf_) {
    if (more_) remove(*more_);
    more_ = nullptr;
    moreOf_ = of;
    if (offers) {
      more_ = MakeMenuButton(
          {{T_("record_erase_menu", "Erase…"),
            [weak = std::weak_ptr<ThreadLinks>(links_), run = row.run_id, entries = row.entry_ids] {
              const auto links = weak.lock();
              if (links && links->erase) links->erase(run, entries);
            }}});
      more_->add_css_class("ur-bot-more");
      more_->set_valign(Gtk::Align::START);
      attach(*more_, 1, 0);
    }
  }
  if (more_) more_->set_margin_top(GapOver(row.kind, row.continues));
}

void ThreadRow::Grow(const std::string& piece) {
  text_ += piece;
  if (part_) part_->ShowText(text_);
}

}  // namespace urnw::sidecar::bot
