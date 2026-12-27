// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include "sidecar/bot/compute/ComputePreviews.hpp"

#include <string>
#include <utility>

#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/compute/AgentSettingsScreen.hpp"
#include "sidecar/bot/compute/AmplifiersScreen.hpp"
#include "sidecar/bot/compute/ModelSettingsScreen.hpp"
#include "sidecar/bot/compute/PickerScreen.hpp"
#include "sidecar/bot/compute/ProvidersScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using Read = urnet::SidecarReadState;
constexpr int64_t kDay = 86'400'000;

Read ReadOf(const std::string& state = "content") { return SampleRead<Read>(state); }

urnet::SidecarModelRow ModelOf(const std::string& name, const std::string& provider,
                               int64_t inputNanoUsd, int64_t outputNanoUsd) {
  urnet::SidecarModelRow row;
  row.key = "model:" + name;
  row.version = 1;
  row.revision = "1";
  row.group = row.tier_id = urnet::SidecarModelTierNotPrivate;
  row.name = name;
  row.provider = provider;
  row.provider_name = provider;
  row.label_signed = true;
  row.input_nano_usd_per_million = inputNanoUsd;
  row.output_nano_usd_per_million = outputNanoUsd;
  row.can_pick = true;
  row.tag = urnet::SidecarModelTag{};
  row.tag->state = urnet::SidecarModelTagMeasured;
  row.tag->text = "20×";
  return row;
}

urnet::SidecarModelPickerSnapshot PickerOf() {
  urnet::SidecarModelPickerSnapshot sample;
  sample.version = 1;
  sample.use = urnet::SidecarModelUsePersonal;
  sample.task = urnet::SidecarModelTaskBuild;
  sample.read = ReadOf();
  sample.settings_read = ReadOf();
  sample.tiers_off_count = 1;
  auto pair = ModelOf("qwen3-coder-30b", "Tinfoil", 24 * kCent, 96 * kCent);
  pair.key = "pair:qwen-opus";
  pair.name = "qwen3-coder-30b + claude-opus-4.8";
  pair.worker = "qwen3-coder-30b";
  pair.mentor = "claude-opus-4.8";
  pair.why_id = urnet::SidecarModelWhyBest;
  pair.price = "$0.31 / $1.40";
  auto own = ModelOf("gpt-5.5-codex", "ChatGPT", 0, 0);
  own.key = "plan:chatgpt:gpt-5.5-codex";
  own.own = true;
  own.price = "Your ChatGPT plan";
  auto local = ModelOf("qwen3-4b-instruct-q4", "", 0, 0);
  local.key = "local:qwen3-4b";
  local.group = local.tier_id = urnet::SidecarModelTierEnterprise;
  local.local = local.free = true;
  local.on_device = urnet::SidecarModelLocal{};
  local.on_device->state = urnet::SidecarModelFileAbsent;
  local.on_device->byte_count = 2'620'000'000;
  local.on_device->min_memory_byte_count = 6'000'000'000;
  local.on_device->tokens_per_second = 42;
  local.on_device->rate_device = "ThinkPad X1";
  sample.recommended = urnet::SidecarModelRowList{pair, own, local};
  auto opus = ModelOf("claude-opus-4.8", "Anthropic", 5 * kDollar, 25 * kDollar);
  opus.picked = true;
  sample.pick_key = opus.key;
  sample.pick_name = opus.name;
  auto deep = ModelOf("deepseek-v4.1-flash", "NEAR AI", 14 * kCent, 28 * kCent);
  deep.group = deep.tier_id = urnet::SidecarModelTierEnterprise;
  auto refused =
      ModelOf("grok-4.3-long-context-with-a-name-that-goes-on", "xAI", 3 * kDollar, 15 * kDollar);
  refused.can_pick = false;
  refused.reason = "Your network allows only models in a TEE.";
  SampleRows(sample.list, sample.rows, urnet::SidecarModelRowList{deep, opus, refused});
  sample.hidden_count = 12;
  return sample;
}

urnet::SidecarModelPickerSnapshot ConfirmOf() {
  urnet::SidecarModelPickerSnapshot sample = PickerOf();
  auto& confirm = sample.confirm.emplace();
  confirm.key = "pair:qwen-opus";
  confirm.revision = "1";
  confirm.name = "qwen3-coder-30b + claude-opus-4.8";
  confirm.price = "$0.31 / $1.40";
  // of a pair the lower one
  confirm.tier_id = urnet::SidecarModelTierNotPrivate;
  urnet::SidecarModelMember worker;
  worker.name = worker.full_name = "qwen3-coder-30b";
  worker.provider = worker.provider_name = "Tinfoil";
  worker.tier_id = urnet::SidecarModelTierEnterprise;
  worker.label_signed = true;
  worker.disclosure = "Runs in a TEE that this device checked. Tinfoil can’t read what you send.";
  worker.harness = "claude";
  urnet::SidecarModelMember mentor = worker;
  mentor.name = mentor.full_name = "claude-opus-4.8";
  mentor.provider = mentor.provider_name = "Anthropic";
  mentor.tier_id = urnet::SidecarModelTierNotPrivate;
  mentor.disclosure =
      "Anthropic sees what is sent to it, keeps it for up to 30 days, and doesn’t train on it.";
  confirm.members = urnet::SidecarModelMemberList{worker, mentor};
  return sample;
}

