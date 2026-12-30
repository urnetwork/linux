// Restore from an export (DESIGN.md 18.8): for a person on the free plan with no other
// device left. The export is looked at first, and the page says what it holds and what the
// restore costs before anything is written. Then come the 12 words of the recovery code,
// three days, and the words once more. An export that holds an open request of the same 12
// words has one step after them: a new recovery code, made on its own page over this one.
//
// A restore is the sidecar's and goes on without its page. The words are this page's alone:
// they are overwritten once they did their part, and as the page goes.
// SPDX-License-Identifier: MPL-2.0
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ApiKeysPresentation.hpp"
#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/StayAwake.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/storage/OtherHolderAsk.hpp"
#include "sidecar/storage/StorageWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarStorageRestoreViewController;
using Snapshot = urnet::SidecarStorageRestoreSnapshot;
using Export = urnet::SidecarStorageRestoreExport;

std::string TimeText(int64_t millis) { return InOwnDigits(LocalDateTime(millis / 1000)); }
std::string SizeText(int64_t byteCount) { return InSentence(StoredSize(byteCount)); }

// Why the last act did nothing, "" for none.
std::string ErrorText(const std::string& error) {
  if (error == urnet::SidecarStorageRestoreErrorNone) return {};
  if (error == urnet::SidecarStorageRestoreErrorWordsOther)
    return T_("storage_restore_words_other",
              "These words don’t belong to this export. They are another person’s, or you got "
              "them after this export was made. Try an export made after you got these words.");
  if (error == urnet::SidecarStorageRestoreErrorWordsReplaced)
    return T_("storage_restore_words_replaced",
              "You replaced these words before this export was made. Enter your newer 12 words.");
  if (error == urnet::SidecarStorageRestoreErrorNoWords)
    return T_("storage_restore_no_words",
              "This export was made before you had 12 words, so they can’t open it. Only a device "
              "that is in it can.");
  if (error == urnet::SidecarStorageRestoreErrorMembers)
    return T_("storage_restore_members_app",
              "This export has other members. Ask one of them to open the app and let this device "
              "in.");
  if (error == urnet::SidecarStorageRestoreErrorIndexer)
    return T_("storage_restore_indexer_app",
              "This export is of storage on an enclave. It can’t be restored onto this device.");
  if (error == urnet::SidecarStorageRestoreErrorOtherHolder) return storage::OtherHolderKeptText();
  if (error == urnet::SidecarStorageRestoreErrorElsewhere)
    return T_("storage_restore_elsewhere_app",
              "Another device has your storage online, with everything newer than this export. "
              "Open the app there and let this one in. If you don’t have that device any more, "
              "remove it from your devices at ur.io, then try again.");
  if (error == urnet::SidecarStorageRestoreErrorSignedIn)
    return T_("storage_restore_signed_in_app",
              "Your lost devices may still be signed in, so nothing was removed yet. Check that "
              "you’re online. Remove those devices from your devices at ur.io, then try again.");
  if (error == urnet::SidecarStorageRestoreErrorKnown)
    return T_("storage_restore_known_app",
              "This device is already in this export, so it can’t be restored here.");
  if (error == urnet::SidecarStorageRestoreErrorInUse)
    return T_("storage_restore_in_use_app",
              "This device already holds storage, or another program has it open. Nothing was "
              "changed.");
  if (error == urnet::SidecarStorageRestoreErrorOtherExport)
    return T_("storage_restore_other_export",
              "A restore of another export, or with other words, stopped on this device. Go on "
              "with that one, or give it up first.");
  if (error == urnet::SidecarStorageRestoreErrorFiles)
    return T_("storage_restore_files_app",
              "This isn’t a whole export of your network. Choose the folder it’s in, with all its "
              "files.");
  if (error == urnet::SidecarStorageRestoreErrorFolder)
    return T_("storage_restore_folder_unread",
              "The app can’t read this folder. Copy the export to this device and choose it "
              "there.");
  if (error == urnet::SidecarStorageRestoreErrorNoRoom)
    return T_("storage_restore_no_room_app",
              "This device has no room for this export. Free up some space and try again.");
  return T_("storage_restore_retry", "That didn’t work. Try again.");
}

