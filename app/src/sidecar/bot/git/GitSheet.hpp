// What stands over the page of git and the other sign-ins (T79 to T84), one page at a time
// in one sheet: a question on the way of something that is added, a key on its way to its
// host, a form, or a key, a repository or a host. What the person typed stays while its page
// does. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/bot/git/GitRules.hpp"
#include "sidecar/bot/git/KeyForm.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class GitSheet : public LiveSheet {
 public:
  using Snapshot = urnet::SidecarGitSnapshot;
  struct Acts {
    GitAct act;
    std::function<void(GitPage page, const std::string& about)> open;
    std::function<void(GitPage page)> left;
  };
  GitSheet(Gtk::Widget& over, Acts acts);

  void Show(const GitShown& shown, const Snapshot& now);
  bool isPage(const GitShown& shown) const { return shown == shown_; }

#ifdef UR_DEVELOPER_SHELL
  KeyForm* keyForm() const { return key_.get(); }
#endif

 private:
  using Key = urnet::SidecarGitKey;
  using Host = urnet::SidecarGitHost;
  using Repository = urnet::SidecarGitRepository;

  void Make();
  void MakeQuestion(const Snapshot& now);
  void MakePerson(const Snapshot& now);
  void MakeAdd(bool repository);
  void MakeKeys(const Snapshot& now);
  void MakeKey(const Key& key, const Snapshot& now);
  void MakeSteps(const Key& key, const Snapshot& now, const std::string& host, bool replaced);
  void MakeRepository(const Repository& repository, const Snapshot& now);
  void DrawCloud();
  void AskCloud();
  void MakeHost(const Host& host);
  void MakeRemove(const Glib::ustring& ask, const Glib::ustring& note, bool isItself,
                  const std::vector<std::string>& names, const Glib::ustring& after = {});
  // A line that the person says yes to with the rest of them.
  void Say(const std::string& words);
  void SayExact(const std::string& text);
  void ShowAddress();
  void DrawKeys(const Snapshot& now);
  void ShowFoot();
  // A field changed.
  void Edited();
  void SavePerson();
  void Add();
  void SendKey();

  const Acts acts_;
  GitShown shown_;
  Snapshot now_;
  std::string made_;  // what the page was made of
  std::string said_;  // all of the text that is agreed to
  bool busy_ = false;
  bool canSend_ = false;
  bool making_ = false;

  Gtk::Box body_{Gtk::Orientation::VERTICAL, 16};
  MessageCard notice_;
  Foot foot_;

  // each its page's own, null in the others
  account::LineField* name_ = nullptr;
  account::LineField* email_ = nullptr;
  Gtk::Label* emailNote_ = nullptr;
  Group* makes_ = nullptr;
  Row* cloud_ = nullptr;
  Row* makesRow_ = nullptr;
  bool makesAddress_ = true;
  account::LineField* added_ = nullptr;
  // not managed by its box: it lets go of what it holds while its fields are there
  std::unique_ptr<KeyForm> key_;
  KeyedGroup* keys_ = nullptr;
  std::string replaces_;     // the key that the form's takes the place of
  std::string fingerprint_;  // the one that is on screen
  std::string host_;
  // a question may be answered after the sheet is gone
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace urnw::sidecar::bot
