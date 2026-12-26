// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Unlock.hpp"

#include <ctime>
#include <utility>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/account/AccountParts.hpp"

namespace urnw::sidecar {
namespace {

void SetWords(Gtk::Label& label, const char* style) {
  label.add_css_class(style);
  label.set_xalign(0);
  label.set_wrap(true);
  label.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
}

// Read out where it is news, and hidden without any.
void Say(Gtk::Label& label, const std::string& text) {
  const bool isNews = !text.empty() && label.get_text().raw() != text;
  label.set_text(text);
  label.set_visible(!text.empty());
  if (isNews) Announce(label, text);
}

bool IsUnlocking(const std::string& busy) { return busy == "unlock" || busy == "unlock_dialog"; }

}  // namespace

UnlockForm::UnlockForm(Host& host, ButtonKind kind)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), host_(host) {
  SetWords(line_, "ur-sc-body");
  append(line_);
  const Glib::ustring name = T_("ur_unlock_pass", "Passphrase for ur");
  auto* over = Gtk::make_managed<Gtk::Label>(name);
  SetWords(*over, "ur-sc-detail");
  typed_.append(*over);
  pass_ = account::MakeSecretEntry(name);
  pass_->property_text().signal_changed().connect([this] { DrawButton(); });
  // gtkmm has no signal for it before 4.18
  g_signal_connect(
      pass_->gobj(), "activate",
      G_CALLBACK(+[](GtkPasswordEntry*, gpointer form) { static_cast<UnlockForm*>(form)->Unlock(); }),
      this);
  typed_.append(*pass_);
  append(typed_);
  SetWords(why_, "ur-sc-detail");
  append(why_);
  button_ = MakeButton(kind, {T_("ur_unlock", "Unlock"), [this] { Unlock(); }});
}

// GTK's password buffer overwrites what it drops.
UnlockForm::~UnlockForm() { gtk_editable_set_text(GTK_EDITABLE(pass_->gobj()), ""); }

bool UnlockForm::HasPass() const {
  return *gtk_editable_get_text(GTK_EDITABLE(pass_->gobj())) != '\0';
}

void UnlockForm::Show(const ShellState& state) {
  lock_ = state.lock;
  busy_ = state.busy;
  if (lock_.retryAfterSeconds <= 0) {
    retryAt_ = 0;
  } else if (retryAt_ == 0) {
    // the seconds count from when they were told
    retryAt_ = static_cast<int64_t>(std::time(nullptr)) + lock_.retryAfterSeconds;
  }
  const auto busy = WordsForBusy(busy_, state.inApp);
  const Words line = busy ? *busy : WordsForState("unavailable", state.reason, state.action);
  Say(line_, T_(line.key, line.english));
  Say(why_, WhyText(state));
  typed_.set_visible(lock_.needsPass);
  pass_->set_sensitive(busy_.empty() && retryAt_ == 0);
  const bool wrong = !PassError(state).empty();
  if (wrong) {
    pass_->add_css_class("error");
  } else {
    pass_->remove_css_class("error");
  }
  gtk_accessible_update_state(GTK_ACCESSIBLE(pass_->gobj()), GTK_ACCESSIBLE_STATE_INVALID,
                              wrong ? GTK_ACCESSIBLE_INVALID_TRUE : GTK_ACCESSIBLE_INVALID_FALSE,
                              -1);
  DrawButton();
}

// What went wrong at the last press, or what keeps the key away.
std::string UnlockForm::WhyText(const ShellState& state) {
  if (!busy_.empty()) return {};
  if (const std::string wrong = PassError(state); !wrong.empty()) return wrong;
  // once the wait after too many tries is over there is nothing more to say of it
  if (!state.actionError.empty() && state.actionError != "too_many_tries") {
    const auto error = WordsForActionError(state.actionError, state.inApp);
    if (error) return T_(error->key, error->english);
  }
  // with a passphrase the store has no part in it
  if (lock_.needsPass) return {};
  const auto wait = WordsForKeyStoreWait(lock_.store, lock_.wait);
  return wait ? T_(wait->key, wait->english) : std::string();
}

// What is wrong with the passphrase itself.
std::string UnlockForm::PassError(const ShellState& state) {
  if (!lock_.needsPass || !busy_.empty()) return {};
  if (retryAt_ != 0) {
    return Format(T_("recovery_code_too_many", "Too many tries. Try again at {}."),
                  InSentence(InOwnDigits(LocalDateTime(retryAt_))));
  }
  if (state.actionError != "wrong_pass") return {};
  const auto words = WordsForActionError(state.actionError);
  return T_(words->key, words->english);
}

void UnlockForm::DrawButton() {
  const bool ready = !lock_.needsPass || (HasPass() && retryAt_ == 0);
  SetButtonBusy(*button_, IsUnlocking(busy_));
  button_->set_sensitive(busy_.empty() && ready);
}

void UnlockForm::Unlock() {
  if (!button_->get_sensitive()) return;
  std::string typed =
      lock_.needsPass ? gtk_editable_get_text(GTK_EDITABLE(pass_->gobj())) : std::string();
  // a try empties the field, whatever comes of it
  gtk_editable_set_text(GTK_EDITABLE(pass_->gobj()), "");
  host_.Unlock(std::move(typed));
}

// the page under it may have a filled button of its own
UnlockCard::UnlockCard(Host& host) : form_(host, ButtonKind::Secondary) {
  form_.button().set_halign(Gtk::Align::START);
  form_.append(form_.button());
  AddBlock(form_);
  set_visible(false);
}

void UnlockCard::Show(const ShellState& state, bool shown) {
  if (shown) form_.Show(state);
  set_visible(shown);
}

UnlockSheet::UnlockSheet(Host& host, Gtk::Widget& over)
    : LiveSheet(over, T_("ur_unlock_title", "Unlock to go on"), {}),
      form_(host, ButtonKind::Primary) {
  auto* why = Gtk::make_managed<Gtk::Label>(
      T_("ur_unlock_idle",
         "This computer locked your keys after 10 minutes without use. What you were doing is "
         "still here."));
  SetWords(*why, "ur-sc-body");
  column().append(*why);
  column().append(form_);
  auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  foot->set_homogeneous(true);
  auto* later =
      MakeButton(ButtonKind::Secondary, {T_("not_now", "Not now"), [this] { close(); }});
  for (Gtk::Button* button : {later, &form_.button()}) {
    button->set_hexpand(true);
    foot->append(*button);
  }
  SetFoot(*foot);
}

void UnlockAsk::Follow() {
  const ShellState& state = host_.state();
  const bool locked =
      host_.attached().sidecar != nullptr && IsKeysLocked(state.reason, state.action);
  // where the person is: over the page, or over the sheet they are filling in
  Gtk::Window* used = nullptr;
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (window->is_active()) used = window;
  }
  const bool asks = once_.Asks(locked, used != nullptr);
  if (asks) sheet_ = std::make_unique<UnlockSheet>(host_, *used);
  if (!sheet_) return;
  if (!locked) {
    sheet_->Finish();
    sheet_ = nullptr;
    return;
  }
  // one that the person put off stays hidden, and the card on the page has the button
  sheet_->Show(state);
  if (asks) sheet_->present();
}

}  // namespace urnw::sidecar
