// This computer goes back to a device of the person's that it was before, and to the storage
// of that one, which it kept (D-UI-92, owner decision 1245). Nothing is lost and nothing is
// put together: what it has stored since stays here too. A device that lost its keys opens
// with the passphrase it had or the recovery code; one that was only set aside asks for
// neither. No sidecar need be attached, so its controller opens on the daemon itself.
// The route's argument is the kept device's id, "" for whichever the code or the pass opens.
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
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/LostKeysRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTakeBackViewController;
using Snapshot = urnet::SidecarTakeBackSnapshot;

std::string TimeText(int64_t millis) { return InOwnDigits(LocalDateTime(millis / 1000)); }

// Why there is no way back, now or at all.
std::string RefusalText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarCodeTakeBackNothingKept || id == urnet::SidecarCodeTakeBackAdmitted)
    return T_("take_back_admitted",
              "Another device has let this one in, so you can’t go back any more.");
  if (id == urnet::SidecarCodeTakeBackUnchecked)
    return T_("take_back_unchecked", "This has to be checked online. Connect, then try again.");
  if (id == urnet::SidecarCodeTakeBackMachines)
    return T_("take_back_machines",
              "This device has cloud computers or servers. Remove them first, then try again.");
  if (id == urnet::SidecarCodeTakeBackShared)
    return T_("take_back_shared",
              "Others use the storage on this device. Remove their devices first, then try "
              "again.");
  if (id == urnet::SidecarCodeTakeBackRevoked)
    return T_("take_back_revoked",
              "The old device was removed from your network, so it can’t come back.");
  return T_("lost_keys_open_failed", "That didn’t work. Try again.");
}

// What is wrong with the 12 words, "" for an error that isn't of them.
std::string CodeErrorText(const Snapshot& now) {
  const std::string& id = now.error_id;
  if (id == urnet::SidecarCodeRecoveryWords) {
    if (now.code_word_position <= 0)
      return T_("recovery_code_length", "A recovery code has 12 words.");
    return Format(T_("recovery_code_word", "Word {} isn’t on the list. Check its spelling."),
                  now.code_word_position);
  }
  if (id == urnet::SidecarCodeRecoveryChecksum)
    return T_("recovery_code_checksum",
              "These words don’t make a valid recovery code. Check each word and the order.");
  if (id == urnet::SidecarCodeRecoveryUnlockWrongCode)
    return T_("recovery_code_wrong", "This isn’t the recovery code for this device’s keys.");
  return {};
}

class TakeBackScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TakeBackScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("take_back_title", "Go back to the old device")),
        pass_(T_("old_passphrase", "Old passphrase"), LineField::Kind::Secret),
        code_(T_("recovery_code", "Recovery code"), LineField::Kind::Secret) {
    read_.OnRetry([this] { Refresh(); });
    column().AddBlock(read_);
    refused_ = AddParagraph();
    again_ = AddButton(ButtonKind::Secondary, T_("try_again", "Try again"), [this] { Refresh(); });
    opens_ = AddParagraph();
    opens_->set_text(
        T_("take_back_opens", "The old device then opens here again, with what it had."));
    stays_ = AddParagraph();
    error_ = AddParagraph();
    error_->remove_css_class("ur-sc-body");
    error_->add_css_class("ur-sc-error");

    // the person's press is their yes: what stays was said above it
    use_ = AddButton(ButtonKind::Primary, {}, [this] {
      Act([](const Controller& c) { c.takeBack(); });
    });
    column().AddBlock(pass_);
    usePass_ = AddButton(ButtonKind::Primary, {}, [this] { UseWith(pass_, kPass); });
    column().AddBlock(code_);
    // one filled button on the page: the passphrase comes first where both open it
    useCode_ = AddButton(ButtonKind::Primary, {}, [this] { UseWith(code_, kCode); });
    useCodeToo_ = AddButton(ButtonKind::Secondary, {}, [this] { UseWith(code_, kCode); });

    // a button waits for something to use
    pass_.onEdit = code_.onEdit = [this](const std::string&) { DrawButtons(); };
    pass_.onEnter = [this] { UseWith(pass_, kPass); };
    code_.onEnter = [this] { UseWith(code_, kCode); };
    OpenByDaemon(
        [](const urnet::SidecarDaemon& daemon) { return daemon.openTakeBackViewController(); },
        [id = route().argument](const Controller& c) {
          if (!id.empty()) c.choose(id);
        });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    // a try empties the fields; a typing mistake is none, and stays to be corrected
    if (!snapshot || (now_ && now_->try_count != snapshot->try_count)) {
      pass_.Clear();
      code_.Clear();
    }
    now_ = snapshot ? std::optional(*snapshot) : std::nullopt;
    const Snapshot now = now_ ? *now_ : Snapshot{};
    // the storage that was set aside is the newer one: no "old device" to its person
    SetTitle(now.needs_nothing ? T_("storage_use", "Use this storage")
                               : T_("take_back_title", "Go back to the old device"));
    ReadWords words;
    // nothing is kept any more, and the last try said why
    words.empty = RefusalText(now.error_id);
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ReadViewFor(snapshot, words);
    read_.Show(view);
    const bool shown = view.body == ReadBody::Content;
    // in place of the fields, so that nobody types a code that would do nothing
    const bool refused = shown && !now.refusal_id.empty();
    asks_ = shown && !refused;

    SetHeard(*refused_, refused ? RefusalText(now.refusal_id) : std::string());
    again_->set_visible(refused && now.refusal_id != urnet::SidecarCodeTakeBackAdmitted);
    opens_->set_visible(asks_ && !now.needs_nothing);
    Set(*stays_, asks_ && now.stays_since
                     ? Format(T_("take_back_stays",
                                 "What this device has stored since {} stays here too. The two "
                                 "storages aren’t put together. You choose which one this device "
                                 "uses."),
                              InSentence(TimeText(now.started_at_millis)))
                     : std::string());
    DrawEntries(now);
    DrawButtons();
    said_ = true;
    if (now_ && now_->read && IsTakeBackOver(now.state_id, now_->read->state, now.error_id))
      Leave();
  }

 private:
  using Way = void (Controller::*)(const uint8_t*, int32_t) const;
  static constexpr Way kPass = &Controller::takeBackWithPass;
  static constexpr Way kCode = &Controller::takeBackWithCode;

  Gtk::Label* AddParagraph() {
    auto* label = MakeParagraph({});
    column().AddBlock(*label);
    return label;
  }
  Gtk::Button* AddButton(ButtonKind kind, const std::string& label, std::function<void()> run) {
    auto* button = MakeButton(kind, {label, std::move(run)});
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

  void Refresh() {
    Act([](const Controller& c) { c.refresh(); });
  }

  // The fields, and what went wrong at the one it is of.
  void DrawEntries(const Snapshot& now) {
    pass_.set_visible(asks_ && now.has_pass_field);
    code_.set_visible(asks_ && now.has_code_field);
    pass_.set_sensitive(now.can_take_back);
    code_.set_sensitive(now.can_take_back);
    const std::string used = UsedUpText(now);
    const TriesAt at = TriesUsedUpAt(!used.empty(), now.has_code_field);
    const std::string code = CodeErrorText(now);
    const std::string pass =
        now.error_id == urnet::SidecarCodeTakeBackWrongPass
            ? std::string(T_("take_back_wrong_pass",
                             "That isn’t the passphrase the old device had."))
            : std::string();
    SetWrong(pass_, passError_, at == TriesAt::Pass ? used : pass);
    SetWrong(code_, codeError_, at == TriesAt::Code ? used : code);
    // of neither field, or of a device that has none
    const bool elsewhere = asks_ && code.empty() && pass.empty() && used.empty();
    SetHeard(*error_, elsewhere ? RefusalText(now.error_id) : std::string());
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
    const Snapshot now = now_ ? *now_ : Snapshot{};
    const bool pass = asks_ && now.has_pass_field;
    const bool code = asks_ && now.has_code_field;
    const bool busy = now.state_id == urnet::SidecarTakeBackReturning;
    use_->set_visible(asks_ && now.needs_nothing);
    usePass_->set_visible(pass);
    useCode_->set_visible(code && !pass);
    useCodeToo_->set_visible(code && pass);
    // with a storage that stays here beside it, the person chooses between two
    const Glib::ustring label = now.stays_since
                                    ? T_("storage_use", "Use this storage")
                                    : T_("take_back_title", "Go back to the old device");
    for (Gtk::Button* button : {use_, usePass_, useCode_, useCodeToo_}) {
      if (button->get_label() != label) button->set_label(label);
    }
    SetButtonBusy(*use_, busy && !used_);
    SetButtonBusy(*usePass_, busy && used_ == &pass_);
    SetButtonBusy(*useCode_, busy && used_ == &code_);
    SetButtonBusy(*useCodeToo_, busy && used_ == &code_);
    // no try is allowed while one runs
    use_->set_sensitive(now.can_take_back);
    usePass_->set_sensitive(now.can_take_back && HasText(pass_));
    for (Gtk::Button* button : {useCode_, useCodeToo_})
      button->set_sensitive(now.can_take_back && HasText(code_));
  }

  static bool HasText(const LineField& field) {
    std::string text = field.text();
    const bool has = text.find_first_not_of(" \t\r\n") != std::string::npos;
    api_keys::Wipe(text);
    return has;
  }

  void UseWith(LineField& field, Way way) {
    if (!now_ || !now_->can_take_back || !HasText(field)) return;
    used_ = &field;
    // the controller copies it
    const auto typed = std::make_shared<std::string>(field.text());
    Act([typed, way](const Controller& c) {
      (c.*way)(reinterpret_cast<const uint8_t*>(typed->data()),
               static_cast<int32_t>(typed->size()));
      api_keys::Wipe(*typed);
    });
  }

  void Leave() {
    if (left_) return;
    left_ = true;
    // not within the drawing of the page that goes
    Glib::signal_idle().connect_once(sigc::track_object([this] { context().back(); }, *this));
  }

  std::optional<Snapshot> now_;
  bool asks_ = false;  // it can come back, and the page says how
  bool said_ = false;  // the page was drawn before, so what changed is read out
  bool left_ = false;
  int64_t retryAt_ = 0;              // in seconds, 0 while a try is taken
  const LineField* used_ = nullptr;  // what was sent last
  std::string passError_;
  std::string codeError_;

  HeadRead read_;
  Gtk::Label* refused_ = nullptr;
  Gtk::Button* again_ = nullptr;
  Gtk::Label* opens_ = nullptr;
  Gtk::Label* stays_ = nullptr;
  Gtk::Label* error_ = nullptr;
  Gtk::Button* use_ = nullptr;
  LineField pass_;
  Gtk::Button* usePass_ = nullptr;
  LineField code_;
  Gtk::Button* useCode_ = nullptr;
  Gtk::Button* useCodeToo_ = nullptr;
};

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.state_id = urnet::SidecarTakeBackChoose;
  now.started_at_millis = 1'766'000'000'000;
  now.stays_since = true;
  now.has_code_field = true;
  now.can_take_back = true;
  return now;
}

