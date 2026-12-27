// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/PrivacyParts.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"

namespace urnw::sidecar::settings {
namespace {

using Store = urnet::SidecarPrivacyStore;

// Another program's text: on one line, and from the left in every language.
std::string PathLine(const std::string& path) {
  std::string line = path;
  for (char& letter : line)
    if (letter == '\n' || letter == '\r' || letter == '\t') letter = ' ';
  return "\u2066" + SanitizeExternalDisplayText(line) + "\u2069";
}

std::string KindWords(const std::string& kind) {
  if (kind == "transcript") return T_("private_file_transcript", "Session transcript");
  if (kind == "subagent") return T_("private_file_subagent", "Subagent’s transcript");
  if (kind == "history") return T_("private_file_history", "Prompt history");
  if (kind == "paste") return T_("private_file_paste", "Saved paste");
  if (kind == "spill") return T_("private_file_spill", "Saved tool output");
  if (kind == "snapshot") return T_("private_file_snapshot", "File snapshot");
  if (kind == "shell_snapshot") return T_("private_file_shell_snapshot", "Shell snapshot");
  if (kind == "debug") return T_("private_file_debug", "Log");
  if (kind == "database") return T_("private_file_database", "Database");
  return T_("private_file_other", "Session file");
}

// How it stands with a file. One that this version doesn't know still holds the value.
std::string StatusWords(const Store& store) {
  const std::string& id = store.StatusId;
  const auto places = static_cast<unsigned long>(std::max<int64_t>(0, store.Count));
  if (id == urnet::SidecarPrivacyStoreFound)
    return Format(TN_("private_file_found", "Holds the value in {} place",
                      "Holds the value in {} places", places),
                  CountText(store.Count));
  if (id == urnet::SidecarPrivacyStoreRedacted)
    return Format(
        TN_("private_file_redacted", "Redacted in {} place", "Redacted in {} places", places),
        CountText(store.Count));
  if (id == urnet::SidecarPrivacyStoreNext)
    return T_("private_file_next", "Next to be redacted");
  if (id == urnet::SidecarPrivacyStoreInUse)
    return T_("private_file_in_use", "In use. It’s redacted once its session ends.");
  if (id == urnet::SidecarPrivacyStoreGone)
    return T_("private_file_gone",
              "Not changed. The file was moved or removed first. If it was moved, it still holds "
              "the value: look again to find it.");
  if (id == urnet::SidecarPrivacyStoreAskAgain)
    return T_("private_file_ask_again",
              "Not changed. The value now stands in a model’s reasoning too, which its provider "
              "sealed, so the session may not resume after a redaction. Look again to decide.");
  if (id == urnet::SidecarPrivacyStoreVersion)
    return T_("private_file_version",
              "Still holds the value. The file is from a version of the harness that URnetwork "
              "doesn’t know.");
  if (id == urnet::SidecarPrivacyStoreFormat)
    return T_("private_file_format",
              "Still holds the value. A redaction would break the file’s format.");
  if (id == urnet::SidecarPrivacyStoreDatabase)
    return T_("private_file_in_database",
              "Still holds the value. URnetwork can’t redact in a database.");
  if (id == urnet::SidecarPrivacyStoreLinked)
    return T_("private_file_linked", "Still holds the value. Another place links to this file.");
  if (id == urnet::SidecarPrivacyStoreSize)
    return T_("private_file_size", "Still holds the value. The file is too large.");
  if (id == urnet::SidecarPrivacyStorePermission)
    return T_("private_file_permission",
              "Still holds the value. URnetwork may not replace this file.");
  return T_("private_file_kept", "Not changed. It still holds the value.");
}

std::string NoteOf(const std::string& id, const Store& store) {
  if (id == urnet::SidecarPrivacyStoreNoteLeft)
    return Format(
        TN_("private_file_note_left",
            "{} place keeps the value: the harness reads it itself, as an id, a path or a number.",
            "{} places keep the value: the harness reads them itself, as ids, paths or numbers.",
            static_cast<unsigned long>(std::max<int64_t>(0, store.Left))),
        CountText(store.Left));
  if (id == urnet::SidecarPrivacyStoreNoteSealed)
    return T_("private_file_note_sealed",
              "The value stands in a model’s reasoning, which its provider sealed. The session "
              "may not resume after a redaction.");
  if (id == urnet::SidecarPrivacyStoreNoteSnapshot)
    return T_("private_file_note_snapshot",
              "If you go back to this snapshot, your file gets the redaction’s marker in place of "
              "the value.");
  return {};
}

std::string NoteOfAll(const std::string& id) {
  if (id == urnet::SidecarPrivacyStoreNoteLeft)
    return T_("private_files_note_left",
              "Some places keep the value: the harness reads them itself, as ids, paths or "
              "numbers.");
  if (id == urnet::SidecarPrivacyStoreNoteSealed)
    return T_("private_files_note_sealed",
              "The value stands in a model’s reasoning, which its provider sealed. Some sessions "
              "may not resume after a redaction.");
  if (id == urnet::SidecarPrivacyStoreNoteSnapshot)
    return T_("private_files_note_snapshot",
              "If you go back to a snapshot among them, your file gets the redaction’s marker in "
              "place of the value.");
  return {};
}

std::vector<std::string> NotesOf(const Store& store) {
  std::vector<std::string> notes;
  for (const std::string& id : ValuesOf(store.NoteIds)) {
    std::string note = NoteOf(id, store);
    if (!note.empty()) notes.push_back(std::move(note));
  }
  return notes;
}

// What the last search didn't reach, or that it found nothing.
std::string SearchWords(const std::string& id) {
  if (id == urnet::SidecarPrivacyStoresNoteMore)
    return T_("private_files_more",
              "Not every file was looked through. More of them may hold the value.");
  if (id == urnet::SidecarPrivacyStoresNoteUnread)
    return T_("private_files_unread", "Some files couldn’t be read. They may hold the value.");
  if (id == urnet::SidecarPrivacyStoresNoteNotFound)
    return T_("private_files_not_found",
              "The value wasn’t found in the harness files on this device that URnetwork can "
              "read.");
  return {};
}

void Say(Gtk::Label& label, const std::string& words) {
  label.set_text(words);
  label.set_visible(!words.empty());
}

std::string Joined(const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) text += (text.empty() ? "" : "\n") + line;
  return text;
}

}  // namespace

