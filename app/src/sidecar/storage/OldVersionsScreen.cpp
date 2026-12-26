// Storage > Old versions of files (ST19): where they are, how much room they take, a folder at
// a time, and deleting them. What goes and what stays is the check's, which the sdk asks for
// (sidecar_old_versions_view_controller.go), and it stands whole before the button. Nothing is
// chosen for the person: no file, no time.
//
// Names and paths are the words of whoever made the files: text, and in no log.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "sidecar/storage/Storage.hpp"
#include "urnetwork_sdk.hpp"
// after the SDK
#include "sidecar/storage/StorageWords.hpp"

namespace urnw::sidecar::storage {
namespace {

using account::LineField;
using Controller = urnet::SidecarOldVersionsViewController;
using Snapshot = urnet::SidecarOldVersionsSnapshot;
using Place = urnet::SidecarOldVersionsPlace;
using Folder = urnet::SidecarOldVersionsFolder;
using Entry = urnet::SidecarOldVersionsRow;
using Choice = urnet::SidecarOldVersionsChoice;
using Deletion = urnet::SidecarOldVersionsDeletion;

// The files of a folder's check that stand before the person asks for all of them.
constexpr size_t kFilesShown = 10;

std::string Said(const std::string& name) { return SanitizeExternalDisplayText(name); }

std::string Moment(int64_t atMillis) {
  return atMillis <= 0 ? std::string() : InOwnDigits(LocalDateTime(atMillis / 1000));
}

std::string VersionsText(int64_t count) {
  return count <= 0 ? std::string()
                    : Format(TN_("old_versions_count", "{} old version", "{} old versions", count),
                             CountText(count));
}

std::string UnsentText(int64_t count) {
  return Format(
      TN_("old_versions_unsent",
          "{} change to a deleted file that was made on this device and never got into your storage "
          "goes too. No other device has it.",
          "{} changes to deleted files that were made on this device and never got into your storage "
          "go too. No other device has them.",
          count),
      CountText(count));
}

std::string FilesText(int64_t count) {
  return count <= 0 ? std::string()
                    : Format(TN_("old_versions_files", "{} file", "{} files", count),
                             CountText(count));
}

std::string MoreText(int64_t count) {
  return Format(TN_("old_versions_more", "and {} more", "and {} more", count), CountText(count));
}

std::string RoomText(int64_t bytes) {
  return bytes <= 0 ? std::string()
                    : Format(T_("old_versions_total", "Up to {}"), SizeInSentence(bytes));
}

std::string PlaceName(const Place& place) {
  return place.name.empty() ? Format(T_("old_versions_unnamed", "Unnamed ({})"), Said(place.short_id))
                            : Said(place.name);
}

std::string LockedText() {
  return T_("old_versions_locked", "An admin keeps every version here, so nothing can be deleted.");
}

// Why something wasn't done, "" for nothing.
std::string ErrorText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarOldVersionsErrorChanged)
    return T_("old_versions_error_changed",
              "The files changed since this was checked. Check them again.");
  if (id == urnet::SidecarOldVersionsErrorGone)
    return T_("old_versions_error_gone", "This deletion no longer waits.");
  if (id == urnet::SidecarOldVersionsErrorHolderOffline)
    return T_("old_versions_error_holder_offline",
              "The device that holds your storage is offline. Try again when it’s back.");
  if (id == urnet::SidecarOldVersionsErrorLimit)
    return T_("old_versions_error_limit",
              "That’s enough deletions or checks for today. Try again tomorrow.");
  if (id == urnet::SidecarOldVersionsErrorLocked)
    return T_("old_versions_error_locked",
              "An admin keeps every version here, so nothing can be deleted.");
  if (id == urnet::SidecarOldVersionsErrorNotAllowed)
    return T_("old_versions_error_not_allowed",
              "You can’t delete old versions here from this device.");
  if (id == urnet::SidecarOldVersionsErrorNothing)
    return T_("old_versions_error_nothing",
              "There are no old versions here that can be deleted.");
  if (id == urnet::SidecarOldVersionsErrorStorageFull)
    return T_("old_versions_error_storage_full",
              "Your storage is full, and deleting old versions of this file needs a little room "
              "itself. Start with files you deleted, small files or files over 8 MB, or get more "
              "storage.");
  if (id == urnet::SidecarOldVersionsErrorTooLarge)
    return T_("old_versions_error_too_large",
              "This file has too many old versions to delete at once.");
  if (id == urnet::SidecarOldVersionsErrorTooLate)
    return T_("old_versions_error_too_late", "It’s too late to stop this deletion.");
  if (id == urnet::SidecarOldVersionsErrorTyped)
    return T_("old_versions_error_typed", "What you typed isn’t the name shown.");
  if (id == urnet::SidecarOldVersionsErrorUnavailable)
    return T_("old_versions_error_unavailable",
              "Old versions can’t be reached on this device right now.");
  if (id == urnet::SidecarOldVersionsErrorUnfollowed)
    return T_("old_versions_error_unfollowed",
              "The history of this file can’t be followed to its beginning, so it can’t be deleted "
              "here.");
  if (id == urnet::SidecarOldVersionsErrorUnlock)
    return T_("old_versions_error_unlock",
              "Nothing was deleted or stopped: it wasn’t confirmed with your passkey.");
  if (id == urnet::SidecarOldVersionsErrorUnsure)
    return T_("old_versions_error_unsure",
              "No answer came back. The list of deletions shows whether it worked.");
  return T_("old_versions_error_failed", "That didn’t work, and nothing changed. Try again.");
}

