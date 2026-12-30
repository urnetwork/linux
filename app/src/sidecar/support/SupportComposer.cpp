// SPDX-License-Identifier: MPL-2.0
#include "sidecar/support/SupportComposer.hpp"

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/support/SupportWords.hpp"

namespace urnw::sidecar::support {
namespace {

using Snapshot = urnet::SidecarSupportSnapshot;

// one line of text in the middle of the field, and the buttons beside it
constexpr int kFieldLine = 44;
constexpr int kFieldEdge = 12;
// six lines of the field's text, and then it scrolls
constexpr int kFieldMaxHeight = 132;

std::string DraftOf(const Gtk::TextView& text) { return text.get_buffer()->get_text(); }

}  // namespace

SupportComposer::SupportComposer(bool attaches)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), attaches_(attaches), scroller_(kFieldMaxHeight) {
  unread_ = MakeButton(ButtonKind::Text, {"", [this] {
                                            if (onUnread) onUnread();
                                          }});
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
  line->append(unreadWords_);
  line->append(unreadWay_);
  kit::MarkDecorative(unreadWay_);
  SetButtonContent(*unread_, *line, {});  // named by the words it shows, once there are some
  unread_->set_halign(Gtk::Align::CENTER);
  unread_->set_visible(false);
  append(*unread_);

  const auto refresh = [this] {
    if (onRefresh) onRefresh();
  };
  MakeLine(banner_, "ur-sc-detail", {T_("retry", "Retry"), refresh});
  banner_.text.set_text(
      T_("support_unreached", "Couldn’t reach support. What you send now waits on this device."));
  for (Gtk::Label* label : {&failure_, &failureMore_, &closed_, &noticeChanged_}) {
    label->set_xalign(0);
    label->set_wrap(true);
    label->set_visible(false);
    append(*label);
  }
  failure_.add_css_class("ur-sc-error");
  failureMore_.add_css_class("ur-sc-detail");
  closed_.add_css_class("ur-sc-detail");
  noticeChanged_.add_css_class("ur-sc-warned");
  noticeChanged_.set_text(T_("support_notice_changed", "Support’s notice has changed"));
  MakeLine(noNotice_, "ur-sc-detail", {T_("retry", "Retry"), refresh});
  noNotice_.text.set_text(T_("support_notice_unavailable",
                             "Support’s notice can’t be read right now, so nothing can be sent."));
  MakeLine(notice_, "ur-sc-detail", {T_("support_read_more", "Read more"), [this] {
                                       if (onNotice) onNotice();
                                     }});

  tags_.set_visible(false);
  append(tags_);

  attach_ = MakeIconButton("mail-attachment-symbolic",
                           T_("support_attach_title", "Add to your message"), [this] {
                             if (onAttach) onAttach();
                           });
  attach_->set_valign(Gtk::Align::END);
  attach_->set_margin_bottom((kFieldLine - 32) / 2);
  line_.append(*attach_);

  text_.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
  text_.set_accepts_tab(false);
  text_.set_top_margin(kFieldEdge);
  text_.set_bottom_margin(kFieldEdge);
  text_.set_left_margin(12);
  text_.set_right_margin(12);
  text_.add_css_class("ur-sc-body");
  kit::SetAccessibleLabel(text_, T_("support_write", "Write to support"));
  text_.get_buffer()->signal_changed().connect([this] { Changed(); });
  keys_ = Gtk::EventControllerKey::create();
  keys_->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  keys_->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType state) { return Pressed(key, state); }, false);
  text_.add_controller(keys_);
  scroller_.set_child(text_);
  scroller_.GiveWay();
  hint_.set_text(T_("support_write", "Write to support"));
  hint_.add_css_class("ur-sc-body");
  hint_.set_opacity(0.6);
  hint_.set_halign(Gtk::Align::START);
  hint_.set_valign(Gtk::Align::CENTER);  // it stands there while there is one line
  hint_.set_margin_start(12);
  hint_.set_can_target(false);
  kit::MarkDecorative(hint_);  // the field is named by the same words
  field_.set_child(scroller_);
  field_.add_overlay(hint_);
  field_.add_css_class("ur-sc-field");
  field_.set_overflow(Gtk::Overflow::HIDDEN);

  firstWords_.set_xalign(0);
  firstWords_.set_ellipsize(Pango::EllipsizeMode::END);
  first_.set_child(firstWords_);
  first_.add_css_class("ur-sc-button");
  first_.add_css_class("secondary");
  first_.signal_clicked().connect([this] {
    if (onNotice) onNotice();
  });

  stack_.set_hhomogeneous(true);
  stack_.set_vhomogeneous(false);
  stack_.add(field_);
  stack_.add(first_);
  stack_.set_hexpand(true);
  line_.append(stack_);

  send_ = MakeButton(ButtonKind::Primary, {T_("send", "Send"), [this] {
                                             if (onSend) onSend();
                                           }});
  send_->set_valign(Gtk::Align::END);
  send_->set_margin_bottom((kFieldLine - 36) / 2);
  sending_.set_halign(Gtk::Align::CENTER);
  sending_.set_valign(Gtk::Align::CENTER);
  sending_.set_margin_start(8);
  sending_.set_margin_end(8);
  sending_.set_visible(false);
  kit::SetAccessibleLabel(sending_, T_("support_status_sending", "Sending"));
  line_.append(*send_);
  line_.append(sending_);
  append(line_);
}

