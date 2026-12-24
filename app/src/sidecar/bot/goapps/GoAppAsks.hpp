// What a Go app waits for from the person, at the top of its page: each of its questions
// (T74, T75) and whether it is still needed. The Go app's name comes first, then the thing,
// then the answers. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <map>
#include <string>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/goapps/GoAppParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class GoAppAsks : public Gtk::Box {
 public:
  struct Acts {
    GoAppAct act;
    // the sheet of a publish, by its question's key
    std::function<void(const std::string& question)> publish;
    // where a publish that was sent is approved
    std::function<void()> approvals;
  };
  explicit GoAppAsks(Acts acts);
  void Show(const urnet::SidecarGoAppSnapshot& snapshot);
  void Clear();

 private:
  // Two answers are a decision, and more are a row each under the card.
  struct Ask {
    Gtk::Box* box = nullptr;
    AttentionCard* card = nullptr;
    KeyedGroup* answers = nullptr;
  };
  Ask& Held(const std::string& key, Gtk::Widget*& before);
  void ShowQuestion(const Ask& ask, const urnet::SidecarGoAppSnapshot& snapshot,
                    const urnet::SidecarGoAppQuestion& question);
  void ShowIdle(const Ask& ask, const urnet::SidecarGoAppSnapshot& snapshot,
                const urnet::SidecarGoAppRun& run);

  const Acts acts_;
  std::map<std::string, Ask> asks_;
};

}  // namespace urnw::sidecar::bot
