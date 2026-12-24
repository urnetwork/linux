// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/FileCard.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int kPreviewLines = 5;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

std::string FileChangedWords(const std::string& writer, int64_t atMillis) {
  if (atMillis == 0) return Shown(writer);
  const std::string at = InSentence(ClockText(atMillis));
  return writer.empty() ? Format(T_("bot_file_changed", "Changed {}"), at)
                        : Format(T_("bot_file_changed_by", "Changed {0} by {1}"), at,
                                 InSentence(Shown(writer)));
}

FileCard::FileCard(const urnet::FileEditorCard& card, std::function<void()> open) {
  add_css_class("flat");
  add_css_class("ur-bot-filecard");
  auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  std::string read = Shown(card.name);
  words->append(*MakeWords(Shown(card.name), "ur-sc-body", false));
  const auto note = [&](const std::string& text) {
    if (text.empty()) return;
    words->append(*MakeWords(text, "ur-sc-detail", false));
    read += ". " + text;
  };
  note(JoinFacts({Shown(card.path), Shown(card.why)}));
  note(JoinFacts({Shown(card.location),
                  card.byte_count > 0 ? StoredSize(card.byte_count) : std::string(),
                  FileChangedWords(card.writer, card.changed_at_millis)}));
  if (!card.preview.empty()) {
    // a look at its start, with each line on one of its own
    std::string preview = Shown(card.preview);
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
    words->append(*code);
  }
  if (!card.read_only.empty())
    note(JoinFacts({T_("bot_file_cant_edit", "Can’t be edited here yet"), Shown(card.read_only)}));
  if (!ValuesOf(card.draft_ids).empty()) note(T_("bot_file_draft", "You have unsaved changes"));
  set_child(*words);
  kit::SetAccessibleLabel(*this, read);
  signal_clicked().connect(std::move(open));
}

}  // namespace urnw::sidecar::bot
