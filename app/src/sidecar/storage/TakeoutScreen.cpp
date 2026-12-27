// Storage > Take everything out (ST21): a copy of what the person has that opens with ordinary
// programs, in a folder of theirs. It isn't sealed, and the page says so before the button.
// Only the person starts it: their press opens the folder picker, and ur asks for this
// computer's unlock itself. Nothing is chosen ahead, saved logins least of all.
//
// Folders are the person's own: text, and in no log.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/burner/BurnerRules.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/TakeoutRules.hpp"
#include "urnetwork_sdk.hpp"
// after the SDK
#include "sidecar/storage/StorageWords.hpp"
#include "sidecar/storage/Takeout.hpp"

namespace urnw::sidecar::storage {
namespace {

using account::LineField;
using Controller = urnet::SidecarTakeoutViewController;
using Snapshot = urnet::SidecarTakeoutSnapshot;
using Part = urnet::SidecarTakeoutPart;
using Left = urnet::SidecarTakeoutLeft;
using Missing = urnet::SidecarTakeoutMissing;

// What isn't in the copy, before the person asks for all of it.
constexpr size_t kLeftShown = 3;
// What a copy goes without: more of it is shown at once.
constexpr size_t kMissingShown = 5;

// "" for one that this version can't name.
std::string PartText(const std::string& id) {
  if (id == "files") return T_("takeout_part_files", "Files");
  if (id == "repositories") return T_("takeout_part_repositories", "Repositories");
  if (id == "mail") return T_("takeout_part_mail", "Mail");
  if (id == "logins") return T_("takeout_part_logins", "Saved logins");
  if (id == "sessions") return T_("takeout_part_sessions", "Sessions");
  if (id == "programs") return T_("takeout_part_programs", "Programs");
  if (id == "settings") return T_("takeout_part_settings", "Notes and settings");
  return {};
}

std::string UnreadText(int64_t count) {
  return Format(TN_("takeout_left_unread", "{} thing that couldn’t be read",
                    "{} things that couldn’t be read", count),
                CountText(count));
}

std::string LeftText(const Left& left) {
  const std::string& id = left.left_id;
  const std::string count = CountText(left.count);
  if (id == "old_versions")
    return Format(TN_("takeout_left_old_versions", "{} older version of a file",
                      "{} older versions of files", left.count),
                  count);
  if (id == "elsewhere")
    return Format(TN_("takeout_left_elsewhere", "{} folder that this device can’t open",
                      "{} folders that this device can’t open", left.count),
                  count);
  if (id == "mail_elsewhere")
    return T_("takeout_left_mail_elsewhere",
              "Your mail is kept on another device. Take it out there too.");
  if (id == "calendars")
    return T_("takeout_left_calendars",
              "Calendars. They’re only linked here, so export them where you keep them.");
  if (id == "passkeys")
    return T_("takeout_left_passkeys",
              "Passkeys. They can’t be copied, so add another way to sign in at those sites first.");
  if (id == "logins") return T_("takeout_left_logins", "Saved logins, unless you include them");
  if (id == "logins_here")
    return T_("takeout_left_logins_here",
              "Saved logins. Take them out in an app that can ask for your device’s unlock.");
  if (id == "team")
    return Format(TN_("takeout_left_team", "{} folder of your Team. Its Owner can take it out.",
                      "{} folders of your Team. Its Owner can take them out.", left.count),
                  count);
  if (id == "members")
    return Format(
        TN_("takeout_left_members", "{} folder or repository that another member keeps to themselves",
            "{} folders and repositories that other members keep to themselves", left.count),
        count);
  if (id == "drafts")
    return Format(TN_("takeout_left_drafts", "{} branch that only one device keeps",
                      "{} branches that only one device keeps", left.count),
                  count);
  if (id == "team_closed")
    return Format(TN_("takeout_left_team_closed",
                      "{} folder or repository of your Team that its Owner can’t open. Whoever "
                      "made it has it in their copy.",
                      "{} folders and repositories of your Team that its Owner can’t open. "
                      "Whoever made them has them in their copy.",
                      left.count),
                  count);
  if (id == "groups")
    return Format(TN_("takeout_left_groups",
                      "Mail of {} group in your Team that you aren’t in. It goes into its "
                      "members’ copies.",
                      "Mail of {} groups in your Team that you aren’t in. It goes into their "
                      "members’ copies.",
                      left.count),
                  count);
  if (id == "unread") return UnreadText(left.count);
  return {};
}

// A part, or a folder or a repository in one, that the copy goes without. One that this
// version doesn't know is named by its id: less than all is never said to be all.
std::string MissingText(const Missing& missing) {
  std::string part = PartText(missing.part_id);
  if (part.empty()) part = SanitizeExternalDisplayText(missing.part_id);
  if (missing.name.empty()) return part;
  return Format(T_("takeout_missing_named", "{0}: {1}"), part,
                InSentence(SanitizeExternalDisplayText(missing.name)));
}

// Why it didn't begin, or stopped. "" for nothing, and where the person closed the unlock.
std::string ErrorText(const std::string& id) {
  if (id.empty()) return {};
  if (id == "folder")
    return T_("takeout_error_folder", "The folder can’t be written to. Choose another one.");
  if (id == "folder_gone")
    return T_("takeout_error_folder_gone",
              "The folder of this copy isn’t there. Connect the disk, or start a new copy.");
  if (id == "folder_other")
    return T_("takeout_error_folder_other",
              "This folder has no unfinished copy of yours. Choose the one you started in, or "
              "start a new copy.");
  if (id == "no_room")
    return T_("takeout_error_no_room",
              "There’s no more room there. Make some and go on, or start a new copy elsewhere.");
  if (id == "network")
    return T_("takeout_error_network",
              "Your storage can’t be reached. Go on when you’re connected.");
  if (id == "locked") return T_("takeout_error_locked", "Unlock the app first.");
  if (id == "busy") return T_("takeout_error_busy", "A copy is being made already.");
  if (id == "typed") return T_("takeout_error_typed", "That isn’t the word.");
  if (id == "person_only")
    return T_("takeout_error_person_only", "Only you can start this, in the app or in a terminal.");
  if (id == "unavailable")
    return T_("takeout_error_unavailable", "This isn’t available here right now.");
  const std::string kind = urnet::sidecarUnlockKindOf(id);
  if (kind == urnet::SidecarUnlockKindQuiet) return {};
  if (id == "unlock" || kind != urnet::SidecarUnlockKindNone) {
    // the unlock's own words, but for those that speak of a saved login
    if (id == urnet::SidecarUnlockStillOpen || id == urnet::SidecarUnlockTooMany ||
        id == urnet::SidecarUnlockNotSetUp || id == urnet::SidecarUnlockNoDisplay) {
      if (const Words why = burner::UnlockWords(id); why.key) return T_(why.key, why.english);
    }
    return T_("takeout_error_unlock", "Nothing was copied, because your device wasn’t unlocked.");
  }
  return T_("takeout_error_failed", "The copy stopped. Try again.");
}

std::string About(int64_t byteCount, bool about) {
  return about ? Format(T_("takeout_size_about", "About {}"), SizeInSentence(byteCount))
               : Size(byteCount);
}

std::string ProgressText(const Snapshot& now) {
  return Format(T_("takeout_progress", "{0} of {1}"), SizeInSentence(now.done_byte_count),
                SizeInSentence(now.total_byte_count));
}

class TakeoutScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TakeoutScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("takeout_title", "Take everything out")) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    ended_ = column().AddNote(
        T_("takeout_plan_ended",
           "Your plan has ended. You can still read and take out everything here."));

    for (Column* part : {&ask_, &running_, &stopped_, &done_}) {
      part->set_margin(0);
      part->SetUnder(0);
      column().AddBlock(*part);
    }
    ask_.AddNote(T_("takeout_about",
                    "Copies your files, repositories, mail, sessions and programs into files that "
                    "open with ordinary programs. Nothing here is changed or deleted."));
    ask_.AddCard(parts_);
    whole_ = ask_.AddNote({});
    // in the tone of a warning, before the button
    missesNow_ = MakeAttention(
        {T_("takeout_missing_now",
            "Some things can’t be read right now. A copy you make now goes without some or all "
            "of:"),
         {},
         {},
         {}});
    ask_.AddBlock(*missesNow_);
    ask_.AddCard(missingNow_);
    leftTitle_ = ask_.AddTitle(T_("takeout_left_title", "Not in the copy"));
    ask_.AddCard(left_);
    ask_.AddCard(logins_);
    ask_.AddBlock(*MakeAttention(
        {T_("takeout_plain", "The copy isn’t encrypted. Anyone who has it can read all of it."),
         {},
         {},
         {}}));

    progress_.set_margin_top(8);
    progress_.set_margin_bottom(4);
    progressCard_.AddBlock(progress_);
    running_.AddCard(progressCard_);

