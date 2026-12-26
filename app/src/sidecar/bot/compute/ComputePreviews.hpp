// The pages of models and of what pays for them, drawn from values written here
// (URNETWORK_PREVIEW_UI=sidecar.compute-..., a developer's build alone).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <functional>
#include <memory>
#include <string>

#include "sidecar/Area.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

void AddModelPreviews(Areas& areas);
void AddTierPreviews(Areas& areas);
void AddComputePreviews(Areas& areas);
void AddOwnPlanPreviews(Areas& areas);
void AddProviderKeyPreviews(Areas& areas);
void AddCloudPreviews(Areas& areas);

urnet::SidecarModelProvidersSnapshot ProvidersOf(bool open);
// A person without a model, with each way to one.
urnet::SidecarNoModel NoModelOf();
// The question whether to give a credit back, in one of its states.
urnet::SidecarComputeRefund RefundSample(const std::string& state);
// Pay as you go, open, in one of its states, for one who may do all of it here.
urnet::SidecarComputePaygo PaygoSample(const std::string& state);
// The form (SidecarComputePaygoOn) or the question (SidecarComputePaygoOff) over it.
urnet::SidecarComputePaygoAsk PaygoAskSample(const std::string& kind, const std::string& state);

template <typename Made, typename Snapshot>
void AddPage(Areas& areas, const char* name, Section section, std::function<Snapshot()> sample,
             std::function<void(Made&, const Snapshot&)> show = {}) {
  areas.AddPreview(name, {section, {}, [sample, show](const ScreenContext& context) -> Screen* {
                            auto* screen =
                                Gtk::make_managed<Made>(context, std::make_shared<BotLink>());
                            const Snapshot shown = sample();
                            screen->ShowSample(shown);
                            if (show) show(*screen, shown);
                            return screen;
                          }});
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
