// The first set-up of Burner, Bot and Storage on this device, with the 12 words of its
// recovery code. The same page makes a code later. A person who has nothing left but an
// export of their storage takes that instead, on a page of its own, and once that began it
// stands in the set-up's place, which would write into the same store.
//
// Whether the person is there is the core's to ask, by the computer's own unlock: the page
// asks nothing itself, and says it when that failed.
// SPDX-License-Identifier: MPL-2.0
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ApiKeysPresentation.hpp"
#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/LimitWords.hpp"
#include "sidecar/NetworkWatch.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/SecretSight.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/storage/LeftStorage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarSetUpViewController;
using Snapshot = urnet::SidecarSetUpSnapshot;
using KeptController = urnet::SidecarKeptStorageViewController;
using KeptSnapshot = urnet::SidecarKeptStorageSnapshot;
using RestoreController = urnet::SidecarStorageRestoreViewController;
using RestoreSnapshot = urnet::SidecarStorageRestoreSnapshot;

// The 12 words, a secret: overwritten when the last who holds them lets go.
struct CodeWords {
  explicit CodeWords(std::vector<std::string> words) : list(std::move(words)) {}
  ~CodeWords() {
    for (std::string& word : list) api_keys::Wipe(word);
  }
  CodeWords(const CodeWords&) = delete;
  CodeWords& operator=(const CodeWords&) = delete;

  std::vector<std::string> list;
};
using CodeWordsPtr = std::shared_ptr<const CodeWords>;

std::string ErrorText(const std::string& error) {
  if (error == urnet::SidecarSetUpErrorPresence)
    return T_("set_up_error_presence", "We couldn’t confirm it’s you. Try again.");
  if (error == urnet::SidecarSetUpErrorNoUnlock)
    return T_("set_up_error_no_unlock",
              "This computer can’t check that it’s you, and a recovery code needs that. Continue "
              "without the words for now. To make a code here later, give your account on this "
              "computer a password, or on Linux install URnetwork’s package.");
  if (error == urnet::SidecarSetUpErrorHostStore)
    return T_("set_up_error_host_store",
              "The URnetwork extension in your browser, or another URnetwork app on this computer, "
              "keeps your account’s sign-in where other programs can read it. Update it, then try "
              "again.");
  if (error == urnet::SidecarSetUpErrorOffline)
    return T_("sidecar_state_offline", "Offline. Reconnecting…");
  if (error == urnet::SidecarSetUpErrorSignIn)
    return T_("set_up_error_sign_in", "Sign in again to set up Burner and Bot.");
  return T_("set_up_error_failed", "Couldn’t set up Burner and Bot. Try again.");
}

// Whether the code counts; without one, what is lost with this device.
std::string EndText(const Snapshot& now) {
  if (now.code_id == urnet::SidecarSetUpCodeOn)
    return T_("recovery_code_active", "Your recovery code is active.");
  if (now.code_id == urnet::SidecarSetUpCodeApproval)
    return T_("recovery_code_waits",
              "An Owner or admin must approve your code first. Until then it isn’t active.");
  if (now.code_id == urnet::SidecarSetUpCodeUnknown)
    return T_("recovery_code_active_unknown",
              "We can’t tell yet whether this code is active. Keep these words until this page "
              "says so.");
  if (now.code_id == urnet::SidecarSetUpCodeOff)
    return T_("recovery_code_not_active", "This code isn’t active. Create a new one.");
  return now.own_store
             ? T_("only_device_store_computer",
                  "If you lose this computer, its mail and sessions are lost.")
             : T_("only_device_hosted",
                  "If you lose this device, you can’t use Burner and Bot on this account again. "
                  "Create a recovery code.");
}

std::string OldStays() {
  return T_("recovery_code_old_stays", "Your old code stays active.");
}

// A restore that has begun: whether it needs the person now, or goes on without them.
std::string RestoreText(const RestoreSnapshot& restore) {
  if (restore.act_id.empty() && restore.state_id != urnet::SidecarStorageRestoreWaiting)
    return T_("storage_restore_needs_you", "The restore from an export is waiting for you.");
  return T_("storage_restore_under_way", "A restore from an export is under way.");
}

