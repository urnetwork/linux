// The words of the pages of a cloud account of the person's own (CL1 to CL10), by the
// sdk's ids.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

std::string CloudName(const std::string& cloud);
std::string CloudKindWords(const std::string& kind);
// What the machine's cloud can see of it.
std::string CloudSeesWords(const std::string& kind, const std::string& cloud);
// An enclave's label, its holder, and what that holder could do. "" for a plain machine.
std::string CloudLabelWords(const std::string& kind, const std::string& cloud,
                            const std::string& confidential);
// Who bills for it, and where the person signs in to it.
std::string CloudBillWords(const std::string& cloud);
std::string CloudSignInWords(const std::string& cloud);
// "2 vCPU" of "cpu-2". A size of another form is as the cloud names it.
std::string CloudSizeWords(const std::string& size);
std::string CloudDiskWords(int64_t gib);
std::string CloudMoney(int64_t micros);
// "$0.12 an hour · 23 ms". "" for a region that nobody compared.
std::string CloudRegionWords(const urnet::SidecarCloudRegion& region);
// Why an act or a machine failed, by its id alone: the text beside it is the core's, for a log.
std::string CloudErrorWords(const std::string& error, const std::string& cloud);
// That this build has no clouds' names in it, which a released one always has.
std::string CloudTestVersion();
void ShowCloudState(Row& row, const std::string& state);
// Where a machine is, how big, and about what it costs. A page whose title says the kind
// leaves it out.
FactsCard::Facts CloudFacts(const urnet::SidecarCloudMachine& machine, bool kind = true);

// One choice of several, closed once it is made.
class CloudPick : public LiveSheet {
 public:
  struct Item {
    std::string id;
    std::string title;
    std::string note;
  };
  CloudPick(Gtk::Widget& over, const Glib::ustring& title,
            std::function<void(const std::string& id)> onPick, std::function<void()> left);
  void Show(const std::vector<Item>& items, const std::string& chosen);

 private:
  const std::function<void(const std::string&)> onPick_;
  const std::function<void()> done_;
  KeyedGroup rows_;
};
std::vector<CloudPick::Item> CloudSizes(const std::vector<std::string>& sizes);
// The disks to choose from, with the one that is set, and none smaller than `least`.
std::vector<CloudPick::Item> CloudDisks(int64_t set, int64_t least);

}  // namespace urnw::sidecar::bot