    stopped_.AddTitle(T_("takeout_stopped", "The copy isn’t finished"));
    stopped_.AddNote(T_("takeout_stopped_line",
                        "What’s there stays. If you go on, only the rest is copied."));

    // one of the two: a copy that goes without something isn't called ready
    missesDone_ = MakeAttention(
        {T_("takeout_missing_done",
            "This copy isn’t complete. Try again later, or on another device of yours. It goes "
            "without some or all of:"),
         {},
         {},
         {}});
    done_.AddBlock(*missesDone_);
    done_.AddCard(missingDone_);
    missingMore_ = done_.AddNote({});
    doneTitle_ = done_.AddTitle(T_("takeout_done", "Your copy is ready"));
    doneLine_ = done_.AddNote({});
    doneUnread_ = done_.AddNote({});
    done_.AddCard(folder_);

    column().AddBlock(word_);
    // a folder that was picked before the person left begins nothing once they are back
    signal_unmap().connect([this] { picked_.reset(); });
    Open(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openTakeoutViewController(api);
        },
        // each time the page comes into sight: the logins are off, and what there is is counted
        [](const Controller& c) {
          c.setLogins(false);
          c.measure();
        });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadWords words{T_("storage_unread", "Your storage couldn’t be read."),
                          T_("storage_unread", "Your storage couldn’t be read.")};
    read_.Show(ReadViewFor(snapshot, words));
    now_ = snapshot ? *snapshot : Snapshot();
    face_ = snapshot ? TakeoutFaceOf(now_.state_id) : TakeoutFace::Unknown;
    if (face_ != TakeoutFace::Ask) picked_.reset();
    BeginWithPicked();

    ended_->set_visible(now_.read_only && face_ != TakeoutFace::Unknown);
    ask_.set_visible(face_ == TakeoutFace::Ask);
    running_.set_visible(face_ == TakeoutFace::Running);
    stopped_.set_visible(face_ == TakeoutFace::Stopped);
    done_.set_visible(face_ == TakeoutFace::Done);
    if (face_ == TakeoutFace::Ask) DrawAsk();
    if (face_ == TakeoutFace::Running) DrawRunning();
    if (face_ == TakeoutFace::Done) DrawDone();
    DrawWord();
    DrawFoot();
    PasswordRefused(now_.error_id == urnet::SidecarUnlockNoAgent ||
                    now_.error_id == urnet::SidecarUnlockNotSetUp);
  }

 private:
  // ---- before it ----

  void DrawAsk() {
    std::vector<const Part*> parts;
    std::vector<std::string> keys;
    for (const Part& part : ValuesOf(now_.parts)) {
      if (PartText(part.part_id).empty()) continue;
      parts.push_back(&part);
      keys.push_back(part.part_id);
    }
    if (now_.state_id != "ready") keys.push_back("counting");
    parts_.Show(keys, [&parts](Row& row, size_t i) {
      row.ShowWhole();
      if (i == parts.size()) {
        row.SetTitle(T_("takeout_measuring", "Counting what you have"));
        row.SetBusy(true);
        return;
      }
      const Part& part = *parts[i];
      row.SetTitle(PartText(part.part_id));
      row.SetValue(JoinFacts({part.count > 0 ? CountText(part.count) : std::string(),
                              About(part.byte_count, part.about)}));
    });

    std::string whole = now_.byte_count > 0 ? About(now_.byte_count, now_.about) : std::string();
    if (KnowsRoom() && now_.has_room)
      whole = Format(T_("takeout_needs", "Needs {0}. {1} is free there."),
                     SizeInSentence(now_.need_byte_count), SizeInSentence(now_.free_byte_count));
    if (HasPlaceForWord()) whole = SanitizeExternalDisplayText(now_.place) + "\n" + whole;
    whole_->set_text(whole);
    whole_->set_visible(!whole.empty());
    missesNow_->set_visible(now_.missing_count > 0);
    DrawMissing(missingNow_);
    DrawLeft();

    logins_.Show(now_.can_logins ? std::vector<std::string>{"logins"} : std::vector<std::string>{},
                 [this](Row& row, size_t) {
                   row.ShowWhole();
                   row.SetTitle(T_("takeout_logins", "Include saved logins"));
                   row.SetNoteLines(-1);
                   row.SetNote(T_("takeout_logins_warning",
                                  "Your passwords are written as plain text. Anyone who has the "
                                  "file can sign in as you. Delete it once you’ve moved them."));
                   DrawLogins(row);
                 });
  }

  // The switch shows what the copy would have, never the press.
  void DrawLogins(Row& row) {
    row.SetSwitch(now_.logins, [this, &row](bool include) {
      DrawLogins(row);
      Press([include](const Controller& c) { c.setLogins(include); });
    });
    row.set_sensitive(!IsBeginning());
  }

  // What belongs in the copy and couldn't be read: the first of it, and the rest by a press.
  void DrawMissing(KeyedGroup& card) {
    const auto& missing = ValuesOf(now_.missing);
    const size_t shown = allMissing_ ? missing.size() : std::min(missing.size(), kMissingShown);
    std::vector<std::string> keys;
    for (size_t i = 0; i < shown; ++i)
      keys.push_back(std::to_string(i) + " " + missing[i].part_id + "/" + missing[i].name);
    if (shown < missing.size()) keys.push_back("more");
    card.Show(keys, [this, &card, &missing, shown](Row& row, size_t i) {
      row.ShowWhole();
      if (i < shown) {
        const Missing& one = missing[i];
        row.SetTitle(MissingText(one));
        row.SetNote(one.count > 0 ? Format(TN_("takeout_missing_count", "About {} missing",
                                               "About {} missing", one.count),
                                           CountText(one.count))
                                  : std::string());
        row.SetValue(one.byte_count > 0 ? Size(one.byte_count) : std::string());
        return;
      }
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      // not within the press, whose row goes
      row.OnPress([this, &card] {
        allMissing_ = true;
        Glib::signal_idle().connect_once(
            sigc::track_object([this, &card] { DrawMissing(card); }, *this));
      });
    });
  }

  void DrawLeft() {
    std::vector<std::string> lines;
    std::vector<std::string> keys;
    for (const Left& left : ValuesOf(now_.left)) {
      const std::string text = LeftText(left);
      if (text.empty()) continue;
      if (!allLeft_ && lines.size() == kLeftShown) {
        keys.push_back("more");
        break;
      }
      lines.push_back(text);
      keys.push_back(left.left_id);
    }
    leftTitle_->set_visible(!lines.empty());
    left_.Show(keys, [this, &lines](Row& row, size_t i) {
      row.ShowWhole();
      if (i < lines.size()) {
        row.SetTitle(lines[i]);
        return;
      }
      row.SetTitle(T_("bot_run_show_more", "Show more"));
      // not within the press, whose row goes
      row.OnPress([this] {
        allLeft_ = true;
        Glib::signal_idle().connect_once(sigc::track_object([this] { DrawLeft(); }, *this));
      });
    });
  }

  // Whether the room in the folder that was picked is known.
  bool KnowsRoom() const {
    return !now_.place.empty() && !now_.reading_place && 0 <= now_.free_byte_count;
  }

  // A computer that can't ask for its unlock has a word typed instead.
  void DrawWord() {
    const bool asks = !now_.asks_word.empty() &&
                      (face_ == TakeoutFace::Ask || face_ == TakeoutFace::Stopped);
    word_.set_visible(asks);
    if (!asks || asked_ != now_.asks_word) {
      if (wordField_) word_.remove(*std::exchange(wordField_, nullptr));
      asked_.clear();
    }
    if (!asks) return;
    if (!wordField_) {
      asked_ = now_.asks_word;
      wordField_ = Gtk::make_managed<LineField>(
          Format(T_("takeout_type_word",
                    "This computer can’t ask for your password. Type {} to go on. Saved logins "
                    "stay out of the copy."),
                 InSentence(SanitizeExternalDisplayText(asked_))),
          LineField::Kind::Exact);
      wordField_->onEdit = [this](const std::string&) { DrawFoot(); };
      word_.append(*wordField_);
    }
    wordField_->set_sensitive(!IsBeginning());
  }

  // The folder that was picked stays while a word is typed for it, and is named meanwhile.
  bool HasPlaceForWord() const {
    return !now_.asks_word.empty() && !now_.place.empty() && now_.can_begin;
  }

  std::string Word() const { return wordField_ ? wordField_->text() : std::string(); }
  bool HasWord() const { return now_.asks_word.empty() || !Word().empty(); }

  bool IsBeginning() const { return picked_.has_value() || !now_.act_id.empty(); }

  // ---- during and after it ----

  void DrawRunning() {
    const std::string part = PartText(now_.running_part_id);
    progress_.Show(ProgressOfCount(now_.done_byte_count, 0, now_.total_byte_count),
                   ProgressText(now_),
                   now_.state_id == "waiting"
                       ? std::string(T_("takeout_waiting", "Waiting for the connection"))
                   : part.empty() ? std::string(T_("storage_export_copying", "Copying"))
                                  : Format(T_("takeout_running", "Copying: {}"), part));
  }

  void DrawDone() {
    const bool misses = now_.missing_count > 0;
    missesDone_->set_visible(misses);
    doneTitle_->set_visible(!misses);
    DrawMissing(missingDone_);
    // those that the list hasn't
    const int64_t more = now_.missing_count - int64_t(ValuesOf(now_.missing).size());
    missingMore_->set_visible(more > 0);
    if (more > 0)
      missingMore_->set_text(
          Format(TN_("takeout_missing_more",
                     "And {} more. The file index.csv in the copy names it.",
                     "And {} more. The file index.csv in the copy names them all.", more),
                 CountText(more)));
    const bool known = now_.done.has_value();
    doneLine_->set_visible(known);
    doneUnread_->set_visible(known && now_.done->unread_count > 0);
    folder_.Show(known ? SanitizeExternalDisplayText(now_.done->folder) : std::string());
    if (!known) return;
    doneLine_->set_text(Format(T_("takeout_done_line", "{}. Start with the file README.txt."),
                               SizeInSentence(now_.done->byte_count)));
    doneUnread_->set_text(UnreadText(now_.done->unread_count));
  }

  // ---- the buttons ----

  void DrawFoot() {
    // one on a phone or a server that has no path here can't be written to, where one is picked
    const bool movable = now_.error_id == "folder_gone" || now_.error_id == "folder_other";
    const bool picks =
        face_ == TakeoutFace::Ask || (face_ == TakeoutFace::Stopped && movable);
    noPath_ = noPath_ && picks;
    const std::string error = ErrorText(noPath_ ? std::string("folder") : now_.error_id);
    const bool rests = !IsBeginning();
    if (face_ == TakeoutFace::Ask) {
      std::string why = error;
      if (why.empty() && KnowsRoom() && !now_.has_room)
        why = Format(T_("takeout_no_room",
                        "There isn’t enough room there. The copy needs {0}, and {1} is free."),
                     SizeInSentence(now_.need_byte_count), SizeInSentence(now_.free_byte_count));
      std::vector<FootButton> buttons;
      if (HasPlaceForWord())
        buttons.push_back({ButtonKind::Secondary,
                           {T_("storage_export_choose", "Choose a folder"),
                            [this] {
                              PickFolder([this](const std::string& path) {
                                Press([path](const Controller& c) { c.choosePlace(path, ""); });
                              });
                            },
                            false, rests}});
      buttons.push_back({ButtonKind::Primary,
                 {T_("takeout_begin", "Take everything out"),
                  [this] {
                    if (HasPlaceForWord()) {
                      // the word was asked for once the folder had been picked, a press ago
                      picked_ = Picked{now_.place, now_.version};
                      BeginWithPicked();
                      return;
                    }
                    PickFolder([this](const std::string& path) {
                      picked_ = Picked{path, now_.version};
                      Press([path](const Controller& c) { c.choosePlace(path, ""); });
                    });
                  },
                  false, now_.state_id == "ready" && rests && HasWord()},
                 !rests});
      ShowFoot(buttons, why);
    } else if (face_ == TakeoutFace::Running) {
      ShowFoot({{ButtonKind::Secondary,
                 {T_("cancel", "Cancel"),
                  [this] { Press([](const Controller& c) { c.cancel(); }); }, false,
                  now_.can_cancel && rests},
                 now_.act_id == "cancel"}},
               error);
    } else if (face_ == TakeoutFace::Stopped) {
      std::vector<FootButton> buttons;
      buttons.push_back({ButtonKind::Secondary,
                         {T_("takeout_start_over", "Start a new copy"),
                          [this] { Press([](const Controller& c) { c.clearStopped(); }); }, false,
                          rests}});
      if (movable)
        buttons.push_back({ButtonKind::Secondary,
                           {T_("storage_export_choose", "Choose a folder"),
                            [this] {
                              PickFolder([this](const std::string& path) {
                                Press([path, word = Word()](const Controller& c) {
                                  c.goOn(path, "", word);
                                });
                              });
                            },
                            false, rests && HasWord()}});
      buttons.push_back({ButtonKind::Primary,
                         {T_("takeout_go_on", "Go on"),
                          [this] {
                            Press([word = Word()](const Controller& c) { c.goOn("", "", word); });
                          },
                          false, now_.can_go_on && rests && HasWord()},
                         now_.act_id == "go_on"});
      ShowFoot(buttons, error);
    } else if (face_ == TakeoutFace::Done) {
      std::vector<FootButton> buttons;
      buttons.push_back({ButtonKind::Secondary,
                         {T_("done", "Done"),
                          [this] { Press([](const Controller& c) { c.clearDone(); }); }}});
      if (now_.done && Glib::path_is_absolute(now_.done->folder))
        buttons.push_back({ButtonKind::Primary,
                           {T_("takeout_open_folder", "Open the folder"),
                            [folder = now_.done->folder] {
                              // at the file to start with, where it is there
                              if (!ext_launch::OpenFolderOf(folder + "/README.txt"))
                                ext_launch::OpenFolderOf(folder);
                            }}});
      ShowFoot(buttons, error);
    } else {
      ShowFoot({});
    }
  }

  // The folder was picked: the copy begins once the page's snapshot is of it.
  void BeginWithPicked() {
    if (!picked_) return;
    TakeoutPicked now;
    now.isPlace = now_.place == picked_->path;
    now.isReading = now_.reading_place;
    now.canBegin = now_.can_begin && now_.act_id.empty();
    now.hasError = !now_.error_id.empty() && now_.version != picked_->version;
    const TakeoutStart start = TakeoutStartOf(now);
    if (start == TakeoutStart::Wait) return;
    picked_.reset();
    if (start == TakeoutStart::Begin)
      Press([word = Word()](const Controller& c) { c.begin(word); });
  }

  // Whatever the person does next, the folder that had no path here is a thing of the past.
  void Press(std::function<void(const Controller&)> act) {
    noPath_ = false;
    Act(std::move(act));
  }

  // The person's press alone opens it, and what they choose there goes to `then`.
  void PickFolder(std::function<void(const std::string& path)> then) {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(T_("storage_export_choose", "Choose a folder"));
    dialog->select_folder(*window, [this, dialog, alive = alive(), then = std::move(then)](
                                       const Glib::RefPtr<Gio::AsyncResult>& result) {
      std::string path;
      try {
        if (const auto folder = dialog->select_folder_finish(result)) path = folder->get_path();
      } catch (const Glib::Error&) {
        return;  // closed without a choice
      }
      if (alive.expired()) return;
      noPath_ = path.empty();
      if (!noPath_) then(path);
      DrawFoot();
    });
  }

  struct Picked {
    std::string path;
    int64_t version = 0;  // the snapshot's as it was picked
  };

  Snapshot now_;
  TakeoutFace face_ = TakeoutFace::Unknown;
  std::optional<Picked> picked_;
  bool noPath_ = false;
  bool allLeft_ = false;
  bool allMissing_ = false;

  HeadRead read_;
  Gtk::Label* ended_ = nullptr;
  Column ask_, running_, stopped_, done_;
  KeyedGroup parts_;
  Gtk::Label* whole_ = nullptr;
  Gtk::Widget* missesNow_ = nullptr;
  KeyedGroup missingNow_;
  Gtk::Label* leftTitle_ = nullptr;
  KeyedGroup left_;
  KeyedGroup logins_;
  Gtk::Box word_{Gtk::Orientation::VERTICAL, 0};
  LineField* wordField_ = nullptr;
  std::string asked_;
  Group progressCard_;
  Progress progress_;
  Gtk::Widget* missesDone_ = nullptr;
  KeyedGroup missingDone_;
  Gtk::Label* missingMore_ = nullptr;
  Gtk::Label* doneTitle_ = nullptr;
  Gtk::Label* doneLine_ = nullptr;
  Gtk::Label* doneUnread_ = nullptr;
  TextCard folder_{true};
};