urnet::SidecarModelPickRow PickOf(const std::string& task, const std::string& worker,
                                  const std::string& mentor = {}) {
  urnet::SidecarModelPickRow pick;
  pick.task = task;
  pick.uses = "own";
  pick.key = "model:" + worker;
  pick.tier_id = mentor.empty() ? urnet::SidecarModelTierEnterprise
                                : urnet::SidecarModelTierNotPrivate;
  pick.worker = worker;
  pick.mentor = mentor;
  return pick;
}

urnet::SidecarModelSettingsSnapshot ModelSettingsOf() {
  urnet::SidecarModelSettingsSnapshot sample = ExitsOf();
  sample.exits_page.reset();
  sample.version = 1;
  sample.read = ReadOf();
  sample.models_read = ReadOf();
  sample.can_change = true;
  sample.picks = urnet::SidecarModelPickRowList{
      PickOf("chat", "deepseek-v4.1-flash"), PickOf(urnet::SidecarModelTaskBuild, "qwen3-coder-30b", "claude-opus-4.8"),
      PickOf("research", "gpt-5.5")};
  auto& fallback = sample.default_model.emplace();
  fallback.name = "claude-opus-4.8";
  fallback.key = "model:claude-opus-4.8";
  fallback.effort = "high";
  fallback.efforts = urnet::StringList{"low", "medium", "high"};
  sample.can_set_cache = true;
  sample.cache_longer = "off";
  urnet::SidecarModelCacheRow cached;
  cached.name = "claude-opus-4.8";
  cached.cached_basis_points = 8240;
  sample.cache_rows = urnet::SidecarModelCacheRowList{cached};
  sample.search_engine = urnet::SidecarModelSearchEngineAuto;
  sample.search_engines = urnet::SidecarModelSearchEngineRowList{
      {urnet::SidecarModelSearchEngineAuto, "", "", ""},
      {urnet::SidecarModelSearchEngineBrave, "Brave", "0.005", ""},
      {urnet::SidecarModelSearchEngineParallel, "Parallel", "0.004", ""}};
  sample.allows_every = true;
  sample.model_count = 48;
  sample.residency = urnet::SidecarModelResidency{};
  sample.residency_saved = sample.residency;
  sample.places = urnet::StringList{"EU", "AT", "BE", "BR", "CA", "CH", "DE", "FR", "JP", "US"};
  sample.unnamed_holders = urnet::StringList{"Targon"};
  sample.no_tee_providers = urnet::StringList{"OpenRouter", "Groq"};
  return sample;
}

// The Team doesn't allow one company, and the other's privacy tier is off: neither can be
// chosen.
urnet::SidecarModelSettingsSnapshot SearchOffOf() {
  urnet::SidecarModelSettingsSnapshot sample = ModelSettingsOf();
  sample.search_engine = "kagi";  // of a newer app
  sample.search_engines->at(1).state_id = urnet::SidecarModelSearchEngineTeamOff;
  sample.search_engines->at(2).state_id = urnet::SidecarModelSearchEngineTierOff;
  sample.search_engines->at(2).tier_id = urnet::SidecarModelTierNotPrivate;
  sample.error_act = urnet::SidecarModelActSearch;
  sample.error_id = urnet::SidecarModelErrorRefused;
  return sample;
}

urnet::SidecarAgentSettingsSnapshot AgentSettingsOf() {
  urnet::SidecarAgentSettingsSnapshot sample;
  sample.version = 1;
  sample.read = sample.digest_read = sample.folders_read = sample.approvals_read = ReadOf();
  sample.can_change = true;
  sample.instructions_byte_count = 912;
  sample.instructions_changed_millis = Now() - 2 * kDay;
  sample.hedge = urnet::SidecarAgentHedgeAuto;
  sample.when_busy = urnet::SidecarAgentWhenBusyAuto;
  sample.default_minutes = 60;
  sample.proposal_cap_minutes = 240;
  sample.notify_first_pass = sample.digest_on = true;
  sample.digest_day = 1;
  sample.digest_hour = 9;
  sample.undo_setting = urnet::SidecarAgentSettingWhenBusy;
  urnet::SidecarAgentFolderRow folder;
  folder.path =
      "/home/sam/Projects/customer-portal/services/very-long-folder-name-for-the-billing-export";
  folder.state = urnet::SidecarAgentFolderReady;
  folder.file_count = 18'420;
  folder.repository_count = 3;
  urnet::SidecarAgentFolderRow indexing = folder;
  indexing.path = "/home/sam/notes";
  indexing.state = urnet::SidecarAgentFolderIndexing;
  indexing.warning = urnet::SidecarAgentFolderPeriodic;
  sample.folders = urnet::SidecarAgentFolderRowList{folder, indexing};
  sample.folder_count = 2;
  urnet::SidecarAgentApprovalRow approval;
  approval.key = "acme/portal";
  approval.repository = "acme/customer-portal";
  approval.destination = "github.com";
  approval.target = "main";
  approval.practice = "pull";
  approval.standing = true;
  sample.approvals = urnet::SidecarAgentApprovalRowList{approval};
  sample.approval_count = 1;
  return sample;
}

