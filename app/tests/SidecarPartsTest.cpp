// Parts of the sidecar's pages on a display. The sheet of Account's acts
// (sidecar/account/AccountParts.hpp): an invitation, a key and a token are given once, so
// it keeps them while the person is on the page, whatever becomes of the window, and lets
// them go when the page is left. What an approval holds (settings/ApprovalLines.hpp):
// nothing of it is left out, not even what this build has no words for. A windowed list
// that goes to a row and says what is in view (WindowedList.hpp). The storage that isn't in
// use (storage/LeftStorage.hpp): another person's has no delete, and a delete asks first.
// The app's Go compiler (storage/GoCompiler.hpp): it goes without a question.
// Over the composer of a run (bot/RunComposer.hpp): where a message waits for a model, the
// list of models is a press away, and what was typed stays.
// Bot's tab (SectionTabs.hpp): a dot while an agent waits for the person, which moves nothing.
// The app's own objects draw them; a runner with no display skips it (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <functional>
#include <string>
#include <vector>

#include "DrawnFrames.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/SectionTabs.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/RunComposer.hpp"
#include "sidecar/settings/ApprovalLines.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "sidecar/storage/GoCompiler.hpp"
#include "sidecar/storage/LeftStorage.hpp"

using namespace urnw::sidecar;

namespace {

int failures = 0;

void Expect(bool holds, const std::string& what) {
  std::printf("%s %s\n", holds ? "ok  " : "FAIL", what.c_str());
  if (!holds) ++failures;
}

void Settle() {
  bool over = false;
  Glib::signal_timeout().connect_once([&over] { over = true; }, 200);
  while (!over) g_main_context_iteration(nullptr, TRUE);
  urnw::testing::DrawFrames(4);  // on a busy machine that time is over before the first
}

// Until `is` holds, for 10 s at most: a list of rows of different heights comes to rest over
// some frames, and how many depends on the machine.
void SettleUntil(const std::function<bool()>& is) {
  const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
  do {
    Settle();
  } while (!is() && g_get_monotonic_time() < end);
}

bool Says(Gtk::Widget& widget, const Glib::ustring& text) {
  if (auto* label = dynamic_cast<Gtk::Label*>(&widget); label && label->get_text() == text)
    return label->get_mapped();
  for (Gtk::Widget* child = widget.get_first_child(); child; child = child->get_next_sibling()) {
    if (Says(*child, text)) return true;
  }
  return false;
}

// Whether a window of the app says it.
bool Shown(const Glib::ustring& text) {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (Says(*window, text)) return true;
  }
  return false;
}

const Glib::ustring kKey = "synthetic-key-shown-once";

struct Page {
  Page() {
    window.set_default_size(700, 500);
    window.set_child(places);
    places.append(narrow);
    places.append(wide);
    narrow.append(page);
    window.present();
    Settle();
  }

  // A key was made, as a controller's snapshot tells it.
  bool ShowKey(bool busy = false) {
    account::ActSheet::Face face;
    face.id = 1;
    face.phase = "made";
    face.title = "Key";
    face.act = Action{"Done", [this] { ++done; }};
    face.busy = busy;
    face.left = [this] { ++left; };
    const bool made = sheet.Show(face);
    if (made) sheet.column().append(*MakeParagraph(kKey));
    Settle();
    return made;
  }

  Gtk::Window window;
  Gtk::Box places{Gtk::Orientation::VERTICAL};
  Gtk::Box narrow{Gtk::Orientation::VERTICAL};
  Gtk::Box wide{Gtk::Orientation::VERTICAL};
  Gtk::Box page{Gtk::Orientation::VERTICAL};
  account::ActSheet sheet{page};
  int done = 0;
  int left = 0;
};

void AKeyStaysWhileThePageIsOpen() {
  Page page;
  Expect(page.ShowKey() && Shown(kKey), "a key that was made is shown");
  Expect(!page.ShowKey(true) && Shown(kKey), "another snapshot of it makes nothing again");
  page.window.minimize();
  Settle();
  Expect(Shown(kKey), "it stays when the window is minimised");
  page.window.unminimize();
  Gtk::Window other;
  other.present();
  Settle();
  Expect(Shown(kKey), "it stays when another window has the focus");
  other.close();

  // the window became wide: its page stands in another place
  page.narrow.remove(page.page);
  page.wide.append(page.page);
  Settle();
  Expect(Shown(kKey), "it stays when the page takes another place");
  Expect(page.left == 0, "nobody was told that the person closed it");
}

