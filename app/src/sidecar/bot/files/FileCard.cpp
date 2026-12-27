// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/FileCard.hpp"

#include <memory>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/files/FileText.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int kPreviewLines = 5;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// Who changed a file, where and when, as the sdk names them. An older one says only who.
struct Changed {
  std::string byId;
  std::string writer;
  std::string device;
  int64_t atMillis = 0;
  bool now = false;
};

std::string ChangedWords(const Changed& changed) {
  const std::string who = InSentence(changed.writer);
  const std::string where = InSentence(changed.device);
  const bool you = changed.byId == urnet::FileEditorByYou;
  if (changed.now) {
    if (you) {
      return where.empty()
                 ? std::string(T_("bot_file_changed_now_you", "Changed just now by you"))
                 : Format(T_("bot_file_changed_now_you_on", "Changed just now by you on {}"),
                          where);
    }
    if (who.empty()) return T_("bot_file_changed_now", "Changed just now");
    return where.empty()
               ? Format(T_("bot_file_changed_now_by", "Changed just now by {}"), who)
               : Format(T_("bot_file_changed_now_by_on", "Changed just now by {0} on {1}"), who,
                        where);
  }
  if (changed.atMillis == 0) return Shown(changed.writer);
  const std::string at = InSentence(ClockText(changed.atMillis));
  if (you) {
    return where.empty()
               ? Format(T_("bot_file_changed_you", "Changed {} by you"), at)
               : Format(T_("bot_file_changed_you_on", "Changed {0} by you on {1}"), at, where);
  }
  if (who.empty()) return Format(T_("bot_file_changed", "Changed {}"), at);
  return where.empty()
             ? Format(T_("bot_file_changed_by", "Changed {0} by {1}"), at, who)
             : Format(T_("bot_file_changed_by_on", "Changed {0} by {1} on {2}"), at, who, where);
}

bool ByMail(const urnet::FileEditorCard& card) {
  return card.why_kind_id == urnet::FileEditorWhyMail ||
         card.why_kind_id == urnet::FileEditorWhyMailYou;
}

// "Dana wrote “the hotel by the river” on Dec 14", with what was searched for in bold.
Gtk::Label* MakeMailLine(const urnet::FileEditorCard& card) {
  const std::string words = Shown(card.why_words);
  const std::string date = InSentence(DayText(card.why_millis));
  const std::string line =
      card.why_kind_id == urnet::FileEditorWhyMailYou
          ? Format(T_("bot_file_why_mail_you", "You wrote “{0}” on {1}"), InSentence(words), date)
          : Format(T_("bot_file_why_mail", "{0} wrote “{1}” on {2}"), InSentence(card.why_from),
                   InSentence(words), date);
  auto* label = MakeWords(line, "ur-sc-detail", false);
  // the marks count in what the sdk read, so not in a text that had to be changed to show
  if (words != card.why_words) return label;
  Pango::AttrList bold;
  for (const auto& [start, end] : MarkedIn(line, words, ValuesOf(card.why_marks))) {
    auto weight = Pango::Attribute::create_attr_weight(Pango::Weight::BOLD);
    weight.set_start_index(static_cast<guint>(start));
    weight.set_end_index(static_cast<guint>(end));
    bold.insert(weight);
  }
  label->set_attributes(bold);
  return label;
}

// A look at its start, with each line on one of its own.
Gtk::Label* MakePreview(const std::string& text) {
  std::string preview = Shown(text);
  size_t end = std::string::npos;
  for (int line = 0; line < kPreviewLines; ++line) {
    end = preview.find('\n', line == 0 ? 0 : end + 1);
    if (end == std::string::npos) break;
  }
  if (end != std::string::npos) preview.resize(end);
  auto* code = MakeWords(preview, "ur-sc-code", false);
  SetCodeTabs(*code, preview);
  code->set_wrap(false);
  code->set_ellipsize(Pango::EllipsizeMode::END);
  code->set_direction(Gtk::TextDirection::LTR);
  return code;
}

