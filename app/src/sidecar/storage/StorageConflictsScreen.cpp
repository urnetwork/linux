// Storage > Changes that aren't in your storage (ST20): what was made on this device while the
// storage's device was away, and that met a newer version or was refused. It is nowhere else,
// so it stays until the person decides (sidecar_storage_conflicts_view_controller.go). Only the
// person's presses choose, one change at a time, and nothing is chosen for them.
//
// Names, folders and what the files say are the words of whoever made them: text, and in no log.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/storage/Storage.hpp"
#include "urnetwork_sdk.hpp"
// after the SDK
#include "sidecar/storage/StorageWords.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStorageConflictsViewController;
using Snapshot = urnet::SidecarStorageConflictsSnapshot;
using Conflict = urnet::SidecarStorageConflict;
using Version = urnet::SidecarStorageConflictVersion;
using Choice = urnet::SidecarStorageConflictChoice;

std::string NameOf(const Conflict& conflict) {
  if (!conflict.name.empty()) return SanitizeExternalDisplayText(conflict.name);
  if (conflict.kind_id == urnet::SidecarStorageConflictKindDeposit)
    return T_("unsent_deposit", "Something left for somebody else");
  return T_("unsent_mail", "A message to send");
}

std::string ReasonText(const std::string& id) {
  if (id == urnet::SidecarStorageConflictReasonChanged)
    return T_("unsent_reason_changed", "This file changed on another device too.");
  if (id == urnet::SidecarStorageConflictReasonNotAllowed)
    return T_("unsent_reason_not_allowed", "You can’t save there any more.");
  if (id == urnet::SidecarStorageConflictReasonRepositoryGone)
    return T_("unsent_reason_repository_gone",
              "Its repository was deleted, or isn’t shared with you any more.");
  if (id == urnet::SidecarStorageConflictReasonNoRoom)
    return T_("unsent_reason_no_room", "The storage had no room for it.");
  if (id == urnet::SidecarStorageConflictReasonNotStorable)
    return T_("unsent_reason_not_storable",
              "The storage can’t hold a file with this name in this place.");
  if (id == urnet::SidecarStorageConflictReasonFailed)
    return T_("unsent_reason_failed", "It couldn’t be sent, after several tries.");
  if (id == urnet::SidecarStorageConflictReasonUncertain)
    return T_("unsent_reason_uncertain", "It was sent, but nobody can tell whether it arrived.");
  if (id == urnet::SidecarStorageConflictReasonContentLost)
    return T_("unsent_reason_content_lost",
              "What you wrote couldn’t be read on this device, after several tries.");
  return T_("unsent_reason_refused", "The storage didn’t take it.");
}

// Why nothing was done, "" for nothing.
std::string ErrorText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  if (id == urnet::SidecarStorageConflictErrorMoved)
    return T_("unsent_error_moved", "The file changed again. Look at both versions once more.");
  if (id == urnet::SidecarStorageConflictErrorWaits)
    return T_("unsent_error_waits",
              "A newer change of this file still waits to be sent. Choose once it is.");
  if (id == urnet::SidecarStorageConflictErrorHolderOffline)
    return T_("unsent_error_holder_offline",
              "The device that holds your storage is offline. Nothing changed.");
  if (id == urnet::SidecarStorageConflictErrorNoRoom)
    return T_("unsaved_queue_full",
              "This device has no room for more changes until your storage takes some. This one "
              "wasn’t saved.");
  if (id == urnet::SidecarStorageConflictErrorFolder)
    return T_("unsent_error_folder", "That folder isn’t there, or nothing can be saved in it.");
  if (id == urnet::SidecarStorageConflictErrorUnsure)
    return T_("unsent_error_unsure",
              "We don’t know whether that worked. This list shows what is left.");
  return T_("unsent_error_failed", "That didn’t work. What you wrote is still here.");
}

// This device's version: who made it, when, and how much it is.
std::string MineText(const Version& mine) {
  const std::string when = InSentence(MomentText(mine.at_millis));
  if (mine.removed) {
    return Format(mine.by_agent
                      ? T_("unsent_here_deleted_agent", "Deleted by an agent on this device, {}")
                      : T_("unsent_here_deleted", "Deleted on this device, {}"),
                  when);
  }
  return Format(mine.by_agent ? T_("unsent_here_agent", "An agent on this device, {0}, {1}")
                              : T_("unsent_here", "This device, {0}, {1}"),
                when, SizeInSentence(mine.byte_count));
}