void AddSamples(Areas& areas) {
  const auto add = [&areas](const char* name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TakeBackScreen>(sample)});
  };
  add("take-back", Sample());
  Snapshot both = Sample();
  both.has_pass_field = true;
  both.stays_since = false;
  both.error_id = urnet::SidecarCodeTakeBackWrongPass;
  add("take-back-pass", both);
  Snapshot wrong = Sample();
  wrong.error_id = urnet::SidecarCodeRecoveryWords;
  wrong.code_word_position = 7;
  add("take-back-wrong", wrong);
  Snapshot aside = Sample();
  aside.has_code_field = false;
  aside.needs_nothing = true;
  add("take-back-aside", aside);
  Snapshot shared = Sample();
  shared.can_take_back = false;
  shared.refusal_id = urnet::SidecarCodeTakeBackShared;
  add("take-back-shared", shared);
  shared.refusal_id = urnet::SidecarCodeTakeBackAdmitted;
  add("take-back-admitted", shared);
  Snapshot gone;
  gone.read = SampleRead<urnet::SidecarReadState>("empty");
  gone.state_id = urnet::SidecarTakeBackChoose;
  gone.error_id = urnet::SidecarCodeTakeBackRevoked;
  add("take-back-gone", gone);
}
#endif

}  // namespace

void AddTakeBack(Areas& areas) {
  areas.AddScreen(kTakeBack, MakesScreen<TakeBackScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddSamples(areas);
#endif
}

}  // namespace urnw::sidecar::account