// An agent with no mentor of its own, and one that is suggested.
urnet::SidecarMentorSnapshot MentorOf() {
  urnet::SidecarMentorSnapshot sample;
  sample.version = 1;
  sample.read = ReadOf();
  sample.agent = "limiter-fix";
  sample.worker = "qwen3-coder-30b";
  sample.revision = 1;
  sample.default_ = urnet::SidecarMentorNone;
  sample.suggestion.emplace();
  sample.suggestion->model = "claude-opus-4.8";
  sample.suggestion->tag = "19×";
  sample.suggestion->projected = true;
  sample.suggestion->reason = "It is the strongest reviewer of code for what it costs.";
  sample.suggestion->price = "$5 in, $25 out per million tokens";
  sample.review.emplace();
  sample.review->version = 1;
  sample.review->stage = urnet::SidecarReviewStageForm;
  return sample;
}

urnet::SidecarMentorSnapshot MentorTermsOf() {
  urnet::SidecarMentorSnapshot sample = MentorOf();
  sample.terms.emplace();
  sample.terms->model = "claude-opus-4.8";
  sample.terms->price = "$5 in, $25 out per million tokens";
  sample.terms->label = "Company sees it";
  sample.terms->worker_label = "Verified TEE";
  sample.terms->worker_tier_id = urnet::SidecarModelTierEnterprise;
  sample.review->stage = urnet::SidecarReviewStageReview;
  urnet::SidecarReviewAsk ask;
  ask.key = "mentor";
  ask.kind = urnet::SidecarReviewAskMentor;
  ask.disclosure.emplace();
  ask.disclosure->id = "inference:anthropic";
  ask.disclosure->text_version = 1;
  ask.disclosure->label_text = "Company sees it";
  ask.disclosure->summary = "Anthropic reads what the mentor is asked.";
  ask.disclosure->exposed =
      urnet::StringList{"What the agent was asked, and what it did since the mentor last looked",
                        "The lines of the files it changed, and the output of its tests"};
  ask.disclosure->private_ = urnet::StringList{"Your name, your account and your address"};
  sample.review->asks = urnet::SidecarReviewAskList{ask};
  return sample;
}

}  // namespace

urnet::SidecarModelProvidersSnapshot ProvidersOf(bool open) {
  urnet::SidecarModelProvidersSnapshot sample;
  sample.version = 1;
  sample.read = ReadOf();
  sample.can_answer = true;
  urnet::SidecarModelOverrunRow late;
  late.key = "o1";
  late.version = 1;
  late.provider = "saygm";
  late.settle_millis = Now() - 40 * kMinuteMillis;
  late.amount_nano_usd = 2 * kDollar;
  late.overrun_nano_usd = 195 * kCent;
  late.budget = "daily";
  late.agent_name = "build-helper";
  late.model = "deepseek-r2";
  late.asked_model = "deepseek-v4.1-flash";
  urnet::SidecarModelProviderRow asks;
  asks.key = "saygm";
  asks.name = "SayGM";
  asks.state = urnet::SidecarModelProviderInUse;
  asks.question = asks.can_keep = asks.can_stop = true;
  asks.overrun_count = 3;
  asks.overrun_nano_usd = 412 * kCent;
  asks.latest = late;
  urnet::SidecarModelProviderRow stopped;
  stopped.key = "targon";
  stopped.name = "Targon";
  stopped.state = urnet::SidecarModelProviderStopped;
  stopped.can_resume = true;
  stopped.answered_by = "sam@acme.example";
  stopped.answer_millis = Now() - 3 * kDay;
  urnet::SidecarModelProviderRow fine;
  fine.key = "tinfoil";
  fine.name = "Tinfoil";
  fine.state = urnet::SidecarModelProviderInUse;
  sample.rows = urnet::SidecarModelProviderRowList{asks, stopped, fine};
  sample.question_count = sample.stopped_count = 1;
  if (!open) return sample;
  sample.open = asks;
  sample.overruns_read = ReadOf();
  urnet::SidecarModelOverrunRow before = late;
  before.key = "o2";
  before.settle_millis = Now() - kDay;
  before.amount_nano_usd = 42 * kCent;
  before.overrun_nano_usd = 7 * kCent;
  before.budget = "run";
  before.asked_model.clear();
  SampleRows(sample.window, sample.overruns, urnet::SidecarModelOverrunRowList{late, before});
  return sample;
}