std::string TheirsText(const Version& theirs) {
  const std::string name =
      theirs.device_name.empty() ? std::string(T_("bot_sessions_another_device", "Another device"))
                                 : SanitizeExternalDisplayText(theirs.device_name);
  const std::string when = InSentence(MomentText(theirs.at_millis));
  if (theirs.at_millis <= 0) return name;
  if (!theirs.removed) return Format(T_("unsent_there", "{0}, {1}"), InSentence(name), when);
  if (theirs.device_name.empty())
    return Format(T_("unsent_there_deleted_unnamed", "Deleted on another device, {}"), when);
  return Format(T_("unsent_there_deleted", "Deleted on {0}, {1}"), InSentence(name), when);
}

std::string LabelText(const std::string& id) {
  if (id == urnet::SidecarStorageConflictLabelKeepDeleted)
    return T_("unsent_keep_deleted", "Delete the file");
  if (id == urnet::SidecarStorageConflictLabelBringBack)
    return T_("unsent_keep_back", "Put the file back");
  if (id == urnet::SidecarStorageConflictLabelKeepFile)
    return T_("unsent_take_kept", "Keep the file");
  if (id == urnet::SidecarStorageConflictLabelForget) return T_("unsent_forget", "Forget it");
  if (id == urnet::SidecarStorageConflictTakeAgain) return T_("unsent_again", "Try again");
  if (id == urnet::SidecarStorageConflictTakeMine) return T_("bot_file_keep", "Keep mine");
  if (id == urnet::SidecarStorageConflictTakeTheirs) return T_("bot_file_take", "Take theirs");
  if (id == urnet::SidecarStorageConflictTakeBoth)
    return T_("bot_file_copy", "Save mine as a copy");
  if (id == urnet::SidecarStorageConflictTakeDelete) return T_("delete", "Delete");
  return {};
}

// The question before a choice, by the sdk's id of it.
Question QuestionOf(const Conflict& conflict, const Choice& choice) {
  Question question;
  question.act = LabelText(choice.label_id);
  question.danger = choice.danger;
  std::string line;
  if (choice.asks_id == urnet::SidecarStorageConflictAsksTake) {
    question.title = T_("unsent_take_title", "Take the other version?");
    line = T_("unsent_take_line",
              "Your version is only on this device and can’t be brought back.");
  } else if (choice.asks_id == urnet::SidecarStorageConflictAsksDelete) {
    question.title = T_("unsent_delete_title", "Delete your version?");
    line = T_("unsent_delete_line", "It is only on this device and can’t be brought back.");
  } else {
    question.title = choice.asks_id == urnet::SidecarStorageConflictAsksKeepDeleted
                         ? T_("unsent_keep_deleted_title", "Delete the file?")
                         : T_("unsent_keep_title", "Keep your version?");
    line = choice.keeps_no_old_versions
               ? T_("unsent_keep_line_none",
                    "This file keeps no old versions, so the other version can’t be brought back.")
               : T_("unsent_keep_line", "The other version stays among the file’s old versions.");
  }
  if (choice.theirs_unseen)
    line += std::string(" ") + T_("unsent_take_unseen",
                                  "You haven’t seen the other version: it can’t be read now.");
  question.body = NameOf(conflict) + "\n\n" + line;
  return question;
}

// One change with the versions that the person sees. Another version has another card, so a
// question over this one goes with it.
class ConflictCard : public KeyedGroup {
 public:
  bool compared = false;  // its texts were asked for
  std::string said;       // the last thing that went wrong
};

class StorageConflictsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit StorageConflictsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("unsent_title", "Changes that aren’t in your storage")) {
    column().AddCard(done_);
    intro_ = column().AddNote(
        T_("unsent_intro",
           "You made these while the device that holds your storage was away. What you wrote is "
           "only on this device, and stays until you decide."));
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddBlock(cards_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStorageConflictsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    read_.Show(ReadViewFor(snapshot,
                           ReadWords{T_("unsent_none", "There’s nothing to decide."),
                                     T_("storage_unread", "Your storage couldn’t be read.")}));
    static const std::vector<Conflict> none;
    const std::vector<Conflict>& rows = snapshot ? ValuesOf(snapshot->rows) : none;
    intro_->set_visible(!rows.empty());
    ShowDone(snapshot && snapshot->done ? &*snapshot->done : nullptr);
    ShowCards(rows);
  }

