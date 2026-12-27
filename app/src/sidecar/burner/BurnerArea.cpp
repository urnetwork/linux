// Burner's screens: B1 to B26, mail and logins (DESIGN-UI.md Burner).
// Its sources are listed in this directory's meson.build, its tests there too, and
// its strings in the block of po/POTFILES.in with its name.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Areas.hpp"
#include "sidecar/bot/compute/PlanParts.hpp"
#include "sidecar/burner/BurnerRules.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/MailFileSheet.hpp"
#include "sidecar/burner/QuickLogin.hpp"

namespace urnw::sidecar {

namespace burner {

void OpenPairing(const ScreenContext& context) {
  context.follow(Section::Account, {Route{"ST3"}, Route{"ST18"}});
}

void OpenStoreIndexer(const ScreenContext& context) { context.open({place::kIndexer}); }

void OpenTeam(const ScreenContext& context) { context.follow(Section::Account, {Route{"TM1"}}); }

}  // namespace burner

void AddBurner(Areas& areas) {
  namespace place = burner::place;
  const auto shared = std::make_shared<burner::Shared>();
  // what an app that stopped left of a message's files goes before any message is open
  areas.AddFollower([](Host& host, Notices&) -> std::shared_ptr<void> {
    burner::ClearMailFiles(host);
    return nullptr;
  });
  areas.AddFollower(burner::FollowBrowsers);
  areas.AddScreen("B1", [suggests = bot::BurnerSuggestion(areas)](const ScreenContext& context) {
    return burner::MakeHome(context, suggests);
  });
  // a list, and a message from it, which knows the ones beside it
  const auto lists = [shared](const ScreenContext& context) {
    return burner::MakeMailList(context, shared);
  };
  for (const char* list : {place::kAllInboxes, place::kInbox, place::kCategoryInbox}) {
    areas.AddScreen(list, lists);
  }
  areas.AddScreen(place::kMessage, [shared](const ScreenContext& context) {
    return burner::MakeMessage(context, shared);
  });
  for (const char* compose :
       {place::kCompose, place::kReply, place::kForward, place::kFromLink, place::kKept}) {
    areas.AddScreen(compose, burner::MakeCompose);
  }
  areas.AddScreen(place::kOutbox, burner::MakeOutbox);
  areas.AddScreen(place::kCategory, burner::MakeCategory);
  areas.AddScreen(place::kNewCategory, burner::MakeNewCategory);
  areas.AddScreen(place::kGroup, burner::MakeGroup);
  areas.AddScreen(place::kNewGroup, burner::MakeNewGroup);
  areas.AddScreen(place::kMailTools, burner::MakeMailTools);
  areas.AddScreen(place::kRules, burner::MakeRules);
  areas.AddScreen(place::kSpam, burner::MakeSpam);
  areas.AddScreen(place::kForwarding, burner::MakeForwarding);
  areas.AddScreen(place::kIndexer, [link = areas.bot](const ScreenContext& context) {
    return burner::MakeIndexer(context, link);
  });
  areas.AddScreen(place::kRecords, burner::MakeRecords);
  areas.AddScreen(place::kBrowsers, burner::MakeBrowsers);
#ifdef UR_DEVELOPER_SHELL
  burner::AddBrowserPreviews(areas);
#endif
  areas.AddScreen(place::kSearch, burner::MakeSearchScreen);
  for (const char* senders : {place::kCleanup, place::kBlockSender, place::kChangeSender}) {
    areas.AddScreen(senders, burner::MakeCleanup);
  }
  areas.AddScreen(place::kBlocked, burner::MakeBlocked);
  // a login for any program, whichever screen is in sight
  areas.AddFollower([](Host& host, Notices&) -> std::shared_ptr<void> {
    return std::make_shared<burner::QuickLogin>(host);
  });
  areas.AddScreen(place::kQuickLogin, burner::MakeQuickLogin);
  areas.AddScreen(place::kPasskey, burner::MakePasskey);
#ifdef UR_DEVELOPER_SHELL
  burner::AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar
