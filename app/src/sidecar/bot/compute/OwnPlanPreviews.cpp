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
  sample.read = sample.machines_read = ReadOf();
  urnet::SidecarPersonalPlanRow chat;
  chat.key = urnet::SidecarPersonalPlanChatGpt;
  chat.name = "ChatGPT";
  chat.company = "OpenAI";
  chat.state = urnet::SidecarPersonalPlanLimited;
  chat.account = "sam@acme.example · Plus";
  chat.reset_millis = Now() + 90 * kMinuteMillis;
  chat.can_replace = chat.can_disconnect = chat.apps_warn = true;
  urnet::SidecarPersonalPlanAppRow app;
  app.key = "a1";
  app.device_name = "ThinkPad X1";
  app.here = app.allowed = true;
  app.harness = "codex";
  app.name = "Codex";
  urnet::SidecarPersonalPlanAppRow other = app;
  other.key = "a2";
  other.device_name.clear();
  other.here = other.allowed = false;
  other.name = "OpenCode";
  chat.apps = urnet::SidecarPersonalPlanAppRowList{app, other};
  urnet::SidecarPersonalPlanRow grok;
  grok.key = urnet::SidecarPersonalPlanGrok;
  grok.name = "Grok";
  grok.company = "xAI";
  grok.state = urnet::SidecarPersonalPlanNotConnected;
  grok.can_connect = true;
  urnet::SidecarPersonalPlanRow google;
  google.key = urnet::SidecarPersonalPlanGoogle;
  google.name = "Google AI";
  google.company = "Google";
  google.state = urnet::SidecarPersonalPlanNotConnected;
  google.can_connect = true;
  sample.plans = urnet::SidecarPersonalPlanRowList{chat, grok, google};
  return sample;
}

urnet::SidecarPersonalPlansSnapshot PlanMachinesOf() {
  auto sample = PersonalPlansOf();
  sample.machines_open = true;
  urnet::SidecarPlanMachineRow here;
  here.key = "m1";
  here.name = "ThinkPad X1";
  here.local = true;
  here.state = urnet::SidecarPlanMachineSignedIn;
  here.version = "1.5.2";
  here.account = "sam@acme.example";
  here.plan = "Google AI Pro";
  here.can_disconnect = here.can_set_sandbox = here.sandbox = here.credits = true;
  here.models = urnet::StringList{"Gemini 3.5 Pro", "Gemini 3.5 Flash", "Claude Opus 4.8"};
  urnet::SidecarPlanMachineRow missing;
  missing.key = "m2";
  missing.name = "office-mini";
  missing.state = urnet::SidecarPlanMachineNotFound;
  urnet::SidecarPlanMachineRow enclave;
  enclave.key = "m3";
  enclave.name = "build-box";
  enclave.enclave = true;
  enclave.state = urnet::SidecarPlanMachineSignedOut;
  enclave.can_sign_in = true;
  sample.machines = urnet::SidecarPlanMachineRowList{here, missing, enclave};
  sample.machine_count = 3;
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
  AddPage<PersonalPlansScreen, Personal>(areas, "compute-own-machines", Section::Account,
                                         PlanMachinesOf);
  AddPage<PersonalPlansScreen, Personal>(areas, "compute-own-disclosure", Section::Account, [] {
    return PlanStepOf(urnet::SidecarPersonalPlanStepDisclosure);
  });
  AddPage<PersonalPlansScreen, Personal>(areas, "compute-own-code", Section::Account, [] {
    return PlanStepOf(urnet::SidecarPersonalPlanStepCode);
  });
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
