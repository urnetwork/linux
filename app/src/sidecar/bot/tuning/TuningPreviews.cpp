// No measure in them was ever taken: the figures are invented.
// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include "sidecar/bot/tuning/TuningPreviews.hpp"

#include <functional>
#include <string>
#include <utility>

#include "sidecar/Page.hpp"
#include "sidecar/bot/tuning/ModelTuningScreen.hpp"
#include "sidecar/bot/tuning/TuningScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using ListSnapshot = urnet::SidecarTuningSnapshot;
using ModelSnapshot = urnet::SidecarModelTuningSnapshot;

constexpr int64_t kDollar = 1'000'000'000;
constexpr const char* kDay = "2026-12-20";

urnet::SidecarTuningRow RowOf(const char* key, const char* group, const char* name,
                              const char* state) {
  urnet::SidecarTuningRow row;
  row.key = key;
  row.version = 1;
  row.group_key = group;
  row.group_id = group;
  row.name = name;
  row.state = state;
  return row;
}

ListSnapshot ListOf() {
  ListSnapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.runs_here = true;
  auto running = RowOf("a", urnet::SidecarTuningGroupActive, "Fast Model", "running");
  running.runs = 84;
  running.likely_all = 300;
  auto yours = RowOf("b", urnet::SidecarTuningGroupYours, "Large Model", "ready");
  yours.in_use_day = kDay;
  auto plan = RowOf("c", urnet::SidecarTuningGroupPlan, "Model of a plan", "better");
  plan.plan_name = "Example Plan";
  auto key = RowOf("d", urnet::SidecarTuningGroupKey, "my-model", "paused");
  key.provider_name = "Work";
  key.pause_id = "key_limit";
  auto local = RowOf("e", urnet::SidecarTuningGroupComputer, "Small Model", "ready");
  auto cannot = RowOf("f", urnet::SidecarTuningGroupCannot, "Model without tools", "cannot");
  cannot.why_not_id = urnet::SidecarTuningWhyNotTools;
  const urnet::SidecarTuningRowList rows = {running, yours, plan, key, local, cannot};
  urnet::SidecarTuningGroupList groups;
  for (const auto& row : rows) {
    urnet::SidecarTuningGroup group;
    group.key = row.group_key;
    group.group_id = row.group_id;
    group.plan_name = row.plan_name;
    group.count = 3;
    groups.push_back(group);
  }
  sample.groups = groups;
  SampleRows(sample.list, sample.rows, rows);
  return sample;
}

urnet::SidecarTuningSettingList SettingsOf() {
  urnet::SidecarTuningSetting effort, guards, later;
  effort.name = "effort";
  effort.effort = "high";
  guards.name = "guards";
  guards.on = true;
  later.name = "of_a_later_core";
  later.on = true;
  return {effort, guards, later};
}

ModelSnapshot ModelOf(const char* state) {
  ModelSnapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.name = "Fast Model";
  sample.full_name = "example/fast-model";
  sample.state = state;
  sample.pays = urnet::SidecarTuningPaysKey;
  sample.can_open_start = true;
  return sample;
}

urnet::SidecarTuningProgress ProgressOf(int64_t used, int64_t limit) {
  urnet::SidecarTuningProgress progress;
  progress.runs = 84;
  progress.likely_runs = 216;
  progress.likely_seconds = 5400;
  progress.charged = true;
  progress.used = used;
  progress.limit = limit;
  progress.likely_nano_usd = 10 * kDollar;
  progress.most_nano_usd = 32 * kDollar;
  return progress;
}

ModelSnapshot FoundOf() {
  ModelSnapshot sample = ModelOf(urnet::SidecarTuningBetter);
  sample.tuning_id = "t1";
  urnet::SidecarTuningResult result;
  result.tuning_id = "t1";
  result.verdict = urnet::SidecarTuningBetter;
  result.settings = SettingsOf();
  result.runs = 120;
  result.solved = 91;
  result.by_before = 84;
  result.has_change = true;
  result.cost_percent = -25;
  result.time_percent = 13;
  urnet::SidecarTuningCareful careful;
  careful.runs = 20;
  careful.solved = 17;
  careful.by_before = 19;
  result.careful = careful;
  result.careful_lost = true;
  result.careful_is_rough = true;
  result.can_use = true;
  result.can_send = true;
  sample.can_forget = true;
  sample.result = result;
  return sample;
}

urnet::SidecarTuningSend SendOf() {
  urnet::SidecarTuningSend send;
  send.read = SampleRead<urnet::SidecarReadState>("content");
  send.tuning_id = "t1";
  send.file_name = "tuning-result.json";
  send.file_text = "{\n  \"model\": \"fast-model\",\n  \"runs\": [\n";
  for (int run = 1; run <= 120; ++run)
    send.file_text += "    {\"task\": " + std::to_string(run) + ", \"solved\": true},\n";
  send.file_text += "  ]\n}\n";
  send.digest = "d1";
  send.message = "The result of a tuning is attached.";
  send.own_name = "my-model";
  send.can_send = true;
  return send;
}

}  // namespace