Gtk::Button* MakePart(Gtk::Widget& words) {
  auto* part = Gtk::make_managed<Gtk::Button>();
  part->add_css_class("flat");
  part->add_css_class("ur-bot-filecard");
  part->set_child(words);
  return part;
}

}  // namespace

std::string FileChangedWords(const urnet::FileEditorCard& card) {
  return ChangedWords({card.changed_by_id, card.writer, card.writer_device,
                       card.changed_at_millis, card.changed_now});
}
std::string FileChangedWords(const urnet::FileEditorFile& file) {
  return ChangedWords({file.changed_by_id, file.writer, file.writer_device,
                       file.changed_at_millis, file.changed_now});
}
std::string FileChangedWords(const urnet::FileEditorConflict& conflict) {
  return ChangedWords({conflict.changed_by_id, conflict.writer, conflict.writer_device,
                       conflict.changed_at_millis, false});
}

FileCard::FileCard(const urnet::FileEditorCard& card, bool reads, bool shown, const Acts& acts)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 4) {
  const bool byMail = ByMail(card);
  std::string read = Shown(card.name);
  const auto note = [&read](Gtk::Box& into, const std::string& text) {
    if (text.empty()) return;
    into.append(*MakeWords(text, "ur-sc-detail", false));
    read += ". " + text;
  };
  auto* named = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  named->append(*MakeWords(Shown(card.name), "ur-sc-body", false));
  note(*named, JoinFacts({Shown(card.path), byMail ? std::string() : Shown(card.why)}));
  // under the line of the mail, which is a button of its own, the card goes on
  auto* rest = byMail ? Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4) : named;
  note(*rest, JoinFacts({Shown(card.location),
                         card.byte_count > 0 ? StoredSize(card.byte_count) : std::string(),
                         FileChangedWords(card)}));
  if (!card.read_only.empty()) {
    note(*rest,
         JoinFacts({T_("bot_file_cant_edit", "Can’t be edited here"), Shown(card.read_only)}));
  }
  if (!ValuesOf(card.draft_ids).empty())
    note(*rest, T_("bot_file_draft", "You have unsaved changes"));
  // the person's own editor has it open
  if (!card.open_in.empty())
    note(*rest, Format(T_("bot_file_open_in", "Open in {0} on {1}"),
                       InSentence(Shown(card.open_in)), InSentence(Shown(card.open_on))));

  Gtk::Button* lines = nullptr;
  if (!card.preview.empty()) {
    lines = MakePart(*MakePreview(card.preview));
    kit::SetAccessibleLabel(
        *lines, JoinFacts({T_("migration_bar_open", "Open"), Shown(card.name)}));
    lines->set_visible(shown);
    lines->signal_clicked().connect(acts.open);
  }
  const bool previews = acts.onShown && (reads || lines);
  auto* card_ = MakePart(*named);
  kit::SetAccessibleLabel(*card_, read);
  const auto show = [card_, lines](bool on) {
    if (lines) lines->set_visible(on);
    gtk_accessible_update_state(GTK_ACCESSIBLE(card_->gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                                on ? TRUE : FALSE, -1);
  };
  if (previews) show(shown);
  const auto press = [previews, show, on = shown, acts]() mutable {
    if (!previews) {
      acts.open();
      return;
    }
    on = !on;
    show(on);
    acts.onShown(on);
  };
  // both of its parts turn the same lines
  const auto turn = std::make_shared<std::function<void()>>(press);
  card_->signal_clicked().connect([turn] { (*turn)(); });
  append(*card_);
  if (byMail) {
    auto* mail = MakePart(*MakeMailLine(card));
    mail->set_sensitive(!card.why_message_id.empty());
    mail->signal_clicked().connect([acts, id = card.why_message_id] { acts.openMail(id); });
    append(*mail);
    auto* under = MakePart(*rest);
    // the first part says it all to a screen reader and the keyboard
    under->set_focusable(false);
    kit::MarkDecorative(*under);
    under->signal_clicked().connect([turn] { (*turn)(); });
    append(*under);
  }
  if (lines) append(*lines);
}

}  // namespace urnw::sidecar::bot