urnet::SidecarNoModel NoModelOf() {
  urnet::SidecarNoModel none;
  none.why_id = urnet::SidecarNoModelNoneYet;
  urnet::SidecarNoModelWay download;
  download.way_id = urnet::SidecarNoModelWayDownload;
  download.model = "local:qwen3-4b";
  download.model_name = "Qwen3 4B";
  download.byte_count = 2'620'000'000;
  urnet::SidecarNoModelWay plans;
  plans.way_id = urnet::SidecarNoModelWayPlans;
  urnet::SidecarNoModelWay computer;
  computer.way_id = urnet::SidecarNoModelWayComputer;
  none.ways = urnet::SidecarNoModelWayList{download, plans, computer};
  return none;
}

void AddModelPreviews(Areas& areas) {
  using Picker = urnet::SidecarModelPickerSnapshot;
  using Settings = urnet::SidecarModelSettingsSnapshot;
  using ProviderList = urnet::SidecarModelProvidersSnapshot;
  using Agents = urnet::SidecarAgentSettingsSnapshot;
  AddPage<PickerScreen, Picker>(areas, "compute-models", Section::Bot, PickerOf);
  AddPage<PickerScreen, Picker>(areas, "compute-pick", Section::Bot, ConfirmOf);
  AddPage<PickerScreen, Picker>(areas, "compute-models-no-engine", Section::Bot, [] {
    Picker sample = PickerOf();
    sample.local_none_id = urnet::SidecarModelLocalNoneEngineMissing;
    return sample;
  });
  AddPage<PickerScreen, Picker>(areas, "compute-models-none", Section::Bot, [] {
    Picker sample;
    sample.version = 1;
    sample.use = urnet::SidecarModelUsePersonal;
    sample.read = ReadOf();
    sample.no_model = NoModelOf();
    return sample;
  });
  AddPage<PickerScreen, Picker>(areas, "compute-models-none-rules", Section::Bot, [] {
    Picker sample;
    sample.version = 1;
    sample.use = urnet::SidecarModelUsePersonal;
    sample.read = ReadOf();
    sample.no_model.emplace().why_id = urnet::SidecarNoModelNetworkRules;
    return sample;
  });
  AddPage<PickerScreen, Picker>(areas, "compute-models-unavailable", Section::Bot, [] {
    Picker none;
    none.version = 1;
    none.read = ReadOf("unavailable");
    return none;
  });
  AddPage<ModelSettingsScreen, Settings>(areas, "compute-model-settings", Section::Account,
                                         ModelSettingsOf);
  AddPage<ModelSettingsScreen, Settings>(areas, "compute-model-search-off", Section::Account,
                                         SearchOffOf);
  AddPage<ModelSettingsScreen, Settings>(
      areas, "compute-model-places", Section::Account, ModelSettingsOf,
      [](ModelSettingsScreen& screen, const Settings& sample) { screen.ShowPlaces(sample); });
  AddPage<ProvidersScreen, ProviderList>(areas, "compute-providers", Section::Account,
                                         [] { return ProvidersOf(false); });
  AddPage<ProvidersScreen, ProviderList>(areas, "compute-provider", Section::Account,
                                         [] { return ProvidersOf(true); });
  const auto memory = [](AmplifiersScreen& screen) {
    urnet::SidecarMemorySnapshot sample;
    sample.version = 1;
    // nothing is remembered yet, and it can be turned off all the same
    sample.read = ReadOf("empty");
    sample.enabled = sample.can_act = true;
    screen.ShowSampleMemory(sample);
  };
  AddPage<AmplifiersScreen, urnet::SidecarMentorSnapshot>(
      areas, "compute-amplifiers", Section::Bot, MentorOf,
      [memory](AmplifiersScreen& screen, const auto&) { memory(screen); });
  AddPage<AmplifiersScreen, urnet::SidecarMentorSnapshot>(
      areas, "compute-mentor", Section::Bot, MentorOf,
      [memory](AmplifiersScreen& screen, const auto&) {
        memory(screen);
        // a sheet stands over the window that the page is in
        screen.signal_map().connect([&screen] { screen.ShowSample(MentorTermsOf()); });
      });
  AddPage<AgentSettingsScreen, Agents>(areas, "compute-agent-settings", Section::Account,
                                       AgentSettingsOf);
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
