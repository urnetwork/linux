// Bot's screens: T1 and its runs, agents, programs and models (DESIGN-UI.md Bot).
// Its sources are listed in this directory's meson.build, its tests there too, and
// its strings in the block of po/POTFILES.in with its name.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Areas.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/AgentScreen.hpp"
#include "sidecar/bot/AttachedScreen.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotPreviews.hpp"
#include "sidecar/bot/DeliveryNotices.hpp"
#include "sidecar/bot/ExitsScreen.hpp"
#include "sidecar/bot/FeedScreen.hpp"
#include "sidecar/bot/HarnessesScreen.hpp"
#include "sidecar/bot/InstructionsScreen.hpp"
#include "sidecar/bot/LeftOpenNotice.hpp"
#include "sidecar/bot/LeftOpenScreen.hpp"
#include "sidecar/bot/RemoteScreen.hpp"
#include "sidecar/bot/RunScreen.hpp"
#include "sidecar/bot/SessionsScreen.hpp"
#include "sidecar/bot/compute/ComputeArea.hpp"
#include "sidecar/bot/compute/ComputePreviews.hpp"
#include "sidecar/bot/compute/PlanParts.hpp"
#include "sidecar/bot/files/FileArea.hpp"
#include "sidecar/bot/git/GitArea.hpp"
#include "sidecar/bot/goapps/GoAppsArea.hpp"
#include "sidecar/bot/kept/KeptPreviews.hpp"
#include "sidecar/bot/kept/KeptScreen.hpp"
#include "sidecar/bot/programs/ProgramsArea.hpp"
#include "sidecar/bot/tuning/TuningPreviews.hpp"
#include "sidecar/bot/tuning/TuningScreen.hpp"

namespace urnw::sidecar {
namespace {

// A screen that knows of the run on T1.
template <typename Made>
Areas::Factory Linked(const bot::BotLinkPtr& link) {
  return [link](const ScreenContext& context) -> Screen* {
    return Gtk::make_managed<Made>(context, link);
  };
}

}  // namespace

void AddBot(Areas& areas) {
  const bot::BotLinkPtr link = areas.bot;
  areas.AddFollower([](Host& host, Notices& notices) -> std::shared_ptr<void> {
    return std::make_shared<bot::DeliveryNotices>(host, notices);
  });
  areas.AddFollower([](Host& host, Notices& notices) -> std::shared_ptr<void> {
    return std::make_shared<bot::LeftOpenNotice>(host, notices);
  });
  areas.AddScreen("T1", Linked<bot::RunScreen>(link));
  areas.AddScreen("T2", Linked<bot::HarnessesScreen>(link));
  areas.AddScreen("T5", Linked<bot::FeedScreen>(link));
  areas.AddScreen("T8", Linked<bot::AgentScreen>(link));
  areas.AddScreen("T9", Linked<bot::SessionsScreen>(link));
  areas.AddScreen("session", Linked<bot::RemoteScreen>(link));
  areas.AddScreen("T19", Linked<bot::AttachedScreen>(link));
  areas.AddScreen("T24", Linked<bot::ExitsScreen>(link));
  areas.AddScreen("T34", Linked<bot::InstructionsScreen>(link));
  // the list, and one thing of it over the list
  areas.AddScreen("T35", Linked<bot::LeftOpenScreen>(link));
  areas.AddScreen("T36", Linked<bot::LeftOpenScreen>(link));
  areas.AddScreen("T85", Linked<bot::KeptScreen>(link));
  areas.AddScreen("B9", MakesScreen<bot::TuningScreen>());
  bot::AddCompute(areas, link);
  // what a member asks an admin to buy (T66), over the approvals that wait
  areas.AddPart("plan_requests", [link](Gtk::Widget& over, const ScreenContext& context) {
    return Gtk::make_managed<bot::PlanRequests>(over, context, link);
  });
  bot::AddFiles(areas);
  bot::AddGit(areas, link);
  bot::AddPrograms(areas, link);
  bot::AddGoApps(areas, link);
#ifdef UR_DEVELOPER_SHELL
  bot::AddBotPreviews(areas);
  bot::AddModelPreviews(areas);
  bot::AddTierPreviews(areas);
  bot::AddComputePreviews(areas);
  bot::AddCloudPreviews(areas);
  bot::AddOwnPlanPreviews(areas);
  bot::AddProviderKeyPreviews(areas);
  bot::AddGitPreviews(areas);
  bot::AddKeptPreviews(areas);
  bot::AddTuningPreviews(areas);
#endif
}

}  // namespace urnw::sidecar