 private:
  // A choice that has nothing to tell says nothing: the change left the list.
  void ShowDone(const urnet::SidecarStorageConflictDone* done) {
    std::string said;
    if (done && !done->copy_name.empty())
      said = Format(T_("unsent_done_copy", "Your version is now beside it, as {}."),
                    InSentence(SanitizeExternalDisplayText(done->copy_name)));
    if (done && done->waits)
      said += (said.empty() ? "" : "\n") +
              std::string(T_("unsent_done_waits",
                             "Your choice is sent once the device that holds your storage is back."));
    if (!said.empty() && !done->name.empty())
      said = SanitizeExternalDisplayText(done->name) + "\n" + said;
    done_.Show(said, Action{T_("dismiss", "Dismiss"), [this] {
                              Act([](const Controller& c) { c.clearConflictDone(); });
                            }});
  }

  void ShowCards(const std::vector<Conflict>& rows) {
    std::vector<std::pair<std::string, ConflictCard*>> next;
    for (const Conflict& row : rows) {
      const std::string id = row.key + " " + row.version_key;
      const auto held = std::find_if(shown_.begin(), shown_.end(),
                                     [&id](const auto& each) { return each.first == id; });
      ConflictCard* card = held == shown_.end() ? nullptr : held->second;
      if (held != shown_.end()) shown_.erase(held);
      next.push_back({id, card});
    }
    for (const auto& gone : shown_) cards_.remove(*gone.second);
    shown_ = std::move(next);
    Gtk::Widget* before = nullptr;
    for (size_t i = 0; i < rows.size(); ++i) {
      ConflictCard*& card = shown_[i].second;
      if (!card) {
        card = Gtk::make_managed<ConflictCard>();
        if (before) {
          cards_.insert_child_after(*card, *before);
        } else {
          cards_.insert_child_at_start(*card);
        }
      } else if (card->get_prev_sibling() != before) {
        if (before) {
          cards_.reorder_child_after(*card, *before);
        } else {
          cards_.reorder_child_at_start(*card);
        }
      }
      before = card;
      DrawCard(*card, rows[i]);
    }
    cards_.set_visible(!rows.empty());
  }

