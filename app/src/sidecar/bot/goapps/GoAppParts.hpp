// What the pages of one Go app share (T73, T76): what they ask its controller for, their
// one button, and how far a build is. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Asks the controller of the Go app that is open for something.
using GoAppAct =
    std::function<void(std::function<void(const urnet::SidecarGoAppViewController&)>)>;

FootButton GoAppRunButton(const urnet::SidecarGoAppSnapshot& snapshot, const GoAppAct& act);
FootButton GoAppBuildButton(const urnet::SidecarGoAppSnapshot& snapshot, const GoAppAct& act);
// In a page's menu, where its button is another one.
Action GoAppBuildAgain(const GoAppAct& act);

// What a build does now, and how far it is where that is known. Hidden for none. A compiler
// that gets ready before anybody builds has its Stop here: the page's button stays Build.
class GoAppBuildLine : public Progress {
 public:
  explicit GoAppBuildLine(const GoAppAct& act);
  void Show(const urnet::SidecarGoAppSnapshot& snapshot);

 private:
  Gtk::Button* stop_ = nullptr;
};

// The file was built with a Go version that has a known hole. Hidden for one that wasn't.
class GoAppHole : public AttentionCard {
 public:
  GoAppHole();
  void Show(const urnet::SidecarGoAppSnapshot& snapshot, const GoAppAct& act);
};

}  // namespace urnw::sidecar::bot