// The words in their order: English in every language, so from the left. They can't be
// selected, so nothing puts them on the clipboard.
class WordList : public Gtk::Box {
 public:
  WordList() : Gtk::Box(Gtk::Orientation::VERTICAL, 4) {
    set_direction(Gtk::TextDirection::LTR);
    set_visible(false);
  }
  // Null for none.
  void Show(const CodeWordsPtr& words) {
    const size_t count = words ? words->list.size() : 0;
    while (lines_.size() < count) {
      auto* line = Gtk::make_managed<Gtk::Label>();
      line->add_css_class("ur-sc-body");
      line->set_direction(Gtk::TextDirection::LTR);
      line->set_xalign(0);
      append(*line);
      lines_.push_back(line);
    }
    while (count < lines_.size()) {
      lines_.back()->set_text({});
      remove(*lines_.back());
      lines_.pop_back();
    }
    for (size_t i = 0; i < count; ++i) {
      std::string line = std::to_string(i + 1) + "  " + words->list[i];
      if (line[1] == ' ') line.insert(0, "\u2007");  // as wide as a digit
      lines_[i]->set_text(line);
      api_keys::Wipe(line);
    }
    set_visible(count != 0);
  }

 private:
  std::vector<Gtk::Label*> lines_;
};

class SetUpScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit SetUpScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("set_up_title", "Set up Burner and Bot")) {
    LeadsIntoNetwork();
    column().AddBlock(read_);
    line_ = AddParagraph();
    more_ = AddParagraph();
    old_ = AddParagraph();
    another_ = column().AddNote(
        T_("recovery_code_waits_replace",
           "If you create a new code, the one that waits never becomes active."));
    starter_ = column().AddNote({});
    notYours_ = column().AddNote(T_(
        "set_up_not_yours", "Not yours? Don’t approve anything, and change your password."));
    column().AddBlock(list_);
    error_ = AddParagraph();
    error_->remove_css_class("ur-sc-body");
    error_->add_css_class("ur-sc-error");
    offline_ = column().AddNote(T_("sidecar_state_offline", "Offline. Reconnecting…"));
    column().AddCard(restoreRow_);
    Hold<RestoreController, RestoreSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openStorageRestoreViewController(api);
        },
        [this](const RestoreSnapshot* restore) { ShowRestore(restore); });
    // what an earlier sign-in, the old device or another person left here
    left_.emplace(
        column(),
        [this](const std::string& key) {
          if (kept_) kept_->Act([key](const KeptController& c) { c.delete_(key); });
        },
        [this](const std::string& device) { this->context().open({kTakeBack, device}); });
    SetFootRequestEnd(left_->title());
    Open([](const urnet::Sidecar& sidecar,
            const urnet::Api& api) { return sidecar.openSetUpViewController(api); },
         [none = network_.reader()](const Controller& c) { c.setOffline(none()); });
    kept_ = &HoldByDaemon<KeptController, KeptSnapshot>(
        [](const urnet::SidecarDaemon& daemon) { return daemon.openKeptStorageViewController(); },
        [this](const KeptSnapshot* kept) { ShowKept(kept); });
  }

  // Beside its list there is nowhere to go back to.
  void OnCanGoBack(bool can) override {
    canGoBack_ = can;
    DrawNow();
  }

  void ShowKept(const KeptSnapshot* kept) {
    keptNow_ = kept ? std::optional(*kept) : std::nullopt;
    DrawNow();
  }

  // An export can take the set-up's place while nothing is stored here. Null for none.
  void ShowRestore(const RestoreSnapshot* restore) {
    const bool offered = restore && restore->offered;
    const std::string begun = restore && restore->begun ? RestoreText(*restore) : std::string();
    const bool needsCode =
        restore && restore->state_id == urnet::SidecarStorageRestoreNewCode;
    if (offered == restoreOffered_ && begun == restoreBegun_ && needsCode == restoreNeedsCode_)
      return;
    restoreOffered_ = offered;
    restoreBegun_ = begun;
    restoreNeedsCode_ = needsCode;
    DrawNow();
  }

  // The words the page shows, by the controller or a sample.
  void ShowWords(const CodeWordsPtr& words) {
    // they went, or the page did, while they were asked for
    if (!words || words->list.empty() || !now_ || !now_->has_words || !sight_.isSeen()) return;
    if (words_ && words_->list == words->list) return;
    words_ = words;
    // others are read again, and so are these after they were out of sight
    ++wordsShown_;
    DrawNow();
  }

