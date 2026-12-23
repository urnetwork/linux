// Opens a run's session on T1, from a page that names a run: at once where this
// device's harness holds it, and through Switch (T10) where it doesn't, which asks
// first. For an agent's card (T8), the feed (T5), a program's runs. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <string>

#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/SwitchSheet.hpp"

namespace urnet {
class SidecarSessionsViewController;
struct SidecarSessionsSnapshot;
}  // namespace urnet

namespace urnw::sidecar::bot {

class RunOpener {
 public:
  RunOpener(Gtk::Widget& over, const ScreenContext& context, BotLinkPtr link);
  ~RunOpener();

  // `label` names the run where its session has no name of its own.
  void Open(const std::string& run, const std::string& label);

 private:
  using Holder =
      ControllerHolder<urnet::SidecarSessionsViewController, urnet::SidecarSessionsSnapshot>;

  void Draw(const urnet::SidecarSessionsSnapshot* snapshot);

  Gtk::Widget& over_;
  const ScreenContext context_;
  const BotLinkPtr link_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::unique_ptr<Holder> sessions_;  // from the first run that is opened
  std::unique_ptr<SwitchSheet> sheet_;
  sigc::connection shown_;
  sigc::connection left_;
};

}  // namespace urnw::sidecar::bot