void AKeyGoesWithThePage() {
  {
    Page page;
    page.ShowKey();
    page.page.set_visible(false);
    Settle();
    Expect(!Shown(kKey), "it goes when the person leaves the page");
    page.page.set_visible(true);
    Settle();
    Expect(!Shown(kKey), "coming back doesn't show it");
  }
  Page page;
  page.ShowKey();
  page.sheet.Show(std::nullopt);
  Settle();
  Expect(!Shown(kKey) && page.left == 0, "it goes when the controller has it no more");
}

void AFieldSaysWhatIsWrong() {
  Gtk::Window window;
  account::LineField field("Uses", account::LineField::Kind::Number);
  window.set_child(field);
  window.present();
  std::string typed;
  field.onEdit = [&typed](const std::string& text) { typed = text; };
  field.Fill("12");
  Expect(field.text() == "12" && typed.empty(), "what the app fills in is no edit");
  field.SetWrong(true, "This list is full.");
  Settle();
  Expect(Shown("This list is full."), "a wrong field says why");
  field.SetWrong(false);
  Settle();
  Expect(!Shown("This list is full."), "and no more once it is right");
}

// ---- what an approval holds ----

urnet::SidecarApprovalNoteValue ValueOf(const char* kind, const std::string& text,
                                        int64_t number = 0, const char* id = "") {
  urnet::SidecarApprovalNoteValue value;
  value.id = id;
  value.kind_id = kind;
  value.text = text;
  value.number = number;
  return value;
}

urnet::SidecarApprovalField FieldOf(const char* label, const std::string& text,
                                    std::vector<urnet::SidecarApprovalNoteValue> values = {}) {
  urnet::SidecarApprovalField field;
  field.label_id = label;
  field.name = "core.name";
  field.text = text;
  field.values = std::move(values);
  return field;
}

std::vector<settings::ApprovalLine> LinesOf(const urnet::SidecarApprovalFieldList& fields) {
  return settings::ApprovalLinesOf(fields);
}

std::vector<settings::ApprovalSentence> SentencesOf(const urnet::SidecarApprovalNoteList& notes) {
  return settings::ApprovalSentencesOf(notes);
}

