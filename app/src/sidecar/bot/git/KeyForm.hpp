// An SSH key to make, or one the person has (T80). What they bring is a file they pick or
// the text they copied: it is read once, stays here until the key was saved or the form
// closes, since a wrong passphrase needs it again, and is never drawn. Nothing looks for a
// key by itself. Not every desktop can leave a window out of pictures of the screen, so
// nothing here says that it is. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/bot/git/KeyBytes.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

using GitAct = std::function<void(std::function<void(const urnet::SidecarGitViewController&)>)>;

class KeyForm : public Gtk::Box {
 public:
  // `name` is that of the key it takes the place of. `changed` hears whether it can be sent.
  KeyForm(const std::string& name, std::function<void()> changed);
  ~KeyForm() override;

  bool brings() const { return brings_; }
  bool canSend() const { return !brings_ || brought_; }
  // `replaces` is the key's row, "" for a further one.
  void Send(const std::string& replaces, const GitAct& act);
  // What was refused, where it is about the passphrase: it stands under that field then.
  bool ShowRefusal(const std::string& refusal);

#ifdef UR_DEVELOPER_SHELL
  // As after a file of this name was picked, with nothing of a key in it.
  void ShowBrought(const std::string& name);
#endif

 private:
  void SetBrings(bool brings);
  void ChooseFile();
  void Read(const Glib::RefPtr<Gio::File>& file);
  void Paste();
  void Take(const std::shared_ptr<KeyBytes>& key, const std::string& name);
  void Forget();

  const std::function<void()> changed_;
  bool brings_ = false;
  std::shared_ptr<KeyBytes> brought_;
  // the read that is under way: another choice, or the form's end, leaves it
  Glib::RefPtr<Gio::Cancellable> reading_ = Gio::Cancellable::create();

  Choice* choice_ = nullptr;
  Gtk::Label* note_ = nullptr;
  Gtk::Box own_{Gtk::Orientation::VERTICAL, 16};
  MessageCard said_;
  Gtk::PasswordEntry* passphrase_ = nullptr;
  Gtk::Label* passphraseNote_ = nullptr;
  account::LineField* name_ = nullptr;
};

}  // namespace urnw::sidecar::bot