std::string FoundName(const urnet::SidecarPrivacyRow& found) {
  return found.KindClass == "vendor" && !found.Kind.empty()
             ? SanitizeExternalDisplayText(found.Kind)
             : std::string(T_("private_secret", "Secret"));
}

std::string FieldNames(const std::optional<urnet::StringList>& names) {
  std::string text;
  for (const std::string& name : ValuesOf(names)) {
    if (!text.empty()) text += OwnZero().empty() ? ", " : "\u060C ";
    text += InSentence(SanitizeExternalDisplayText(name));
  }
  return text;
}

void AddCopies(std::vector<std::string>& lines,
               const std::optional<urnet::SidecarPrivacyCaveatList>& copies) {
  for (const auto& copy : ValuesOf(copies)) {
    std::string line = JoinFacts({SanitizeExternalDisplayText(copy.Provider),
                                  SanitizeExternalDisplayText(copy.Model),
                                  bot::EvidenceWords(copy.Label), AgoText(copy.AtMs)});
    if (!line.empty()) line = Format(T_("private_already_sent", "Already sent to {}"), line);
    if (copy.Rotate || copy.Possible) {
      if (!line.empty()) line += "\n";
      line += T_("private_sent", "A recipient may still have a copy. Rotate this secret.");
    }
    if (!line.empty()) lines.push_back(line);
  }
}

std::vector<std::string> ReachLines(const urnet::SidecarPrivacySnapshot& now) {
  std::vector<std::string> lines;
  if (!now.Unreached.empty())
    lines.push_back(T_("private_unreached",
                       "Earlier terminal output and logs, paste buffers, notifications, "
                       "screenshots and pasted copies may still contain the text."));
  if (0 < now.ExportCount)
    lines.push_back(Format(TN_("private_exports_hold", "{} earlier export still contains it.",
                               "{} earlier exports still contain it.",
                               static_cast<unsigned long>(now.ExportCount)),
                           CountText(now.ExportCount)));
  if (now.NeverLeft)
    lines.push_back(T_("private_never_left", "It never left your devices in the clear."));
  AddCopies(lines, now.Caveats);
  return lines;
}