  void DrawCard(ConflictCard& card, const Conflict& conflict) {
    struct Part {
      std::string key;
      std::function<void(Row&)> draw;
    };
    std::vector<Part> parts;
    const auto line = [&parts](const char* key, const std::string& title, const std::string& note) {
      parts.push_back({key, [title, note](Row& row) {
                         row.ShowWhole();
                         row.SetTitle(title);
                         row.SetNoteLines(-1);
                         row.SetNote(note);
                       }});
    };
    const std::string folder = SanitizeExternalDisplayText(conflict.folder_path);
    line("what", NameOf(conflict),
         folder + (folder.empty() ? "" : "\n") + ReasonText(conflict.reason_id));

    const auto reads = [](const std::optional<Version>& version) {
      return version && version->text_state_id == urnet::SidecarStorageConflictTextReading;
    };
    if (reads(conflict.mine) || reads(conflict.theirs)) card.compared = true;
    // a text that wasn't asked for, or that may be there at the next try. One that is still
    // without a word after it was asked for has none to show
    const auto isToAsk = [&card](const std::optional<Version>& version) {
      if (!version || version->removed) return false;
      const std::string& state = version->text_state_id;
      return state == urnet::SidecarStorageConflictTextFailed ||
             (state == urnet::SidecarStorageConflictTextNone && !card.compared);
    };
    const auto version = [&](const char* key, const Version& each, const std::string& who) {
      const std::string& state = each.text_state_id;
      std::string note;
      if (state == urnet::SidecarStorageConflictTextOther ||
          (state == urnet::SidecarStorageConflictTextNone && card.compared && !each.removed))
        note = T_("unsent_text_other", "This version can’t be shown here.");
      if (state == urnet::SidecarStorageConflictTextFailed)
        note = T_("unsent_text_failed", "This version couldn’t be read.");
      if (each.removed && each.at_millis <= 0)
        note = T_("old_versions_removed", "Deleted file");
      line(key, who, note);
      parts.back().draw = [draw = parts.back().draw, busy = reads(each)](Row& row) {
        draw(row);
        row.SetBusy(busy);
      };
      if (state == urnet::SidecarStorageConflictTextShown)
        // the sdk took out what no screen may draw
        parts.push_back({std::string(key) + " text", [text = each.text](Row& row) {
                           row.SetExact(text);
                         }});
    };
    if (conflict.mine) version("mine", *conflict.mine, MineText(*conflict.mine));
    if (conflict.theirs) {
      version("theirs", *conflict.theirs, TheirsText(*conflict.theirs));
    } else if (conflict.reason_id == urnet::SidecarStorageConflictReasonChanged) {
      line("theirs",
           conflict.theirs_offline
               ? T_("unsent_there_offline", "The other version is on a device that is offline now.")
               : T_("unsent_there_unread", "The other version can’t be read now."),
           {});
    }

    // nothing else is begun while one of them is on its way
    const bool free = conflict.taking_id.empty() && !conflict.saving;
    const auto press = [&parts, free](const std::string& key, const std::string& title,
                                      const std::string& note, bool danger, bool busy,
                                      std::function<void()> run) {
      parts.push_back({key, [=](Row& row) {
                         row.ShowWhole();
                         row.SetTitle(title);
                         row.SetNoteLines(-1);
                         row.SetNote(note);
                         row.SetDanger(danger);
                         row.OnPress(run);
                         row.SetBusy(busy);
                         row.set_sensitive(free || busy);
                       }});
    };
    const std::string key = conflict.key;
    if (conflict.can_save && (isToAsk(conflict.mine) || isToAsk(conflict.theirs)))
      press("compare", T_("unsent_compare", "Show what they say"), {}, false, false, [this, key] {
        Settle([key](const Controller& c) { c.compareConflict(key); });
      });

    const std::string error = ErrorText(
        noPath_ == conflict.key ? urnet::SidecarStorageConflictErrorFolder : conflict.error_id);
    if (!error.empty()) line("error", error, {});
    if (error != card.said) {
      card.said = error;
      if (!error.empty()) Announce(card, error);
    }

    const auto save = [&] {
      if (!conflict.can_save) return;
      const bool both = conflict.mine && !conflict.mine->removed && conflict.theirs &&
                        !conflict.theirs->removed;
      const auto& paths = ValuesOf(conflict.saved_paths);
      const std::string saved =
          paths.empty() ? std::string()
                        : Format(T_("unsent_saved", "Saved in {}"),
                                 InSentence(SanitizeExternalDisplayText(
                                     Glib::path_get_dirname(paths.front()))));
      press("save",
            both ? T_("unsent_save_both", "Save both as files")
                 : T_("unsent_save_one", "Save as a file"),
            saved, false, conflict.saving, [this, key] { ChooseFolder(key); });
    };
    bool isSaveIn = false;
    for (const Choice& choice : ValuesOf(conflict.choices)) {
      const std::string label = LabelText(choice.label_id);
      if (label.empty()) continue;
      // it stands before what deletes the only version
      if (choice.take_id == urnet::SidecarStorageConflictTakeDelete) {
        save();
        isSaveIn = true;
      }
      const std::optional<Question> question =
          choice.asks_id.empty() ? std::nullopt : std::optional(QuestionOf(conflict, choice));
      press("take " + choice.take_id, label,
            choice.may_be_twice ? T_("unsent_again_twice", "If you try again, it may arrive twice.")
                                : "",
            choice.danger, conflict.taking_id == choice.take_id,
            [this, &card, key, versionKey = conflict.version_key, take = choice.take_id,
             question] { Take(card, key, versionKey, take, question); });
    }
    if (!isSaveIn) save();

    std::vector<std::string> keys;
    for (const Part& part : parts) keys.push_back(part.key);
    card.Show(keys, [&parts](Row& row, size_t i) { parts[i].draw(row); });
  }

  // For the versions that stood there as it was pressed: the sdk takes none for others.
  void Take(ConflictCard& card, const std::string& key, const std::string& versionKey,
            const std::string& take, const std::optional<Question>& question) {
    const auto settle = [this, alive = alive(), key, versionKey, take] {
      if (alive.expired()) return;
      Settle([key, versionKey, take](const Controller& c) {
        c.settleConflict(key, versionKey, take);
      });
    };
    if (question) {
      Confirm(card, *question, settle);
    } else {
      settle();
    }
  }

