// "Bring files back": an export or a takeout comes back into the storage in use, whole or the
// parts the person ticks. Nothing there is overwritten. What was picked, how each part stands
// against the storage and what may be pressed is the sdk's. The 12 words are this page's
// alone: they are asked for once, handed over and wiped.
// SPDX-License-Identifier: MPL-2.0
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ApiKeysPresentation.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageBrought.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStorageBringBackViewController;
using Snapshot = urnet::SidecarStorageBringBackSnapshot;
using Part = urnet::SidecarStorageBringBackRow;

std::string ErrorText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarStorageBringBackErrorFiles)
    return T_("storage_back_error_files",
              "This isn’t an export or a copy made with “Take everything out”, or files are missing.");
  if (id == urnet::SidecarStorageBringBackErrorFolder)
    return T_("storage_back_error_folder", "The files can’t be read. Choose them again.");
  if (id == urnet::SidecarStorageBringBackErrorNetwork)
    return T_("storage_back_error_network", "This is another network’s export.");
  if (id == urnet::SidecarStorageBringBackErrorWords)
    return T_("storage_back_error_words", "These words don’t open it.");
  if (id == urnet::SidecarStorageBringBackErrorRoom)
    return T_("storage_back_error_room", "This device doesn’t have enough room.");
  if (id == urnet::SidecarStorageBringBackErrorRoomThere)
    return T_("storage_back_error_room_there", "Your storage doesn’t have enough room.");
  if (id == urnet::SidecarStorageBringBackErrorRules)
    return T_("storage_back_error_rules", "Your network’s rules don’t allow it.");
  return T_("storage_back_error_retry", "That didn’t work. Try again.");
}

std::string PartText(const Part& part) {
  const std::string& id = part.state_id;
  if (id == urnet::SidecarStorageBringBackMissing)
    return T_("storage_back_missing", "Not in your storage");
  if (id == urnet::SidecarStorageBringBackDiffers)
    return Format(TN_("storage_back_differs", "{} file differs", "{} files differ", part.count),
                  CountText(part.count));
  if (id == urnet::SidecarStorageBringBackErased)
    return T_("storage_back_erased", "Deleted for good since then");
  if (id == urnet::SidecarStorageBringBackSame)
    return T_("storage_back_same", "Already in your storage");
  if (id == urnet::SidecarStorageBringBackClosed)
    return T_("storage_back_closed", "You can’t open it");
  return {};
}

std::string MadeText(const Snapshot& now) {
  if (now.made_at_millis <= 0) return {};
  const std::string made = InSentence(DayText(now.made_at_millis));
  return now.device_name.empty()
             ? Format(T_("storage_back_made", "Made on {}"), made)
             : Format(T_("storage_back_made_on", "Made on {0} on {1}"), made,
                      DeviceIn(now.device_name));
}

class BringBackScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit BringBackScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("storage_back_title", "Bring files back")) {
    ShowsNetwork();
    column().AddCard(notice_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    about_ = MakeParagraph({});
    column().AddBlock(*about_);
    line_ = MakeParagraph({});
    column().AddBlock(*line_);
    made_ = column().AddNote({});
    work_.AddBlock(progress_);
    column().AddCard(work_);

    const Glib::ustring asks =
        T_("storage_back_words", "Enter the 12 recovery words you had when it was made.");
    auto* label = MakeParagraph(asks);
    words_.append(*label);
    entry_ = account::MakeSecretEntry(asks);
    entry_->property_text().signal_changed().connect([this] {
      if (clearing_) return;
      wordsWrong_ = false;
      DrawError();
      DrawFoot();
    });
    // the entry goes with the screen
    g_signal_connect(entry_->gobj(), "activate", G_CALLBACK(+[](GtkPasswordEntry*, gpointer screen) {
                       static_cast<BringBackScreen*>(screen)->SendWords();
                     }),
                     this);
    words_.append(*entry_);
    column().AddBlock(words_);

    leftOut_.add_css_class("ur-sc-row");
    leftOut_.append(*MakeStatus(Dot::Caution, LeftOutText()));
    column().AddBlock(leftOut_);
    column().AddCard(all_);
    column().AddCard(parts_);
    unknown_ = column().AddNote({});
    room_ = column().AddNote({});
    staysTitle_ = column().AddTitle(T_("storage_join_stays", "Stays on this device"));
    column().AddCard(stays_);
    error_ = MakeParagraph({});
    error_->remove_css_class("ur-sc-body");
    error_->add_css_class("ur-sc-error");
    column().AddBlock(*error_);
    giveUp_ = MakeButton(ButtonKind::Text, {T_("storage_back_let_go", "Close these files"), [this] {
                                              Act([](const Controller& c) { c.giveUp(); });
                                            }});
    giveUp_->set_halign(Gtk::Align::START);
    column().AddBlock(*giveUp_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStorageBringBackViewController(api);
    });
  }

  ~BringBackScreen() override { ClearWords(); }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, {T_("storage_unread", "Your storage couldn’t be read."),
                   T_("storage_unread", "Your storage couldn’t be read.")});
    read_.Show(view);
    shown_ = view.body == ReadBody::Content;
    now_ = shown_ ? *snapshot : Snapshot{};
    if (!At(urnet::SidecarStorageBringBackWords)) ClearWords();
    if (!now_.act_id.empty()) noPath_ = false;
    notice_.Show(snapshot ? NoticeText(snapshot->notice_id, snapshot->notice_text) : "",
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    PasswordRefused(snapshot && snapshot->notice_id == urnet::SidecarStorageNoticeNoUnlock);
    Set(*about_, shown_ ? T_("storage_back_about",
                             "Choose an export, or a copy made with “Take everything out”. Nothing in your storage is "
                             "overwritten.")
                        : std::string());
    Set(*line_, LineText());
    Set(*made_, At(urnet::SidecarStorageBringBackWords) ||
                        At(urnet::SidecarStorageBringBackChoose)
                    ? MadeText(now_)
                    : std::string());
    DrawWork();
    words_.set_visible(At(urnet::SidecarStorageBringBackWords));
    entry_->set_sensitive(now_.act_id.empty());
    leftOut_.set_visible(0 < now_.left_out_count);
    DrawParts();
    DrawError();
    giveUp_->set_visible(now_.can_give_up);
    giveUp_->set_sensitive(now_.act_id.empty());
    DrawFoot();
  }

 private:
  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }
  bool At(const char* state) const { return shown_ && now_.state_id == state; }

  std::string LineText() const {
    if (At(urnet::SidecarStorageBringBackLetIn))
      return Format(T_("storage_back_let_in",
                       "The words are right. You can open it from {}."),
                    InSentence(MomentText(now_.admits_at_millis)));
    if (At(urnet::SidecarStorageBringBackDone))
      return T_("storage_back_done", "The files are back.");
    if (At(urnet::SidecarStorageBringBackBusy))
      return T_("storage_back_busy",
                "This device’s storage is moving. You can bring files back after that.");
    if (At(urnet::SidecarStorageBringBackRestore))
      return T_("storage_back_restore",
                "This device has no storage. Restore it from an export instead.");
    return {};
  }

  void DrawWork() {
    const std::string work =
        At(urnet::SidecarStorageBringBackChecking)
            ? T_("storage_back_checking", "Checking the files")
        : At(urnet::SidecarStorageBringBackComparing)
            ? T_("storage_back_comparing", "Comparing with your storage")
        : At(urnet::SidecarStorageBringBackBringing)
            ? T_("storage_back_bringing", "Bringing files back")
            : std::string();
    work_.set_visible(!work.empty());
    if (!work.empty()) ShowBringing(progress_, now_, now_.holder_name, work);
  }

  void DrawParts() {
    const bool chooses = At(urnet::SidecarStorageBringBackChoose);
    const bool brings = At(urnet::SidecarStorageBringBackBringing);
    const auto& rows = ValuesOf(now_.rows);
    const bool acts = !now_.act_id.empty();
    bool some = false;  // one that a press can tick
    std::vector<std::string> keys, stays;
    for (const Part& part : rows) {
      some = some || part.can_choose;
      if (chooses || brings) keys.push_back(part.key);
      if (!chooses && !brings && !part.stayed_id.empty()) stays.push_back(part.key);
    }
    all_.Show(chooses && some ? std::vector<std::string>{"all"} : std::vector<std::string>{},
              [&](Row& row, size_t) {
                row.SetTitle(T_("burner_all", "All"));
                row.SetSwitch(now_.all_chosen, [this](bool on) {
                  Act([on](const Controller& c) { c.chooseAll(on); });
                });
              });
    parts_.Show(keys, [&](Row& row, size_t at) {
      const Part& part = rows[at];
      row.ShowWhole();
      row.SetTitle(part.name.empty() ? BroughtText(part.kind_id, part.count)
                                     : account::Outside(part.name));
      row.SetNoteLines(-1);
      std::string note = JoinFacts({PartText(part), Size(part.byte_count)});
      // said before anything is chosen; the other reasons are for the end
      if (part.stayed_id == urnet::SidecarStorageStaysNewReaders ||
          part.stayed_id == urnet::SidecarStorageStaysGit ||
          part.stayed_id == urnet::SidecarStorageStaysGitFile)
        note += "\n" + StaysText(part.stayed_id);
      if (!part.as_name.empty())
        note += "\n" + Format(T_("storage_back_as", "Comes in as {}"),
                              InSentence(account::Outside(part.as_name)));
      row.SetNote(note);
      if (chooses && part.can_choose) {
        row.SetSwitch(part.chosen, [this, key = part.key](bool on) {
          Act([key, on](const Controller& c) { c.choose(key, on); });
        });
      } else {
        row.SetValue({});
      }
      row.SetBusy(acts && now_.act_key == part.key);
    });
    Set(*unknown_,
        chooses && 0 < now_.unknown_count
            ? Format(TN_("storage_back_unknown",
                         "{} thing was made by a newer app and stays out. Update this app to "
                         "bring it back.",
                         "{} things were made by a newer app and stay out. Update this app to "
                         "bring them back.",
                         now_.unknown_count),
                     CountText(now_.unknown_count))
            : std::string());
    Set(*room_, chooses && !now_.has_room
                    ? Format(T_("storage_back_room", "Needs {0}. {1} is free."),
                             SizeInSentence(now_.chosen_byte_count),
                             SizeInSentence(now_.free_byte_count))
                    : std::string());
    staysTitle_->set_visible(!stays.empty());
    stays_.Show(stays, [&](Row& row, size_t at) {
      for (const Part& part : rows) {
        if (part.key != stays[at]) continue;
        row.ShowWhole();
        row.SetTitle(account::Outside(part.name));
        row.SetNoteLines(-1);
        row.SetNote(StaysText(part.stayed_id));
      }
    });
  }

  void DrawError() {
    std::string error;
    if (noPath_) {
      error = ErrorText(urnet::SidecarStorageBringBackErrorFolder);
    } else if (wordsWrong_) {
      error = T_("storage_restore_words_wrong",
                 "These aren’t 12 valid words. Check them and try again.");
    } else {
      error = ErrorText(now_.error_id);
    }
    const bool heard = !error.empty() && error_->get_text().raw() != error;
    Set(*error_, error);
    if (heard) Announce(*this, error);
  }

  void DrawFoot() {
    const bool acts = !now_.act_id.empty();
    std::vector<FootButton> foot;
    if (now_.can_cancel)
      foot.push_back({ButtonKind::Secondary,
                      {T_("cancel", "Cancel"),
                       [this] { Act([](const Controller& c) { c.cancel(); }); }, false, !acts}});
    if (At(urnet::SidecarStorageBringBackPick)) {
      foot.push_back({ButtonKind::Secondary,
                      {T_("choose_file", "Choose file"), [this] { Pick(false); }, false,
                       now_.can_pick && !acts}});
      foot.push_back({ButtonKind::Primary,
                      {T_("storage_export_choose", "Choose a folder"), [this] { Pick(true); },
                       false, now_.can_pick && !acts},
                      now_.act_id == urnet::SidecarStorageBringBackActCheck});
      // a full copy here, with changes that the storage doesn't have: no file is chosen
      if (now_.can_pick_copy)
        foot.push_back({ButtonKind::Secondary,
                        {T_("storage_back_copy", "Use the copy on this device"),
                         [this] { Act([](const Controller& c) { c.checkCopy(); }); }, false,
                         !acts}});
    } else if (At(urnet::SidecarStorageBringBackWords)) {
      foot.push_back({ButtonKind::Primary,
                      {T_("continue_txt", "Continue"), [this] { SendWords(); }, false, MaySend()},
                      now_.act_id == urnet::SidecarStorageBringBackActOpen});
    } else if (At(urnet::SidecarStorageBringBackChoose)) {
      foot.push_back({ButtonKind::Primary,
                      {Format(T_("storage_back_bring", "Bring back {}"),
                              SizeInSentence(now_.chosen_byte_count)),
                       [this] { Act([](const Controller& c) { c.bring(); }); }, false,
                       now_.can_bring && !acts},
                      now_.act_id == urnet::SidecarStorageBringBackActBring});
    } else if (At(urnet::SidecarStorageBringBackDone)) {
      foot.push_back({ButtonKind::Primary,
                      {T_("done", "Done"), [this] { Act([](const Controller& c) { c.done(); }); },
                       false, now_.can_done && !acts}});
    } else if (At(urnet::SidecarStorageBringBackRestore)) {
      foot.push_back({ButtonKind::Primary,
                      {T_("storage_restore", "Restore from an export"),
                       [this] { context().open(Route{account::kRestore}); }}});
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
    return At(urnet::SidecarStorageBringBackWords) && now_.can_open && now_.act_id.empty() &&
           HasWords();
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
    const auto typed = std::make_shared<std::string>(entry_->get_text());
    Ask<bool>(
        [typed](const Controller& c) {
          const bool taken = c.open(*typed);
          api_keys::Wipe(*typed);
          return taken;
        },
        [this](const bool& taken) {
          if (wordsWrong_ == !taken) return;
          wordsWrong_ = !taken;
          DrawError();
        });
  }

  // ---- what is picked --------------------------------------------------------------

  // An export is a folder, or one part of it; a takeout is a file.
  void Pick(bool folder) {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    const auto dialog = Gtk::FileDialog::create();
    dialog->set_title(T_("storage_back_title", "Bring files back"));
    const auto took = [this, dialog, folder,
                       alive = alive()](const Glib::RefPtr<Gio::AsyncResult>& result) {
      std::string path;
      try {
        const auto file =
            folder ? dialog->select_folder_finish(result) : dialog->open_finish(result);
        if (file) path = file->get_path();
      } catch (const Glib::Error&) {
        return;  // closed without a choice
      }
      if (alive.expired()) return;
      // one on a phone or a server that has no path here
      noPath_ = path.empty();
      DrawError();
      if (!noPath_) Act([path](const Controller& c) { c.check(path); });
    };
    if (folder) {
      dialog->select_folder(*window, took);
    } else {
      dialog->open(*window, took);
    }
  }

  Snapshot now_;
  bool shown_ = false;
  bool noPath_ = false;      // what was chosen last has no path
  bool wordsWrong_ = false;  // what was typed is no recovery code
  bool clearing_ = false;
  MessageCard notice_;
  HeadRead read_;
  Gtk::Label* about_ = nullptr;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* made_ = nullptr;
  Group work_;
  Progress progress_;
  Gtk::Box words_{Gtk::Orientation::VERTICAL, 4};
  Gtk::Box leftOut_{Gtk::Orientation::VERTICAL, 0};
  Gtk::PasswordEntry* entry_ = nullptr;
  KeyedGroup all_;
  KeyedGroup parts_;
  Gtk::Label* unknown_ = nullptr;
  Gtk::Label* room_ = nullptr;
  Gtk::Label* staysTitle_ = nullptr;
  KeyedGroup stays_;
  Gtk::Label* error_ = nullptr;
  Gtk::Button* giveUp_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const char* state) {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.state_id = state;
  now.source_kind_id = urnet::SidecarStorageBringBackExport;
  now.made_at_millis = 1'763'600'000'000;
  now.device_name = "sam-laptop";
  now.can_pick = now.can_open = now.can_bring = now.can_done = now.has_room = true;
  now.free_byte_count = 90'000'000'000;
  return now;
}

