// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/CloudWords.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/SignInPage.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }
bool Amazon(const std::string& cloud) { return cloud == urnet::SidecarCloudAmazon; }

}  // namespace

std::string CloudName(const std::string& cloud) {
  return Amazon(cloud) ? T_("cloud_aws", "AWS") : T_("cloud_google", "Google Cloud");
}

std::string CloudKindWords(const std::string& kind) {
  if (kind == urnet::SidecarCloudKindAgentsEnclave)
    return T_("cloud_kind_agents_enclave", "An agents’ enclave for you");
  if (kind == urnet::SidecarCloudKindIndexerEnclave)
    return T_("cloud_kind_indexer_enclave", "The network’s indexer enclave");
  return T_("cloud_kind_indexer", "An indexer");
}

std::string CloudSeesWords(const std::string& kind, const std::string& cloud) {
  return kind == urnet::SidecarCloudKindIndexer
             ? Format(T_("cloud_sees_vm",
                         "A standard VM. Like any server you rent, {} can read its memory, "
                         "where its keys for your mail and search live. Its disk holds only "
                         "sealed data."),
                      InSentence(CloudName(cloud)))
             : std::string(T_("cloud_sees_enclave",
                              "A confidential VM. Its memory is encrypted, and your devices "
                              "check its chip’s evidence before they let it in. Its disk holds "
                              "only sealed data."));
}

std::string CloudLabelWords(const std::string& kind, const std::string& cloud,
                            const std::string& confidential) {
  if (kind.empty() || kind == urnet::SidecarCloudKindIndexer) return {};
  if (Amazon(cloud))
    return T_("cloud_region_holder",
              "AP · AWS. AWS and whoever controls this AWS account could "
              "change what the machine boots without your devices detecting it.");
  if (confidential == "tdx")
    return T_("cloud_label_tdx",
              "A1 · Google Cloud. Your devices check everything it "
              "boots.");
  if (confidential == "sev-snp")
    return T_("cloud_label_sev_google",
              "AP · Google Cloud. Your devices check its chip’s "
              "report and its firmware; Google vouches for the "
              "rest of what it boots.");
  return {};
}

std::string CloudBillWords(const std::string& cloud) {
  return Amazon(cloud) ? T_("cloud_aws_bills",
                            "AWS bills you directly, at its own prices. Nothing goes through "
                            "URnetwork.")
                       : T_("cloud_google_bills",
                            "Google Cloud bills you directly, at its own "
                            "prices. Nothing goes through URnetwork.");
}

std::string CloudSignInWords(const std::string& cloud) {
  return Amazon(cloud) ? T_("cloud_aws_sign_in_console",
                            "You sign in to AWS in its own console, never in this app.")
                       : T_("cloud_google_sign_in_stays",
                            "Your Google sign-in stays on this device. URnetwork never sees it.");
}

std::string CloudSizeWords(const std::string& size) {
  constexpr size_t kPrefix = 4;  // "cpu-"
  const bool counts =
      size.rfind("cpu-", 0) == 0 && size.size() > kPrefix &&
      std::all_of(size.begin() + kPrefix, size.end(), [](char c) { return c >= '0' && c <= '9'; });
  return counts ? Format(T_("cloud_size_cpus", "{} vCPU"), size.substr(kPrefix)) : Shown(size);
}