#ifdef UR_DEVELOPER_SHELL
  void ShowSampleWords(std::vector<std::string> words) {
    sample_ = std::make_shared<const CodeWords>(std::move(words));
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    now_ = snapshot ? std::optional(*snapshot) : std::nullopt;
    drawn_ = true;
    if (!now_ || !now_->has_words) words_.reset();
    DrawNow();
    AskWords();
  }

 private:
  Gtk::Label* AddParagraph() {
    auto* label = MakeParagraph({});
    column().AddBlock(*label);
    return label;
  }

  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  // The controller has them for as long as the page shows them, so they are asked for again
  // when the page comes back.
  void OnSeen(bool seen) {
    if (seen) {
      AskWords();
      return;
    }
    words_.reset();
    DrawNow();
  }

  void AskWords() {
    if (!now_ || !now_->has_words || !sight_.isSeen()) return;
    if (sample_) {
      ShowWords(sample_);
      return;
    }
    Ask<CodeWordsPtr>(
        [](const Controller& c) {
          auto words = c.words();
          return std::make_shared<const CodeWords>(words ? std::move(*words)
                                                         : std::vector<std::string>());
        },
        [this](const CodeWordsPtr& words) { ShowWords(words); });
  }

  bool At(const char* step) const { return now_ && now_->state_id == step; }

  void DrawNow() {
    const Snapshot now = now_ ? *now_ : Snapshot{};
    SetTitle(now.code_only ? T_("recovery_code", "Recovery code")
                           : T_("set_up_title", "Set up Burner and Bot"));
    const bool intro = At(urnet::SidecarSetUpIntro);
    const bool restores = intro && !restoreBegun_.empty();
    const std::string line = restores           ? restoreBegun_
                             : EndsRestore(now) ? NewCodeText()
                                                : Line(now);
    // read out as the page goes on, and not as it opens
    if (!said_.empty() && !line.empty() && said_ != line) Announce(*this, line);
    said_ = line;
    ReadView view;
    if (drawn_ && !now_) {
      view = UnavailableView({});
    } else if (!line.empty() || now.offline) {
      view.body = ReadBody::Content;
    }
    read_.Show(view);
    Set(*line_, line);
    Set(*more_, restores ? std::string() : More(now));
    Set(*old_, Old(now));
    // the code was made earlier, and the page can make one in its place
    another_->set_visible(At(urnet::SidecarSetUpDone) && now.can_create_code &&
                          now.code_id == urnet::SidecarSetUpCodeApproval);
    const bool other = At(urnet::SidecarSetUpOtherFirst);
    Set(*starter_, other && !now.starter_name.empty()
                       ? Format(T_("set_up_started_by", "Started by {}."),
                                InSentence(SanitizeExternalDisplayText(now.starter_name)))
                       : std::string());
    notYours_->set_visible(other);
    list_.Show(words_);
    // the page's last line says so already
    const bool said = now.error_id == urnet::SidecarSetUpErrorOffline && now.offline;
    std::string error;
    if (!now.error_id.empty() && !said) error = now.limit ? LimitText(now.limit) : ErrorText(now.error_id);
    if (!error.empty() && error_->get_text().raw() != error) Announce(*this, error);
    Set(*error_, error);
    offline_->set_visible(now.offline);
    restoreRow_.Show(intro && restoreOffered_ && !restores ? std::vector<std::string>{kRestore}
                                                           : std::vector<std::string>{},
                     [this](Row& row, size_t) {
                       row.SetTitle(T_("storage_restore", "Restore from an export"));
                       row.SetGo({});
                       row.OnPress([this] { this->context().open({kRestore}); });
                     });
    left_->Show(At(urnet::SidecarSetUpIntro) && keptNow_ ? &*keptNow_ : nullptr);
    DrawActs(now);
  }

  static std::string Line(const Snapshot& now) {
    const std::string& step = now.state_id;
    if (step == urnet::SidecarSetUpIntro)
      return T_("set_up_intro",
                "This device creates the keys to your mail, passwords and bot sessions. URnetwork "
                "can’t read them or restore them.");
    if (step == urnet::SidecarSetUpOwnerFirst)
      return T_("set_up_owner_first", "An Owner must set up Burner and Bot first.");
    if (step == urnet::SidecarSetUpWords)
      return T_("set_up_words",
                "Write down these 12 words and keep them safe. They are shown only once.");
    if (step == urnet::SidecarSetUpWorking)
      return T_("sidecar_state_setting_up", "Setting up this device…");
    if (step == urnet::SidecarSetUpOtherFirst)
      return T_("set_up_other_first", "Another of your devices started first.");
    if (step == urnet::SidecarSetUpDone) return EndText(now);
    return {};
  }

  static std::string More(const Snapshot& now) {
    if (now.state_id == urnet::SidecarSetUpIntro && now.own_store)
      return T_("set_up_free_plan_computer",
                "On your plan, each device keeps its own mail and sessions. They aren’t shared "
                "between devices. If you lose this computer, they’re lost.");
    // of the code that counts, and not beside one that still waits
    if (now.code_id == urnet::SidecarSetUpCodeOn && now.code_made_ms > 0)
      return Format(T_("recovery_code_made", "Created {}"), InSentence(DayText(now.code_made_ms)));
    if (now.state_id != urnet::SidecarSetUpWords) return {};
    if (now.own_store)
      return T_("recovery_code_free_plan",
                "These 12 words open the mail and sessions on this device if it loses its keys. "
                "They can’t bring them back if you lose the device.");
    // when a later code counts isn't known here
    if (now.code_only) return {};
    return T_("recovery_code_three_days",
              "A second device gets you back in at once. With the words alone it takes three "
              "days.");
  }

  // A restore ends once there is a new code, whatever the old one opens.
  bool EndsRestore(const Snapshot& now) const {
    return restoreNeedsCode_ && now.state_id == urnet::SidecarSetUpDone && now.can_create_code;
  }

  // With a code that counts, or waits for somebody else, there is nothing to do here.
  bool Rests(const Snapshot& now) const {
    return !EndsRestore(now) && (now.code_id == urnet::SidecarSetUpCodeOn ||
                                 now.code_id == urnet::SidecarSetUpCodeApproval);
  }

  static std::string Old(const Snapshot& now) {
    const bool ended = now.state_id == urnet::SidecarSetUpDone;
    if (!now.replaces || !(ended || now.state_id == urnet::SidecarSetUpWords)) return {};
    if (ended && now.code_id == urnet::SidecarSetUpCodeOff) return OldStays();
    return T_("recovery_code_old_until", "Your old code works until this one is active.");
  }

  void DrawActs(const Snapshot& now) {
    std::string request;
    std::vector<FootButton> foot;
    std::function<void()> asksFirst;
    if (At(urnet::SidecarSetUpIntro) && !restoreBegun_.empty()) {
      foot.push_back({ButtonKind::Primary, {T_("continue_txt", "Continue"), [this] {
                                              this->context().open({kRestore});
                                            }}});
    } else if (At(urnet::SidecarSetUpIntro)) {
      // On the free plan the press sets up at once, so what is lost with this device has to
      // have been in view. Elsewhere it leads to the words.
      if (now.own_store) request = "own store";
      Action act{T_("set_up_action", "Set up"),
                 [this] { Act([](const Controller& c) { c.setUp(); }); }};
      act.approves = now.own_store;
      // an older sign-in can't, and another press wouldn't mend it
      if (now.error_id != urnet::SidecarSetUpErrorSignIn)
        foot.push_back({ButtonKind::Primary, act});
    } else if (At(urnet::SidecarSetUpWords)) {
      request = "words " + std::to_string(words_ ? wordsShown_ : 0);
      // the person's word that they have them: only once the last one was in view
      Action wrote{T_("set_up_wrote_down", "I wrote them down"),
                   [this] {
                     if (CanAskPassword()) Act([](const Controller& c) { c.wroteDown(); });
                   },
                   false,
                   words_ && !now.offline};
      wrote.approves = true;
      const bool leaves = now.code_only && canGoBack_;
      foot.push_back({ButtonKind::Text,
                      {T_("set_up_later", "Later"), [this] { AskLater(); }, false,
                       leaves || !now.offline}});
      foot.push_back({ButtonKind::Primary, wrote});
      if (leaves) asksFirst = [this] { AskLater(); };
    } else if (At(urnet::SidecarSetUpDone)) {
      const bool rests = Rests(now);
      const Action create{now.code_id == urnet::SidecarSetUpCodeNone
                              ? T_("recovery_code_create", "Create a recovery code")
                              : T_("recovery_code_create_new", "Create a new code"),
                          // before anybody writes words down that can't be turned on
                          [this] {
                            if (CanAskPassword()) Act([](const Controller& c) { c.createCode(); });
                          }};
      if (now.can_create_code && rests) foot.push_back({ButtonKind::Text, create});
      if (canGoBack_) foot.push_back({rests || !now.can_create_code ? ButtonKind::Primary
                                                                    : ButtonKind::Secondary,
                                      Done()});
      if (now.can_create_code && !rests) foot.push_back({ButtonKind::Primary, create});
    } else if (At(urnet::SidecarSetUpOtherFirst) && canGoBack_) {
      foot.push_back({ButtonKind::Primary, Done()});
    }
    // a code is turned on with this computer's own unlock, which it may have no way to ask for
    const bool refused = now.error_id == urnet::SidecarSetUpErrorNoUnlock;
    PasswordRefused(refused);
    AsksPassword(refused || At(urnet::SidecarSetUpWords) ||
                 (At(urnet::SidecarSetUpDone) && now.can_create_code && !Rests(now)));
    SetStepBack(std::move(asksFirst));
    SetFootRequest(request);
    ShowFoot(foot);
  }

  Action Done() {
    return {T_("done", "Done"), [this] { context().back(); }};
  }

  // What going on without the words costs. Those of a later code go with the page and don't
  // count yet, which a person who wrote them down has to know. Before the first set-up there
  // is nothing that could.
  void AskLater() {
    if (!now_) return;
    if (!now_->code_only) {
      Confirm(*this,
              {T_("set_up_title", "Set up Burner and Bot"),
               T_("set_up_later_text",
                  "If you lose access on all your devices, nothing can be brought back without "
                  "these words."),
               T_("set_up_without_words", "Continue without them")},
              [this] { Act([](const Controller& c) { c.later(); }); });
      return;
    }
    std::string text = T_("recovery_code_leave_words", "These words won’t work.");
    if (now_->replaces) text += "\n" + OldStays();
    Confirm(*this,
            {T_("recovery_code_leave", "Leave without turning this code on?"), text,
             T_("bot_sessions_leave", "Leave")},
            [this] {
              Act([](const Controller& c) { c.later(); });
              // beside its list the page stays, and says what counts without them
              if (canGoBack_) context().back();
            });
  }

  std::optional<Snapshot> now_;
  bool drawn_ = false;
  std::optional<KeptSnapshot> keptNow_;
  ControllerHolder<KeptController, KeptSnapshot>* kept_ = nullptr;
  bool canGoBack_ = false;
  // while they show
  CodeWordsPtr words_;
  int wordsShown_ = 0;
  CodeWordsPtr sample_;  // a preview's
  std::string said_;
  bool restoreOffered_ = false;
  std::string restoreBegun_;  // what a restore that has begun says, "" for none
  bool restoreNeedsCode_ = false;  // its last step is a new code

  HeadRead read_;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* more_ = nullptr;
  Gtk::Label* old_ = nullptr;
  Gtk::Label* another_ = nullptr;
  Gtk::Label* starter_ = nullptr;
  Gtk::Label* notYours_ = nullptr;
  WordList list_;
  Gtk::Label* error_ = nullptr;
  Gtk::Label* offline_ = nullptr;
  KeyedGroup restoreRow_;
  std::optional<storage::LeftStorage> left_;
  const SecretSight sight_{*this, [this](bool seen) { OnSeen(seen); }};
  const NetworkWatch network_{
      [this](bool none) { Act([none](const Controller& c) { c.setOffline(none); }); }};
};

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const char* state) {
  Snapshot now;
  now.state_id = state;
  now.has_words = now.state_id == urnet::SidecarSetUpWords;
  return now;
}

