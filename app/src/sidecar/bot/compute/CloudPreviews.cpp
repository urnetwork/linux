// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include "sidecar/bot/compute/ComputePreviews.hpp"

#include <string>
#include <utility>

#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/compute/CloudMachinesScreen.hpp"
#include "sidecar/bot/compute/CloudSetupScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using Read = urnet::SidecarReadState;

Read ReadOf(const std::string& state = "content") { return SampleRead<Read>(state); }

urnet::SidecarCloudMachine CloudMachineOf(const std::string& state) {
  urnet::SidecarCloudMachine machine;
  machine.key = "c1";
  machine.cloud_id = urnet::SidecarCloudGoogle;
  machine.account_name = "acme-agents-prod";
  machine.region_id = "europe-west4";
  machine.kind_id = urnet::SidecarCloudKindIndexerEnclave;
  machine.size_id = "cpu-4";
  machine.disk_byte_count = int64_t{100} << 30;
  machine.confidential_id = "tdx";
  machine.state_id = state;
  machine.holds_store = true;
  machine.monthly_micros = 187'400'000;
  return machine;
}

urnet::SidecarCloudSetupSnapshot CloudSetupOf(const std::string& step) {
  urnet::SidecarCloudSetupSnapshot sample;
  sample.version = 1;
  sample.read = sample.regions_read = sample.price_read = ReadOf();
  sample.step_id = step;
  sample.can_go_back = step != urnet::SidecarCloudSetupCloud;
  const auto kind = [](const char* id) {
    urnet::SidecarCloudKind made;
    made.id = id;
    return made;
  };
  urnet::SidecarCloudOffer google;
  google.cloud_id = urnet::SidecarCloudGoogle;
  google.kinds = urnet::SidecarCloudKindList{kind(urnet::SidecarCloudKindIndexer),
                                             kind(urnet::SidecarCloudKindIndexerEnclave),
                                             kind(urnet::SidecarCloudKindAgentsEnclave)};
  google.size_ids = urnet::StringList{"cpu-2", "cpu-4", "cpu-8"};
  urnet::SidecarCloudOffer amazon = google;
  amazon.cloud_id = urnet::SidecarCloudAmazon;
  sample.offers = urnet::SidecarCloudOfferList{google, amazon};
  auto& choice = sample.choice.emplace();
  choice.cloud_id = urnet::SidecarCloudGoogle;
  choice.kind_id = urnet::SidecarCloudKindIndexerEnclave;
  choice.store_on = sample.can_hold_store = sample.can_sign_in = true;
  choice.region_id = "europe-west4";
  choice.size_id = "cpu-4";
  choice.disk_gib = 100;
  if (step == urnet::SidecarCloudSetupPlace) {
    sample.account_name = "acme-agents-prod";
    auto& price = sample.price.emplace();
    price.version = 1;
    price.monthly_micros = 187'400'000;
    price.confidential_id = "tdx";
    urnet::SidecarCloudRegion region;
    region.id = choice.region_id;
    region.hour_nano_usd = 24 * kCent;
    region.round_trip_micros = 23'400;
    sample.regions = urnet::SidecarCloudRegionList{region};
  }
  if (step != urnet::SidecarCloudSetupMaking) return sample;
  sample.act_id = urnet::SidecarCloudSetupActCreate;
  sample.machine = CloudMachineOf(urnet::SidecarCloudMachineCreating);
  sample.waits_for_approval = true;
  sample.makes = urnet::SidecarCloudMakeList{
      {urnet::SidecarCloudMakeInvite, urnet::SidecarCloudMakeDone},
      {urnet::SidecarCloudMakeCreate, urnet::SidecarCloudMakeDone},
      {urnet::SidecarCloudMakeBoot, urnet::SidecarCloudMakeDone},
      {urnet::SidecarCloudMakeEnroll, urnet::SidecarCloudMakeDone},
      {urnet::SidecarCloudMakeEvidence, urnet::SidecarCloudMakeDone},
      {urnet::SidecarCloudMakeAdmit, urnet::SidecarCloudMakeCurrent},
      {urnet::SidecarCloudMakeDesignate, urnet::SidecarCloudMakeWaiting}};
  return sample;
}