std::string CloudDiskWords(int64_t gib) { return StoredSize(gib * 1'000'000'000); }

std::string CloudMoney(int64_t micros) { return MoneyText(micros * 1000, Money::Balance); }

std::string CloudRegionWords(const urnet::SidecarCloudRegion& region) {
  if (region.hour_nano_usd == 0) return {};
  return JoinFacts(
      {Format(T_("cloud_region_hour", "{} an hour"), MoneyText(region.hour_nano_usd, Money::Price)),
       Format(T_("dns_lookup_latency", "{} ms"), (region.round_trip_micros + 500) / 1000)});
}

std::string CloudTestVersion() {
  return T_("cloud_setup_test_version",
            "This is a test version, which can’t make a machine in a cloud. The released app can.");
}

std::string CloudErrorWords(const std::string& error, const std::string& cloud) {
  if (error == urnet::SidecarCloudErrorLeft)
    return Format(T_("cloud_error_left",
                     "The machine and its disk are deleted and cost nothing now. {} kept some free "
                     "parts. Delete the rest later."),
                  InSentence(CloudName(cloud)));
  if (error == "not_confirmed")
    return T_("cloud_error_not_confirmed", "Your key wasn’t confirmed, so nothing was deleted.");
  if (error == urnet::SidecarCloudErrorNotReleased) return CloudTestVersion();
  if (error == urnet::SidecarCloudErrorUnchecked)
    return T_("cloud_unchecked_title", "Nobody has checked this server");
  if (error == urnet::SidecarCloudErrorNotOffered)
    return T_("cloud_error_not_offered",
              "This isn’t offered there for your "
              "network.");
  if (error == urnet::SidecarCloudErrorSignIn)
    return T_("cloud_error_sign_in",
              "This device isn’t signed in to manage "
              "it.");
  if (error == urnet::SidecarCloudErrorSignInEnded)
    return T_("cloud_error_sign_in_ended",
              "Google ended your sign-in before this was done. Nothing was lost. Sign in to "
              "Google again to go on.");
  if (error == urnet::SidecarCloudErrorDeviceLimit)
    return T_("cloud_error_device_limit",
              "This computer counts as a device, and your plan has no room for one more right now. "
              "Disconnect one, or change your plan.");
  if (error == urnet::SidecarCloudErrorHoldsStore)
    return T_("cloud_error_holds_store",
              "Your network’s storage is on it. "
              "Move the storage first.");
  if (error == urnet::SidecarCloudErrorEnroll)
    return T_("cloud_error_enroll",
              "The machine didn’t join your network "
              "in time.");
  if (error == urnet::SidecarCloudErrorConsole)
    return T_("cloud_error_console",
              "The device that joined isn’t the "
              "machine you made, so it wasn’t "
              "approved.");
  if (error == urnet::SidecarCloudErrorRevokeFirst)
    return T_("cloud_error_revoke_first",
              "Revoke this device in Devices "
              "before you delete it.");
  if (error == urnet::SidecarCloudErrorEvidence)
    return T_("cloud_error_evidence",
              "The machine didn’t pass this "
              "device’s check of what it runs. It "
              "won’t be approved.");
  if (error == urnet::SidecarCloudErrorDenied)
    return T_("cloud_error_denied", "You denied this machine.");
  if (error == urnet::SidecarCloudErrorTierOff) return TierOffWords(true);
  if (error == urnet::SidecarCloudErrorReplaced) return SignInReplacedText();
  if (error == urnet::SidecarCloudErrorNoBrowser)
    return T_("cloud_error_no_browser",
              "Signing in needs a browser, and "
              "this device has none.");
  if (error == urnet::SidecarCloudErrorOtherAccount)
    return T_("cloud_error_other_account",
              "That sign-in doesn’t reach the project or account this machine is in. Nothing "
              "was changed. Sign in to the one it was made in.");
  if (error == urnet::SidecarCloudErrorOtherMember)
    return T_("ur_other_sign_in",
              "ur on this computer belongs to another person in your network. Sign in to the "
              "computer with your own account to use yours.");
  if (error == urnet::SidecarCloudErrorAccessRemoved)
    return Format(T_("cloud_error_access_removed",
                     "This device’s access was removed in {}. Sign in here to manage it again."),
                  InSentence(CloudName(cloud)));
  return T_("storage_act_refused", "That change didn’t go through.");
}

void ShowCloudState(Row& row, const std::string& state) {
  if (state == urnet::SidecarCloudMachineRunning)
    row.SetStatus(Dot::Good, T_("bot_run_tool_running", "Running"));
  else if (state == urnet::SidecarCloudMachineCreating)
    row.SetStatus(Dot::Working, T_("cloud_state_creating", "Creating"));
  else if (state == urnet::SidecarCloudMachineStarting)
    row.SetStatus(Dot::Working, T_("cloud_state_starting", "Starting"));
  else if (state == urnet::SidecarCloudMachineStopping)
    row.SetStatus(Dot::Working, T_("cloud_state_stopping", "Stopping"));
  else if (state == urnet::SidecarCloudMachineFailed)
    row.SetStatus(Dot::Failed, T_("bot_work_step_failed", "Failed"));
  else if (state == urnet::SidecarCloudMachineEmptied)
    row.SetStatus(Dot::Idle, T_("cloud_state_emptied", "Deleted, costs nothing"));
  else if (state == urnet::SidecarCloudMachineDeleted)
    row.SetStatus(Dot::Idle, T_("cloud_state_deleted", "Deleted"));
  else
    row.SetStatus(Dot::Idle, T_("bot_run_stopped", "Stopped"));
}

FactsCard::Facts CloudFacts(const urnet::SidecarCloudMachine& machine, bool kind) {
  FactsCard::Facts facts;
  if (kind) facts.emplace_back(CloudName(machine.cloud_id), CloudKindWords(machine.kind_id));
  if (!machine.account_name.empty()) {
    facts.emplace_back(
        Amazon(machine.cloud_id) ? T_("account", "Account") : T_("cloud_project", "Project"),
        Shown(machine.account_name));
  }
  if (!machine.region_id.empty())
    facts.emplace_back(T_("cloud_region", "Region"), Shown(machine.region_id));
  if (!machine.size_id.empty()) {
    const int64_t gib = machine.disk_byte_count >> 30;
    facts.emplace_back(
        T_("storage_move_size", "Size"),
        JoinFacts({CloudSizeWords(machine.size_id), gib ? CloudDiskWords(gib) : std::string()}));
  }
  if (machine.monthly_micros) {
    facts.emplace_back(T_("cloud_cost", "Cost"), Format(T_("cloud_cost_month", "About {} a month"),
                                                        CloudMoney(machine.monthly_micros)));
  }
  return facts;
}

CloudPick::CloudPick(Gtk::Widget& over, const Glib::ustring& title,
                     std::function<void(const std::string&)> onPick, std::function<void()> left)
    : LiveSheet(over, title, left), onPick_(std::move(onPick)), done_(std::move(left)) {
  column().append(rows_);
}

void CloudPick::Show(const std::vector<Item>& items, const std::string& chosen) {
  std::vector<std::string> keys;
  for (const Item& item : items) keys.push_back(item.id);
  rows_.Show(keys, [&](Row& row, size_t index) {
    const Item& item = items[index];
    row.SetTitle(item.title);
    row.SetNote(item.note);
    row.SetChoice(item.id == chosen);
    row.OnPress([this, id = item.id] {
      // its own copies: the choice may let this sheet go
      const auto pick = onPick_;
      const auto done = done_;
      Finish();
      pick(id);
      done();
    });
  });
}

std::vector<CloudPick::Item> CloudSizes(const std::vector<std::string>& sizes) {
  std::vector<CloudPick::Item> items;
  for (const std::string& size : sizes) items.push_back({size, CloudSizeWords(size), {}});
  return items;
}

std::vector<CloudPick::Item> CloudDisks(int64_t set, int64_t least) {
  std::vector<int64_t> disks = {10, 20, 50, 100, 200, 500, 1024, 2048, 4096, set};
  std::sort(disks.begin(), disks.end());
  disks.erase(std::unique(disks.begin(), disks.end()), disks.end());
  std::vector<CloudPick::Item> items;
  for (int64_t gib : disks) {
    if (gib < least || gib > urnet::SidecarCloudDiskMaxGib) continue;
    items.push_back({std::to_string(gib), CloudDiskWords(gib), {}});
  }
  return items;
}

}  // namespace urnw::sidecar::bot
