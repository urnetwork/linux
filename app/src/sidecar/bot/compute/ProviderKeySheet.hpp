// The steps of an act on one of the person's own provider keys (A9): an address, what the
// provider sees, the key, its month's limit and its models, or a question. One sheet that
// goes on from step to step. A typed key is in its field alone. It goes to the controller as
// bytes, once, and is wiped here in the same press. Not every desktop can leave a window out
// of pictures of the screen, so nothing here says that it is. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

using ProviderKeysAct =
    std::function<void(std::function<void(const urnet::SidecarProviderKeysViewController&)>)>;

// What was not done or taken, and under it the provider's own words, told apart from the
// app's: plain text, never a link.
class KeyErrorView : public Gtk::Box {
 public:
  KeyErrorView();
  void Show(const std::string& words, const std::string& name, const std::string& providerText,
            const std::optional<Action>& action = {});

 private:
  MessageCard message_;
  Gtk::Label* who_ = nullptr;
  Gtk::Label* said_ = nullptr;
};

class ProviderKeySheet : public LiveSheet {
 public:
  using Step = urnet::SidecarProviderKeyStep;
  using ModelRow = urnet::SidecarProviderKeyModelRow;
  ProviderKeySheet(Gtk::Widget& over, ProviderKeysAct act);
  ~ProviderKeySheet() override;
  // The step as it is now. `keys` has the most addresses and models there can be.
  void Show(const Step& step, const urnet::SidecarProviderKeysSnapshot& keys);
  // Whether `step` is another page than the one it shows.
  bool IsAnother(const Step& step) const;

 private:
  class PriceSheet;

  void Make(const Step& step);
  void MakeAddress(const Step& step);
  void MakeRead(const Step& step);
  void MakeKey(const Step& step);
  void MakeWait(const Step& step);
  void MakeChoices(const Step& step);
  void MakeQuestion(const Step& step);
  void DrawChoices(const Step& step);
  void ShowFoot();
  void Say(const std::string& words);
  void Proceed();
  void SubmitKey();
  bool HasKey() const;

  const ProviderKeysAct act_;
  Step step_;
  std::string page_;
  std::string said_;  // all of the text that is accepted

  Gtk::Box body_{Gtk::Orientation::VERTICAL, 16};
  Gtk::Label* changed_ = nullptr;
  KeyErrorView error_;
  Foot foot_;

  // each its step's own, null in the others
  account::LineField* name_ = nullptr;
  account::LineField* address_ = nullptr;
  Gtk::PasswordEntry* key_ = nullptr;
  account::LineField* workspace_ = nullptr;
  std::string workspaceText_;

  account::LineField* limit_ = nullptr;
  std::string limitText_;
  Row* noLimit_ = nullptr;
  Gtk::Label* limitNote_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  std::string query_;
  KeyedGroup* models_ = nullptr;
  Gtk::Widget* loading_ = nullptr;
  Gtk::Label* listNote_ = nullptr;
  Gtk::Box* add_ = nullptr;
  account::LineField* added_ = nullptr;
  Gtk::Button* addButton_ = nullptr;
  Gtk::Label* unpriced_ = nullptr;
  std::unique_ptr<PriceSheet> price_;
};

// The sheet that a snapshot asks for, over the page that has it.
void ShowKeyStep(std::unique_ptr<ProviderKeySheet>& sheet, Gtk::Widget& over,
                 const urnet::SidecarProviderKeysSnapshot* snapshot, const ProviderKeysAct& act);

}  // namespace urnw::sidecar::bot
