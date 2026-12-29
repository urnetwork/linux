// What the person does to a run that goes on: a job of it is stopped, and a message that
// the agent hasn't read yet is taken back. Which can be, and what became of it, is the
// sdk's to say. The same beside the bot's own run and a session on another device.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

bool IsStoppingJob(const std::optional<urnet::SidecarRunActs>& acts, const std::string& jobId);

// The messages that wait to be read, above the composer, and the last act that failed.
class QueuedMessages : public Gtk::Box {
 public:
  explicit QueuedMessages(std::function<void(const std::string& id)> takeBack);
  // `thread`: null for none.
  void Show(const urnet::SidecarThreadSnapshot* thread,
            const std::optional<urnet::SidecarRunActs>& acts);

 private:
  const std::function<void(const std::string& id)> takeBack_;
  KeyedGroup rows_;
  FailedLine failed_;
  std::string failedShown_;
};

}  // namespace urnw::sidecar::bot
