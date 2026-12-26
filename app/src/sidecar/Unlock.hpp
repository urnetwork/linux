// This computer's locked keys: why nothing can be done now, what keeps the key away, and the
// one button that opens them. On a card over the page, which keeps what it holds, and once
// in a dialog where the person is at work.
//
// Nothing here asks by itself. The system's own window comes from the press on Unlock alone,
// and a passphrase that the person typed goes to the daemon and is kept nowhere.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/ShellState.hpp"
#include "sidecar/StateWords.hpp"

namespace urnw::sidecar {

class Host;

// The words, the field where only a passphrase opens the keys, and the button, which its
// owner places.
class UnlockForm : public Gtk::Box {
 public:
  UnlockForm(Host& host, ButtonKind kind);
  ~UnlockForm() override;
  void Show(const ShellState& state);
  Gtk::Button& button() { return *button_; }

 private:
  std::string WhyText(const ShellState& state);
  std::string PassError(const ShellState& state);
  bool HasPass() const;
  void Unlock();
  void DrawButton();

  Host& host_;
  Gtk::Label line_;
  Gtk::Label why_;  // under the field, where there is one
  Gtk::Box typed_{Gtk::Orientation::VERTICAL, 4};
  Gtk::PasswordEntry* pass_ = nullptr;
  Gtk::Button* button_ = nullptr;
  KeyLock lock_;
  std::string busy_;
  int64_t retryAt_ = 0;  // in seconds, 0 while a passphrase is taken
};

// On a card, hidden while nothing is locked.
class UnlockCard : public Group {
 public:
  explicit UnlockCard(Host& host);
  void Show(const ShellState& state, bool shown);

 private:
  UnlockForm form_;
};

// The dialog over what the person does.
class UnlockSheet : public LiveSheet {
 public:
  UnlockSheet(Host& host, Gtk::Widget& over);
  void Show(const ShellState& state) { form_.Show(state); }

 private:
  UnlockForm form_;
};

// Opens that dialog once for each time the keys are locked, and takes it away when they
// are open.
class UnlockAsk {
 public:
  explicit UnlockAsk(Host& host) : host_(host) {}
  void Follow();

 private:
  Host& host_;
  UnlockOnce once_;
  std::unique_ptr<UnlockSheet> sheet_;
};

}  // namespace urnw::sidecar