Snapshot SampleEnd(const char* code, bool canCreate) {
  Snapshot now = Sample(urnet::SidecarSetUpDone);
  now.code_id = code;
  now.can_create_code = canCreate;
  now.code_only = true;
  if (now.code_id == urnet::SidecarSetUpCodeOn) now.code_made_ms = 1'766'000'000'000;
  now.has_words = now.code_id == urnet::SidecarSetUpCodeUnknown;
  return now;
}

void AddSamples(Areas& areas) {
  const auto add = [&areas](const char* name, const Snapshot& sample, bool left = false,
                            const RestoreSnapshot& restore = {}) {
    areas.AddPreview(name, {Section::Account, {}, [=](const ScreenContext& context) {
                              auto* screen = Gtk::make_managed<SetUpScreen>(context);
                              // nobody's code: the words of a sentence
                              screen->ShowSampleWords({"these", "are", "only", "sample", "words",
                                                       "and", "they", "open", "nothing", "for",
                                                       "anybody", "here"});
                              screen->ShowSample(sample);
                              if (left) {
                                const KeptSnapshot kept = storage::SampleLeftStorage();
                                screen->ShowKept(&kept);
                              }
                              screen->ShowRestore(&restore);
                              return screen;
                            }});
  };
  add("set-up", Sample(urnet::SidecarSetUpIntro));
  Snapshot own = Sample(urnet::SidecarSetUpIntro);
  own.own_store = true;
  add("set-up-left", own, true);
  RestoreSnapshot restore;
  restore.state_id = urnet::SidecarStorageRestoreReady;
  restore.offered = true;
  add("set-up-own", own, false, restore);
  restore.offered = false;
  restore.begun = true;
  restore.state_id = urnet::SidecarStorageRestoreAdmitted;
  add("set-up-restore", own, false, restore);
  own.error_id = urnet::SidecarSetUpErrorPresence;
  add("set-up-free", own);
  Snapshot noUnlock = Sample(urnet::SidecarSetUpWords);
  noUnlock.error_id = urnet::SidecarSetUpErrorNoUnlock;
  add("set-up-no-unlock", noUnlock);
  Snapshot signIn = Sample(urnet::SidecarSetUpIntro);
  signIn.error_id = urnet::SidecarSetUpErrorSignIn;
  add("set-up-sign-in", signIn);
  add("set-up-owner", Sample(urnet::SidecarSetUpOwnerFirst));
  add("set-up-words", Sample(urnet::SidecarSetUpWords));
  add("set-up-working", Sample(urnet::SidecarSetUpWorking));
  Snapshot offline = Sample(urnet::SidecarSetUpReading);
  offline.offline = true;
  add("set-up-offline", offline);
  Snapshot other = Sample(urnet::SidecarSetUpOtherFirst);
  other.starter_name = "sam-phone";
  add("set-up-other", other);
  Snapshot code = Sample(urnet::SidecarSetUpWords);
  code.code_only = code.replaces = true;
  add("recovery-code", code);
  add("recovery-code-none", SampleEnd(urnet::SidecarSetUpCodeNone, true));
  add("recovery-code-on", SampleEnd(urnet::SidecarSetUpCodeOn, true));
  Snapshot off = SampleEnd(urnet::SidecarSetUpCodeOff, true);
  off.replaces = true;
  add("recovery-code-off", off);
  restore.state_id = urnet::SidecarStorageRestoreNewCode;
  add("recovery-code-restore", SampleEnd(urnet::SidecarSetUpCodeOn, true), false, restore);
  add("recovery-code-unknown", SampleEnd(urnet::SidecarSetUpCodeUnknown, false));
  add("recovery-code-approval", SampleEnd(urnet::SidecarSetUpCodeApproval, false));
  Snapshot waits = SampleEnd(urnet::SidecarSetUpCodeApproval, true);
  waits.replaces = true;
  add("recovery-code-waits", waits);
}
#endif

}  // namespace

void AddSetUp(Areas& areas) {
  areas.AddScreen(kSetUp, MakesScreen<SetUpScreen>());
  // Settings' row for a code made later: the page goes by whether the network has started
  areas.AddScreen(kRecoveryCode, MakesScreen<SetUpScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddSamples(areas);
#endif
}

}  // namespace urnw::sidecar::account
