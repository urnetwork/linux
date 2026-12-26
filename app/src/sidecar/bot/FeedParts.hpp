// How an agent and what it wrote are shown: its state in a word and a mark, and a
// thread of messages, whole. For the feed (T5), an agent's card (T8), the harnesses
// (T2). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"

namespace urnet {
struct SidecarFeedReply;
struct SidecarFeedRow;
}  // namespace urnet

namespace urnw::sidecar::bot {

// By a SidecarAgentState* id. The mark stands beside the word, never alone.
Dot AgentDot(const std::string& state, bool retired = false);
// `stopped`: the person stopped it, and it stays so until its next prompt. It has the idle
// state's mark.
std::string AgentStateWords(const std::string& state, bool retired = false, bool stopped = false);

// "Unverified", or "" for a sender whose name is checked.
std::string UnverifiedWords(bool verified);
// Names of others, in one line.
std::string NamesText(const std::vector<std::string>& names);
// Who wrote a thing of the feed, and a reply to it.
std::string SenderName(const urnet::SidecarFeedRow& row);
std::string SenderName(const urnet::SidecarFeedReply& reply);
// A message, or that it is withheld.
std::string MessageText(const std::string& text, bool withheld);
// Whom a thread is to, and what to know of it.
std::string ThreadFacts(const urnet::SidecarFeedRow& row);

// A thread's first message and the replies to it.
class ThreadSheet : public LiveSheet {
 public:
  ThreadSheet(Gtk::Widget& over, std::function<void()> retry, std::function<void()> left);
  // Null while there is none: then `view` says what stands in its place.
  void Show(const urnet::SidecarFeedRow* thread, const ReadView& view);

 private:
  void AddMessage(const std::string& sender, bool verified, int64_t atMillis,
                  const std::string& text);

  Gtk::Box thread_{Gtk::Orientation::VERTICAL, 12};
  ReadBox read_{thread_, 3};
  std::string digest_;
};

}  // namespace urnw::sidecar::bot
