// A device that lost its keys for this network (D-UI-92): what opens what it kept here, the
// passphrase it had or the recovery code, or starting new, with what that costs and who then
// lets it in. No sidecar is attached while the keys are lost, so its controller opens on `ur`
// itself, and the page leaves once it is over: the one it was opened from goes on.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <ctime>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "ApiKeysPresentation.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/NetworkWatch.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/LostKeysRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarLostKeysViewController;
using Snapshot = urnet::SidecarLostKeysSnapshot;

std::string OtherSignIn() {
  return T_("ur_other_sign_in",
            "ur on this computer belongs to another person in your network. Sign in to the "
            "computer with your own account to use yours.");
}

// Why the read has nothing to show, where the page can say more than that.
std::string UnavailableText(const Snapshot* now) {
  const std::string id = now && now->read ? now->read->error_id : std::string();
  if (id == urnet::SidecarErrorOtherMember) return OtherSignIn();
  if (id == urnet::SidecarErrorUnsupported)
    return T_("ur_older_than_app",
              "ur on this computer is older than this app. Update ur to use this.");
  return {};
}

// Why what was typed opened nothing, "" for none.
std::string EntryErrorText(const std::string& id, int64_t wordPosition) {
  if (id.empty()) return {};
  if (id == urnet::SidecarCodeRecoveryWords) {
    if (wordPosition <= 0) return T_("recovery_code_length", "A recovery code has 12 words.");
    return Format(T_("recovery_code_word", "Word {} isn’t on the list. Check its spelling."),
                  wordPosition);
  }
  if (id == urnet::SidecarCodeRecoveryChecksum)
    return T_("recovery_code_checksum",
              "These words don’t make a valid recovery code. Check each word and the order.");
  if (id == urnet::SidecarCodeRecoveryUnlockWrongCode)
    return T_("recovery_code_wrong", "This isn’t the recovery code for this device’s keys.");
  if (id == urnet::SidecarCodeLostKeysWrongPass)
    return T_("take_back_wrong_pass", "That isn’t the passphrase the old device had.");
  if (id == urnet::SidecarErrorOtherMember) return OtherSignIn();
  return T_("lost_keys_open_failed", "That didn’t work. Try again.");
}

// Why starting new changed nothing. That there is no connection is the page's own line.
std::string StartErrorText(const Snapshot& now) {
  const std::string& id = now.start_error_id;
  if (id.empty() || now.offline) return {};
  if (id == urnet::SidecarCodeStartOverChanged)
    return T_("lost_keys_start_changed",
              "Who can let this device in has changed. Check above, then try again.");
  if (id == urnet::SidecarCodeStartOverRevoked)
    return T_("sidecar_state_revoked", "This device was removed from this network");
  if (id == urnet::SidecarErrorOtherMember) return OtherSignIn();
  return T_("lost_keys_start_failed", "Nothing was changed. Try again.");
}

// Who lets this device in once it started new. "" while that isn't known, and for a store
// that is this device's own.
std::string AdmitterText(const Snapshot& now) {
  const std::string& by = now.admitter_id;
  const bool later = 0 < now.code_wait_seconds;
  std::string who;
  if (by == urnet::SidecarLostKeysAdmitterNobody) {
    who = T_("lost_keys_admit_nobody",
             "Nobody can let this device back in: no other device is signed in, and there is no "
             "recovery code. The rest of the app works as before.");
  } else if (by == urnet::SidecarLostKeysAdmitterDevice) {
    who = T_("lost_keys_admit_device",
             "Another of your devices must let this one in. It has to be one where Burner still "
             "opens.");
  } else if (by == urnet::SidecarLostKeysAdmitterAdmin) {
    who = now.code_needed
              ? T_("lost_keys_admit_admin_and_code",
                   "An admin must let this device in, and you need your recovery code too.")
              : T_("lost_keys_admit_admin", "An admin must let this device in.");
  } else if (by == urnet::SidecarLostKeysAdmitterCode) {
    return later ? T_("lost_keys_admit_code_later",
                      "Your recovery code lets this device in. That takes 72 hours after you "
                      "enter it. You’ll need the code again then.")
                 : T_("lost_keys_admit_code", "Your recovery code lets this device in.");
  } else if (by == urnet::SidecarLostKeysAdmitterUnknown) {
    who = T_("lost_keys_admit_unknown",
             "We can’t tell who can let this device in. If it’s your only device and you have no "
             "recovery code, you may not get back into Burner and Bot.");
  } else {
    return {};
  }
  if (!now.code_admits) return who;
  who += " ";
  who += later ? T_("lost_keys_admit_or_code_later",
                    "Or use your recovery code. It lets this device in 72 hours after you enter "
                    "it. You’ll need the code again then.")
               : T_("lost_keys_admit_or_code", "Or use your recovery code.");
  return who;
}