// Why the export that was checked can't be restored here, "" where it can.
std::string RefusalOf(const Export& picked) {
  if (1 < picked.member_count) return ErrorText(urnet::SidecarStorageRestoreErrorMembers);
  if (!picked.has_code) return ErrorText(urnet::SidecarStorageRestoreErrorNoWords);
  if (!picked.has_room) return ErrorText(urnet::SidecarStorageRestoreErrorNoRoom);
  return {};
}

class RestoreScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit RestoreScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("storage_restore", "Restore from an export")) {
    LeadsIntoNetwork();
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    line_ = MakeParagraph({});
    column().AddBlock(*line_);
    stoppedMade_ = column().AddNote({});

    // what runs
    work_.AddBlock(progress_);
    column().AddCard(work_);
    keepOpen_ = column().AddNote(T_("storage_restore_open_app",
                                    "Keep the app open until it’s done. If it closes, choose the "
                                    "same export and it goes on."));

    // the export that was chosen
    made_ = MakeParagraph({});
    column().AddBlock(*made_);
    column().AddCard(size_);
    refusal_ = AddError();
    devicesTitle_ = column().AddTitle(T_("storage_restore_devices", "Devices in this export"));
    column().AddCard(devices_);
    otherDevice_ = column().AddNote(
        T_("storage_restore_other_device_app",
           "If you still have another device, open the app there and let this one in instead. That "
           "doesn’t take three days."));

    // the three days
    dates_ = MakeParagraph({});
    column().AddBlock(*dates_);
    meanwhile_ = column().AddNote(
        T_("storage_restore_meanwhile",
           "Until then the VPN and your account work as always. Burner, Bot and Storage open once "
           "you’ve entered your 12 words again."));
    mail_ = column().AddNote(
        T_("storage_restore_mail",
           "Mail that arrives until then may be lost. Some senders keep trying for up to five "
           "days, others give up within a day."));

    column().AddCard(noneLeft_);

    const Glib::ustring asks = T_("storage_restore_enter", "Enter your 12 words");
    auto* label = Gtk::make_managed<Gtk::Label>(asks);
    label->add_css_class("ur-sc-detail");
    label->set_xalign(0);
    label->set_wrap(true);
    words_.append(*label);
    entry_ = MakeSecretEntry(asks);
    entry_->property_text().signal_changed().connect([this] { Edited(); });
    // the entry goes with the screen
    g_signal_connect(entry_->gobj(), "activate", G_CALLBACK(+[](GtkPasswordEntry*, gpointer screen) {
                       static_cast<RestoreScreen*>(screen)->SendWords();
                     }),
                     this);
    words_.append(*entry_);
    column().AddBlock(words_);
    error_ = AddError();

    giveUp_ = MakeButton(ButtonKind::Text, {T_("storage_restore_give_up", "Give up this restore"),
                                            [this] { AskToGiveUp(); }, true});
    giveUp_->set_halign(Gtk::Align::START);
    column().AddBlock(*giveUp_);