// The files of one harness, and one button for all that can be redacted.
class PrivacyFiles::Tool : public Gtk::Box {
 public:
  explicit Tool(std::function<void(Asked)> ask)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 8), ask_(std::move(ask)) {
    title_ = MakeSectionTitle({});
    append(*title_);
    append(files_);
    all_ = MakeButton(ButtonKind::Secondary, {"", [this] { ask_(whole_); }});
    all_->set_halign(Gtk::Align::START);
    append(*all_);
  }

  void Show(const urnet::SidecarPrivacyStoreTool& tool, int64_t version, bool busy) {
    const std::string name = SanitizeExternalDisplayText(tool.Name);
    title_->set_text(name);
    const auto& stores = ValuesOf(tool.Stores);
    std::vector<std::string> keys;
    for (const Store& store : stores) keys.push_back(std::to_string(store.Index));
    files_.Show(keys, [&](Row& row, size_t at) {
      const Store& store = stores[at];
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetTitle(KindWords(store.Kind));
      const std::vector<std::string> notes = NotesOf(store);
      row.SetNote(PathLine(store.Path) + "\n" + StatusWords(store) +
                  (notes.empty() ? "" : "\n" + Joined(notes)));
      if (!store.CanRedact || busy) {
        row.SetValue("");
        return;
      }
      Asked asked{version, store.Index, false, {}, notes, PathLine(store.Path)};
      asked.title = Format(T_("private_file_ask", "Redact in this file of {}?"),
                           InSentence(SanitizeExternalDisplayText(store.Harness)));
      asked.lines.insert(asked.lines.begin(), KindWords(store.Kind));
      row.SetAction(Action{T_("private_file_redact", "Redact there too"),
                           [this, asked] { ask_(asked); }});
    });
    all_->set_visible(0 < tool.AllCount && !busy);
    if (tool.AllCount <= 0) return;
    const auto count = static_cast<unsigned long>(tool.AllCount);
    all_->set_label(Format(TN_("private_files_redact_all", "Redact in {} file",
                               "Redact in all {} files", count),
                           CountText(tool.AllCount)));
    WrapButton(*all_);
    whole_ = Asked{version, tool.AllIndex, true, {}, {}, {}};
    whole_.title = Format(TN_("private_files_ask_all", "Redact in {0} file of {1}?",
                              "Redact in all {0} files of {1}?", count),
                          CountText(tool.AllCount), InSentence(name));
    for (const std::string& id : ValuesOf(tool.AllNoteIds)) {
      const std::string note = NoteOfAll(id);
      if (!note.empty()) whole_.lines.push_back(note);
    }
  }

 private:
  const std::function<void(Asked)> ask_;
  Gtk::Label* title_ = nullptr;
  KeyedGroup files_;
  Gtk::Button* all_ = nullptr;
  Asked whole_;
};

PrivacyFiles::PrivacyFiles(Gtk::Widget& over, Acts acts)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 12), acts_(std::move(acts)), question_(over) {
  append(*MakeNote(T_("private_files_line",
                      "A harness keeps files of its own on this device, such as the text of a "
                      "session. URnetwork can redact a value there too, and asks you before it "
                      "changes a file.")));
  values_ = MakeParagraph({});
  append(*values_);
  note_ = MakeParagraph({});
  append(*note_);
  search_ = MakeButton(ButtonKind::Secondary, {"", [this] { acts_.search(version_, -1); }});
  search_->set_halign(Gtk::Align::START);
  append(*search_);
  reading_ = MakeSkeletonRows(3);
  append(*reading_);
  append(toolsBox_);
  unsearched_ = MakeNote({});
  append(*unsearched_);
  backups_ = MakeNote(
      T_("private_files_backups", "Backups of these files may still hold the value."));
  append(*backups_);
}

PrivacyFiles::~PrivacyFiles() = default;