void SupportComposer::MakeLine(Line& line, const char* cssClass, const Action& action) {
  line.text.add_css_class(cssClass);
  line.text.set_xalign(0);
  line.text.set_wrap(true);
  line.text.set_hexpand(true);
  line.box.append(line.text);
  line.act = MakeButton(ButtonKind::Text, action);
  line.act->set_valign(Gtk::Align::CENTER);
  line.box.append(*line.act);
  line.box.set_visible(false);
  append(line.box);
}

void SupportComposer::Show(const Snapshot& snapshot) {
  const std::string& composer = snapshot.composer_id;
  ShowUnread(snapshot);
  banner_.box.set_visible(!snapshot.banner_id.empty());
  // a connection that comes back is noticed by itself
  banner_.act->set_visible(snapshot.banner_id == urnet::SidecarSupportBannerUnreached);
  ShowFailure(snapshot);
  noNotice_.box.set_visible(composer == urnet::SidecarSupportComposerNoNotice);
  closed_.set_visible(composer == urnet::SidecarSupportComposerClosed);
  const std::string closed = ClosedWords(snapshot.closed_reason_id);
  closed_.set_text(closed.empty() ? T_("support_not_open", "Support isn’t open yet") : closed);

  const bool asksFirst = composer == urnet::SidecarSupportComposerAsksFirst;
  const bool writes = asksFirst || composer == urnet::SidecarSupportComposerOpen;
  // the room it will take, so nothing moves when it comes
  const bool waits = composer == urnet::SidecarSupportComposerWaiting;
  noticeChanged_.set_visible(writes && snapshot.notice && snapshot.notice->changed);
  notice_.box.set_visible(writes && snapshot.notice.has_value());
  if (snapshot.notice) notice_.text.set_text(snapshot.notice->summary);
  ShowTags(snapshot);
  tags_.set_visible(writes && !tagsShown_.empty());

  line_.set_visible(writes || waits);
  line_.set_opacity(waits ? 0 : 1);
  line_.set_sensitive(!waits);
  const std::string draft = DraftOf(text_);
  firstWords_.set_text(draft.empty() ? std::string(T_("support_write", "Write to support"))
                                     : draft);
  stack_.set_visible_child(asksFirst ? static_cast<Gtk::Widget&>(first_) : field_);
  attach_->set_visible(attaches_ && !asksFirst);
  attach_->set_sensitive(!snapshot.sending);
  text_.set_editable(!snapshot.sending);
  send_->set_visible(!snapshot.sending && !asksFirst);
  send_->set_sensitive(snapshot.can_send);
  sending_.set_visible(snapshot.sending);
  sending_.set_spinning(snapshot.sending);

  // the field takes the keyboard when the person said to reply, and never because
  // the page was drawn again
  if (replyTo_ != snapshot.reply_entry) {
    replyTo_ = snapshot.reply_entry;
    if (!replyTo_.empty() && !asksFirst) text_.grab_focus();
  }
}

// What just went wrong, until the next act. Said as it comes: nothing else on the
// screen moves.
void SupportComposer::ShowFailure(const Snapshot& snapshot) {
  std::string line = RefusalWords(snapshot.refusal_id);
  if (line.empty()) {
    if (snapshot.failed_act_id == urnet::SidecarSupportActDelete) {
      line = Format(T_("support_delete_failed", "Couldn’t delete #{}"), snapshot.failed_id);
    } else if (snapshot.failed_act_id == urnet::SidecarSupportActResend) {
      line = T_("support_refused", "Your message wasn’t sent");
    } else if (snapshot.failed_act_id == urnet::SidecarSupportActDiscard) {
      line = T_("support_discard_failed", "Couldn’t discard the message");
    }
  }
  std::string more = snapshot.refusal_detail;
  if (snapshot.retry_at_millis) {
    more = Format(T_("support_retry_at", "You can send again at {}."),
                  InSentence(InOwnDigits(LocalDateTime(snapshot.retry_at_millis / 1000))));
  }
  if (line.empty()) more.clear();
  if (!line.empty() && failure_.get_text().raw() != line) Announce(*this, JoinFacts({line, more}));
  failure_.set_text(line);
  failure_.set_visible(!line.empty());
  failureMore_.set_text(more);
  failureMore_.set_visible(!more.empty());
}

