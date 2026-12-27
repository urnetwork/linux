// The person's own provider keys, with a key in none of the pictures: its field is empty.
// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include <string>
#include <utility>

#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/compute/ComputePreviews.hpp"
#include "sidecar/bot/compute/PersonalPlansScreen.hpp"
#include "sidecar/bot/compute/ProviderKeyScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarProviderKeysSnapshot;
using Step = urnet::SidecarProviderKeyStep;
using KeyRow = urnet::SidecarProviderKeyRow;
using ModelRow = urnet::SidecarProviderKeyModelRow;

constexpr const char* kProviders[][2] = {{"anthropic", "Anthropic"},
                                         {"openai", "OpenAI"},
                                         {"google", "Google"},
                                         {"xai", "xAI"},
                                         {"openrouter", "OpenRouter"}};

KeyRow Connected(const char* key, const char* name) {
  KeyRow row;
  row.key = row.provider = key;
  row.name = name;
  row.state = urnet::SidecarProviderKeyActive;
  row.revision = "4";
  row.limit_nano_usd = 20 * kDollar;
  row.spent_known = true;
  row.spent_nano_usd = 4 * kDollar + 10 * kCent;
  row.key_page_url = "https://keys.example/";
  row.can_replace = row.can_remove = row.can_choose = row.can_check = true;
  return row;
}

Snapshot KeysOf() {
  Snapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.can_add_address = true;
  sample.address_max_count = 8;
  sample.model_max_count = 64;
  urnet::SidecarProviderKeyRowList keys;
  for (const auto& provider : kProviders) {
    KeyRow row;
    row.key = row.provider = provider[0];
    row.name = provider[1];
    row.state = urnet::SidecarProviderKeyNotConnected;
    row.can_connect = true;
    keys.push_back(std::move(row));
  }
  keys[0] = Connected("anthropic", "Anthropic");
  keys[1] = Connected("openai", "OpenAI");
  keys[1].state = urnet::SidecarProviderKeyRefused;
  keys[1].notices = urnet::StringList{urnet::SidecarProviderKeyNoticeRefused};
  keys[1].asks_count = 1;
  keys[1].spent_known = false;
  auto lab = Connected("lab", "lab");
  lab.provider = urnet::SidecarProviderKeyCustom;
  lab.address = "https://models.example.com/v1";
  lab.no_limit = true;
  keys.push_back(std::move(lab));
  sample.keys = std::move(keys);
  return sample;
}

ModelRow Model(const char* id, const char* title, int64_t in, int64_t out) {
  ModelRow model;
  model.key = id;
  model.title = title;
  model.window_token_count = 200'000;
  model.price_known = in > 0;
  model.input_nano_usd = in;
  model.output_nano_usd = out;
  model.chosen = model.can_choose = true;
  return model;
}

urnet::SidecarProviderKeyModelRowList Models() {
  auto small = Model("m2", "Claude Haiku 4.5", 1 * kDollar, 5 * kDollar);
  auto unknown = Model("m3", "Claude Preview", 0, 0);
  return {Model("m1", "Claude Opus 4.8", 5 * kDollar, 25 * kDollar), small, unknown};
}

// A key's page; `asks` with everything that one can ask at once.
Snapshot KeyPageOf(bool asks) {
  auto sample = KeysOf();
  auto& page = sample.page.emplace();
  KeyRow row = Connected("anthropic", "Anthropic");
  row.unsettled_nano_usd = 35 * kCent;
  if (asks) {
    row.notices = urnet::StringList{
        urnet::SidecarProviderKeyNoticeTypeAgain, urnet::SidecarProviderKeyNoticeChoices,
        urnet::SidecarProviderKeyNoticeFormer, urnet::SidecarProviderKeyNoticeUnchecked,
        urnet::SidecarProviderKeyNoticeUnpriced};
    row.asks_count = 3;
    row.state = urnet::SidecarProviderKeyTypeAgain;
    row.unconfirmed_limit_nano_usd = 200 * kDollar;
    row.unconfirmed_model_count = 12;
    row.spent_known = false;
  }
  page.row = row;
  page.models = Models();
  urnet::SidecarProviderKeyAppRow claude;
  claude.key = "a1";
  claude.device_name = "ThinkPad X1";
  claude.here = claude.can_allow = true;
  claude.harness = "claude-code";
  claude.name = "Claude Code";
  urnet::SidecarProviderKeyAppRow codex = claude;
  codex.key = "a2";
  codex.device_name = "office-mini";
  codex.here = codex.can_allow = false;
  codex.allowed = true;
  codex.name = "Codex";
  page.apps = urnet::SidecarProviderKeyAppRowList{claude, codex};
  page.usage_read = SampleRead<urnet::SidecarReadState>("content");
  urnet::SidecarProviderKeyUsageRow use;
  use.key = "u1";
  use.name = "Claude Opus 4.8";
  use.month_nano_usd = 3 * kDollar + 80 * kCent;
  use.month_input_tokens = 412'000;
  use.month_output_tokens = 61'000;
  use.all_time_nano_usd = 11 * kDollar;
  use.all_time_input_tokens = 1'240'000;
  use.all_time_output_tokens = 188'000;
  use.not_reported_call_count = 2;
  page.usage = urnet::SidecarProviderKeyUsageRowList{use};
  return sample;
}