// What starting new costs, and who lets the device in then.
std::string QuestionText(const Snapshot& now) {
  std::string text;
  switch (StartCostOf(now.can_come_back, now.has_pass_field)) {
    case StartCost::Final:
      text = T_("lost_keys_start_body",
                "What it kept for this network is lost. If this is your only device, so is "
                "everything only it could open. The old device stays in your list until you "
                "revoke it.");
      break;
    case StartCost::BackWithPass:
      text = T_("lost_keys_start_back_pass",
                "You can go back to the old device with your old passphrase until another device "
                "lets this one in. After that, what it kept here is gone. The old device stays in "
                "your list until you revoke it.");
      break;
    case StartCost::BackWithCode:
      text = T_("lost_keys_start_back",
                "You can go back to the old device with your recovery code until another device "
                "lets this one in. After that, what it kept here is gone. The old device stays in "
                "your list until you revoke it.");
      break;
  }
  if (now.can_come_back) {
    // the storage is the exception to "what it kept here is gone" (owner decision 1245)
    text += "\n\n";
    text += T_("lost_keys_start_kept",
               "The exception is storage that was only on this device: it stays here until you "
               "delete it. If you go back, what this device has stored by then stays here too.");
  }
  const std::string who = AdmitterText(now);
  return who.empty() ? text : text + "\n\n" + who;
}

class LostKeysScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit LostKeysScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("lost_keys_title", "Lost keys")),
        pass_(T_("old_passphrase", "Old passphrase"), LineField::Kind::Secret),
        code_(T_("recovery_code", "Recovery code"), LineField::Kind::Secret) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    line_ = MakeParagraph(T_("lost_keys_text",
                             "This device lost its keys for this network. Without them it can’t "
                             "open what it kept here."));
    column().AddBlock(*line_);

    column().AddBlock(pass_);
    openPass_ = AddOpen(ButtonKind::Primary, [this] { OpenWith(pass_, &Controller::unlockWithPass); });
    column().AddBlock(code_);
    help_ = column().AddNote(T_("lost_keys_code_help", "Your 12 words open all of it again."));
    // one filled button on the page: the passphrase comes first where both open it
    openCode_ = AddOpen(ButtonKind::Primary, [this] { OpenWith(code_, &Controller::unlock); });
    openCodeToo_ = AddOpen(ButtonKind::Secondary, [this] { OpenWith(code_, &Controller::unlock); });

    admitter_ = column().AddNote({});
    offline_ = column().AddNote(T_("lost_keys_no_connection", "No connection."));
    startError_ = MakeParagraph({});
    startError_->remove_css_class("ur-sc-body");
    startError_->add_css_class("ur-sc-error");
    column().AddBlock(*startError_);
    start_ = AddStart(ButtonKind::Secondary);
    startToo_ = AddStart(ButtonKind::Text);

    // a button waits for something to use
    pass_.onEdit = code_.onEdit = [this](const std::string&) { DrawButtons(); };
    pass_.onEnter = [this] { OpenWith(pass_, &Controller::unlockWithPass); };
    code_.onEnter = [this] { OpenWith(code_, &Controller::unlock); };
    // sdk 71ee1932f opens it on the sidecar alone; by the daemon from sdk 35142a80c on
    Open(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openLostKeysViewController(api, kHasCodePage);
        },
        [none = network_.reader()](const Controller& c) { c.setOffline(none()); });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    // an entry that was used up empties the fields; a typing mistake stays, to be corrected
    if (!snapshot || (now_ && now_->try_count != snapshot->try_count)) {
      pass_.Clear();
      code_.Clear();
    }
    now_ = snapshot ? std::optional(*snapshot) : std::nullopt;
    const Snapshot now = now_ ? *now_ : Snapshot{};
    ReadWords words;
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    words.unavailable = UnavailableText(snapshot);
    const ReadView view = ReadViewFor(snapshot, words);
    read_.Show(view);
    const bool shown = view.body == ReadBody::Content;

    line_->set_visible(shown);
    DrawEntries(now, shown);
    Set(*admitter_, shown ? AdmitterText(now) : std::string());
    offline_->set_visible(shown && now.offline);
    SetHeard(*startError_, shown ? StartErrorText(now) : std::string());
    const bool offers = shown && OffersStartNew(now.admitter_id);
    // with a way to open it all, that comes first
    const bool opens = now.has_pass_field || now.has_code_field;
    start_->set_visible(offers && !opens);
    startToo_->set_visible(offers && opens);
    for (Gtk::Button* button : {start_, startToo_}) {
      const bool starting = now.state_id == urnet::SidecarLostKeysStarting;
      SetButtonBusy(*button, starting);
      button->set_sensitive(now.can_start_new && !starting);
    }
    DrawButtons();
    said_ = true;
    if (now_ && now_->read && IsLostKeysOver(now.state_id, now_->read->state)) Leave();
  }

 private:
  using Way = void (Controller::*)(const uint8_t*, int32_t) const;

  Gtk::Button* AddOpen(ButtonKind kind, std::function<void()> open) {
    auto* button = MakeButton(kind, {T_("lost_keys_open", "Open"), std::move(open)});
    button->set_halign(Gtk::Align::START);
    column().AddBlock(*button);
    return button;
  }
  Gtk::Button* AddStart(ButtonKind kind) {
    auto* button =
        MakeButton(kind, {T_("lost_keys_start", "Start new"), [this] { AskToStart(); }});
    button->set_halign(Gtk::Align::START);
    column().AddBlock(*button);
    return button;
  }

  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }
  // Read out, since the person's hand is elsewhere on the page.
  void SetHeard(Gtk::Label& label, const std::string& text) {
    if (said_ && !text.empty() && label.get_text().raw() != text) Announce(*this, text);
    Set(label, text);
  }

  void DrawEntries(const Snapshot& now, bool shown) {
    pass_.set_visible(shown && now.has_pass_field);
    code_.set_visible(shown && now.has_code_field);
    help_->set_visible(shown && now.has_code_field);
    pass_.set_sensitive(now.can_unlock);
    code_.set_sensitive(now.can_unlock);
    const std::string used = UsedUpText(now);
    const TriesAt at = TriesUsedUpAt(!used.empty(), now.has_code_field);
    SetWrong(pass_, passError_, at == TriesAt::Pass ? used : EntryErrorText(now.pass_error_id, 0));
    SetWrong(code_, codeError_,
             at == TriesAt::Code ? used
                                 : EntryErrorText(now.code_error_id, now.code_word_position));
  }

  void SetWrong(LineField& field, std::string& held, std::string text) {
    if (said_ && !text.empty() && text != held) Announce(*this, text);
    held = std::move(text);
    field.SetWrong(!held.empty(), held);
  }

  // "" while a try is taken. The snapshot counts from when it was made, so the hour stands
  // from the first one that has it.
  std::string UsedUpText(const Snapshot& now) {
    if (now.retry_after_seconds <= 0) {
      retryAt_ = 0;
      return {};
    }
    if (retryAt_ == 0)
      retryAt_ = static_cast<int64_t>(std::time(nullptr)) + now.retry_after_seconds;
    return Format(T_("recovery_code_too_many", "Too many tries. Try again at {}."),
                  InSentence(InOwnDigits(LocalDateTime(retryAt_))));
  }

  void DrawButtons() {
    const bool can = now_ && now_->can_unlock;
    const bool opening = now_ && now_->state_id == urnet::SidecarLostKeysOpening;
    const bool pass = pass_.get_visible();
    const bool code = code_.get_visible();
    openPass_->set_visible(pass);
    openCode_->set_visible(code && !pass);
    openCodeToo_->set_visible(code && pass);
    SetButtonBusy(*openPass_, opening && used_ == &pass_);
    SetButtonBusy(*openCode_, opening && used_ == &code_);
    SetButtonBusy(*openCodeToo_, opening && used_ == &code_);
    openPass_->set_sensitive(can && !opening && HasText(pass_));
    for (Gtk::Button* button : {openCode_, openCodeToo_})
      button->set_sensitive(can && !opening && HasText(code_));
  }

  static bool HasText(const LineField& field) {
    std::string text = field.text();
    const bool has = text.find_first_not_of(" \t\r\n") != std::string::npos;
    api_keys::Wipe(text);
    return has;
  }

  void OpenWith(LineField& field, Way way) {
    if (!now_ || !now_->can_unlock || !HasText(field)) return;
    used_ = &field;
    // the controller copies it
    const auto typed = std::make_shared<std::string>(field.text());
    Act([typed, way](const Controller& c) {
      (c.*way)(reinterpret_cast<const uint8_t*>(typed->data()),
               static_cast<int32_t>(typed->size()));
      api_keys::Wipe(*typed);
    });
  }

  void AskToStart() {
    if (!now_ || !now_->can_start_new) return;
    Confirm(*this,
            {T_("lost_keys_start_title", "Start new on this device?"), QuestionText(*now_),
             T_("lost_keys_start", "Start new"), true},
            // the sdk asks once more who lets it in, and says it where that has changed
            [this] { Act([](const Controller& c) { c.startNew(); }); });
  }

  void Leave() {
    if (left_) return;
    left_ = true;
    // not within the drawing of the page that goes
    Glib::signal_idle().connect_once(sigc::track_object([this] { context().back(); }, *this));
  }

  std::optional<Snapshot> now_;
  bool said_ = false;  // the page was drawn before, so what changed is read out
  bool left_ = false;
  int64_t retryAt_ = 0;               // in seconds, 0 while a try is taken
  const LineField* used_ = nullptr;   // what was sent last
  std::string passError_;
  std::string codeError_;

  HeadRead read_;
  Gtk::Label* line_ = nullptr;
  LineField pass_;
  Gtk::Button* openPass_ = nullptr;
  LineField code_;
  Gtk::Label* help_ = nullptr;
  Gtk::Button* openCode_ = nullptr;
  Gtk::Button* openCodeToo_ = nullptr;
  Gtk::Label* admitter_ = nullptr;
  Gtk::Label* offline_ = nullptr;
  Gtk::Label* startError_ = nullptr;
  Gtk::Button* start_ = nullptr;
  Gtk::Button* startToo_ = nullptr;
  const NetworkWatch network_{
      [this](bool none) { Act([none](const Controller& c) { c.setOffline(none); }); }};
};

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.state_id = urnet::SidecarLostKeysChoose;
  now.has_code_field = true;
  now.can_unlock = true;
  now.can_come_back = true;
  now.admitter_id = urnet::SidecarLostKeysAdmitterDevice;
  now.code_admits = true;
  now.code_wait_seconds = 72 * 3600;
  now.can_start_new = true;
  return now;
}

