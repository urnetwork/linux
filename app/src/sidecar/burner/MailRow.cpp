// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/MailRow.hpp"

#include "I18n.hpp"
#include "PaneKit.hpp"

namespace urnw::sidecar::burner {
namespace {

namespace shipped = urnw::kit;

// what a person wrote runs the way its own letters do, whatever the app's language
void OneLine(Gtk::Label& label, const char* style) {
  label.add_css_class(style);
  label.set_ellipsize(Pango::EllipsizeMode::END);
  label.set_single_line_mode(true);
  label.set_xalign(0);
  label.set_hexpand(true);
}

void Bold(Gtk::Label& label, bool bold) {
  if (bold) {
    label.add_css_class("ur-bn-strong");
  } else {
    label.remove_css_class("ur-bn-strong");
  }
}

}  // namespace

MailRow::MailRow() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  EnsureBurnerCss();
  heading_.add_css_class("ur-sc-detail");
  heading_.add_css_class("ur-bn-day");
  heading_.set_xalign(0);
  g_object_set(heading_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  append(heading_);

  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  line->append(circle_);
  auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
  words->set_hexpand(true);
  auto* top = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  OneLine(sender_, "ur-sc-body");
  top->append(sender_);
  flag_.set_from_icon_name("emoji-flags-symbolic");
  flag_.add_css_class("ur-bn-flag");
  shipped::MarkDecorative(flag_);
  top->append(flag_);
  time_.add_css_class("ur-sc-detail");
  top->append(time_);
  dot_.add_css_class("ur-bn-unread");
  dot_.set_valign(Gtk::Align::CENTER);
  shipped::MarkDecorative(dot_);
  top->append(dot_);
  words->append(*top);
  OneLine(subject_, "ur-bn-subject");
  words->append(subject_);
  OneLine(snippet_, "ur-sc-detail");
  words->append(snippet_);
  facts_.add_css_class("ur-sc-detail");
  facts_.set_xalign(0);
  WrapWhole(facts_);
  words->append(facts_);
  line->append(*words);

  open_.add_css_class("ur-bn-mailrow");
  open_.set_child(*line);
  open_.signal_clicked().connect([this] {
    if (onOpen) onOpen(key_);
  });
  append(open_);

  // beside the row's button and not in it, so each is pressed and read by itself
  acts_.add_css_class("ur-bn-mailacts");
  acts_.append(code_);
  notSpam_ = MakeButton(ButtonKind::Text, {T_("burner_not_spam", "Not spam"), [this] {
                                             if (onNotSpam) onNotSpam(key_);
                                           }});
  Flush(*notSpam_);
  acts_.append(*notSpam_);
  append(acts_);
  add_css_class("ur-bn-mail");
}

void MailRow::Show(const urnet::SidecarMailRow& row, const std::string& day,
                   const std::string& heading, bool chosen) {
  key_ = row.key;
  shipped::SetTextOrCollapse(heading_, heading);
  circle_.Show(row.sender_initial, row.sender_color);

  std::string from = TheirText(row.sender_name);
  if (from.empty()) from = AddressText(row.sender_address);
  if (from.empty()) from = T_("burner_no_sender", "Unknown sender");
  sender_.set_text(from);
  Bold(sender_, row.unread);
  flag_.set_visible(row.flagged);
  const std::string time = MailTime(row.time_millis, day);
  time_.set_text(time);
  dot_.set_visible(row.unread);
  std::string subject = TheirText(row.subject);
  if (subject.empty()) subject = T_("burner_no_subject", "No subject");
  subject_.set_text(subject);
  Bold(subject_, row.unread);
  const std::string snippet = TheirText(row.snippet);
  shipped::SetTextOrCollapse(snippet_, snippet);

  const Line label = LabelWords(row.label);
  const std::string facts =
      JoinFacts({SpamText(row.spam_reason, row.spam_percent, row.spam_model_name),
                 row.spam_reported ? T_("burner_spam_reported", "Reported to URnetwork") : "",
                 row.unsubscribed_rule_id.empty()
                     ? std::string()
                     : std::string(T_("burner_cleanup_unsubscribed", "Unsubscribed")),
                 CalledText(row.inbox_name),
                 Say_(label.words).raw(),
                 row.attachment_count > 0 ? Format(TN_("burner_attachments", "{} attachment",
                                                       "{} attachments", row.attachment_count),
                                                   CountText(row.attachment_count))
                                          : std::string()});
  shipped::SetTextOrCollapse(facts_, facts);
  SetTone(facts_, row.spam_reason.empty() ? ToneOf(label.say) : Tone::Danger);

  code_.set_visible(!row.code.empty());
  if (!row.code.empty()) code_.Show(row.code, row.code_text);
  // one they marked themselves is moved back from the message
  notSpam_->set_visible(row.can_not_spam);
  acts_.set_visible(code_.get_visible() || notSpam_->get_visible());

  if (chosen) {
    add_css_class("selected");
  } else {
    remove_css_class("selected");
  }
  // one sentence to a screen reader, with what the dot and the flag show
  shipped::SetAccessibleLabel(
      open_, JoinFacts({row.unread ? T_("burner_unread_mark", "Unread") : "",
                        row.flagged ? T_("burner_flagged", "Flagged") : "", from, subject, snippet,
                        facts, time}));
  gtk_accessible_update_state(GTK_ACCESSIBLE(open_.gobj()), GTK_ACCESSIBLE_STATE_SELECTED,
                              chosen ? TRUE : FALSE, -1);
}

MailCard::MailCard() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  EnsureBurnerCss();
  add_css_class("ur-bn-card");
  // so a row's fill stays inside the card's corners
  set_overflow(Gtk::Overflow::HIDDEN);
}

