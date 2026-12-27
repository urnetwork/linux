// Burner's screens, as its area adds them (BurnerArea.cpp) and its previews draw
// them (BurnerPreviews.cpp). A screen's constructor makes what never changes, Connect
// opens its controller, and Draw shows a snapshot: a preview calls Draw alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "sidecar/Screen.hpp"

namespace urnw::sidecar::bot {
struct BotLink;
class FirstSuggestion;
}

namespace urnw::sidecar::burner {

// Makes the first suggestion of an AI plan (T68): bot::BurnerSuggestion.
using MakesSuggestion =
    std::function<bot::FirstSuggestion*(const ScreenContext& context, std::function<void()> start)>;

// What Burner's screens share while the shell is open: the list of mail that a message
// was opened from, which knows the messages beside it.
struct Shared {
  // Asks for the key of the message beside `key`, "" for none, and answers on the main
  // loop. Empty while no list is open.
  std::function<void(const std::string& key, bool older, std::function<void(std::string)>)>
      neighbor;
  // the list is another one, or its messages changed
  sigc::signal<void()> listed;
  // which list set `neighbor`, so that no other clears it
  const void* list = nullptr;
};
using SharedPtr = std::shared_ptr<Shared>;

// Pairs this device with the one that has the mail (ST18), in Storage's own screens.
void OpenPairing(const ScreenContext& context);
// A device that keeps the mail and files (B10).
void OpenStoreIndexer(const ScreenContext& context);
// The network's people (TM1), where a group's are asked in.
void OpenTeam(const ScreenContext& context);

Screen* MakeHome(const ScreenContext& context, const MakesSuggestion& suggests);
Screen* MakeMailList(const ScreenContext& context, const SharedPtr& shared);
Screen* MakeMessage(const ScreenContext& context, const SharedPtr& shared);
Screen* MakeCompose(const ScreenContext& context);
Screen* MakeOutbox(const ScreenContext& context);
Screen* MakeCategory(const ScreenContext& context);
Screen* MakeNewCategory(const ScreenContext& context);
Screen* MakeGroup(const ScreenContext& context);
Screen* MakeNewGroup(const ScreenContext& context);
Screen* MakeMailTools(const ScreenContext& context);
Screen* MakeRules(const ScreenContext& context);
Screen* MakeSpam(const ScreenContext& context);
// What looks for spam, as the row that opens that page says it.
std::string SpamChosenWords(const urnet::SidecarMailSpamSnapshot& snapshot);
Screen* MakeForwarding(const ScreenContext& context);
// Off, On or Paused, as that row says it; "" until it is known.
std::string ForwardingWords(const std::string& id);
// `link` is what the Bot's screens share: the plans offer the network's own machine there.
Screen* MakeIndexer(const ScreenContext& context, const std::shared_ptr<bot::BotLink>& link);
Screen* MakeRecords(const ScreenContext& context);
// The page of the web browsers, and the question over any page before one may ask Burner.
Screen* MakeBrowsers(const ScreenContext& context);
std::shared_ptr<void> FollowBrowsers(Host& host, Notices& notices);
#ifdef UR_DEVELOPER_SHELL
void AddBrowserPreviews(Areas& areas);
#endif
Screen* MakeSearchScreen(const ScreenContext& context);
Screen* MakeCleanup(const ScreenContext& context);
Screen* MakeBlocked(const ScreenContext& context);
Screen* MakeQuickLogin(const ScreenContext& context);
Screen* MakePasskey(const ScreenContext& context);

#ifdef UR_DEVELOPER_SHELL
void AddPreviews(Areas& areas);

// Draws a snapshot that a preview wrote, as JSON, without a controller.
Screen* PreviewHome(const ScreenContext& context, const std::string& home,
                    const std::string& outbox, const std::string& records,
                    const MakesSuggestion& suggests = {});
Screen* PreviewMailList(const ScreenContext& context, const std::string& mail);
// Edit inbox over it
Screen* PreviewEditInbox(const ScreenContext& context, const std::string& mail,
                         const std::string& edit);
Screen* PreviewMessage(const ScreenContext& context, const std::string& message);
// With one of its files open; `copy` is what became of reading it, "" for not yet asked.
Screen* PreviewMessageFile(const ScreenContext& context, const std::string& message,
                           const std::string& file, const std::string& copy);
// With one of its links pressed.
Screen* PreviewMessageLink(const ScreenContext& context, const std::string& message,
                           const std::string& link);
Screen* PreviewCompose(const ScreenContext& context, const std::string& compose);
Screen* PreviewOutbox(const ScreenContext& context, const std::string& outbox);
Screen* PreviewCategory(const ScreenContext& context, const std::string& category,
                        const std::string& secret);
Screen* PreviewNewCategory(const ScreenContext& context, const std::string& category);
Screen* PreviewGroup(const ScreenContext& context, const std::string& group);
Screen* PreviewNewGroup(const ScreenContext& context, const std::string& group);
Screen* PreviewMailTools(const ScreenContext& context, const std::string& tools);
Screen* PreviewRules(const ScreenContext& context, const std::string& rules);
Screen* PreviewIndexer(const ScreenContext& context, const std::string& indexer);
Screen* PreviewRecords(const ScreenContext& context, const std::string& records);
Screen* PreviewAllowedDomains(const ScreenContext& context, const std::string& records);
Screen* PreviewAllowDomain(const ScreenContext& context, const std::string& records);
Screen* PreviewCopiedStep(const ScreenContext& context, const std::string& records);
Screen* PreviewSearch(const ScreenContext& context, const std::string& search);
Screen* PreviewCleanup(const ScreenContext& context, const std::string& cleanup);
Screen* PreviewSpam(const ScreenContext& context, const std::string& spam);
Screen* PreviewForwarding(const ScreenContext& context, const std::string& forwarding);
Screen* PreviewBlocked(const ScreenContext& context, const std::string& blocked);
Screen* PreviewPasskey(const ScreenContext& context, const std::string& passkey);
#endif

}  // namespace urnw::sidecar::burner