bool PrivacyFiles::Has(const Reading& now) {
  return !ValuesOf(now.StoreTools).empty() || !now.StoresNoteId.empty() ||
         !now.StoresSearchId.empty() || !ValuesOf(now.StoresUnsearched).empty();
}

void PrivacyFiles::ShowRow(Row& row, const Reading& now) {
  row.SetTitle(T_("private_files_title", "Files of your harnesses"));
  row.ShowWhole();
  row.SetNote(now.StoresOfferedCount <= 0
                  ? std::string()
                  : Format(TN_("private_files_offered", "{} file can be redacted",
                               "{} files can be redacted",
                               static_cast<unsigned long>(now.StoresOfferedCount)),
                           CountText(now.StoresOfferedCount)));
  row.SetGo();
}

void PrivacyFiles::Show(const Reading* now) {
  // the file may be another one in a later reading
  if (asked_ && (!now || now->Busy || now->Version != asked_->version)) {
    asked_.reset();
    ShowQuestion();
  }
  if (!now) return;
  version_ = now->Version;
  std::vector<std::string> values;
  for (const auto& found : ValuesOf(now->Entries))
    if (found.StoresShown)
      values.push_back(
          JoinFacts({FoundName(found), SanitizeExternalDisplayText(found.Tail)}));
  Say(*values_, Joined(values));
  Say(*note_, SearchWords(now->StoresNoteId));
  const bool goesOn = now->StoresSearchId == urnet::SidecarPrivacyStoresSearchGoOn;
  search_->set_visible(!now->Busy &&
                       (goesOn || now->StoresSearchId == urnet::SidecarPrivacyStoresSearchAgain));
  search_->set_label(goesOn ? T_("private_files_go_on", "Keep looking")
                            : T_("waiting_look_again", "Look again"));

  const auto& tools = ValuesOf(now->StoreTools);
  reading_->set_visible(now->Busy && tools.empty());
  while (tools_.size() < tools.size()) {
    tools_.push_back(Gtk::make_managed<Tool>([this](Asked asked) { Ask(std::move(asked)); }));
    toolsBox_.append(*tools_.back());
  }
  for (size_t i = 0; i < tools_.size(); ++i) {
    tools_[i]->set_visible(i < tools.size());
    if (i < tools.size()) tools_[i]->Show(tools[i], now->Version, now->Busy);
  }
  std::vector<std::string> unsearched;
  for (const std::string& harness : ValuesOf(now->StoresUnsearched))
    unsearched.push_back(
        Format(T_("private_files_unsearched",
                  "{} keeps files that URnetwork can’t search. They may hold the value."),
               InSentence(SanitizeExternalDisplayText(harness))));
  Say(*unsearched_, Joined(unsearched));
  backups_->set_visible(now->StoresBackups);
}

void PrivacyFiles::Ask(Asked asked) {
  if (asked.version != version_) return;
  asked_ = std::move(asked);
  asked_->id = ++asks_;
  ShowQuestion();
}

void PrivacyFiles::ShowQuestion() {
  if (!asked_) {
    question_.Show(std::nullopt);
    return;
  }
  account::ActSheet::Face face;
  face.id = asked_->id;
  face.phase = (asked_->all ? "all " : "one ") + std::to_string(asked_->index);
  face.title = asked_->title;
  face.act = Action{T_("private_file_redact", "Redact there too"),
                    [this] {
                      // once: the next reading closes the question
                      if (!asked_ || std::exchange(asked_->sent, true)) return;
                      acts_.redact(asked_->version, asked_->index, asked_->all);
                      ShowQuestion();
                    },
                    true};
  // what can't be undone is read to its end first
  face.act->approves = true;
  face.busy = asked_->sent;
  face.left = [this] { asked_.reset(); };
  if (!question_.Show(face)) return;
  Gtk::Box& words = question_.column();
  for (size_t i = 0; i < asked_->lines.size(); ++i) {
    words.append(*MakeParagraph(asked_->lines[i]));
    // under the file's kind
    if (i == 0 && !asked_->path.empty()) words.append(*MakeNote(asked_->path));
  }
  words.append(*MakeParagraph(
      T_("private_file_ask_line",
         "URnetwork writes a marker in place of the value. This can’t be undone.")));
}

}  // namespace urnw::sidecar::settings
