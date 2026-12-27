// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/ApprovalLines.hpp"

#include <algorithm>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/ApprovalWords.hpp"

namespace urnw::sidecar::settings {
namespace {

using Value = ApprovalLine::Value;
using NoteValue = urnet::SidecarApprovalNoteValue;

// The core writes what can't be seen as codes and the sdk takes out what turns a
// direction, so the text of a value stands here as it comes. Nothing for a value that
// this build can't write whole.
std::optional<Value> ValueOf(const NoteValue& value) {
  const std::string& kind = value.kind_id;
  if (kind == urnet::SidecarApprovalValueCount) return Value{CountText(value.number)};
  if (kind == urnet::SidecarApprovalValueSize) return Value{StoredSize(value.number)};
  if (kind == urnet::SidecarApprovalValueTime)
    return Value{InOwnDigits(LocalDateTime(value.number / 1000))};
  if (kind == urnet::SidecarApprovalValueDay) return Value{DayText(value.number)};
  if (kind == urnet::SidecarApprovalValueAmount) {
    if (value.text != "USD") return std::nullopt;
    return Value{MoneyText(value.number, Money::Exact)};
  }
  if (kind == urnet::SidecarApprovalValueWord) {
    const std::string words = ApprovalValueWords(value.id);
    if (!words.empty()) return Value{words};
  }
  const bool isContent = kind == urnet::SidecarApprovalValueContent;
  if (value.text.empty() && !isContent) return std::nullopt;
  if (value.text.empty()) return Value{T_("none", "None")};
  return Value{value.text, kind == urnet::SidecarApprovalValueCode ||
                               kind == urnet::SidecarApprovalValueMember};
}

// All the values, or the core's whole line where one of them can't be written.
std::vector<Value> ValuesOfField(const urnet::SidecarApprovalField& field) {
  std::vector<Value> values;
  for (const NoteValue& value : ValuesOf(field.values)) {
    const auto shown = ValueOf(value);
    if (!shown) {
      values.clear();
      break;
    }
    values.push_back(*shown);
  }
  if (values.empty()) values.push_back(Value{ApprovalFieldText(field.label_id, field.text)});
  return values;
}

bool HasLines(const std::string& text) { return text.find('\n') != std::string::npos; }

std::string LabelOf(const std::string& id, const std::string& name, bool calendar = false) {
  const std::string words = ApprovalFieldLabel(id, calendar);
  if (!words.empty()) return words;
  if (!name.empty()) return name;
  return id.empty() ? T_("approval_field_details", "Details") : id;
}

void Add(std::string& digest, const std::string& part) {
  digest += std::to_string(part.size()) + ":" + part;
}

Gtk::Label* MakeText(const Glib::ustring& text, const char* style) {
  auto* label = MakeParagraph(text);
  label->remove_css_class("ur-sc-body");
  label->add_css_class(style);
  return label;
}

Gtk::Label* MakeValue(const Value& value) {
  auto* label = MakeText(value.text, value.code ? "ur-sc-code" : "ur-sc-body");
  if (value.code) {
    label->set_direction(Gtk::TextDirection::LTR);
    label->set_wrap_mode(Pango::WrapMode::CHAR);
  }
  return label;
}

Gtk::Widget* MakeUnder(const ApprovalLine& line) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  auto* name = MakeText(line.label, "ur-sc-detail");
  box->append(*name);
  for (const Value& value : line.values) {
    auto* label = MakeValue(value);
    gtk_accessible_update_relation(GTK_ACCESSIBLE(label->gobj()),
                                   GTK_ACCESSIBLE_RELATION_LABELLED_BY, name->gobj(), label->gobj(),
                                   nullptr, -1);
    box->append(*label);
  }
  return box;
}

}  // namespace

std::vector<ApprovalLine> ApprovalLinesOf(const ApprovalFields& fields, bool calendar) {
  std::vector<ApprovalLine> lines;
  for (const auto& field : ValuesOf(fields)) {
    ApprovalLine line;
    line.label = LabelOf(field.label_id, field.name, calendar);
    if (field.entry_number > 0) line.label += " (" + CountText(field.entry_number) + ")";
    if (field.outside)
      line.label = JoinFacts({line.label, T_("bot_run_untrusted_text", "Untrusted text")});
    line.values = ValuesOfField(field);
    line.under = field.outside || line.values.size() > 1 || HasLines(line.values.front().text);
    if (field.changes) {
      const std::string before = std::string(T_("settings_calendar_before", "Before")) + ": " +
                                 ApprovalFieldText(field.label_id, field.before);
      if (line.under || HasLines(before)) {
        line.under = true;
        line.values.push_back(Value{before});
      } else {
        line.values.front().text += "\n" + before;
      }
    }
    lines.push_back(std::move(line));
  }
  return lines;
}

