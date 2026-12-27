// This device while it isn't in its network yet: the number another device compares before
// it lets this one in, who can do that, and the person's own way in by the 12 words of
// their recovery code.
// SPDX-License-Identifier: MPL-2.0
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ApiKeysPresentation.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/CodeText.hpp"
#include "sidecar/NetworkWatch.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarWaitingViewController;
using Snapshot = urnet::SidecarWaitingSnapshot;

std::string TimeText(int64_t millis) { return InOwnDigits(LocalDateTime(millis / 1000)); }

// Where a code that was entered stands, "" for none and while it is tried.
std::string EnteredText(const Snapshot& now) {
  const std::string& code = now.code_id;
  if (code.empty() || code == urnet::SidecarWaitingCodeTrying) return {};
  if (code == urnet::SidecarWaitingCodeSent) return T_("feedback_sending", "Sending…");
  if (code == urnet::SidecarWaitingCodeCounts)
    return Format(T_("waiting_code_counts",
                     "You’re let in on {}, unless another device stops it. The app can stay "
                     "closed. Then enter your 12 words once more."),
                  InSentence(TimeText(now.code_at_millis)));
  // the last day counts whole, so it has no time
  if (code == urnet::SidecarWaitingCodeCountsByHolder)
    return Format(T_("waiting_code_counts_holder",
                     "You’re let in from {0}, once the device that keeps your storage is open, "
                     "unless another device stops it. Open it by {1}. Then enter your 12 words "
                     "once more."),
                  InSentence(TimeText(now.code_at_millis)),
                  InSentence(DayText(now.code_until_millis)));
  if (code == urnet::SidecarWaitingCodeAdmin)
    return T_("waiting_code_admin",
              "Your code was accepted. An admin must approve this device too.");
  // it can follow a time that was said, and once somebody signed there is one again
  if (code == urnet::SidecarWaitingCodeSignature)
    return T_("waiting_code_signature",
              "An admin or another Owner has to sign before this device gets in. Ask one of "
              "them.");
  if (code == urnet::SidecarWaitingCodeAgain)
    return T_("waiting_code_again", "Enter your recovery code once more to finish.");
  if (code == urnet::SidecarWaitingCodeStopped)
    return T_("waiting_code_stopped", "Another device stopped this. This device is still waiting.");
  if (code == urnet::SidecarWaitingCodeRemoved)
    return T_("waiting_code_removed",
              "This device was removed from your network. Sign in on it again, then enter your 12 "
              "words.");
  if (code == urnet::SidecarWaitingCodeExpired)
    return T_("waiting_code_unanswered",
              "Your network shows no answer to this request, and its seven days are over. Look "
              "again, or enter your 12 words to ask anew. The three days start over.");
  if (code == urnet::SidecarWaitingCodeOtherNetwork)
    return T_("waiting_code_other_network",
              "Your recovery code doesn’t match what the server shows. Don’t enter it again, and "
              "don’t use Burner or Bot on this device.");
  return T_("waiting_code_ended", "This didn’t go through. Enter your recovery code again.");
}

// Why the last entry changed nothing, "" for none.
std::string EntryErrorText(const Snapshot& now) {
  const std::string& error = now.error_id;
  // the second is said at the button it is of
  if (error.empty() || error == urnet::SidecarWaitingErrorUnread) return {};
  if (error == urnet::SidecarWaitingErrorWords) {
    if (now.code_word_position <= 0)
      return T_("recovery_code_length", "A recovery code has 12 words.");
    return Format(T_("recovery_code_word", "Word {} isn’t on the list. Check its spelling."),
                  now.code_word_position);
  }
  if (error == urnet::SidecarWaitingErrorChecksum)
    return T_("recovery_code_checksum",
              "These words don’t make a valid recovery code. Check each word and the order.");
  if (error == urnet::SidecarWaitingErrorNotActive)
    return T_("recovery_code_not_yours", "This isn’t your active recovery code.");
  if (error == urnet::SidecarWaitingErrorOtherCode)
    return T_("waiting_code_other", "Enter the same code as the first time.");
  if (error == urnet::SidecarWaitingErrorRefused)
    return T_("waiting_code_refused", "Your recovery code can’t let this device in right now.");
  if (error == urnet::SidecarWaitingErrorOffline)
    return T_("sidecar_state_offline", "Offline. Reconnecting…");
  return T_("something_went_wrong", "Something went wrong.");
}