urnet::SidecarCloudMachinesSnapshot CloudMachinesOf() {
  urnet::SidecarCloudMachinesSnapshot sample;
  sample.version = 1;
  sample.read = sample.machine_read = sample.price_read = ReadOf();
  auto machine = CloudMachineOf(urnet::SidecarCloudMachineRunning);
  auto making = CloudMachineOf(urnet::SidecarCloudMachineCreating);
  making.key = "c2";
  making.cloud_id = urnet::SidecarCloudAmazon;
  making.kind_id = urnet::SidecarCloudKindIndexer;
  making.region_id = "us-east-2";
  sample.machines = urnet::SidecarCloudMachineList{machine, making};
  sample.machine = machine;
  sample.machine_key = machine.key;
  sample.size_ids = urnet::StringList{"cpu-2", "cpu-4", "cpu-8"};
  sample.size_id = "cpu-8";
  sample.disk_gib = 100;
  auto& price = sample.price.emplace();
  price.version = 1;
  price.monthly_micros = 341'900'000;
  sample.can_resize = true;
  return sample;
}

// A machine that the app was making as it closed: as the page opens, once its cloud wants a
// sign-in first, after a sign-in to another project, and once the cloud lets this device in no
// more.
urnet::SidecarCloudMachinesSnapshot UnfinishedOf(const std::string& error) {
  urnet::SidecarCloudMachinesSnapshot sample = CloudMachinesOf();
  auto left = CloudMachineOf(urnet::SidecarCloudMachineFailed);
  left.key = "c3";
  left.is_unfinished = true;
  sample.machines->insert(sample.machines->begin(), left);
  sample.unfinished_count = 1;
  sample.machine.reset();
  sample.machine_key.clear();
  if (error.empty()) return sample;
  sample.machine = left;
  sample.machine_key = left.key;
  sample.notice_id = urnet::SidecarCloudMachineNoticeRefused;
  sample.notice_error_id = error;
  sample.needs_sign_in = true;
  sample.can_delete_removed = error == urnet::SidecarCloudErrorAccessRemoved;
  return sample;
}

// Two that only a removed device wrote down: in the list, with one of them open.
urnet::SidecarCloudMachinesSnapshot UncheckedOf(bool open) {
  urnet::SidecarCloudMachinesSnapshot sample = CloudMachinesOf();
  auto left = CloudMachineOf(urnet::SidecarCloudMachineFailed);
  left.key = "c4";
  left.is_unchecked = true;
  left.by_device_name = "an-old-laptop";
  left.console_url = "https://console.cloud.example/";
  auto gone = left;
  gone.key = "c5";
  gone.by_device_name.clear();
  gone.by_device_removed = true;
  gone.console_url.clear();
  sample.machines->push_back(left);
  sample.machines->push_back(gone);
  sample.unchecked_count = 2;
  sample.machine.reset();
  sample.machine_key.clear();
  if (!open) return sample;
  sample.machine = left;
  sample.machine_key = left.key;
  return sample;
}

// What a machine has at its cloud, and what of it a delete left there.
urnet::SidecarCloudPartList PartsOf(bool left) {
  const char* state = left ? urnet::SidecarCloudPartMaybe : urnet::SidecarCloudPartThere;
  urnet::SidecarCloudPartList parts;
  parts.push_back({urnet::SidecarCloudPartVm, "ur-7f3a", state, true, {}});
  parts.push_back({urnet::SidecarCloudPartDisk, "ur-7f3a-data", state, true,
                   left ? "https://console.cloud.example/" : ""});
  parts.push_back({urnet::SidecarCloudPartNetwork, "ur", state, false, {}});
  if (left) parts.erase(parts.begin());
  return parts;
}

// Open, after a delete that left something, and with what an unfinished one can still take.
urnet::SidecarCloudMachinesSnapshot PartedOf(bool left) {
  urnet::SidecarCloudMachinesSnapshot sample = CloudMachinesOf();
  if (!left) {
    sample.machine->parts = PartsOf(false);
    return sample;
  }
  sample.machine.reset();
  sample.machine_key.clear();
  sample.left = PartsOf(true);
  sample.left_cloud_id = urnet::SidecarCloudGoogle;
  sample.left_indexer = true;
  return sample;
}

}  // namespace