    online_ = context.host.signal_state().connect([this] { LeaveOnceIn(); });
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStorageRestoreViewController(api);
    });
  }

  ~RestoreScreen() override {
    online_.disconnect();
    ClearWords();
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    now_ = snapshot ? std::optional(*snapshot) : std::nullopt;
    if (now_ && !now_->state_id.empty() && now_->state_id != state_) {
      // the words did their part, or are asked for anew
      if (!state_.empty() && !TakesExport()) ClearWords();
      state_ = now_->state_id;
    }
    // that no device is left is said of one export
    const int64_t made = now_ && now_->export_ ? now_->export_->time_millis : 0;
    if (made != 0 && made != saidOf_) {
      saidOf_ = made;
      saysNoneLeft_ = false;
    }
    if (now_ && !now_->act_id.empty()) unread_ = false;
    DrawNow();
    drawn_ = true;
    awake_.Set(*this, now_ && now_->can_cancel, WorkText());
    LeaveOnceIn();
    otherHolder_.Show(
        *this,
        now_ ? now_->other_holder : std::optional<urnet::SidecarStorageOtherHolder>(),
        [this] { Act([](const Controller& c) { c.cancelHolderLost(); }); },
        [this](const std::string& key) {
          Act([key](const Controller& c) { c.confirmHolderLost(key); });
        });
  }

 private:
  Gtk::Label* AddError() {
    auto* label = MakeParagraph({});
    label->remove_css_class("ur-sc-body");
    label->add_css_class("ur-sc-error");
    column().AddBlock(*label);
    return label;
  }

  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }
  // Read out as it changes, since the person's hand is elsewhere on the page.
  void SetHeard(Gtk::Label& label, const std::string& text) {
    if (drawn_ && !text.empty() && label.get_text().raw() != text) Announce(*this, text);
    Set(label, text);
  }

  bool At(const char* state) const { return now_ && now_->state_id == state; }
  bool Doing(const char* act) const { return now_ && now_->act_id == act; }
  bool TakesExport() const {
    return At(urnet::SidecarStorageRestoreReady) || At(urnet::SidecarStorageRestoreStopped);
  }
  // The restored storage waits for the words once more.
  bool GoesOn() const {
    return At(urnet::SidecarStorageRestoreUnfiled) || At(urnet::SidecarStorageRestoreLapsed) ||
           At(urnet::SidecarStorageRestoreAdmitted);
  }

  // What runs for a while and takes the page.
  std::string WorkText() const {
    if (Doing(urnet::SidecarStorageRestoreActCheck))
      return T_("storage_restore_checking", "Checking the export");
    if (Doing(urnet::SidecarStorageRestoreActRestore))
      return T_("storage_restore_running", "Restoring your storage");
    if (Doing(urnet::SidecarStorageRestoreActGiveUp))
      return T_("storage_restore_giving_up", "Removing what was restored");
    return {};
  }

  std::string Line() const {
    if (At(urnet::SidecarStorageRestoreReady))
      return now_->export_ ? std::string()
                           : T_("storage_restore_about_app",
                                "For when this device is all you have left. Choose an export of "
                                "your storage and enter your 12 words.");
    if (At(urnet::SidecarStorageRestoreStopped))
      return T_("storage_restore_stopped",
                "The restore stopped. Choose the same export and it goes on.");
    if (At(urnet::SidecarStorageRestoreUnfiled))
      return T_("storage_restore_unfiled",
                "Your storage is back. Enter your 12 words once more to start the three days.");
    if (At(urnet::SidecarStorageRestoreLapsed))
      return T_("storage_restore_lapsed",
                "This request ran out. Enter your 12 words to ask again. The three days start "
                "over.");
    if (At(urnet::SidecarStorageRestoreAdmitted))
      return T_("storage_restore_admitted_app",
                "This device is let in. Enter your 12 words to open your mail and sessions.");
    if (At(urnet::SidecarStorageRestoreNewCode))
      return NewCodeText();
    if (At(urnet::SidecarStorageRestoreWaiting))
      return T_("storage_restore_waiting", "Your storage is restored and waiting");
    // this device's storage is in use, so nothing is written into it
    if (At(urnet::SidecarStorageRestoreNone))
      return ErrorText(urnet::SidecarStorageRestoreErrorInUse);
    return {};
  }

  void DrawNow() {
    const Snapshot now = now_ ? *now_ : Snapshot{};
    const ReadView view = ReadViewFor(now_ ? &*now_ : nullptr, {});
    read_.Show(view);
    const bool shown = view.body == ReadBody::Content;
    const std::string work = shown ? WorkText() : std::string();
    const bool rests = rests_ = shown && work.empty();

    SetHeard(*line_, rests ? Line() : std::string());
    Set(*stoppedMade_, rests && At(urnet::SidecarStorageRestoreStopped) &&
                               0 < now.stopped_export_millis
                           ? Format(T_("storage_restore_stopped_made",
                                       "It was from the export made on {}."),
                                    InSentence(DayText(now.stopped_export_millis)))
                           : std::string());
    DrawWork(now, work);
    const bool restores = restores_ = DrawExport(now, rests && TakesExport());
    asks_ = rests && (restores || GoesOn());
    DrawDays(now, rests, restores);
    words_.set_visible(asks_);
    entry_->set_sensitive(now.act_id.empty());
    giveUp_->set_visible(rests && now.can_give_up);
    DrawError();
    DrawActs();
  }

  void DrawWork(const Snapshot& now, const std::string& work) {
    work_.set_visible(!work.empty());
    keepOpen_->set_visible(!work.empty() && Doing(urnet::SidecarStorageRestoreActRestore));
    if (work.empty()) return;
    if (drawn_ && said_ != work) Announce(*this, work);
    said_ = work;
    if (now.total_byte_count <= 0) {
      progress_.Show({}, work);
      return;
    }
    progress_.Show(ProgressOfCount(now.done_byte_count, 0, now.total_byte_count),
                   Format(T_("program_status_progress_count", "{0} of {1}"),
                          SizeText(now.done_byte_count), SizeText(now.total_byte_count)),
                   work);
  }

  // What the chosen export says of itself. True where it can be restored here.
  bool DrawExport(const Snapshot& now, bool shown) {
    const bool has = shown && now.export_.has_value();
    const Export picked = has ? *now.export_ : Export{};
    const std::string refusal = has ? RefusalOf(picked) : std::string();
    const bool restores = has && refusal.empty();
    // what goes, and what was erased since and comes back with it
    std::string made;
    if (has && picked.time_millis > 0) {
      made = Format(T_("storage_restore_made",
                       "This export was made on {}. Everything newer will be gone."),
                    InSentence(DayText(picked.time_millis))) +
             " " + T_("storage_restore_erased", "What was erased since then comes back.");
    } else if (has) {
      made = T_("storage_import_erased",
                "What was erased since the export was made comes back.");
    }
    SetHeard(*made_, made);
    size_.Show(has ? std::vector<std::string>{"size"} : std::vector<std::string>{},
               [&picked](Row& row, size_t) {
                 row.SetTitle(T_("storage_move_size", "Size"));
                 // -1 where the disk doesn't say
                 row.SetNote(picked.free_byte_count < 0
                                 ? std::string()
                                 : Format(T_("storage_restore_room",
                                             "It needs {0}. This device has {1} free."),
                                          SizeText(picked.need_byte_count),
                                          SizeText(picked.free_byte_count)));
                 row.SetNoteLines(-1);
                 row.SetValue(StoredSize(picked.byte_count));
               });
    SetHeard(*refusal_, refusal);

    // their names are sealed until this device is let in
    const auto& known = ValuesOf(picked.devices);
    std::vector<std::string> keys;
    if (restores)
      for (const auto& device : known) keys.push_back(device.sidecar_id);
    devices_.Show(keys, [&known](Row& row, size_t index) {
      row.SetExact(known[index].sidecar_id);
      row.SetNote(Format(T_("storage_restore_device", "Let in on {}"),
                         InSentence(DayText(known[index].admitted_millis))));
    });
    devicesTitle_->set_visible(!keys.empty());
    otherDevice_->set_visible(restores);

    noneLeft_.Show(restores ? std::vector<std::string>{"none"} : std::vector<std::string>{},
                   [this, ends = picked.sign_out_hint_id == urnet::SidecarSignOutHintEnds](
                       Row& row, size_t) {
                     row.SetNoteLines(-1);
                     row.SetNote(ends ? T_("storage_restore_none_left_signs_out",
                                           "Their apps are also signed out of URnetwork. VPN and "
                                           "providing stop on them until you sign in there "
                                           "again.")
                                      : "");
                     row.SetTitle(T_("storage_restore_none_left",
                                     "I have no other device left. These lose their access."));
                     row.ShowWhole();
                     // not the row itself: this is what it runs
                     row.SetSwitch(saysNoneLeft_, [this](bool on) {
                       saysNoneLeft_ = on;
                       DrawActs();
                     });
                   });
    return restores;
  }

  // When to come back, what works until then, and what may be lost: of the wait that runs,
  // or of the one that would begin now.
  void DrawDays(const Snapshot& now, bool rests, bool restores) {
    const bool waits = rests && At(urnet::SidecarStorageRestoreWaiting);
    const int64_t from = restores ? now.export_->admits_at_millis
                                  : (waits ? now.admits_at_millis : 0);
    const int64_t until = restores ? now.export_->lapses_at_millis
                                   : (waits ? now.lapses_at_millis : 0);
    Set(*dates_, 0 < from && 0 < until
                     ? Format(T_("storage_restore_dates_app",
                                 "Open the app between {0} and {1} and enter your 12 words again. "
                                 "After that you can read and write. Keep the words at hand."),
                              InSentence(TimeText(from)), InSentence(TimeText(until)))
                     : std::string());
    meanwhile_->set_visible(waits || restores);
    mail_->set_visible(waits || restores);
  }

  void DrawError() {
    std::string error;
    // an export that can't be restored says so in its own place
    const bool refused = TakesExport() && now_->export_ && !asks_;
    // while the question is open, it says it
    if (rests_ && !refused && !now_->other_holder) {
      if (asks_ && wordsWrong_)
        error = T_("storage_restore_words_wrong",
                   "These aren’t 12 valid words. Check them and try again.");
      else if (unread_ && TakesExport())
        error = ErrorText(urnet::SidecarStorageRestoreErrorFolder);
      else
        error = ErrorText(now_->error_id);
    }
    SetHeard(*error_, error);
  }

  void DrawActs() {
    std::vector<FootButton> foot;
    const auto choose = [this](ButtonKind kind) {
      return FootButton{kind, {T_("storage_restore_folder", "Choose the export’s folder"),
                               [this] { ChooseFolder(); }}};
    };
    if (now_ && now_->can_cancel) {
      foot.push_back({ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] {
                                                Act([](const Controller& c) { c.cancel(); });
                                              }}});
    } else if (rests_ && TakesExport()) {
      if (restores_) {
        foot.push_back(choose(ButtonKind::Text));
        foot.push_back({ButtonKind::Primary, {T_("bot_thr_restore", "Restore"),
                                              [this] { SendWords(); }, false, MaySend()}});
      } else {
        foot.push_back(choose(ButtonKind::Primary));
      }
    } else if (rests_ && GoesOn()) {
      foot.push_back({ButtonKind::Primary,
                      {T_("continue_txt", "Continue"), [this] { SendWords(); }, false, MaySend()},
                      Doing(urnet::SidecarStorageRestoreActGoOn)});
    } else if (rests_ && At(urnet::SidecarStorageRestoreNewCode)) {
      foot.push_back({ButtonKind::Primary,
                      {T_("recovery_code_create_new", "Create a new code"),
                       [this] { context().open({kRecoveryCode}); }}});
    }
    ShowFoot(foot);
  }

  // ---- the words -----------------------------------------------------------------

  bool HasWords() const {
    std::string text = entry_->get_text();
    const bool has = text.find_first_not_of(" \t\r\n") != std::string::npos;
    api_keys::Wipe(text);
    return has;
  }

  bool MaySend() const {
    return asks_ && now_ && now_->act_id.empty() && HasWords() &&
           (GoesOn() || saysNoneLeft_);
  }

  void Edited() {
    if (clearing_) return;
    wordsWrong_ = false;
    DrawError();
    DrawActs();
  }

  // GTK's password buffer overwrites what it drops.
  void ClearWords() {
    clearing_ = true;
    entry_->set_text({});
    clearing_ = false;
    wordsWrong_ = false;
  }

  void SendWords() {
    if (!MaySend()) return;
    const bool goesOn = GoesOn();
    const auto typed = std::make_shared<std::string>(entry_->get_text());
    Ask<bool>(
        [typed, goesOn](const Controller& c) {
          const bool taken = goesOn ? c.goOn(*typed) : c.restore(*typed);
          api_keys::Wipe(*typed);
          return taken;
        },
        [this](const bool& taken) {
          // which word is wrong isn't said
          if (wordsWrong_ == !taken) return;
          wordsWrong_ = !taken;
          DrawError();
        });
  }

  // ---- the export ----------------------------------------------------------------

  void ChooseFolder() {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    const auto dialog = Gtk::FileDialog::create();
    dialog->set_title(T_("storage_restore_folder", "Choose the export’s folder"));
    dialog->select_folder(
        *window, [this, dialog, alive = alive()](const Glib::RefPtr<Gio::AsyncResult>& result) {
          std::string path;
          try {
            if (const auto folder = dialog->select_folder_finish(result)) path = folder->get_path();
          } catch (const Glib::Error&) {
            return;  // closed without a choice
          }
          if (alive.expired()) return;
          // one on a phone or a server that has no path here
          unread_ = path.empty();
          if (unread_) {
            DrawError();
            return;
          }
          Act([path](const Controller& c) { c.check(path); });
        });
  }

  void AskToGiveUp() {
    if (!now_ || !now_->can_give_up) return;
    Confirm(*this,
            {T_("storage_restore_give_up_title", "Give up this restore?"),
             Format(T_("storage_restore_give_up_body",
                       "This removes the {} it has written to this device. Your export stays as it "
                       "is, and you can choose it again."),
                    SizeText(now_->stopped_byte_count)),
             T_("remove", "Remove"), true},
            [this] { Act([](const Controller& c) { c.giveUp(); }); });
  }

  // It is over once the storage runs: back to the page that waited for it. Not from under
  // the page of the new code, which still says whether that one counts: once that is closed.
  void LeaveOnceIn() {
    began_ = began_ || (now_ && now_->begun);
    if (left_ || !began_ || !get_mapped() || context().host.state().state != "online") return;
    left_ = true;
    // not within the drawing of the page that goes
    Glib::signal_idle().connect_once(sigc::track_object(
        [this] {
          left_ = get_mapped();
          if (left_) context().back();
        },
        *this));
  }

  std::optional<Snapshot> now_;
  std::string state_;  // the last one that was known
  bool drawn_ = false;
  bool began_ = false;  // a restore was under way while this page showed
  bool left_ = false;
  bool rests_ = false;       // the page shows, and nothing takes it
  bool restores_ = false;    // the export that is shown can be restored here
  bool asks_ = false;        // the field for the words shows
  bool wordsWrong_ = false;  // what was typed is no recovery code
  bool clearing_ = false;
  StayAwake awake_;
  storage::OtherHolderAsk otherHolder_;
  bool unread_ = false;  // the folder that was chosen last has no path
  InSight inSight_{*this, [this](bool in) {
                     if (in) LeaveOnceIn();
                   }};
  bool saysNoneLeft_ = false;
  int64_t saidOf_ = 0;  // the export that saysNoneLeft_ is about, by when it was made
  std::string said_;    // the work that was read out

  HeadRead read_;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* stoppedMade_ = nullptr;
  Group work_;
  Progress progress_;
  Gtk::Label* keepOpen_ = nullptr;
  Gtk::Label* made_ = nullptr;
  KeyedGroup size_;
  Gtk::Label* refusal_ = nullptr;
  Gtk::Label* devicesTitle_ = nullptr;
  KeyedGroup devices_;
  Gtk::Label* otherDevice_ = nullptr;
  Gtk::Label* dates_ = nullptr;
  Gtk::Label* meanwhile_ = nullptr;
  Gtk::Label* mail_ = nullptr;
  KeyedGroup noneLeft_;
  Gtk::Box words_{Gtk::Orientation::VERTICAL, 4};
  Gtk::PasswordEntry* entry_ = nullptr;
  Gtk::Label* error_ = nullptr;
  Gtk::Button* giveUp_ = nullptr;
  sigc::connection online_;
};

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kDay = int64_t{24} * 3600 * 1000;
constexpr int64_t kMade = 1766577600000;  // 2025-12-24, noon UTC
constexpr int64_t kGigabyte = 1000 * 1000 * 1000;