// What goes with the message: the item it goes on with, the pictures and the
// support bundle, each with its Remove.
void SupportComposer::ShowTags(const Snapshot& snapshot) {
  struct Tag {
    std::string text;
    std::function<void()> remove;
  };
  std::vector<Tag> tags;
  if (!snapshot.reply_entry.empty()) {
    tags.push_back({Format(T_("support_reply_on", "Reply on #{}"), snapshot.reply_entry), [this] {
                      if (onClearReply) onClearReply();
                    }});
  }
  if (snapshot.attached) {
    for (const auto& file : ValuesOf(snapshot.attached->files)) {
      // the pictures go by their check, this computer's logs while they are there
      if (!file.device_logs && !snapshot.attached->files_checked) continue;
      tags.push_back({file.name, [this, key = file.key] {
                        if (onRemoveFile) onRemoveFile(key);
                      }});
    }
  }
  if (snapshot.attached && snapshot.attached->bundle_checked) {
    tags.push_back({T_("support_attach_bundle", "Support bundle"), [this] {
                      if (onRemoveBundle) onRemoveBundle();
                    }});
  }
  std::string shown;
  for (const Tag& tag : tags) shown += tag.text + "\n";
  if (shown != tagsShown_) {
    tagsShown_ = shown;
    tags_.Clear();
    for (const Tag& tag : tags) {
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
      box->add_css_class("ur-sc-tag");
      auto* words = Gtk::make_managed<Gtk::Label>(tag.text);
      words->add_css_class("ur-sc-detail");
      words->set_ellipsize(Pango::EllipsizeMode::MIDDLE);
      words->set_margin_start(12);
      box->append(*words);
      box->append(*MakeIconButton("window-close-symbolic",
                                  JoinFacts({T_("remove", "Remove"), tag.text}), tag.remove));
      tags_.Append(*box);
    }
  }
  tags_.set_sensitive(!snapshot.sending);
}

// The sdk says whether there is a link, and which way it leads.
void SupportComposer::ShowUnread(const Snapshot& snapshot) {
  unread_->set_visible(snapshot.unread.has_value());
  if (!snapshot.unread) return;
  const int64_t count = snapshot.counts ? snapshot.counts->unread_count : 0;
  const Glib::ustring words = Format(TN_("support_unread", "{} unread reply from support",
                                         "{} unread replies from support", count),
                                     count);
  unreadWords_.set_text(words);
  kit::SetAccessibleLabel(*unread_, words);
  unreadWay_.set_from_icon_name(snapshot.unread->direction_id == urnet::SidecarSupportUnreadUp
                                    ? "pan-up-symbolic"
                                    : "pan-down-symbolic");
}

void SupportComposer::SetDraft(const std::string& draft) {
  if (DraftOf(text_) == draft) return;
  setting_ = true;
  text_.get_buffer()->set_text(draft);
  setting_ = false;
}

std::string SupportComposer::Draft() const { return DraftOf(text_); }

void SupportComposer::Focus() { text_.grab_focus(); }

void SupportComposer::Changed() {
  const std::string draft = DraftOf(text_);
  hint_.set_visible(draft.empty());
  if (!setting_ && onDraft) onDraft(draft);
}

// Enter sends and Shift+Enter breaks the line, as a desktop's messages do. An input
// method's own Enter comes first. The sdk decides whether there is a message to send.
bool SupportComposer::Pressed(guint key, Gdk::ModifierType state) {
  if (key != GDK_KEY_Return && key != GDK_KEY_KP_Enter) return false;
  if ((state & Gdk::ModifierType::SHIFT_MASK) != Gdk::ModifierType{}) return false;
  GdkEvent* event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(keys_->gobj()));
  if (event && gtk_text_view_im_context_filter_keypress(text_.gobj(), event)) return true;
  if (onSend && !DraftOf(text_).empty()) onSend();
  return true;
}

}  // namespace urnw::sidecar::support