void MailCard::Show(const std::vector<urnet::SidecarMailRow>& rows) {
  set_visible(!rows.empty());
  std::vector<std::pair<std::string, int64_t>> stamp;
  for (const auto& row : rows) stamp.emplace_back(row.key, row.version);
  if (!drawn_.Changes(stamp)) return;
  while (auto* child = get_first_child()) remove(*child);
  for (const auto& row : rows) {
    auto* made = Gtk::make_managed<MailRow>();
    made->onOpen = [this](const std::string& key) {
      if (onOpen) onOpen(key);
    };
    made->Show(row, {}, {}, false);
    append(*made);
  }
}

WaitingMail::WaitingMail() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  auto* parts = Gtk::make_managed<Column>();
  parts->SetUnder(0);
  parts->AddTitle(T_("burner_mail_waits", "Waiting to come in"));
  parts->AddNote(T_("burner_mail_waits_note",
                    "Your storage with URnetwork takes nothing new right now, so these messages "
                    "can’t be opened yet. They come in once you have a plan with storage or your "
                    "mail has moved."));
  parts->AddCard(rows_);
  more_ = parts->AddNote(T_("burner_mail_waits_more", "More messages are waiting."));
  append(*parts);
  set_visible(false);
}

void WaitingMail::Show(const std::vector<urnet::SidecarMailRow>& rows, bool more) {
  std::vector<std::string> keys;
  for (const auto& mail : rows) keys.push_back(mail.key);
  rows_.Show(keys, [&rows](Row& row, size_t index) {
    const urnet::SidecarMailRow& mail = rows[index];
    auto* circle = Gtk::make_managed<SenderCircle>();
    circle->Show(mail.sender_initial, mail.sender_color);
    row.SetIcon(*circle);
    std::string from = TheirText(mail.sender_name);
    if (from.empty()) from = AddressText(mail.sender_address);
    if (from.empty()) from = T_("burner_no_sender", "Unknown sender");
    row.SetTitle(from);
    std::string subject = TheirText(mail.subject);
    if (subject.empty()) subject = T_("burner_no_subject", "No subject");
    row.SetNoteLines(2);
    row.SetOff(JoinFacts(
        {subject, CalledText(mail.inbox_name),
         mail.attachment_count > 0 ? Format(TN_("burner_attachments", "{} attachment",
                                                "{} attachments", mail.attachment_count),
                                            CountText(mail.attachment_count))
                                   : std::string()}));
    row.SetValue(mail.time_millis > 0 ? MailTime(mail.time_millis, {}) : std::string());
  });
  more_->set_visible(more);
  set_visible(more || !rows.empty());
}

}  // namespace urnw::sidecar::burner