Snapshot StepOf(const char* kind, const std::function<void(Step&)>& more = {}) {
  auto sample = KeysOf();
  auto& step = sample.step.emplace();
  step.revision = "1";
  step.kind = kind;
  step.act = urnet::SidecarProviderKeyActConnect;
  step.provider = "anthropic";
  step.name = "Anthropic";
  if (more) more(step);
  return sample;
}

void Address(Step& step) {
  step.provider = urnet::SidecarProviderKeyCustom;
  step.name.clear();
}

// A provider's answer in German: it is quoted as it came, and never translated.
constexpr const char* kSaid = "Der Schlüssel ist ungültig oder wurde gelöscht.";

}  // namespace

void AddProviderKeyPreviews(Areas& areas) {
  const auto list = [&](const char* name, std::function<Snapshot()> sample) {
    AddPage<PersonalPlansScreen, urnet::SidecarPersonalPlansSnapshot>(
        areas, name, Section::Account,
        [] {
          // the plans are the other previews'
          urnet::SidecarPersonalPlansSnapshot plans;
          plans.version = 1;
          plans.read = SampleRead<urnet::SidecarReadState>("content");
          return plans;
        },
        [sample](PersonalPlansScreen& screen, const urnet::SidecarPersonalPlansSnapshot&) {
          screen.ShowKeysSample(sample());
        });
  };
  const auto step = [&](const char* name, const char* kind, std::function<void(Step&)> more = {}) {
    list(name, [kind, more] { return StepOf(kind, more); });
  };
  list("compute-keys", KeysOf);
  list("compute-keys-removed", [] {
    auto sample = KeysOf();
    sample.removed_name = "Anthropic";
    sample.removed_key_page_url = "https://keys.example/";
    return sample;
  });
  AddPage<ProviderKeyScreen, Snapshot>(areas, "compute-key", Section::Account,
                                       [] { return KeyPageOf(false); });
  AddPage<ProviderKeyScreen, Snapshot>(areas, "compute-key-asks", Section::Account,
                                       [] { return KeyPageOf(true); });
  step("compute-key-address", urnet::SidecarProviderKeyStepAddress, Address);
  step("compute-key-address-refused", urnet::SidecarProviderKeyStepAddress, [](Step& step) {
    Address(step);
    step.address = "http://models.example.com/v1";
    step.error_id = urnet::SidecarProviderKeyErrorAddressHttps;
  });
  step("compute-key-terms", urnet::SidecarProviderKeyStepTerms, [](Step& step) {
    step.text = "Anthropic reads everything that is sent to its models with this key.";
    step.exposed_lines = urnet::StringList{"What you type, and the files an agent reads for it.",
                                           "When you use the key, and from which country."};
    step.private_lines = urnet::StringList{"Your other sessions, and your vault."};
  });
  step("compute-key-field", urnet::SidecarProviderKeyStepKey,
       [](Step& step) { step.key_page_url = "https://keys.example/"; });
  step("compute-key-field-refused", urnet::SidecarProviderKeyStepKey, [](Step& step) {
    step.key_page_url = "https://keys.example/";
    step.needs_workspace = true;
    step.error_id = urnet::SidecarProviderKeyErrorRefused;
    step.provider_text = kSaid;
  });
  step("compute-key-unreachable", urnet::SidecarProviderKeyStepUnreachable);
  const auto choices = [](Step& step) {
    step.list_state = urnet::SidecarProviderKeyListReady;
    step.models = Models();
    step.models->back().chosen = true;
    step.model_count = 14;
    step.more_models = true;
    step.chosen_count = 3;
    step.unpriced_count = 1;
    step.limit_nano_usd = 20 * kDollar;
    step.limit_text = "20";
    step.can_save = true;
  };
  step("compute-key-choices", urnet::SidecarProviderKeyStepChoices, choices);
  step("compute-key-choices-named", urnet::SidecarProviderKeyStepChoices, [](Step& step) {
    step.provider = urnet::SidecarProviderKeyCustom;
    step.name = "lab";
    step.host = "models.example.com";
    step.open = step.no_limit = true;
    step.list_state = urnet::SidecarProviderKeyListNone;
    step.error_id = urnet::SidecarProviderKeyErrorNoModel;
  });
  step("compute-key-warning", urnet::SidecarProviderKeyStepWarning, [](Step& step) {
    step.act = urnet::SidecarProviderKeyActAllow;
    step.text =
        "Claude Code may then spend from this key, up to its monthly limit. What it sends "
        "goes to Anthropic, and Anthropic bills you for it.";
  });
  step("compute-key-remove", urnet::SidecarProviderKeyStepConfirm,
       [](Step& step) { step.act = urnet::SidecarProviderKeyActRemove; });
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
