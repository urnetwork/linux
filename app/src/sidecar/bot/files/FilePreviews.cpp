// Pictures of the file's pages, without a sidecar.
// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include <memory>
#include <string>
#include <utility>

#include "sidecar/Page.hpp"
#include "sidecar/bot/files/FileArea.hpp"
#include "sidecar/bot/files/FileScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int64_t kChanged = 1'798'034'520'000;

const char* const kText =
    "# Release notes\n\n"
    "## 3.4.1\n\n"
    "- The timeout for uploads is 90 seconds, and one that was cut goes on where it stopped "
    "instead of from the start.\n"
    "- `config/server.toml` has a new key, `upload.resume`.\n"
    "- Größere Dateien und 日本語 names keep their place.\n\n"
    "## 3.4.0\n\n"
    "- Backups run every night at 02:00.\n"
    "- The old key is read until 4.0.\n";

urnet::FileEditorCard CardOf(const std::string& path, const std::string& why) {
  urnet::FileEditorCard card;
  card.key = card.path = path;
  card.name = path.substr(path.rfind('/') + 1);
  card.location = "studio · ~/work/server";
  card.why = why;
  card.preview = kText;
  card.writer = "build-helper";
  card.changed_at_millis = kChanged;
  card.byte_count = 18'432;
  return card;
}

FileShown FilesOf() {
  FileShown shown;
  shown.version = 1;
  auto& view = shown.view;
  view.version = 1;
  view.words = "release notes";
  view.can_search = true;
  auto first = CardOf("docs/release/RELEASE-NOTES.md", "changed in this session");
  auto second = CardOf("packages/desktop/docs/release-notes/2026/december/NOTES.md", "same words");
  second.preview = "Release notes for the desktop app";
  second.draft_ids = urnet::StringList{"draft-1", "draft-2"};
  auto third = CardOf("vendor/tool/RELEASE_NOTES", "same name");
  third.read_only = "belongs to another package";
  view.cards = urnet::FileEditorCardList{first, second, third};
  view.more_count = 14;
  view.coverage = urnet::StringList{"The laptop is offline. Its files weren’t searched."};
  return shown;
}

// A file that an email is about, and what only deleted mail names.
FileShown MailOf() {
  FileShown shown = FilesOf();
  auto& view = shown.view;
  view.words = "hotel";
  view.more_count = 0;
  view.coverage.reset();
  auto trip = CardOf("travel/BOOKING.md", "");
  trip.why_kind_id = urnet::FileEditorWhyMail;
  trip.why_from = "Dana";
  trip.why_words = "the hotel by the river";
  trip.why_millis = kChanged;
  trip.why_message_id = "m1";
  trip.why_marks = urnet::IntList{4, 9};
  trip.changed_by_id = urnet::FileEditorByAgent;
  trip.writer = "Codex";
  trip.writer_device = "laptop";
  auto own = trip;
  own.key = own.path = "travel/COSTS.md";
  own.name = "COSTS.md";
  own.why_kind_id = urnet::FileEditorWhyMailYou;
  own.changed_by_id = urnet::FileEditorByYou;
  own.changed_now = true;
  own.writer.clear();
  own.writer_device.clear();
  view.cards = urnet::FileEditorCardList{trip, own};
  view.deleted_cards = urnet::FileEditorCardList{CardOf("travel/OLD.md", "")};
  view.deleted_count = 1;
  return shown;
}

FileShown ReadingOf() {
  FileShown shown = FilesOf();
  shown.view.reading = true;
  shown.view.more_count = 0;
  for (auto& card : *shown.view.cards) card.preview.clear();
  return shown;
}

FileShown NamesOf() {
  FileShown shown = FilesOf();
  shown.view.names_only = true;
  shown.view.more_count = 0;
  (*shown.view.cards)[2].location = "laptop · ~/work/tool";
  return shown;
}

FileShown EditorOf() {
  FileShown shown;
  shown.version = 1;
  auto& view = shown.view;
  view.version = 1;
  view.path = "docs/release/RELEASE-NOTES.md";
  auto& file = view.file.emplace();
  file.path = view.path;
  file.state = "opened";
  file.writer = "build-helper";
  file.changed_at_millis = kChanged;
  view.editable = view.can_save = view.can_undo = view.can_export = true;
  urnet::FileEditorText text;
  text.revision = view.text_revision = 1;
  text.text = kText;
  shown.text = std::make_shared<const urnet::FileEditorText>(std::move(text));
  return shown;
}

FileShown DraftOf() {
  FileShown shown = EditorOf();
  shown.view.dirty = shown.view.can_discard = true;
  shown.view.waiter = "build-helper";
  shown.view.find = "key";
  shown.view.match_count = 2;
  shown.view.cursor = 184;
  shown.view.can_advance = true;
  return shown;
}

FileShown ReadOnlyOf() {
  FileShown shown = EditorOf();
  shown.view.file->read_only = "belongs to another package";
  shown.view.editable = shown.view.can_save = shown.view.can_undo = false;
  return shown;
}

FileShown LongOf() {
  FileShown shown = EditorOf();
  urnet::FileEditorText text = *shown.text;
  text.text.clear();
  for (int i = 1; i <= 12000; ++i) {
    text.text += "line " + std::to_string(i) +
                 " of a file with many of them, some of which are "
                 "longer than the window is wide and go on below\n";
  }
  text.cursor = 600'000;
  shown.text = std::make_shared<const urnet::FileEditorText>(std::move(text));
  return shown;
}

FileShown ConflictOf() {
  FileShown shown = EditorOf();
  auto& conflict = shown.view.conflict.emplace();
  conflict.writer = "build-helper";
  conflict.changed_at_millis = kChanged;
  conflict.can_resolve = true;
  const auto line = [](const char* kind, const std::string& text, int64_t count = 0) {
    urnet::SidecarDiffLine diff;
    diff.kind = kind;
    diff.text = text;
    diff.count = count;
    return diff;
  };
  conflict.changes = urnet::SidecarDiffLineList{
      line(urnet::SidecarDiffFold, "", 4),
      line(urnet::SidecarDiffSame, "## 3.4.1"),
      line(urnet::SidecarDiffRemoved, "- The timeout for uploads is 90 seconds."),
      line(urnet::SidecarDiffAdded,
           "- The timeout for uploads is 120 seconds, and one that was cut goes on where it "
           "stopped instead of from the start."),
      line(urnet::SidecarDiffSame, "- `config/server.toml` has a new key, `upload.resume`."),
      line(urnet::SidecarDiffFold, "", 5)};
  return shown;
}

}  // namespace

void AddFilePreviews(Areas& areas) {
  const auto add = [&areas](const char* name, FileShown (*sample)()) {
    areas.AddPreview(name, {Section::Bot, {}, [sample](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<FileScreen>(context);
                              screen->ShowSample(sample());
                              return screen;
                            }});
  };
  add("file-which", FilesOf);
  add("file-mail", MailOf);
  add("file-reading", ReadingOf);
  add("file-names", NamesOf);
  add("file-editor", EditorOf);
  add("file-draft", DraftOf);
  add("file-read-only", ReadOnlyOf);
  add("file-long", LongOf);
  add("file-conflict", ConflictOf);
  AddDocumentPreviews(areas);
}

}  // namespace urnw::sidecar::bot

#endif