void AddCloudPreviews(Areas& areas) {
  using Setup = urnet::SidecarCloudSetupSnapshot;
  const auto setup = [&areas](const char* name, const char* step) {
    AddPage<CloudSetupScreen, Setup>(areas, name, Section::Account,
                                     [step] { return CloudSetupOf(step); });
  };
  setup("compute-cloud", urnet::SidecarCloudSetupCloud);
  setup("compute-cloud-account", urnet::SidecarCloudSetupAccount);
  setup("compute-cloud-kind", urnet::SidecarCloudSetupKind);
  setup("compute-cloud-place", urnet::SidecarCloudSetupPlace);
  setup("compute-cloud-making", urnet::SidecarCloudSetupMaking);
  // Google ended the sign-in in the middle of a making, and its page as it is open again
  const auto ended = [&areas](const char* name, bool open) {
    AddPage<CloudSetupScreen, Setup>(areas, name, Section::Account, [open] {
      Setup sample = CloudSetupOf(urnet::SidecarCloudSetupMaking);
      sample.waits_for_approval = false;
      sample.machine->state_id = urnet::SidecarCloudMachineFailed;
      sample.machine->error_id = urnet::SidecarCloudErrorSignInEnded;
      sample.makes->at(5).state_id = urnet::SidecarCloudMakeFailed;
      sample.can_try_again = sample.signs_in_first = true;
      sample.act_id = open ? urnet::SidecarCloudSetupActSignIn : "";
      if (open) sample.sign_in_page_id = urnet::SidecarSignInPageOpened;
      return sample;
    });
  };
  ended("compute-cloud-sign-in-ended", false);
  ended("compute-cloud-sign-in-again", true);
  AddPage<CloudMachinesScreen, urnet::SidecarCloudMachinesSnapshot>(
      areas, "compute-cloud-machines", Section::Account, CloudMachinesOf);
  AddPage<CloudMachinesScreen, urnet::SidecarCloudMachinesSnapshot>(
      areas, "compute-cloud-parts", Section::Account, [] { return PartedOf(false); });
  AddPage<CloudMachinesScreen, urnet::SidecarCloudMachinesSnapshot>(
      areas, "compute-cloud-emptied", Section::Account, [] {
        auto sample = PartedOf(true);
        sample.machine = CloudMachineOf(urnet::SidecarCloudMachineEmptied);
        sample.machine_key = sample.machine->key;
        sample.machine->parts = std::exchange(sample.left, std::nullopt);
        sample.left_cloud_id.clear();
        sample.can_finish_delete = sample.finish_signs_in = true;
        return sample;
      });
  AddPage<CloudMachinesScreen, urnet::SidecarCloudMachinesSnapshot>(
      areas, "compute-cloud-left", Section::Account, [] { return PartedOf(true); });
  // a test version makes no machine, and the link of AWS's page handed in by hand
  AddPage<CloudSetupScreen, Setup>(areas, "compute-cloud-test-version", Section::Account, [] {
    Setup sample = CloudSetupOf(urnet::SidecarCloudSetupPlace);
    sample.missing_id = urnet::SidecarCloudMissingTestVersion;
    return sample;
  });
  AddPage<CloudSetupScreen, Setup>(areas, "compute-cloud-link", Section::Account, [] {
    Setup sample = CloudSetupOf(urnet::SidecarCloudSetupMaking);
    sample.choice->cloud_id = urnet::SidecarCloudAmazon;
    sample.waits_for_approval = false;
    sample.waits_for_console = sample.can_paste_link = true;
    return sample;
  });
  AddPage<CloudMachinesScreen, urnet::SidecarCloudMachinesSnapshot>(
      areas, "compute-cloud-unchecked", Section::Account, [] { return UncheckedOf(false); });
  AddPage<CloudMachinesScreen, urnet::SidecarCloudMachinesSnapshot>(
      areas, "compute-cloud-unchecked-open", Section::Account, [] { return UncheckedOf(true); });
  const auto unfinished = [&areas](const char* name, const char* error) {
    AddPage<CloudMachinesScreen, urnet::SidecarCloudMachinesSnapshot>(
        areas, name, Section::Account, [error] { return UnfinishedOf(error); });
  };
  unfinished("compute-cloud-unfinished", "");
  unfinished("compute-cloud-unfinished-sign-in", urnet::SidecarCloudErrorSignIn);
  unfinished("compute-cloud-unfinished-ended", urnet::SidecarCloudErrorSignInEnded);
  unfinished("compute-cloud-unfinished-other", urnet::SidecarCloudErrorOtherAccount);
  unfinished("compute-cloud-unfinished-removed", urnet::SidecarCloudErrorAccessRemoved);
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