void AddSamples(Areas& areas) {
  const auto add = [&areas](const char* name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<LostKeysScreen>(sample)});
  };
  add("lost-keys", Sample());
  Snapshot both = Sample();
  both.has_pass_field = true;
  both.pass_error_id = urnet::SidecarCodeLostKeysWrongPass;
  add("lost-keys-pass", both);
  Snapshot wrong = Sample();
  wrong.code_error_id = urnet::SidecarCodeRecoveryWords;
  wrong.code_word_position = 7;
  add("lost-keys-wrong", wrong);
  Snapshot used = Sample();
  used.can_unlock = false;
  used.retry_after_seconds = 480;
  add("lost-keys-tries", used);
  Snapshot alone = Sample();
  alone.has_code_field = false;
  alone.can_unlock = false;
  alone.can_come_back = false;
  alone.code_admits = false;
  add("lost-keys-start", alone);
  Snapshot nobody = alone;
  nobody.admitter_id = urnet::SidecarLostKeysAdmitterNobody;
  nobody.can_start_new = false;
  add("lost-keys-nobody", nobody);
  Snapshot offline = Sample();
  offline.admitter_id.clear();
  offline.offline = true;
  offline.can_start_new = false;
  add("lost-keys-offline", offline);
}
#endif

}  // namespace

void AddLostKeys(Areas& areas) {
  areas.AddScreen(kLostKeys, MakesScreen<LostKeysScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddSamples(areas);
#endif
}

}  // namespace urnw::sidecar::account
