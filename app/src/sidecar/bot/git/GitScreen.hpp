// Git and the other sign-ins (T78), from Settings > Agents: the name on the person's
// commits, their SSH keys, the hosts outside URnetwork, and the repositories there that
// their agents may use. Keys are SSH keys alone; no access token has a place here. With
// "person" as its route's argument it opens at the name. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/git/GitRules.hpp"
#include "sidecar/bot/git/GitSheet.hpp"

namespace urnw::sidecar::bot {

class GitScreen final
    : public BotScreen<urnet::SidecarGitViewController, urnet::SidecarGitSnapshot> {
 public:
  GitScreen(const ScreenContext& context, BotLinkPtr link);

#ifdef UR_DEVELOPER_SHELL
  // The sample with a page over it; `brought` is the name of a file that was picked there.
  void ShowOver(const GitShown& shown, const std::string& brought = {});
#endif

 protected:
  void Draw(const urnet::SidecarGitSnapshot* snapshot) override;

 private:
  using Snapshot = urnet::SidecarGitSnapshot;

  void OpenPage(GitPage page, const std::string& about = {});
  void Left(GitPage page);
  void DrawPage(const Snapshot& snapshot);
  void DrawSheet();
  bool IsThere(const GitShown& shown) const;

  std::optional<Snapshot> now_;
  GitShown opened_;
  std::string heard_;  // the notice that was heard last
  bool asksPerson_ = false;

  GitAct act_;
  MessageCard notice_;
  HeadRead read_;
  Column page_;
  MessageCard off_;
  Group personGroup_;
  Row person_;
  MessageCard noKeys_;
  KeyedGroup keys_;
  MessageCard noRepositories_;
  KeyedGroup repositories_;
  KeyedGroup hosts_;
  Gtk::Label* unread_ = nullptr;
  std::unique_ptr<GitSheet> sheet_;
};

}  // namespace urnw::sidecar::bot
