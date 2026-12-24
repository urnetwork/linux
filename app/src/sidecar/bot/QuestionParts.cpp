// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/QuestionParts.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// What is asked, without what the person answered.
std::string AskedOf(const urnet::SidecarRunQuestion& question) {
  urnet::SidecarRunQuestionPartList parts = ValuesOf(question.parts);
  for (auto& part : parts) {
    part.other.clear();
    part.other_chosen = false;
    if (!part.options) continue;
    for (auto& option : *part.options) option.chosen = false;
  }
  return question.key +
         nlohmann::json(parts).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace

QuestionParts::QuestionParts(Actions actions)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), actions_(std::move(actions)) {}

void QuestionParts::Set(const urnet::SidecarRunQuestion& question, bool enabled) {
  const auto& parts = ValuesOf(question.parts);
  const std::string digest = AskedOf(question);
  if (digest != digest_) {
    digest_ = digest;
    while (auto* child = get_first_child()) remove(*child);
    options_.clear();
    fields_.clear();
    recommended_ = nullptr;
    for (size_t i = 0; i < parts.size(); ++i) AddPart(parts[i], i);
  }
  size_t at = 0;
  for (size_t i = 0; i < parts.size() && i < fields_.size(); ++i) {
    for (const auto& option : ValuesOf(parts[i].options)) {
      if (at >= options_.size()) break;
      options_[at].chosen = option.chosen;
      options_[at].row->SetChoice(option.chosen);
      options_[at].row->set_sensitive(enabled);
      ++at;
    }
    fields_[i]->Set(parts[i].other);
    fields_[i]->set_sensitive(enabled);
  }
}

void QuestionParts::AddPart(const urnet::SidecarRunQuestionPart& part, size_t index) {
  auto* asked = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  if (index > 0) asked->set_margin_top(8);
  if (!part.header.empty()) asked->append(*MakeOutside(part.header, "ur-sc-detail"));
  auto* question = MakeOutside(part.question);
  g_object_set(question->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  asked->append(*question);
  append(*asked);
  const auto& options = ValuesOf(part.options);
  const auto at = static_cast<int64_t>(index);
  if (!options.empty()) {
    auto* group = Gtk::make_managed<Group>();
    for (const auto& option : options) {
      auto* row = Gtk::make_managed<Row>(Shown(option.label));
      row->ShowWhole();
      row->SetNoteLines(-1);
      row->SetNote(JoinFacts({option.recommended ? T_("plan_recommended", "Recommended") : "",
                              Shown(option.description)}));
      const size_t place = options_.size();
      row->OnPress([this, at, id = option.option, multiple = part.multiple, place] {
        actions_.choose(at, id, !(options_[place].chosen && multiple));
      });
      group->Add(*row);
      options_.push_back({row, option.chosen});
      if (option.recommended) recommended_ = row;
      if (option.preview.empty()) continue;
      auto* preview = MakeExact(option.preview);
      group->AddBlock(*preview);
      if (option.recommended) recommended_ = preview;
    }
    append(*group);
  }
  auto* field = Gtk::make_managed<AnswerField>(
      options.empty() ? T_("bot_thr_reply", "Reply") : T_("plan_other", "Other"),
      [this, at](const std::string& text) { actions_.setOther(at, !text.empty(), text); });
  fields_.push_back(field);
  append(*field);
}

}  // namespace urnw::sidecar::bot