void AddTuningPreviews(Areas& areas) {
  const auto list = [&](const char* name, std::function<void(ListSnapshot&)> change = {}) {
    ListSnapshot sample = ListOf();
    if (change) change(sample);
    areas.AddPreview(name, {Section::Bot, {}, MakesSample<TuningScreen>(std::move(sample))});
  };
  const auto model = [&](const char* name, ModelSnapshot sample) {
    areas.AddPreview(name, {Section::Bot, {}, MakesSample<ModelTuningScreen>(std::move(sample))});
  };
  list("bot-tuning");
  list("bot-tuning-elsewhere", [](ListSnapshot& sample) { sample.runs_here = false; });
  const auto elsewhere = [](ListSnapshot& sample) {
    urnet::SidecarTuningDevice studio, laptop;
    studio.key = "studio";
    studio.name = "studio";
    laptop.key = "laptop";
    laptop.status = urnet::SidecarHarnessNotAnswering;
    sample.devices = urnet::SidecarTuningDeviceList{studio, laptop};
  };
  list("bot-tuning-devices", elsewhere);
  list("bot-tuning-device", [&](ListSnapshot& sample) {
    elsewhere(sample);
    sample.device_key = sample.device_name = "studio";
    sample.unreachable = true;
  });
  list("bot-tuning-device-old", [&](ListSnapshot& sample) {
    elsewhere(sample);
    sample.device_key = sample.device_name = "studio";
    sample.read = SampleRead<urnet::SidecarReadState>("unavailable");
    sample.read->error_id = urnet::SidecarTuningOldDevice;
  });
  list("bot-tuning-search", [](ListSnapshot& sample) {
    sample.query = "large";
    sample.no_match = true;
    sample.groups.reset();
    SampleRows(sample.list, sample.rows, urnet::SidecarTuningRowList{});
  });

  model("bot-tuning-model", ModelOf(urnet::SidecarTuningReady));
  auto running = ModelOf(urnet::SidecarTuningRunning);
  running.tuning_id = "t1";
  running.progress = ProgressOf(4 * kDollar + kDollar / 10, 25 * kDollar);
  running.can_open_start = false;
  model("bot-tuning-running", running);
  auto limit = ModelOf(urnet::SidecarTuningPaused);
  limit.tuning_id = "t1";
  limit.progress = ProgressOf(25 * kDollar, 25 * kDollar);
  limit.pause_id = "limit";
  limit.can_go_on = limit.needs_limit = true;
  limit.go_on_limit_text = "50";
  limit.can_open_start = false;
  model("bot-tuning-limit", limit);
  auto there = limit;
  there.device_key = there.device_name = "studio";
  there.needs_limit = false;
  there.pause_id = "computer";
  there.failed_act = urnet::SidecarTuningActGoOn;
  there.failed_reason = urnet::SidecarTuningUnreachable;
  model("bot-tuning-model-device", there);
  model("bot-tuning-better", FoundOf());
  auto used = FoundOf();
  urnet::SidecarTuningInUse inUse;
  inUse.tuning_id = "t1";
  inUse.measured_day = kDay;
  inUse.settings = SettingsOf();
  used.in_use = inUse;
  used.result->can_send = false;
  used.result->sent_day = kDay;
  model("bot-tuning-used", used);

  auto start = ModelOf(urnet::SidecarTuningReady);
  urnet::SidecarTuningStart form;
  form.read = SampleRead<urnet::SidecarReadState>("content");
  form.charged = form.guess = form.can_start = true;
  form.likely_runs = 300;
  form.most_runs = 900;
  form.likely_nano_usd = 14 * kDollar;
  form.most_nano_usd = 41 * kDollar;
  form.likely_seconds = 5400;
  form.limit_text = "25";
  start.start = form;
  model("bot-tuning-start", start);
  auto startThere = start;
  startThere.device_key = startThere.device_name = "studio";
  startThere.pays = urnet::SidecarTuningPaysComputer;
  model("bot-tuning-start-device", startThere);
  start.failed_act = urnet::SidecarTuningActBegin;
  start.failed_reason = urnet::SidecarTuningLimitInvalid;
  model("bot-tuning-start-limit", start);

  auto send = FoundOf();
  send.send = SendOf();
  model("bot-tuning-send", send);
  send.send->text = "This may help others.";
  send.send->asks_secret = true;
  model("bot-tuning-send-secret", send);
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
