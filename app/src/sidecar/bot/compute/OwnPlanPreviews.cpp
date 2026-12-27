// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include "sidecar/bot/compute/ComputePreviews.hpp"

#include <string>
#include <utility>

#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/compute/PersonalPlansScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using Read = urnet::SidecarReadState;

Read ReadOf(const std::string& state = "content") { return SampleRead<Read>(state); }

urnet::SidecarPersonalPlansSnapshot PersonalPlansOf() {
  urnet::SidecarPersonalPlansSnapshot sample;
  sample.version = 1;
  sample.read = ReadOf();
  urnet::SidecarPersonalPlanRow chat;
  chat.key = urnet::SidecarPersonalPlanChatGpt;
  chat.name = "ChatGPT";
  chat.company = "OpenAI";
  chat.state = urnet::SidecarPersonalPlanLimited;
  chat.account = "dana@example.com";
  chat.retry_millis = Now() + 40 * kMinuteMillis;
  chat.usage_url = "https://plans.example/usage";
  chat.wait_at_limit = chat.apps_warn = true;
  chat.can_try_again = chat.can_use_another = chat.can_disconnect = true;
  chat.can_set_limit_wait = chat.can_set_background = true;
  urnet::SidecarPersonalPlanAppRow app;
  app.key = app.harness = "codex";
  app.name = "Codex";
  app.allowed = true;
  urnet::SidecarPersonalPlanAppRow other = app;
  other.key = other.harness = "opencode";
  other.name = "OpenCode";
  other.allowed = false;
  chat.apps = urnet::SidecarPersonalPlanAppRowList{app, other};
  urnet::SidecarPersonalPlanRow grok;
  grok.key = urnet::SidecarPersonalPlanGrok;
  grok.name = "Grok";
  grok.company = "xAI";
  grok.state = urnet::SidecarPersonalPlanNotConnected;
  grok.known_account = "dana@example.com";
  grok.can_connect = grok.can_use_another = true;
  sample.plans = urnet::SidecarPersonalPlanRowList{chat, grok};
  return sample;
}

urnet::SidecarPersonalPlansSnapshot PlanStepOf(const std::string& kind) {
  auto sample = PersonalPlansOf();
  auto& step = sample.step.emplace();
  step.revision = "1";
  step.kind = kind;
  step.act = urnet::SidecarPersonalPlanConnect;
  step.plan = urnet::SidecarPersonalPlanGrok;
  step.plan_name = "Grok";
  step.company = "xAI";
  step.address = "https://accounts.example/device";
  step.code = "WDJB-MJHT";
  step.expire_millis = Now() + 15 * kMinuteMillis;
  step.text = "xAI sees everything that is sent to its models with this plan.";
  step.exposed_lines = urnet::StringList{"What you type, and the files an agent reads for it.",
                                         "Your account at xAI, and when you use it."};
  step.private_lines = urnet::StringList{"Your other sessions, and your vault."};
  return sample;
}

}  // namespace

void AddOwnPlanPreviews(Areas& areas) {
  using Personal = urnet::SidecarPersonalPlansSnapshot;
  AddPage<PersonalPlansScreen, Personal>(areas, "compute-own-plans", Section::Account,
                                         PersonalPlansOf);
  AddPage<PersonalPlansScreen, Personal>(areas, "compute-own-background", Section::Account, [] {
    auto sample = PlanStepOf(urnet::SidecarPersonalPlanStepConfirm);
    sample.step->act = urnet::SidecarPersonalPlanBackground;
    return sample;
  });
  AddPage<PersonalPlansScreen, Personal>(areas, "compute-own-disclosure", Section::Account, [] {
    return PlanStepOf(urnet::SidecarPersonalPlanStepDisclosure);
  });
  AddPage<PersonalPlansScreen, Personal>(areas, "compute-own-code", Section::Account, [] {
    return PlanStepOf(urnet::SidecarPersonalPlanStepCode);
  });
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