Part SamplePart(const char* key, const char* name, const char* state, bool chosen, bool can) {
  Part part;
  part.key = key;
  part.kind_id = urnet::SidecarStorageBroughtRepositories;
  part.name = name;
  part.state_id = state;
  part.count = 3;
  part.byte_count = 420'000'000;
  part.chosen = chosen;
  part.can_choose = can;
  return part;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<BringBackScreen>(sample)});
  };
  Snapshot pick = Sample(urnet::SidecarStorageBringBackPick);
  pick.can_pick_copy = true;
  add("storage-back", pick);
  pick.error_id = urnet::SidecarStorageBringBackErrorFiles;
  add("storage-back-files", pick);
  Snapshot checking = Sample(urnet::SidecarStorageBringBackChecking);
  checking.can_cancel = true;
  checking.done_byte_count = 1'000'000'000;
  checking.total_byte_count = 3'000'000'000;
  add("storage-back-checking", checking);
  Snapshot words = Sample(urnet::SidecarStorageBringBackWords);
  words.can_give_up = true;
  add("storage-back-words", words);
  Snapshot letIn = Sample(urnet::SidecarStorageBringBackLetIn);
  letIn.admits_at_millis = 1'766'000'000'000;
  letIn.can_give_up = true;
  add("storage-back-let-in", letIn);
  Snapshot choose = Sample(urnet::SidecarStorageBringBackChoose);
  std::vector<Part> parts = {
      SamplePart("1", "family-photos", urnet::SidecarStorageBringBackMissing, true, true),
      SamplePart("2", "notes", urnet::SidecarStorageBringBackDiffers, true, true),
      SamplePart("3", "old-plans", urnet::SidecarStorageBringBackErased, false, true),
      SamplePart("4", "recipes", urnet::SidecarStorageBringBackSame, false, false),
      SamplePart("5", "client-site", urnet::SidecarStorageBringBackClosed, false, false)};
  parts[1].as_name = "notes (export 20 Nov)";
  choose.rows = parts;
  choose.chosen_count = 2;
  choose.chosen_byte_count = 840'000'000;
  choose.unknown_count = 2;
  choose.can_give_up = true;
  add("storage-back-choose", choose);
  choose.has_room = choose.can_bring = false;
  choose.free_byte_count = 100'000'000;
  add("storage-back-room", choose);
  Snapshot bringing = checking;
  bringing.state_id = urnet::SidecarStorageBringBackBringing;
  bringing.rows = parts;
  add("storage-back-bringing", bringing);
  Snapshot done = Sample(urnet::SidecarStorageBringBackDone);
  parts[0].stayed_id = urnet::SidecarStorageStaysRules;
  done.rows = parts;
  add("storage-back-done", done);
  add("storage-back-busy", Sample(urnet::SidecarStorageBringBackBusy));
  add("storage-back-restore", Sample(urnet::SidecarStorageBringBackRestore));
}
#endif

}  // namespace

void AddStorageBringBack(Areas& areas) {
  areas.AddScreen(kStorageBringBack, MakesScreen<BringBackScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
