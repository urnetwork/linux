// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ComputeArea.hpp"

#include <memory>

#include "sidecar/Area.hpp"
#include "sidecar/bot/compute/AgentSettingsScreen.hpp"
#include "sidecar/bot/compute/AmplifiersScreen.hpp"
#include "sidecar/bot/compute/CloudMachinesScreen.hpp"
#include "sidecar/bot/compute/CloudSetupScreen.hpp"
#include "sidecar/bot/compute/ComputeScreen.hpp"
#include "sidecar/bot/compute/ModelSettingsScreen.hpp"
#include "sidecar/bot/compute/PersonalPlansScreen.hpp"
#include "sidecar/bot/compute/PickerScreen.hpp"
#include "sidecar/bot/compute/ProviderKeyScreen.hpp"
#include "sidecar/bot/compute/ProviderNotices.hpp"
#include "sidecar/bot/compute/ProvidersScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

// A page, by the design's name for it and by that of its row in Settings or Account.
template <typename Made>
void Add(Areas& areas, const BotLinkPtr& link, std::initializer_list<const char*> names) {
  for (const char* name : names) {
    areas.AddScreen(name, [link](const ScreenContext& context) -> Screen* {
      return Gtk::make_managed<Made>(context, link);
    });
  }
}

}  // namespace

void AddCompute(Areas& areas, const BotLinkPtr& link) {
  Add<PickerScreen>(areas, link, {"T4"});
  Add<ModelSettingsScreen>(areas, link, {"T49", "models"});
  Add<ProvidersScreen>(areas, link, {"T60", "model_providers"});
  // the plans' sheets stand over the balance
  Add<ComputeScreen>(areas, link, {"T7", "T63"});
  Add<AgentSettingsScreen>(areas, link, {"T72", "agents"});
  // of one agent, or the default of all
  Add<AmplifiersScreen>(areas, link, {"T31", "default_mentor"});
  Add<PersonalPlansScreen>(areas, link, {"A6"});
  Add<ProviderKeyScreen>(areas, link, {"A8"});
  Add<CloudSetupScreen>(areas, link, {"CL1"});
  Add<CloudMachinesScreen>(areas, link, {"CL10"});
  areas.AddFollower([](Host& host, Notices& notices) -> std::shared_ptr<void> {
    return std::make_shared<ProviderNotices>(host, notices);
  });
}

}  // namespace urnw::sidecar::bot