// What a deletion leaves, "" for something that this version can't say.
std::string StaysText(const std::string& id) {
  if (id == urnet::SidecarOldVersionsStaySmallFiles)
    return T_("old_versions_stays_small_files",
              "Small files (up to about 16 KB) aren’t deleted. They stay encrypted in storage, but "
              "can’t be opened from there. If one held a password or a key, change it.");
  if (id == urnet::SidecarOldVersionsStayFullCopies)
    return T_("old_versions_stays_full_copies",
              "A device set to keep full copies keeps this content for now.");
  if (id == urnet::SidecarOldVersionsStayMayFullCopies)
    return T_("old_versions_stays_may_full_copies",
              "If one of your devices keeps full copies, it keeps this content for now.");
  if (id == urnet::SidecarOldVersionsStayOffline)
    return T_("old_versions_stays_offline_devices",
              "A device that is offline can still open old versions it opened before.");
  if (id == urnet::SidecarOldVersionsStayUndoCopies)
    return T_("old_versions_stays_undo_copies",
              "Copies this device made for undoing an agent’s changes stay on it too.");
  return {};
}

std::string StateText(const Deletion& deletion) {
  const std::string& id = deletion.state_id;
  if (id == urnet::SidecarOldVersionsStatePending)
    return Format(T_("old_versions_state_pending", "Runs on {}"), Moment(deletion.runs_at_millis));
  if (id == urnet::SidecarOldVersionsStateRunning) return T_("old_versions_state_running", "Running");
  if (id == urnet::SidecarOldVersionsStateDone) return T_("old_versions_state_done", "Done");
  if (id == urnet::SidecarOldVersionsStateStopped) return T_("old_versions_state_stopped", "Stopped");
  if (id == urnet::SidecarOldVersionsStateRefused)
    return T_("old_versions_state_refused", "Refused. Nothing was deleted.");
  return T_("old_versions_state_unsure", "Its time has passed. We can’t tell yet whether it ran.");
}

std::string EntryFacts(const Entry& entry) {
  return JoinFacts({entry.removed ? T_("old_versions_removed", "Deleted file") : "",
                    entry.is_folder ? FilesText(entry.file_count) : std::string(),
                    VersionsText(entry.version_count), RoomText(entry.byte_count),
                    entry.dropping ? T_("old_versions_dropping", "Some are being deleted") : ""});
}

class OldVersionsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit OldVersionsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("old_versions_title", "Old versions of files")),
        check_(*this) {
    column().AddNote(T_("old_versions_intro",
                        "Each time a file changes, the version before it is kept. Deleting old "
                        "versions makes room. Your files stay as they are now."));
    read_.OnRetry([this] { Refresh(); });
    column().AddBlock(read_);
    column().AddCard(places_);
    placesUnread_ = column().AddNote(T_("old_versions_places_unread",
                                        "Some places couldn’t be read, so one may be missing."));
    git_ = column().AddNote(
        T_("old_versions_git",
           "Old versions in git repositories can’t be deleted here. They stay until the repository "
           "is deleted, large files kept with Git LFS included."));

    inner().AddCard(done_);
    path_ = inner().AddNote({});
    room_ = inner().AddNote({});
    said_ = inner().AddNote({});
    folderRead_.OnRetry([this] { Refresh(); });
    inner().AddBlock(folderRead_);
    inner().AddCard(entries_);
    inner().AddCard(more_);
    deletionsTitle_ = inner().AddTitle(T_("old_versions_deletions", "Deletions"));
    deletionsUnread_ = inner().AddNote(
        T_("old_versions_deletions_unread",
           "The deletions couldn’t be read, so one that waits may be missing."));
    inner().AddCard(deletions_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openOldVersionsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot,
        ReadWords{T_("old_versions_none", "There are no files here whose old versions you can delete."),
                  WhyUnread(snapshot && snapshot->read ? snapshot->read->error_id : std::string())});
    read_.Show(view);
    const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    const auto& places = ValuesOf(now.places);
    std::vector<std::string> keys;
    for (const Place& place : places) keys.push_back(place.key);
    places_.Show(keys, [&](Row& row, size_t i) {
      const Place& place = places[i];
      row.ShowWhole();
      row.SetTitle(PlaceName(place));
      row.SetNoteLines(-1);
      row.SetNote(place.locked ? LockedText() : std::string());
      row.SetGo();
      row.SetSelected(now.folder && now.folder->place && now.folder->place->key == place.key);
      row.OnPress([this, key = place.key] {
        Act([key](const Controller& c) { c.openPlace(key); });
      });
    });
    placesUnread_->set_visible(now.places_unread);
    // also where there is no place at all
    git_->set_visible(now.has_git);
    const Folder* folder = now.folder && now.folder->place ? &*now.folder : nullptr;
    ShowFolder(folder, now);
    ShowCheck(folder && now.choice ? &*now.choice : nullptr);
  }

 private:
  void Refresh() {
    Act([](const Controller& c) { c.refresh(); });
  }

  static std::string WhyUnread(const std::string& errorId) {
    return ErrorText(errorId.empty() ? urnet::SidecarOldVersionsErrorUnavailable : errorId);
  }

  // ---- one folder of a place ----

  void ShowFolder(const Folder* folder, const Snapshot& now) {
    if (!folder) {
      CloseInner();
      ShowFoot({});
      return;
    }
    const std::string& path = folder->path;
    const size_t slash = path.rfind('/');
    OpenInner(folder->place->key + "/" + path,
              path.empty() ? PlaceName(*folder->place)
                           : Said(slash == std::string::npos ? path : path.substr(slash + 1)),
              [this, path, up = folder->parent_path] {
                Act([path, up](const Controller& c) {
                  if (path.empty()) {
                    c.closePlace();
                  } else {
                    c.openFolder(up);
                  }
                });
              });
    ShowDone(now.done ? &*now.done : nullptr);
    SetLine(*path_, slash == std::string::npos ? std::string() : Said(path));
    SetLine(*room_, RoomText(folder->byte_count));
    const ReadView view = ReadViewFor(
        folder, ReadWords{T_("old_versions_empty", "No old versions here."),
                          WhyUnread(folder->read ? folder->read->error_id : std::string())});
    folderRead_.Show(view);
    const bool isRead = view.body == ReadBody::Content;
    std::string said;
    if (folder->place->locked) {
      said = LockedText();
    } else if (view.body == ReadBody::Loading) {
      said = T_("old_versions_counting", "Counting old versions. This can take a few minutes.");
    } else if (isRead && !folder->counted) {
      said = T_("old_versions_uncounted",
                "This history is too long to count here. You see the files as they are now, without "
                "sizes. Choose a file or a folder to check it.");
    }
    SetLine(*said_, said);
    ShowEntries(*folder);
    ShowDeletions(ValuesOf(now.deletions), now.deletions_unread);

    // a file is checked by a press on it, and a folder from its own page
    if (!path.empty() && isRead && !folder->place->locked) {
      ShowFoot({{ButtonKind::Secondary,
                 {T_("old_versions_delete", "Delete old versions"),
                  [this, path] { Check(path, true); }, true}}});
    } else {
      ShowFoot({});
    }
  }

  // Sets a quiet line, which is there only with words.
  static void SetLine(Gtk::Label& label, const std::string& words) {
    if (label.get_text().raw() != words) label.set_text(words);
    label.set_visible(!words.empty());
  }

  void ShowEntries(const Folder& folder) {
    const auto& entries = ValuesOf(folder.rows);
    std::vector<std::string> keys;
    for (const Entry& entry : entries) keys.push_back((entry.is_folder ? "d " : "f ") + entry.path);
    const bool locked = folder.place->locked;
    entries_.Show(keys, [&](Row& row, size_t i) {
      const Entry& entry = entries[i];
      row.ShowWhole();
      row.SetTitle(Said(entry.name));
      row.SetNoteLines(-1);
      row.SetNote(EntryFacts(entry));
      row.SetIcon(entry.is_folder ? "folder-symbolic" : "text-x-generic-symbolic");
      if (entry.is_folder) {
        row.SetGo();
        row.OnPress([this, path = entry.path] {
          Act([path](const Controller& c) { c.openFolder(path); });
        });
      } else if (locked) {
        row.SetValue({});
        row.OnPress({});
      } else {
        row.SetGo();
        row.OnPress([this, path = entry.path] { Check(path, false); });
      }
    });
    more_.Show(folder.has_more ? std::vector<std::string>{"more"} : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("bot_run_show_more", "Show more"));
                 row.OnPress([this] { Act([](const Controller& c) { c.showMore(); }); });
               });
  }

  void ShowDone(const urnet::SidecarOldVersionsDone* done) {
    if (!done) {
      done_.Show({});
      return;
    }
    std::string said =
        done->now ? std::string(T_("old_versions_done_now",
                                   "The old versions are being deleted. The room is free in about a "
                                   "day."))
                  : Format(T_("old_versions_done_week",
                              "The old versions will be deleted on {}. You can stop it until then."),
                           Moment(done->runs_at_millis));
    if (done->small_files_stay)
      said += std::string("\n") +
              T_("old_versions_done_small",
                 "Small files (up to about 16 KB) aren’t deleted. They stay encrypted in storage, "
                 "but can’t be opened from there.");
    done_.Show(Said(done->path) + "\n" + said,
               Action{T_("done", "Done"),
                      [this] { Act([](const Controller& c) { c.clearDone(); }); }});
  }

  void ShowDeletions(const std::vector<Deletion>& deletions, bool unread) {
    std::vector<std::string> keys;
    for (const Deletion& deletion : deletions) keys.push_back(deletion.key);
    deletionsTitle_->set_visible(!deletions.empty());
    deletionsUnread_->set_visible(unread);
    deletions_.Show(keys, [&](Row& row, size_t i) {
      const Deletion& deletion = deletions[i];
      std::string files;
      for (const std::string& path : ValuesOf(deletion.paths))
        files += (files.empty() ? "" : "\n") + Said(path);
      if (files.empty()) {
        files = FilesText(deletion.more_path_count);
      } else if (0 < deletion.more_path_count) {
        files += "\n" + MoreText(deletion.more_path_count);
      }
      row.ShowWhole();
      row.SetTitle(files.empty() ? std::string(T_("old_versions_title", "Old versions of files"))
                                 : files);
      row.SetNoteLines(-1);
      const std::string why = ErrorText(deletion.error_id);
      row.SetNote(JoinFacts({StateText(deletion),
                             deletion.freed_byte_count <= 0
                                 ? std::string()
                                 : Format(T_("old_versions_freed", "{} freed"),
                                          SizeInSentence(deletion.freed_byte_count))}) +
                  (why.empty() ? "" : "\n" + why));
      if (deletion.can_stop && !deletion.stopping) {
        row.SetAction({T_("old_versions_stop", "Stop it"),
                       [this, key = deletion.key] { AskStop(key); }});
      } else {
        row.SetValue({});
      }
      row.SetBusy(deletion.stopping);
    });
  }

  void AskStop(const std::string& key) {
    Question question;
    question.title = T_("old_versions_stop_title", "Stop this deletion?");
    question.body = T_("old_versions_stop_line", "Every old version it lists stays.");
    question.act = T_("old_versions_stop_yes", "Stop the deletion");
    Confirm(*this, question, [this, alive = alive(), key] {
      if (!alive.expired()) Act([key](const Controller& c) { c.stopDeletion(key); });
    });
  }

  // ---- the check ----

  // Asks what deleting would do. It deletes nothing.
  void Check(const std::string& path, bool isFolder) {
    check_.Close();
    made_.clear();
    Act([path, isFolder](const Controller& c) { c.choose(path, isFolder); });
  }

  void ShowCheck(const Choice* choice) {
    if (!choice) {
      check_.Close();
      made_.clear();
      return;
    }
    if (check_.Open(T_("old_versions_check_title", "Delete old versions of"),
                    [this] { Act([](const Controller& c) { c.clearChoice(); }); }))
      made_.clear();
    const bool isChecked = !choice->check_key.empty();
    // the words are made once for each check, so what is typed stays while it is
    const std::string made = isChecked ? "check " + choice->check_key
                             : choice->checking ? "checking"
                                                : "error " + choice->error_id;
    if (made != made_) {
      made_ = made;
      check_.Clear();
      name_ = word_ = nullptr;
      why_ = nullptr;
      known_ = true;
      can_ = false;
      check_.column().append(*MakeCode(Said(choice->path)));
      if (isChecked) {
        MakeCheck(*choice);
      } else if (choice->checking) {
        check_.column().append(*MakeParagraph(T_(
            "old_versions_checking", "Checking what this deletes. Nothing is deleted yet.")));
      }
      check_.column().append(*(why_ = Gtk::make_managed<account::Why>()));
      if (isChecked || choice->checking) {
        check_.SetAct(T_("old_versions_delete", "Delete old versions"), true);
      } else {
        check_.SetAct(T_("compute_pay_check", "Check again"), false);
      }
    }
    std::string why = ErrorText(choice->error_id);
    const auto add = [&why](const std::string& words) {
      why += (why.empty() ? "" : "\n") + words;
    };
    if (choice->partly)
      add(T_("old_versions_partly",
             "A part is already deleted, or waits to be. The list of deletions shows it."));
    // nothing to type for a button that stays off
    if (!known_)
      add(T_("old_versions_stays_unknown",
             "This app can’t show everything that stays. Update it to delete here."));
    why_->Show(why);
    if (!isChecked) {
      check_.ShowAct(!choice->checking, choice->checking,
                     [this, path = choice->path, isFolder = choice->is_folder] {
                       Act([path, isFolder](const Controller& c) { c.choose(path, isFolder); });
                     });
      return;
    }
    when_.week->SetChoice(choice->when_id == urnet::SidecarOldVersionsWhenWeek);
    when_.now->SetChoice(choice->when_id == urnet::SidecarOldVersionsWhenNow);
    ShowWord(choice->confirm_word);
    for (Gtk::Widget* part : std::vector<Gtk::Widget*>{when_.week, when_.now, name_, word_}) {
      if (part) part->set_sensitive(!choice->deleting && known_);
    }
    key_ = choice->check_key;
    deleting_ = choice->deleting;
    AskCan();
  }

  void MakeCheck(const Choice& choice) {
    Gtk::Box& words = check_.column();
    // what goes
    const auto tell = [&words](const std::string& text) {
      if (!text.empty()) words.append(*MakeParagraph(text));
    };
    tell(JoinFacts({choice.is_folder ? FilesText(choice.file_count) : std::string(),
                    VersionsText(choice.version_count)}));
    // always read, for no other device has them and nothing brings them back
    if (0 < choice.unsent_count) tell(UnsentText(choice.unsent_count));
    if (0 < choice.oldest_at_millis && 0 < choice.newest_at_millis)
      tell(Format(T_("old_versions_check_dates", "From {0} to {1}"),
                  DayText(choice.oldest_at_millis), DayText(choice.newest_at_millis)));
    tell(choice.freed_byte_count <= 0
             ? std::string(T_("old_versions_frees_none", "This makes no room."))
             : Format(T_("old_versions_frees",
                         "Makes about {} of room, about a day after it runs."),
                      SizeInSentence(choice.freed_byte_count)));
    if (choice.is_folder) {
      files_ = ValuesOf(choice.files);
      auto* files = Gtk::make_managed<KeyedGroup>();
      words.append(*files);
      ShowFiles(*files, files_.size() <= kFilesShown);
    }
    // what stays, always before the button and behind no press
    words.append(*MakeSectionTitle(T_("old_versions_stays", "What stays")));
    for (const std::string& id : ValuesOf(choice.stay_ids)) {
      const std::string stays = StaysText(id);
      // what this version can't say, the person can't say yes to
      if (stays.empty()) known_ = false;
      tell(stays);
    }
    if (0 < choice.shared_byte_count)
      tell(Format(T_("old_versions_shared",
                     "{} is also used by versions that stay, so it isn’t freed."),
                  SizeInSentence(choice.shared_byte_count)));
    if (0 < choice.kept_byte_count)
      tell(Format(T_("old_versions_kept",
                     "{} stays in storage, but can’t be opened from there."),
                  SizeInSentence(choice.kept_byte_count)));
    // when, and none is chosen as it comes
    words.append(*MakeSectionTitle(T_("old_versions_when", "When")));
    auto* times = Gtk::make_managed<Group>();
    when_.week = AddWhen(*times, urnet::SidecarOldVersionsWhenWeek,
                         T_("old_versions_when_week", "In 7 days. You can stop it until then."));
    when_.now = AddWhen(*times, urnet::SidecarOldVersionsWhenNow,
                        T_("old_versions_when_now", "Now. It can’t be stopped."));
    words.append(*times);
    // as they are typed, and nothing fills them in
    name_ = Gtk::make_managed<LineField>(
        Format(T_("old_versions_type_name", "Type {} to confirm"),
               InSentence(Said(choice.confirm_name))),
        LineField::Kind::Exact);
    name_->onEdit = [this](const std::string&) { AskCan(); };
    words.append(*name_);
  }

  // A deletion at once asks for a word besides, the same one in every language.
  void ShowWord(const std::string& word) {
    if (!word_ && !word.empty()) {
      word_ = Gtk::make_managed<LineField>(
          Format(T_("old_versions_type_word", "Type {} to delete without waiting"),
                 InSentence(Said(word))),
          LineField::Kind::Exact);
      word_->onEdit = [this](const std::string&) { AskCan(); };
      check_.column().insert_child_after(*word_, *name_);
    }
    if (word_) word_->set_visible(!word.empty());
  }

  void ShowFiles(KeyedGroup& card, bool all) {
    std::vector<std::string> keys;
    const size_t shown = all ? files_.size() : std::min(files_.size(), kFilesShown);
    for (size_t i = 0; i < shown; ++i) keys.push_back("f " + files_[i].path);
    if (shown < files_.size()) keys.push_back("more");
    card.Show(keys, [&](Row& row, size_t i) {
      row.ShowWhole();
      if (i == shown) {
        row.SetTitle(MoreText(static_cast<int64_t>(files_.size() - shown)));
        // not within the press, whose row goes
        row.OnPress([this, &card] {
          Glib::signal_idle().connect_once(
              sigc::track_object([this, &card] { ShowFiles(card, true); }, card));
        });
        return;
      }
      row.SetTitle(Said(files_[i].path));
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({files_[i].removed ? T_("old_versions_removed", "Deleted file") : "",
                             VersionsText(files_[i].version_count)}));
    });
  }

  Row* AddWhen(Group& times, const char* id, const char* words) {
    auto* row = Gtk::make_managed<Row>(words);
    row->ShowWhole();
    row->SetChoice(false);
    row->OnPress([this, id = std::string(id)] {
      Act([id](const Controller& c) { c.setWhen(id); });
    });
    times.Add(*row);
    return row;
  }

  // Whether what is typed is right is the controller's answer, for each letter and each time.
  void AskCan() {
    if (!name_) return;
    DrawAct();
    Ask<bool>([key = key_, name = name_->text(), word = Word()](
                  const Controller& c) { return c.canDelete(key, name, word); },
              [this, key = key_](const bool& can) {
                if (key != key_ || !name_) return;
                can_ = can;
                DrawAct();
              });
  }

  void DrawAct() {
    if (made_ != "check " + key_) return;
    check_.ShowAct(
        can_ && known_, deleting_,
        [this, key = key_] {
          if (!name_) return;
          Act([key, name = name_->text(), word = Word()](const Controller& c) {
            c.delete_(key, name, word);
          });
        },
        made_);
  }

  std::string Word() const { return word_ ? word_->text() : std::string(); }

  HeadRead read_;
  KeyedGroup places_;
  Gtk::Label* placesUnread_ = nullptr;
  Gtk::Label* git_ = nullptr;

  MessageCard done_;
  Gtk::Label* path_ = nullptr;
  Gtk::Label* room_ = nullptr;
  Gtk::Label* said_ = nullptr;
  HeadRead folderRead_;
  KeyedGroup entries_;
  KeyedGroup more_;
  Gtk::Label* deletionsTitle_ = nullptr;
  Gtk::Label* deletionsUnread_ = nullptr;
  KeyedGroup deletions_;

  account::StepSheet check_;
  std::string made_;  // what the sheet's words are of
  std::vector<urnet::SidecarOldVersionsCheckedFile> files_;
  struct {
    Row* week = nullptr;
    Row* now = nullptr;
  } when_;
  LineField* name_ = nullptr;
  LineField* word_ = nullptr;
  account::Why* why_ = nullptr;
  std::string key_;
  bool known_ = true;  // every line of what stays has its words
  bool can_ = false;
  bool deleting_ = false;
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kSampleMillis = 1'798'300'000'000;

Entry SampleEntry(const char* path, bool isFolder, int64_t files, int64_t versions, int64_t bytes) {
  Entry entry;
  entry.path = path;
  const size_t slash = entry.path.rfind('/');
  entry.name = slash == std::string::npos ? entry.path : entry.path.substr(slash + 1);
  entry.is_folder = isFolder;
  entry.file_count = files;
  entry.version_count = versions;
  entry.byte_count = bytes;
  return entry;
}

Snapshot SamplePlaces() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  Place home, unnamed, kept;
  home.key = "1";
  home.name = "Home";
  unnamed.key = "2";
  unnamed.short_id = "019b5a10";
  kept.key = "3";
  kept.name = "Books of the team";
  kept.locked = true;
  snapshot.places = std::vector<Place>{home, unnamed, kept};
  snapshot.has_git = true;
  return snapshot;
}

Snapshot SampleFolder() {
  Snapshot snapshot = SamplePlaces();
  Folder folder;
  folder.place = snapshot.places->front();
  folder.read = SampleRead<urnet::SidecarReadState>("content");
  folder.counted = true;
  folder.path = "projects/a-website";
  folder.parent_path = "projects";
  Entry pictures = SampleEntry("projects/a-website/pictures", true, 48, 312, 2'340'000'000);
  pictures.dropping = true;
  Entry gone = SampleEntry("projects/a-website/an-old-draft-with-a-name-that-is-long.psd", false, 0,
                           57, 812'000'000);
  gone.removed = true;
  folder.rows = std::vector<Entry>{
      pictures, gone, SampleEntry("projects/a-website/index.html", false, 0, 1, 14'000)};
  folder.byte_count = 3'152'014'000;
  folder.has_more = true;
  snapshot.folder = folder;
  Deletion waits, ran;
  waits.key = "1";
  waits.state_id = urnet::SidecarOldVersionsStatePending;
  waits.runs_at_millis = kSampleMillis;
  waits.can_stop = true;
  waits.paths = std::vector<std::string>{"projects/a-website/pictures/one.png",
                                         "projects/a-website/pictures/two.png",
                                         "projects/a-website/pictures/three.png"};
  waits.more_path_count = 45;
  ran.key = "2";
  ran.state_id = urnet::SidecarOldVersionsStateDone;
  ran.freed_byte_count = 96'000'000;
  ran.paths = std::vector<std::string>{"notes.txt"};
  snapshot.deletions = std::vector<Deletion>{waits, ran};
  return snapshot;
}

Choice SampleCheck() {
  Choice choice;
  choice.path = "projects/a-website/pictures";
  choice.is_folder = true;
  choice.check_key = "1";
  std::vector<urnet::SidecarOldVersionsCheckedFile> files;
  for (int i = 1; i <= 14; ++i) {
    urnet::SidecarOldVersionsCheckedFile file;
    file.path = "projects/a-website/pictures/picture-" + std::to_string(i) + ".png";
    file.version_count = i;
    file.removed = i % 5 == 0;
    files.push_back(file);
  }
  choice.files = files;
  choice.file_count = 14;
  choice.version_count = 105;
  choice.oldest_at_millis = kSampleMillis - int64_t{400} * 86'400'000;
  choice.newest_at_millis = kSampleMillis - int64_t{9} * 86'400'000;
  choice.freed_byte_count = 1'900'000'000;
  choice.shared_byte_count = 240'000'000;
  choice.unsent_count = 2;
  choice.kept_byte_count = 48'000;
  choice.stay_ids = std::vector<std::string>{urnet::SidecarOldVersionsStaySmallFiles,
                                             urnet::SidecarOldVersionsStayMayFullCopies,
                                             urnet::SidecarOldVersionsStayOffline};
  choice.confirm_name = "pictures";
  return choice;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<OldVersionsScreen>(sample)});
  };
  add("old-versions", SamplePlaces());
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  none.has_git = true;
  add("old-versions-none", none);
  Snapshot unread = SamplePlaces();
  unread.places_unread = true;
  add("old-versions-unread", unread);
  const Snapshot folder = SampleFolder();
  add("old-versions-folder", folder);
  Snapshot counting = SamplePlaces();
  counting.folder.emplace();
  counting.folder->place = counting.places->front();
  counting.folder->read = SampleRead<urnet::SidecarReadState>("loading");
  add("old-versions-counting", counting);
  Snapshot uncounted = folder;
  uncounted.folder->counted = false;
  uncounted.folder->byte_count = 0;
  uncounted.folder->rows =
      std::vector<Entry>{SampleEntry("projects/a-website/pictures", true, 0, 0, 0),
                         SampleEntry("projects/a-website/index.html", false, 0, 0, 0)};
  uncounted.deletions.reset();
  uncounted.deletions_unread = true;
  add("old-versions-uncounted", uncounted);
  Snapshot locked = folder;
  locked.folder->place->locked = true;
  add("old-versions-locked", locked);
  Snapshot done = folder;
  done.done.emplace();
  done.done->path = "projects/a-website/pictures";
  done.done->runs_at_millis = kSampleMillis;
  done.done->small_files_stay = true;
  add("old-versions-done", done);
  Snapshot check = folder;
  check.choice.emplace();
  check.choice->path = "projects/a-website/pictures";
  check.choice->is_folder = check.choice->checking = true;
  add("old-versions-checking", check);
  check.choice = SampleCheck();
  add("old-versions-check", check);
  check.choice->when_id = urnet::SidecarOldVersionsWhenNow;
  check.choice->confirm_word = "now";
  add("old-versions-check-now", check);
  check.choice.emplace();
  check.choice->path = "projects/a-website/pictures";
  check.choice->is_folder = check.choice->partly = true;
  check.choice->error_id = urnet::SidecarOldVersionsErrorUnsure;
  add("old-versions-check-failed", check);
}
#endif

}  // namespace

void AddOldVersions(Areas& areas) {
  areas.AddScreen("ST19", MakesScreen<OldVersionsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