// The code is what the page is for now, so its field is open without a press.
bool AsksForCode(const Snapshot& now) {
  return now.can_enter_code && (now.by_id == urnet::SidecarWaitingByCode ||
                                now.code_id == urnet::SidecarWaitingCodeAgain ||
                                now.code_id == urnet::SidecarWaitingCodeEnded ||
                                now.code_id == urnet::SidecarWaitingCodeExpired);
}

class WaitingScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit WaitingScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("waiting_for_approval", "Waiting for approval")),
        code_(T_("recovery_code", "Recovery code"), LineField::Kind::Secret) {
    LeadsIntoNetwork();
    column().AddBlock(read_);
    refused_ = column().AddNote(
        T_("device_key_refused",
           "This key no longer lets devices in. Somebody has to approve this device."));
    line_ = MakeParagraph({});
    column().AddBlock(*line_);
    column().AddCard(setUp_);

    where_ = column().AddNote({});
    number_ = MakeSafetyNumber();
    column().AddBlock(*number_);
    orUr_ = column().AddNote(T_("waiting_or_ur", "Or on a computer with ur, run:"));
    command_.add_css_class("ur-sc-codeblock");
    column().AddBlock(command_);

    entered_ = MakeParagraph({});
    column().AddBlock(*entered_);
    look_ = MakeButton(ButtonKind::Secondary,
                       {T_("waiting_look_again", "Look again"),
                        [this] { Act([](const Controller& c) { c.lookAgain(); }); }});
    look_->set_halign(Gtk::Align::START);
    column().AddBlock(*look_);
    ask_ = MakeButton(ButtonKind::Text, {T_("team_ask", "Ask to be let in"),
                                         [this] { this->context().open({kTeamAsk}); }});
    ask_->set_halign(Gtk::Align::START);
    column().AddBlock(*ask_);
    notRead_ = AddError(T_("load_failed", "Couldn't load. Check your connection and try again."));

    error_ = AddError({});
    open_ = MakeButton(ButtonKind::Text,
                       {T_("recovery_code_use", "Use your recovery code"), [this] {
                          opened_ = true;
                          DrawNow();
                          code_.child_focus(Gtk::DirectionType::TAB_FORWARD);
                        }});
    open_->set_halign(Gtk::Align::START);
    column().AddBlock(*open_);
    does_ = column().AddNote({});
    admin_ = column().AddNote(T_("waiting_line_admin", "An admin must let this device in."));
    column().AddBlock(code_);
    // this device started new after it lost its keys, and what it was before is still here
    old_ = MakeButton(ButtonKind::Text, {T_("take_back_title", "Go back to the old device"),
                                         [this] { this->context().open({kTakeBack}); }});
    old_->set_halign(Gtk::Align::START);
    column().AddBlock(*old_);
    offline_ = column().AddNote(T_("sidecar_state_offline", "Offline. Reconnecting…"));

    // the button waits for a word
    code_.onEdit = [this](const std::string&) { DrawFoot(); };
    code_.onEnter = [this] { Enter(); };
    online_ = context.host.signal_state().connect([this] { LeaveOnceIn(); });
    Open([](const urnet::Sidecar& sidecar,
            const urnet::Api& api) { return sidecar.openWaitingViewController(api); },
         [none = network_.reader()](const Controller& c) { c.setOffline(none()); });
  }
  ~WaitingScreen() override { online_.disconnect(); }

 protected:
  void Draw(const Snapshot* snapshot) override {
    // an entry that was used up empties the field; a typing mistake stays, to be corrected
    if (!snapshot || (now_ && now_->codes_used != snapshot->codes_used)) code_.Clear();
    now_ = snapshot ? std::optional(*snapshot) : std::nullopt;
    drawn_ = true;
    refused_->set_visible(now_ && now_->key_refused);
    DrawNow();
    LeaveOnceIn();
  }

 private:
  Gtk::Label* AddError(const std::string& text) {
    auto* label = MakeParagraph(text);
    label->remove_css_class("ur-sc-body");
    label->add_css_class("ur-sc-error");
    column().AddBlock(*label);
    return label;
  }

  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }
  // The same for what the person has to hear of while they are elsewhere on the page.
  void SetHeard(Gtk::Label& label, const std::string& text) {
    if (said_ && !text.empty() && label.get_text().raw() != text) Announce(*this, text);
    Set(label, text);
  }

  bool At(const char* state) const { return now_ && now_->state_id == state; }
  bool Trying() const { return now_ && now_->code_id == urnet::SidecarWaitingCodeTrying; }

  void DrawNow() {
    const Snapshot now = now_ ? *now_ : Snapshot{};
    const bool waits = At(urnet::SidecarWaitingToBeLetIn);
    const bool letIn = At(urnet::SidecarWaitingLetIn);
    const bool removed = At(urnet::SidecarWaitingRemoved);
    const bool first = At(urnet::SidecarWaitingNoFirstDevice);
    ReadView view;
    if (drawn_ && !now_) {
      view = UnavailableView({});
    } else if (waits || letIn || removed || first || now.offline) {
      view.body = ReadBody::Content;
    }
    read_.Show(view);

    std::string line;
    if (waits) {
      line = Who(now);
    } else if (removed) {
      line = T_("sidecar_state_revoked", "This device was removed from this network");
    } else if (letIn && now.code_id != urnet::SidecarWaitingCodeAgain) {
      // a recovery can need the code once more, which the line under it asks for
      line = T_("waiting_let_in", "This device was let in. Setting it up…");
    }
    SetHeard(*line_, line);
    setUp_.Show(first ? std::vector<std::string>{kSetUp} : std::vector<std::string>{},
                [this](Row& row, size_t) {
                  row.SetTitle(T_("set_up_title", "Set up Burner and Bot"));
                  row.SetGo({});
                  row.OnPress([this] { this->context().open({kSetUp}); });
                });
    DrawNumber(now, waits);

    const bool code = waits || letIn;
    SetHeard(*entered_, code || removed ? EnteredText(now) : std::string());
    look_->set_visible(code && now.can_look_again);
    SetButtonBusy(*look_, now.looking);
    look_->set_sensitive(!now.offline && !now.looking);
    ask_->set_visible(waits && now.by_id == urnet::SidecarWaitingByAdmin);
    notRead_->set_visible(code && now.can_look_again &&
                          now.error_id == urnet::SidecarWaitingErrorUnread);

    // where the code stands, and its field once the person asks for it or the page does
    const bool can = code && (Trying() || now.can_enter_code);
    asks_ = can && (opened_ || Trying() || AsksForCode(now));
    const std::string error = code ? EntryErrorText(now) : std::string();
    SetHeard(*error_, asks_ ? std::string() : error);
    open_->set_visible(can && !asks_);
    // before it is entered: what it does and when
    std::string does;
    if (asks_ && waits) {
      does = now.code_wait_hours == 0
                 ? std::string(T_("waiting_code_now", "Your recovery code lets this device in."))
                 : Format(T_("waiting_code_after",
                             "Your recovery code lets this device in after {} hours. Until then "
                             "your other devices can stop it. You’ll need the code again then."),
                          now.code_wait_hours);
    }
    Set(*does_, does);
    admin_->set_visible(!does.empty() && now.code_needs_admin);
    code_.set_visible(asks_);
    code_.set_sensitive(!Trying());
    if (asks_ && !error.empty() && said_ && fieldError_ != error) Announce(*this, error);
    fieldError_ = asks_ ? error : std::string();
    code_.SetWrong(!fieldError_.empty(), fieldError_);
    old_->set_visible((waits || letIn) && now.has_old_device);
    offline_->set_visible(now.offline);
    said_ = drawn_;
    DrawFoot();
  }

  // Who can let it in. The lines about the code say it where only the code can.
  static std::string Who(const Snapshot& now) {
    if (now.by_id == urnet::SidecarWaitingByNobody)
      return T_("waiting_nobody",
                "Nobody can let this device in: no other device is signed in, and there is no "
                "recovery code. The rest of the app works as before.");
    if (now.by_id == urnet::SidecarWaitingByAdmin)
      return T_("waiting_line_admin", "An admin must let this device in.");
    if (now.by_id == urnet::SidecarWaitingByDevice)
      return T_("waiting_line_device", "Another of your devices must let this one in.");
    return {};
  }

  // The number both devices show, and where the other one does.
  void DrawNumber(const Snapshot& now, bool waits) {
    const bool byDevice = now.by_id == urnet::SidecarWaitingByDevice;
    const bool compares = waits && now.by_id != urnet::SidecarWaitingByNobody &&
                          now.by_id != urnet::SidecarWaitingByCode;
    std::string where;
    if (!compares) {
      // nobody compares one
    } else if (now.safety_number.empty()) {
      where = T_("waiting_no_number", "The number shows once you’re connected.");
    } else if (now.by_id == urnet::SidecarWaitingByAdmin) {
      where = T_("waiting_ask_admin",
                 "Ask an Owner, Admin or IT admin to approve this device. Compare this number "
                 "with them:");
    } else if (byDevice) {
      where = Format(T_("waiting_where",
                        "On a device where Burner opens, go to {0}, {1}, and choose this device. "
                        "Approve it only if it shows this number:"),
                     InSentence(T_("settings", "Settings")),
                     InSentence(T_("other_device_title", "Other devices")));
    } else {
      // not known yet: the number alone
      where = T_("team_wait_number", "Safety number");
    }
    Set(*where_, where);
    ShowSafetyNumber(*number_, compares ? now.safety_number : std::string());
    const bool command = byDevice && number_->get_visible() && !now.ur_command.empty();
    orUr_->set_visible(command);
    command_.SetText(now.ur_command);
    command_.set_visible(command);
  }

  bool CanEnter() const {
    return asks_ && now_ && !now_->offline && now_->can_enter_code && !Trying() &&
           code_.text().find_first_not_of(" \t\r\n") != std::string::npos;
  }

  void DrawFoot() {
    if (!asks_) {
      ShowFoot({});
      return;
    }
    ShowFoot({{ButtonKind::Primary,
               {T_("continue_txt", "Continue"), [this] { Enter(); }, false, CanEnter()},
               Trying()}});
  }

  void Enter() {
    if (!CanEnter()) return;
    // the controller copies them
    const auto words = std::make_shared<std::string>(code_.text());
    Act([words](const Controller& c) {
      c.enterCode(reinterpret_cast<const uint8_t*>(words->data()),
                  static_cast<int32_t>(words->size()));
      api_keys::Wipe(*words);
    });
  }

  // Once it runs, the page that waited for it is the place to be.
  void LeaveOnceIn() {
    if (left_ || !At(urnet::SidecarWaitingLetIn) || context().host.state().state != "online")
      return;
    left_ = true;
    // not within the drawing of the page that goes
    Glib::signal_idle().connect_once(sigc::track_object([this] { context().back(); }, *this));
  }

  std::optional<Snapshot> now_;
  bool drawn_ = false;
  bool said_ = false;    // the page was drawn before, so what changed is read out
  bool opened_ = false;  // the person asked for the field
  bool asks_ = false;    // the field shows
  bool left_ = false;
  std::string fieldError_;
  sigc::connection online_;

  HeadRead read_;
  Gtk::Label* refused_ = nullptr;
  Gtk::Label* line_ = nullptr;
  KeyedGroup setUp_;
  Gtk::Label* where_ = nullptr;
  Gtk::Label* number_ = nullptr;
  Gtk::Label* orUr_ = nullptr;
  CodeText command_;
  Gtk::Label* entered_ = nullptr;
  Gtk::Button* ask_ = nullptr;
  Gtk::Button* look_ = nullptr;
  Gtk::Label* notRead_ = nullptr;
  Gtk::Label* error_ = nullptr;
  Gtk::Button* open_ = nullptr;
  Gtk::Label* does_ = nullptr;
  Gtk::Label* admin_ = nullptr;
  LineField code_;
  Gtk::Button* old_ = nullptr;
  Gtk::Label* offline_ = nullptr;
  const NetworkWatch network_{
      [this](bool none) { Act([none](const Controller& c) { c.setOffline(none); }); }};
};

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const char* by) {
  Snapshot now;
  now.state_id = urnet::SidecarWaitingToBeLetIn;
  now.by_id = by;
  now.safety_number =
      "48213 90675 11820 64902\n37518 20946 85163 72094\n56381 03927 61450 98276";
  now.ur_command = "ur devices approve 0190a1f2-88f1-7a4f-9d10-2f6c1b7e0004";
  now.can_enter_code = true;
  now.code_wait_hours = 72;
  return now;
}