  // Whatever the person does next, the folder that had no path here is a thing of the past.
  void Settle(std::function<void(const Controller&)> act) {
    noPath_.clear();
    Act(std::move(act));
  }

  void ChooseFolder(const std::string& key) {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(T_("storage_export_choose", "Choose a folder"));
    dialog->select_folder(*window, [this, dialog, alive = alive(),
                                    key](const Glib::RefPtr<Gio::AsyncResult>& result) {
      std::string path;
      try {
        if (const auto folder = dialog->select_folder_finish(result)) path = folder->get_path();
      } catch (const Glib::Error&) {
        return;  // closed without a choice
      }
      if (alive.expired()) return;
      // one on a phone or a server that has no path here
      noPath_ = path.empty() ? key : std::string();
      if (const Snapshot* now = lastSnapshot()) Draw(now);
      if (!path.empty()) Act([key, path](const Controller& c) { c.saveVersions(key, path); });
    });
  }

  MessageCard done_;
  Gtk::Label* intro_ = nullptr;
  HeadRead read_;
  Gtk::Box cards_{Gtk::Orientation::VERTICAL, kGapBlock};
  std::vector<std::pair<std::string, ConflictCard*>> shown_;
  std::string noPath_;  // the change whose folder can't be written to from here
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kSampleMillis = 1'798'300'000'000;

Version SampleVersion(bool here) {
  Version version;
  version.here = here;
  version.at_millis = kSampleMillis - (here ? 0 : 3'600'000);
  version.byte_count = here ? 14'000 : 0;
  if (!here) version.device_name = "office-desktop";
  return version;
}

Choice SampleChoice(const char* take, const char* label, const char* asks = "",
                    bool danger = false) {
  Choice choice;
  choice.take_id = take;
  choice.label_id = label;
  choice.asks_id = asks;
  choice.danger = danger;
  return choice;
}

Choice SampleTake(bool unseen) {
  Choice take = SampleChoice(urnet::SidecarStorageConflictTakeTheirs,
                             urnet::SidecarStorageConflictTakeTheirs,
                             urnet::SidecarStorageConflictAsksTake, true);
  take.theirs_unseen = unseen;
  return take;
}

const Choice kSampleCopy = SampleChoice(urnet::SidecarStorageConflictTakeBoth,
                                        urnet::SidecarStorageConflictTakeBoth);

Conflict SampleConflict(const char* key, const char* name, const char* reason) {
  Conflict conflict;
  conflict.key = key;
  conflict.version_key = reason;
  conflict.kind_id = urnet::SidecarStorageConflictKindFile;
  conflict.name = name;
  conflict.reason_id = reason;
  conflict.mine = SampleVersion(true);
  conflict.can_save = true;
  return conflict;
}

Conflict SampleChanged(const char* key, const char* name) {
  Conflict changed = SampleConflict(key, name, urnet::SidecarStorageConflictReasonChanged);
  changed.folder_path = "projects/a-website";
  changed.theirs = SampleVersion(false);
  changed.choices = std::vector<Choice>{
      SampleChoice(urnet::SidecarStorageConflictTakeMine, urnet::SidecarStorageConflictTakeMine,
                   urnet::SidecarStorageConflictAsksKeep),
      SampleTake(false), kSampleCopy};
  return changed;
}

Conflict SampleRefused(const char* key, const char* kind, const char* name, const char* reason) {
  Conflict refused = SampleConflict(key, name, reason);
  refused.kind_id = kind;
  Choice again = SampleChoice(urnet::SidecarStorageConflictTakeAgain,
                              urnet::SidecarStorageConflictTakeAgain);
  again.may_be_twice = refused.reason_id == urnet::SidecarStorageConflictReasonUncertain;
  refused.choices = std::vector<Choice>{
      again,
      SampleChoice(urnet::SidecarStorageConflictTakeDelete,
                   urnet::SidecarStorageConflictTakeDelete,
                   urnet::SidecarStorageConflictAsksDelete, true)};
  return refused;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, std::vector<Conflict> rows,
                            const std::optional<urnet::SidecarStorageConflictDone>& done = {}) {
    Snapshot sample;
    sample.read = SampleRead<urnet::SidecarReadState>(rows.empty() ? "empty" : "content");
    sample.rows = std::move(rows);
    sample.done = done;
    areas.AddPreview(name, {Section::Account, {}, MakesSample<StorageConflictsScreen>(sample)});
  };
  add("unsent-none", {});
  const Conflict changed = SampleChanged("1", "an-invoice-with-a-name-that-is-long.md");
  add("unsent", {changed,
                 SampleRefused("2", urnet::SidecarStorageConflictKindFile, "index.html",
                               urnet::SidecarStorageConflictReasonNoRoom),
                 SampleRefused("3", urnet::SidecarStorageConflictKindMail, "",
                               urnet::SidecarStorageConflictReasonUncertain),
                 SampleRefused("4", urnet::SidecarStorageConflictKindDeposit, "",
                               urnet::SidecarStorageConflictReasonNotAllowed)});
  Conflict compared = changed;
  compared.mine->text_state_id = compared.theirs->text_state_id =
      urnet::SidecarStorageConflictTextShown;
  compared.mine->text = "# Invoice 12\n\n- 14 hours\n- due in 30 days\n";
  compared.theirs->text = "# Invoice 12\n\n- 12 hours\n- due in 14 days\n";
  Conflict other = SampleChanged("2", "logo.png");
  other.mine->text_state_id = urnet::SidecarStorageConflictTextOther;
  other.theirs->text_state_id = urnet::SidecarStorageConflictTextFailed;
  Conflict reading = SampleChanged("3", "notes.txt");
  reading.mine->text_state_id = reading.theirs->text_state_id =
      urnet::SidecarStorageConflictTextReading;
  add("unsent-compared", {compared, other, reading});
  Conflict deletedHere = SampleChanged("1", "old.txt");
  deletedHere.mine->removed = deletedHere.mine->by_agent = true;
  deletedHere.choices = std::vector<Choice>{
      SampleChoice(urnet::SidecarStorageConflictTakeMine,
                   urnet::SidecarStorageConflictLabelKeepDeleted,
                   urnet::SidecarStorageConflictAsksKeepDeleted, true),
      SampleChoice(urnet::SidecarStorageConflictTakeTheirs,
                   urnet::SidecarStorageConflictLabelKeepFile)};
  Conflict deletedThere = SampleChanged("2", "kept.txt");
  deletedThere.theirs->removed = true;
  deletedThere.theirs->device_name = {};
  deletedThere.choices = std::vector<Choice>{
      SampleChoice(urnet::SidecarStorageConflictTakeMine,
                   urnet::SidecarStorageConflictLabelBringBack),
      SampleTake(false), kSampleCopy};
  Conflict offline = SampleChanged("3", "plan.txt");
  offline.theirs.reset();
  offline.theirs_offline = true;
  offline.choices = std::vector<Choice>{SampleTake(true)};
  add("unsent-deleted", {deletedHere, deletedThere, offline});
  Conflict taking = changed;
  taking.taking_id = urnet::SidecarStorageConflictTakeBoth;
  Conflict saving = SampleRefused("2", urnet::SidecarStorageConflictKindFile, "index.html",
                                  urnet::SidecarStorageConflictReasonRepositoryGone);
  saving.saving = true;
  Conflict saved = SampleRefused("3", urnet::SidecarStorageConflictKindMail, "",
                                 urnet::SidecarStorageConflictReasonFailed);
  saved.saved_paths = std::vector<std::string>{"/home/sam/Documents/message.eml"};
  Conflict unsure = SampleRefused("4", urnet::SidecarStorageConflictKindFile, "a.txt",
                                  urnet::SidecarStorageConflictReasonNotStorable);
  unsure.error_id = urnet::SidecarStorageConflictErrorUnsure;
  urnet::SidecarStorageConflictDone done;
  done.name = "budget.csv";
  done.taken_id = urnet::SidecarStorageConflictTakeBoth;
  done.copy_name = "budget (sam-laptop).csv";
  done.waits = true;
  add("unsent-busy", {taking, saving, saved, unsure}, done);
}
#endif

}  // namespace

void AddStorageConflicts(Areas& areas) {
  areas.AddScreen("ST20", MakesScreen<StorageConflictsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