#ifdef UR_DEVELOPER_SHELL
Snapshot SampleReady() {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.state_id = "ready";
  const auto part = [&now](const char* id, int64_t count, int64_t bytes, bool about = false) {
    Part one;
    one.part_id = id;
    one.count = count;
    one.byte_count = bytes;
    one.about = about;
    if (!now.parts) now.parts.emplace();
    now.parts->push_back(one);
  };
  part("files", 1'204, 3'100'000'000);
  part("repositories", 6, 420'000'000, true);
  part("mail", 8'310, 940'000'000);
  part("sessions", 57, 38'000'000);
  part("programs", 4, 12'000'000);
  part("settings", 21, 96'000);
  const auto left = [&now](const char* id, int64_t count = 0) {
    Left one;
    one.left_id = id;
    one.count = count;
    if (!now.left) now.left.emplace();
    now.left->push_back(one);
  };
  left("old_versions", 312);
  left("elsewhere", 2);
  left("calendars");
  left("passkeys");
  left("logins");
  now.byte_count = now.need_byte_count = 4'510'096'000;
  now.about = true;
  now.free_byte_count = -1;
  now.can_logins = true;
  now.login_count = 84;
  return now;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TakeoutScreen>(sample)});
  };
  const Snapshot ready = SampleReady();
  add("takeout", ready);
  Snapshot counting = ready;
  counting.state_id = "counting";
  counting.parts->resize(2);
  counting.byte_count = 0;
  add("takeout-counting", counting);
  Snapshot full = ready;
  full.logins = true;
  full.place = "/media/sam/BACKUP";
  full.free_byte_count = 1'200'000'000;
  add("takeout-no-room", full);
  Snapshot word = ready;
  word.read_only = true;
  word.can_logins = false;
  word.asks_word = "copy";
  word.error_id = "typed";
  add("takeout-word", word);
  Snapshot running = ready;
  running.state_id = "running";
  running.running_part_id = "mail";
  running.done_byte_count = 3'600'000'000;
  running.total_byte_count = 4'510'096'000;
  running.can_cancel = true;
  add("takeout-running", running);
  running.state_id = "waiting";
  add("takeout-waiting", running);
  Snapshot stopped = running;
  stopped.state_id = "stopped";
  stopped.error_id = "folder_gone";
  stopped.can_go_on = true;
  add("takeout-stopped", stopped);
  Snapshot done = ready;
  done.state_id = "done";
  done.done.emplace();
  done.done->folder = "/home/sam/Documents/ur-takeout-harbor-2026-12-27";
  done.done->byte_count = 4'498'000'000;
  done.done->unread_count = 3;
  add("takeout-done", done);
  const auto misses = [](Snapshot& now, int count) {
    now.missing.emplace();
    const auto one = [&now](const char* part, const std::string& name, int64_t count,
                            int64_t bytes) {
      Missing missing;
      missing.part_id = part;
      missing.name = name;
      missing.count = count;
      missing.byte_count = bytes;
      now.missing->push_back(missing);
    };
    one("mail", "", 0, 0);
    one("files", "Photos of the harbor, 2019 to 2026", 1'204, 2'100'000'000);
    one("repositories", "harbor-site", 1, 0);
    for (int i = 4; i <= count; ++i) one("files", "Folder " + std::to_string(i), i, 0);
    now.missing_count = count;
  };
  Snapshot lacks = ready;
  misses(lacks, 3);
  add("takeout-missing", lacks);
  misses(done, 12);
  done.missing_count = 90;
  add("takeout-done-missing", done);
}
#endif

}  // namespace

std::string TakeoutLine(const Snapshot* now) {
  if (now) {
    switch (TakeoutFaceOf(now->state_id)) {
      case TakeoutFace::Running:
        return ProgressText(*now);
      case TakeoutFace::Stopped:
        return T_("takeout_stopped", "The copy isn’t finished");
      case TakeoutFace::Done:
        // one that goes without something isn't called ready
        if (now->missing_count > 0) return UnreadText(now->missing_count);
        return T_("takeout_done", "Your copy is ready");
      case TakeoutFace::Ask:
      case TakeoutFace::Unknown:
        break;
    }
    if (now->read_only)
      return T_("takeout_plan_ended",
                "Your plan has ended. You can still read and take out everything here.");
  }
  return T_("takeout_row_line", "A copy you can read without the app");
}

void AddTakeout(Areas& areas) {
  areas.AddScreen(kTakeout, MakesScreen<TakeoutScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