Snapshot Sample(const char* state) {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.state_id = state;
  return now;
}

Export SampleExport() {
  Export picked;
  picked.time_millis = kMade;
  picked.member_count = 1;
  picked.has_code = true;
  picked.has_room = true;
  picked.byte_count = 3 * kGigabyte;
  picked.need_byte_count = 4 * kGigabyte;
  picked.free_byte_count = 90 * kGigabyte;
  picked.admits_at_millis = kMade + 10 * kDay;
  picked.lapses_at_millis = kMade + 14 * kDay;
  urnet::SidecarStorageRestoreDevice device;
  device.sidecar_id = "00000000-0000-0000-0000-000000000001";
  device.admitted_millis = kMade - 90 * kDay;
  picked.devices.emplace();
  picked.devices->push_back(device);
  device.sidecar_id = "00000000-0000-0000-0000-000000000002";
  device.admitted_millis = kMade - 30 * kDay;
  picked.devices->push_back(device);
  return picked;
}

void AddSamples(Areas& areas) {
  const auto add = [&areas](const char* name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<RestoreScreen>(sample)});
  };
  Snapshot ready = Sample(urnet::SidecarStorageRestoreReady);
  ready.offered = true;
  add("restore", ready);
  Snapshot unread = ready;
  unread.error_id = urnet::SidecarStorageRestoreErrorFiles;
  add("restore-files", unread);
  Snapshot checking = ready;
  checking.act_id = urnet::SidecarStorageRestoreActCheck;
  checking.can_cancel = true;
  add("restore-checking", checking);
  Snapshot picked = ready;
  picked.export_ = SampleExport();
  add("restore-export", picked);
  Snapshot words = picked;
  words.error_id = urnet::SidecarStorageRestoreErrorWordsReplaced;
  add("restore-words", words);
  Snapshot full = picked;
  full.export_->has_room = false;
  full.export_->free_byte_count = kGigabyte;
  add("restore-no-room", full);
  Snapshot running = picked;
  running.begun = true;
  running.act_id = urnet::SidecarStorageRestoreActRestore;
  running.can_cancel = true;
  running.done_byte_count = kGigabyte;
  running.total_byte_count = 3 * kGigabyte;
  add("restore-running", running);
  Snapshot stopped = Sample(urnet::SidecarStorageRestoreStopped);
  stopped.begun = true;
  stopped.stopped_export_millis = kMade;
  stopped.stopped_byte_count = kGigabyte;
  stopped.can_give_up = true;
  add("restore-stopped", stopped);
  Snapshot waiting = Sample(urnet::SidecarStorageRestoreWaiting);
  waiting.begun = true;
  waiting.admits_at_millis = kMade + 10 * kDay;
  waiting.lapses_at_millis = kMade + 14 * kDay;
  add("restore-waiting", waiting);
  for (const auto& [name, state] :
       {std::pair{"restore-unfiled", urnet::SidecarStorageRestoreUnfiled},
        std::pair{"restore-lapsed", urnet::SidecarStorageRestoreLapsed},
        std::pair{"restore-admitted", urnet::SidecarStorageRestoreAdmitted},
        std::pair{"restore-new-code", urnet::SidecarStorageRestoreNewCode}}) {
    Snapshot goesOn = Sample(state);
    goesOn.begun = true;
    add(name, goesOn);
  }
}
#endif

}  // namespace

void AddRestore(Areas& areas) {
  areas.AddScreen(kRestore, MakesScreen<RestoreScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddSamples(areas);
#endif
}

}  // namespace urnw::sidecar::account