void NothingOfARequestIsLeftOut() {
  using urnet::SidecarApprovalField;
  const auto only = [](const SidecarApprovalField& field) {
    const auto lines = LinesOf({field});
    return lines.size() == 1 && lines[0].values.size() == 1 ? lines[0].values[0].text
                                                            : std::string("not one line");
  };
  Expect(only(FieldOf("record_kept", "3600", {ValueOf("count", "", 3600)})) == "3600",
         "a count is its number");
  const auto files = LinesOf({FieldOf("files", "2 files, 1200000 bytes",
                                      {ValueOf("count", "", 2), ValueOf("size", "", 1'200'000)})});
  Expect(files[0].under && files[0].values.size() == 2 && files[0].values[0].text == "2" &&
             files[0].values[1].text == "1.2\u00a0MB",
         "the files of a mail are how many they are and how large");
  Expect(only(FieldOf("quorum", "3 of 5", {ValueOf("share", "", 3)})) == "3 of 5",
         "a value of a kind this build doesn't know shows the core's line");
  Expect(only(FieldOf("budget", "7 EUR", {ValueOf("amount", "EUR", 7'000'000'000)})) == "7 EUR",
         "and so does an amount in another currency");
  Expect(only(FieldOf("why", "a new reason", {ValueOf("word", "", 0, "new_reason")})) ==
             "a new reason",
         "and a word this build doesn't have");
  Expect(only(FieldOf("quorum", "", {ValueOf("share", "three", 3)})) == "three",
         "a value of an unknown kind shows its text");

  Expect(LinesOf({FieldOf("quorum", "3")})[0].label == "core.name",
         "a line this build has no word for has the core's name");
  Expect(!LinesOf({FieldOf("", "3")})[0].label.empty(), "a line always has a label");

  auto second = FieldOf("path", "", {ValueOf("content", "notes/a.md")});
  second.entry_number = 2;
  Expect(LinesOf({second})[0].label.find("(2)") != std::string::npos, "the second entry says so");
  auto outside = FieldOf("agent_reason", "", {ValueOf("content", "It's safe.")});
  outside.outside = true;
  const auto marked = LinesOf({outside});
  Expect(marked[0].under && marked[0].label.find("Untrusted text") != std::string::npos,
         "what an agent wrote is marked");
  const auto several = LinesOf({FieldOf(
      "to", "", {ValueOf("content", "a@example.com"), ValueOf("content", "b@example.com")})});
  Expect(several[0].values.size() == 2 && several[0].under, "each of several values is there");
}

void EverySentenceIsSaid() {
  urnet::SidecarApprovalNote known, unknown;
  known.id = urnet::SidecarApprovalNoteHostInternational;
  known.values =
      urnet::SidecarApprovalNoteValueList{ValueOf("content", "xn--bcher-kva.example", 0, "host")};
  known.text = "The core's own.";
  unknown.id = "of_a_later_core";
  unknown.text = "A new rule keeps this from being approved.";
  const auto sentences = SentencesOf({known, unknown});
  Expect(
      sentences.size() == 2 && sentences[0].words != known.text && sentences[0].lines.size() == 1,
      "a sentence with what it is about on a line under it");
  Expect(sentences.size() == 2 && sentences[1].words == unknown.text,
         "one this build has no words for stands in the core's");

  // about a line this build can't name: the core's sentence names it
  urnet::SidecarApprovalNote hidden;
  hidden.id = urnet::SidecarApprovalNoteEventHidden;
  hidden.field_id = "of_a_later_core";
  hidden.text = "Hidden characters in a new line.";
  Expect(settings::ApprovalWordsOf(SentencesOf({hidden})) == hidden.text,
         "and so does one about a line without a word");
}

// Closing the prompt says nothing. Everything else that approved nothing says why, each in its own words.
void AnUnlockSaysWhatCameOfIt() {
  for (const char* quiet :
       {urnet::SidecarUnlockDeclined, urnet::SidecarUnlockEnded, urnet::SidecarUnlockTimedOut}) {
    Expect(settings::ApprovalUnlockWords(quiet).empty(), "a closed prompt says nothing");
  }
  std::vector<std::string> said;
  for (const char* why :
       {urnet::SidecarUnlockOtherAsked, urnet::SidecarUnlockStillOpen, urnet::SidecarUnlockTooMany,
        urnet::SidecarUnlockNoDisplay, urnet::SidecarUnlockNoAgent, urnet::SidecarUnlockNotSetUp,
        urnet::SidecarUnlockNotInstalled, urnet::SidecarUnlockNoKey,
        urnet::SidecarUnlockKeyLocked, urnet::SidecarUnlockFailed}) {
    const std::string words = settings::ApprovalUnlockWords(why);
    Expect(!words.empty() && std::find(said.begin(), said.end(), words) == said.end(),
           "each reason has words of its own");
    said.push_back(words);
  }
  // and what can be done about it: each way its own line, one that isn't known none
  for (const char* way :
       {urnet::SidecarUnlockWayDevice, urnet::SidecarUnlockWayPackage,
        urnet::SidecarUnlockWayPassword, urnet::SidecarUnlockWayTerminal,
        urnet::SidecarUnlockWayHere, urnet::SidecarUnlockWayKey, urnet::SidecarUnlockWayBrowser}) {
    const std::string words = settings::UnlockWayWords(way);
    Expect(!words.empty() && std::find(said.begin(), said.end(), words) == said.end(),
           "each way has words of its own");
    said.push_back(words);
  }
  Expect(settings::UnlockWayWords("later").empty(), "an unknown way draws nothing");
  // beside Approve: the code that the system's prompt has, and the key's turn only while it waits
  const std::string code = settings::ApprovalAskWords("K7Q2M4", false);
  const std::string key = settings::ApprovalAskWords("K7Q2M4", true);
  Expect(code.find("K7Q2M4") != std::string::npos && code.find('\n') == std::string::npos,
         "the code stands beside Approve");
  Expect(key.rfind(code + "\n", 0) == 0 && key.size() > code.size() + 1,
         "and while the key waits, what to do with it");
  Expect(settings::ApprovalAskWords("", false).empty(), "without a code there is no line");
}

// ---- a windowed list ----

struct ListRow {
  std::string key;
};
struct ListEdit {
  int64_t start = 0, removed = 0, added = 0;
};
struct ListState {
  bool reset = true;
  std::optional<std::vector<ListEdit>> edits;
  bool has_older = false, has_newer = false;
  std::string older, newer;
};
struct ListSnapshot {
  std::optional<ListState> list = ListState{};
  std::optional<std::vector<ListRow>> rows;
};

void AListGoesToARow() {
  WindowedList<ListRow> list(ListWindow::Newest::Bottom, "List");
  list.make = [] { return Gtk::make_managed<Gtk::Label>(); };
  // of different heights, so that the list can only guess where a row is
  list.draw = [](Gtk::Widget& widget, const ListRow& row, const std::string&) {
    widget.set_size_request(-1, 40 + std::stoi(row.key) % 7 * 30);
  };
  std::vector<std::string> inView;
  list.onInSight = [&inView](const std::vector<std::string>& keys) { inView = keys; };
  Gtk::Window window;
  window.set_default_size(500, 600);
  window.set_child(list);
  window.present();
  ListSnapshot snapshot;
  snapshot.rows.emplace();
  for (int i = 100; i < 400; ++i) snapshot.rows->push_back({std::to_string(i)});
  snapshot.list->edits.emplace().push_back({0, 0, 300});
  list.Show(snapshot);
  const auto endsAt = [&inView](const char* key) { return !inView.empty() && inView.back() == key; };
  SettleUntil([&endsAt] { return endsAt("399"); });
  Expect(endsAt("399"), "a list opens at its newest row");
  const auto inOrder = [&inView] { return std::is_sorted(inView.begin(), inView.end()); };
  Expect(inOrder(), "and says what is in view, from the top");

  Expect(list.GoToTop("120"), "it goes to a row that it holds");
  Settle();
  Expect(!inView.empty() && inView.front() == "120" && inOrder(), "which stands at the top");
  list.GoToTop("310");
  Settle();
  Expect(!inView.empty() && inView.front() == "310", "and down to another");
  list.GoToTop("399");
  Settle();
  Expect(!inView.empty() && inView.back() == "399", "the last one as far up as the list goes");
  Expect(!list.GoToTop("400"), "and to none that it doesn't hold");
}

// A disclosure is named by its subject, its label or its own sentence, and never by its id.
void ADisclosureIsNamed() {
  Expect(DisclosureTitle("search:web", "No TEE", "It sees the search.") ==
             DisclosureSubject("search:web"),
         "a known disclosure goes by its subject");
  Expect(!GoesBySentence("search:web", ""), "also without a label");
  Expect(DisclosureTitle("later:web", "Later", "It sees all.") == "Later",
         "one that isn't known goes by its label");
  Expect(DisclosureTitle("later:web", "", "It sees all.") == "It sees all." &&
             GoesBySentence("later:web", ""),
         "and without a label by its sentence");
  Expect(DisclosureTitle("later:web", "", "").find("later") == std::string::npos,
         "an id names nothing");
}

Gtk::Button* ButtonOf(Gtk::Widget& from, const Glib::ustring& label) {
  if (auto* button = dynamic_cast<Gtk::Button*>(&from);
      button && button->get_mapped() && button->get_label() == label)
    return button;
  for (Gtk::Widget* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (auto* button = ButtonOf(*child, label)) return button;
  }
  return nullptr;
}
Gtk::Button* DeleteOf(Gtk::Widget& from) { return ButtonOf(from, "Delete"); }

// The row to press that says `words`.
Gtk::ListBoxRow* RowSaying(Gtk::Widget& from, const Glib::ustring& words) {
  if (auto* row = dynamic_cast<Gtk::ListBoxRow*>(&from))
    return row->get_mapped() && row->get_activatable() && Says(*row, words) ? row : nullptr;
  for (Gtk::Widget* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (auto* row = RowSaying(*child, words)) return row;
  }
  return nullptr;
}

// Presses the row's Delete, and answers the question that it opens.
void PressDelete(Gtk::Widget& from, const Glib::ustring& body, const char* answer) {
  auto* button = DeleteOf(from);
  Expect(button != nullptr, "there is a Delete");
  if (!button) return;
  g_signal_emit_by_name(button->gobj(), "clicked");
  Settle();
  Expect(Shown("Delete this storage for good?") && Shown(body), "it asks, and says what goes");
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (!ADW_IS_MESSAGE_DIALOG(window->gobj())) continue;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    adw_message_dialog_response(ADW_MESSAGE_DIALOG(window->gobj()), answer);
    G_GNUC_END_IGNORE_DEPRECATIONS
    break;
  }
  Settle();
}

void StorageThatIsNotInUse() {
  const Glib::ustring person =
      "Only the person who left it here can open or delete it, after signing in on this device.";
  const Glib::ustring ownBody =
      "It’s from an earlier sign-in and may belong to someone else who used this device. Other "
      "devices may still need it.";
  const Glib::ustring oldBody =
      "It holds what this device stored before it started over: files, mail, saved logins and "
      "sessions.";
  Gtk::Window window;
  window.set_default_size(700, 700);
  Column column;
  window.set_child(column);
  std::vector<std::string> deleted;
  std::vector<std::string> used;
  storage::LeftStorage left(
      column, [&](const std::string& key) { deleted.push_back(key); },
      [&](const std::string& device) { used.push_back(device); });
  window.present();
  Settle();
  Expect(!Says(column, "On this device"), "where nothing was left nothing is said");

  urnet::SidecarKeptStorageSnapshot kept;
  urnet::SidecarKeptStorageRow row;
  row.key = "left-0";
  row.reason_id = urnet::SidecarKeptStorageLeftSignedIn;
  row.last_used_at_millis = 1'766'000'000'000;
  row.byte_count = 120'000'000;
  kept.rows = urnet::SidecarKeptStorageRowList{row};
  left.Show(&kept);
  Settle();
  Expect(Says(column, "Storage from an earlier sign-in") && Says(column, person),
         "another person's is there to see, with who can open it");
  Expect(Says(column, JoinFacts({Format("Last used {}", InSentence(DayText(1'766'000'000'000))),
                                 StoredSize(120'000'000)})),
         "with when it was used last and its size");
  Expect(!DeleteOf(column), "and nobody else deletes it");

  // one that couldn't be read
  kept.rows->front().last_used_at_millis = 0;
  kept.rows->front().byte_count = 0;
  left.Show(&kept);
  Settle();
  Expect(Says(column, "Storage from an earlier sign-in"), "that it is here is all there is to say");

  row.key = "own";
  row.reason_id = urnet::SidecarKeptStorageSignOut;
  row.kept_at_millis = row.last_used_at_millis;
  row.last_used_at_millis = 0;
  row.can_delete = true;
  kept.rows = urnet::SidecarKeptStorageRowList{row};
  left.Show(&kept);
  Settle();
  Expect(!Says(column, person), "a sign-out's own says nothing of another person");
  PressDelete(column, ownBody, "cancel");
  Expect(deleted.empty(), "Cancel leaves it");
  PressDelete(column, ownBody, "act");
  Expect(deleted == std::vector<std::string>{"own"}, "and only the question's Delete deletes it");
  kept.rows->front().deleting = true;
  left.Show(&kept);
  Settle();
  Expect(DeleteOf(column) && !DeleteOf(column)->is_sensitive(), "one that goes is asked once");

  row.key = "old";
  row.reason_id = urnet::SidecarKeptStorageStartOver;
  row.can_use = true;
  kept.rows = urnet::SidecarKeptStorageRowList{row};
  left.Show(&kept);
  Settle();
  Expect(Says(column, "Storage of the old device"), "the old device's is said to be that");
  PressDelete(column,
              oldBody + "\n\nAfter this, your recovery code can’t bring it back.", "cancel");
  kept.rows->front().can_delete = false;
  left.Show(&kept);
  Settle();
  const Glib::ustring started =
      "This device was the only one with your network’s storage, so it started a new one. The old "
      "storage stays here until you open it again or delete it.";
  Expect(!DeleteOf(column) && !Says(column, started),
         "where it can't be deleted, nothing says that it can");
  Expect(!RowSaying(column, "Storage of the old device"),
         "without the old device there is nothing to go back to");

  kept.rows->front().old_sidecar_id = "old-device";
  left.Show(&kept);
  Settle();
  auto* line = RowSaying(column, "Storage of the old device");
  Expect(line != nullptr, "one that this device can go back to is there to press");
  if (line) line->activate();
  Settle();
  Expect(used == std::vector<std::string>{"old-device"}, "and leads to its device");
}

void AMessageThatWaitsForAModel() {
  Gtk::Window window;
  window.set_default_size(700, 500);
  int opened = 0;
  bot::RunFoot::Actions actions;
  actions.models = [&] { ++opened; };
  bot::RunFoot foot(std::move(actions));
  window.set_child(foot);
  window.present();
  foot.composer().SetText("Fix the test");
  urnet::SidecarBotRunSnapshot run;
  run.can_send = true;
  run.notice.emplace();
  run.notice->id = urnet::SidecarBotNoticeSendFailed;
  run.notice->failed_id = urnet::SidecarBotFailedNotReady;
  foot.Show(run);
  Settle();
  Expect(!RowSaying(foot, "Models"), "another reason leads to no models");

  run.notice->failed_id = urnet::SidecarBotFailedPickModel;
  foot.Show(run);
  Settle();
  Expect(Says(foot, JoinFacts({"Your message wasn’t sent", "Pick a model to start."})),
         "it says that a model has to be picked, in place of the reason before");
  auto* models = RowSaying(foot, "Models");
  Expect(models != nullptr, "with the way to the models under it");
  if (models) models->activate();
  Settle();
  Expect(opened == 1, "which opens them");
  Expect(foot.composer().text() == "Fix the test", "and what was typed is still there");

  run.notice.reset();
  foot.Show(run);
  Settle();
  Expect(!RowSaying(foot, "Models"), "and goes with the notice");
}

void TheGoCompilerGoesWithoutAQuestion() {
  Gtk::Window window;
  window.set_default_size(700, 500);
  Column column;
  window.set_child(column);
  int removed = 0;
  storage::GoCompiler compiler(column, [&] { ++removed; });
  window.present();
  urnet::SidecarGoCompilerSnapshot kept;
  compiler.Show(&kept);
  Settle();
  Expect(!compiler.isShown() && !Says(column, "Go compiler"),
         "where none is kept there is no row for it");
  kept.kept_byte_count = 412'000'000;
  kept.can_remove = true;
  compiler.Show(&kept);
  Settle();
  Expect(Says(column, "Go compiler") && Says(column, StoredSize(412'000'000)),
         "one that is kept says what it takes");
  auto* remove = ButtonOf(column, "Remove");
  Expect(remove && remove->is_sensitive(), "and can be removed");
  if (remove) g_signal_emit_by_name(remove->gobj(), "clicked");
  Settle();
  Expect(removed == 1, "at once: the next build puts it back");
  kept.error_id = urnet::SidecarGoAppErrorNotAllowed;
  compiler.Show(&kept);
  Settle();
  Expect(Says(column, JoinFacts({StoredSize(412'000'000),
                                 "A Go app is being built. Try again after that."})),
         "while a Go app is being built it says why it stays");
}

// Large text and a long language: the buttons of an attention card go under each other and
// break their words, and none makes the page wider than its window.
void ActionsKeepToThePage() {
  Gtk::Window window;
  auto* card = MakeAttention({"none \u2192 quarantine", "Move from monitoring to quarantine?", "",
                              {{"Approve and copy the value of the record", [] {}},
                               {"Not now", [] {}}}});
  window.set_child(*card);
  window.set_default_size(220, 400);
  window.present();
  Settle();
  Expect(card->get_width() <= 220, "a card with long actions is no wider than its page");
  auto* first = ButtonOf(*card, "Approve and copy the value of the record");
  auto* second = ButtonOf(*card, "Not now");
  Expect(first && second, "and has them all");
  if (!first || !second) return;
  double x = 0, y = 0;
  Expect(second->translate_coordinates(*first, 0, 0, x, y) && y >= first->get_height(),
         "the second under the first");
  Expect(first->get_height() > second->get_height(), "whose words go on in a next line");
}

// A field keeps what the person types while the text of a snapshot is on its way, and lets go
// of it where another text is in force.
// The dots of the tabs that are drawn now.
void DotsIn(Gtk::Widget& widget, std::vector<Gtk::Widget*>& dots) {
  if (widget.has_css_class("ur-sc-tab-dot") && widget.get_mapped()) dots.push_back(&widget);
  for (Gtk::Widget* child = widget.get_first_child(); child; child = child->get_next_sibling())
    DotsIn(*child, dots);
}

bool IsNamed(Gtk::Widget& widget, const char* name) {
  char* other = gtk_test_accessible_check_property(
      GTK_ACCESSIBLE(widget.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1);
  const bool same = !other;
  g_free(other);
  return same;
}

void BotHasADotWhileAnAgentWaits() {
  for (const SectionBar form : {SectionBar::WideRail, SectionBar::Bottom}) {
    Gtk::Window window;
    SectionTabs tabs([](Section) {});
    tabs.SetForm(form);
    window.set_default_size(500, 400);
    window.set_child(tabs);
    window.present();
    const auto at = [&] {
      std::vector<Gtk::Widget*> dots;
      DotsIn(tabs, dots);
      return dots;
    };
    Gtk::Widget* bot = tabs.get_first_child();
    for (size_t i = 0; i < static_cast<size_t>(Section::Bot); ++i) bot = bot->get_next_sibling();
    tabs.Show({}, {"bot"}, {});
    Settle();
    int before = 0, after = 0, least = 0, base = 0;
    bot->measure(Gtk::Orientation::HORIZONTAL, -1, least, before, base, base);
    Expect(at().empty() && IsNamed(*bot, "Bot, Working"), "work alone puts no dot on Bot");
    tabs.Show({}, {"bot"}, {"bot"});
    Settle();
    bot->measure(Gtk::Orientation::HORIZONTAL, -1, least, after, base, base);
    Expect(at().size() == 1 && at().front()->is_ancestor(*bot),
           "an agent that waits puts one there");
    Expect(IsNamed(*bot, "Bot, Working, Needs you"), "the tab's name says it beside the work");
    Expect(before == after, "the dot takes no room");
    tabs.Show({}, {}, {});
    Settle();
    Expect(at().empty() && IsNamed(*bot, "Bot"), "it goes with the last one that waits");
    window.unset_child();
  }
}

void AFieldTakesAnotherText() {
  std::string typed;
  bot::AnswerField field("Instructions", [&typed](const std::string& text) { typed = text; });
  field.Set("saved");
  Expect(field.text() == "saved", "an empty field takes the text");
  field.Set("saved on another device");
  Expect(field.text() == "saved", "one that holds words keeps them");
  field.Replace("saved on another device");
  Expect(field.text() == "saved on another device", "until they are replaced");
  field.Replace("");
  Expect(field.text().empty(), "by nothing too");
  Expect(typed.empty(), "and none of that was typed");
}

}  // namespace

// The program's own main: the app's is linked too, and never called (meson.build).
extern "C" int __wrap_main(int, char**) {
  gtk_disable_setlocale();
  if (!gtk_init_check()) {
    std::printf("no display: skipped\n");
    return 77;
  }
  adw_init();
  Gtk::init_gtkmm_internals();
  EnsureKitCss();
  AKeyStaysWhileThePageIsOpen();
  AKeyGoesWithThePage();
  AFieldSaysWhatIsWrong();
  NothingOfARequestIsLeftOut();
  EverySentenceIsSaid();
  AnUnlockSaysWhatCameOfIt();
  ADisclosureIsNamed();
  AListGoesToARow();
  StorageThatIsNotInUse();
  AMessageThatWaitsForAModel();
  TheGoCompilerGoesWithoutAQuestion();
  ActionsKeepToThePage();
  AFieldTakesAnotherText();
  BotHasADotWhileAnAgentWaits();
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