void AddSamples(Areas& areas) {
  const auto add = [&areas](const char* name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<WaitingScreen>(sample)});
  };
  add("waiting", Sample(urnet::SidecarWaitingByDevice));
  add("waiting-admin", Sample(urnet::SidecarWaitingByAdmin));
  Snapshot unread = Sample("");
  unread.safety_number.clear();
  unread.offline = true;
  add("waiting-offline", unread);
  Snapshot code = Sample(urnet::SidecarWaitingByCode);
  code.code_needs_admin = true;
  code.has_old_device = true;
  add("waiting-code", code);
  Snapshot nobody = Sample(urnet::SidecarWaitingByNobody);
  nobody.can_enter_code = false;
  add("waiting-nobody", nobody);
  Snapshot wrong = Sample(urnet::SidecarWaitingByCode);
  wrong.error_id = urnet::SidecarWaitingErrorWords;
  wrong.code_word_position = 7;
  add("waiting-code-wrong", wrong);
  Snapshot counts = Sample(urnet::SidecarWaitingByDevice);
  counts.can_enter_code = false;
  counts.code_id = urnet::SidecarWaitingCodeCountsByHolder;
  counts.code_at_millis = 1'766'000'000'000;
  counts.code_until_millis = 1'766'400'000'000;
  add("waiting-code-counts", counts);
  Snapshot signature = Sample(urnet::SidecarWaitingByAdmin);
  signature.can_enter_code = false;
  signature.code_id = urnet::SidecarWaitingCodeSignature;
  add("waiting-code-signature", signature);
  Snapshot expired = Sample(urnet::SidecarWaitingByDevice);
  expired.code_id = urnet::SidecarWaitingCodeExpired;
  expired.can_look_again = true;
  expired.error_id = urnet::SidecarWaitingErrorUnread;
  add("waiting-code-expired", expired);
  Snapshot again = Sample("");
  again.state_id = urnet::SidecarWaitingLetIn;
  again.code_id = urnet::SidecarWaitingCodeAgain;
  add("waiting-code-again", again);
  Snapshot in = Sample("");
  in.state_id = urnet::SidecarWaitingLetIn;
  in.can_enter_code = false;
  add("waiting-let-in", in);
  Snapshot first = Sample("");
  first.state_id = urnet::SidecarWaitingNoFirstDevice;
  add("waiting-no-first", first);
}
#endif

}  // namespace

void AddWaiting(Areas& areas) {
  areas.AddScreen(kWaiting, MakesScreen<WaitingScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddSamples(areas);
#endif
}

}  // namespace urnw::sidecar::account