std::vector<ApprovalSentence> ApprovalSentencesOf(const ApprovalNotes& notes) {
  std::vector<ApprovalSentence> sentences;
  for (const auto& note : ValuesOf(notes)) {
    ApprovalSentence sentence;
    std::string device, time, day;
    int64_t count = 0, days = 0;
    for (const NoteValue& value : ValuesOf(note.values)) {
      if (value.kind_id == urnet::SidecarApprovalValueContent)
        sentence.lines.push_back(
            {LabelOf(value.id, {}), {Value{value.text}}, HasLines(value.text)});
      // who did what may already have been done, and when: these stand in the sentence
      if (value.id == "device" && value.kind_id == urnet::SidecarApprovalValueDevice)
        device = value.text;
      if (value.id == "time" && value.kind_id == urnet::SidecarApprovalValueTime) {
        if (const auto shown = ValueOf(value)) time = shown->text;
      }
      if (value.kind_id == urnet::SidecarApprovalValueDay) day = DayText(value.number);
      if (value.id == "count") count = value.number;
      if (value.id == "days") days = value.number;
    }
    sentence.words =
        ApprovalNoteWords(note.id, ApprovalFieldLabel(note.field_id), device, time);
    if (sentence.words.empty())
      sentence.words = SignsOutWords(note.id, device, day, count, days);
    // the core's sentence has its values in it
    if (sentence.words.empty()) sentence = ApprovalSentence{note.text, {}};
    if (!sentence.words.empty()) sentences.push_back(std::move(sentence));
  }
  return sentences;
}

std::vector<ApprovalSentence> ApprovalReasonsOf(const urnet::SidecarApprovalDetail& detail) {
  std::vector<ApprovalSentence> reasons = ApprovalSentencesOf(detail.reasons);
  if (!detail.instead) return reasons;
  urnet::SidecarApprovalNote instead = *detail.instead;
  // a Flatpak reaches no security key
  if (g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS)) {
    if (instead.id == urnet::SidecarApprovalNoteInsteadKey) {
      reasons.push_back({T_("settings_approvals_presence",
                            "This request needs a device with a presence key."),
                         {}});
      return reasons;
    }
    if (instead.id == urnet::SidecarApprovalNoteInsteadDeviceKey)
      instead.id = urnet::SidecarApprovalNoteInsteadDevice;
  }
  for (ApprovalSentence& sentence : ApprovalSentencesOf(urnet::SidecarApprovalNoteList{instead}))
    reasons.push_back(std::move(sentence));
  return reasons;
}

std::string ApprovalWordsOf(const std::vector<ApprovalSentence>& sentences) {
  std::string words;
  for (const ApprovalSentence& sentence : sentences)
    words += (words.empty() ? "" : "\n") + sentence.words;
  return words;
}

std::string ApprovalDigest(const std::vector<ApprovalLine>& lines) {
  std::string digest;
  for (const ApprovalLine& line : lines) {
    Add(digest, line.label);
    Add(digest, std::to_string(line.values.size()));
    for (const Value& value : line.values) Add(digest, value.text);
  }
  return digest;
}

std::string ApprovalDigest(const std::vector<ApprovalSentence>& sentences) {
  std::string digest;
  for (const ApprovalSentence& sentence : sentences) {
    Add(digest, sentence.words);
    Add(digest, ApprovalDigest(sentence.lines));
  }
  return digest;
}

Gtk::Widget* MakeApprovalLines(const std::vector<ApprovalLine>& lines) {
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  box->set_valign(Gtk::Align::CENTER);
  for (const ApprovalLine& line : lines)
    box->append(line.under ? *MakeUnder(line)
                           : *MakeFact(line.label, *MakeValue(line.values.front())));
  return box;
}

void ApprovalLinesCard::Show(const std::vector<ApprovalLine>& lines) {
  const std::string digest = ApprovalDigest(lines);
  if (digest != shown_) {
    shown_ = digest;
    Clear();
    if (!lines.empty()) AddBlock(*MakeApprovalLines(lines));
  }
  set_visible(!lines.empty());
}

ApprovalSentences::ApprovalSentences(bool warns)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), warns_(warns) {
  set_visible(false);
}

void ApprovalSentences::Show(const std::vector<ApprovalSentence>& sentences) {
  const std::string digest = ApprovalDigest(sentences);
  if (digest != shown_) {
    shown_ = digest;
    while (auto* child = get_first_child()) remove(*child);
    for (const ApprovalSentence& sentence : sentences) {
      auto* words = MakeParagraph(sentence.words);
      if (warns_) words->add_css_class("ur-sc-warned");
      append(*words);
      if (!sentence.lines.empty()) append(*MakeApprovalLines(sentence.lines));
    }
  }
  set_visible(!sentences.empty());
}

}  // namespace urnw::sidecar::settings
