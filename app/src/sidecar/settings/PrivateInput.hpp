// An agent asks the person for a password or a code that it never sees (DESIGN-UI.md T42):
// a dialog over whatever the window shows, for as long as the window is in sight. Who asks,
// for what, the exact call and where the value goes stand over the field. Neither Escape nor
// a press beside it answers for the person.
//
// What is typed stays in GTK's own password buffer until Submit hands its bytes to the sdk
// once. It is in no text of ours, no undo, no clipboard and no log, and the field is empty
// as soon as the request is answered, changes or goes, or the device is locked. Another
// program can still take a picture of the screen: Linux has no call that keeps one window
// out of it, so the field shows dots and has no button that shows the text.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/settings/PrivateInputRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

using PrivateRequest = urnet::SidecarHumanInputSnapshot;

// Why to read the address that a secret goes to twice, "" for no reason
// (SidecarHumanInputAddress*).
std::string AddressWords(const std::string& flag);

// The request that waits, with a field for each value it asks for.
class PrivateInputSheet : public LiveSheet {
 public:
  struct Answers {
    std::function<void(std::shared_ptr<urnet::SidecarPrivateInputs>)> submit;
    std::function<void()> decline;
  };
  PrivateInputSheet(Gtk::Widget& over, const PrivateRequest& request, Answers answers);
  ~PrivateInputSheet() override;
  // How many wait, with this one: the only thing that changes under what is typed.
  void ShowPending(int64_t count);

 private:
  struct Slot {
    bool saved = false;
    Gtk::PasswordEntry* field = nullptr;  // none for a saved one
    Row* run = nullptr;
    Row* save = nullptr;
    PrivateUse use = PrivateUse::Once;
  };
  void AddRequest(const PrivateRequest& request);
  void AddField(const urnet::SidecarHumanInputField& field, size_t index);
  void SetUse(size_t index, PrivateUse use);
  void ShowSubmit();
  void Submit();
  void Clear();

  const Answers answers_;
  std::string read_;  // all that the person decides by
  std::string destination_;
  std::vector<Slot> slots_;
  Gtk::Button* submit_ = nullptr;
  Gtk::Label* pending_ = nullptr;
};

// The part that follows the requests, on the shell's own content. It takes no room.
class PrivateInput : public Gtk::Box {
 public:
  explicit PrivateInput(const ScreenContext& context);
  ~PrivateInput() override;

 private:
  class Holder;
  void Follow();
  void Draw();

  const ScreenContext context_;
  std::unique_ptr<Holder> holder_;
  std::unique_ptr<InSight> sight_;
  PrivateShown shown_;
  std::unique_ptr<LiveSheet> sheet_;
  PrivateInputSheet* request_ = nullptr;  // the sheet, where it asks
  std::vector<sigc::connection> connections_;
};

}  // namespace urnw::sidecar::settings
