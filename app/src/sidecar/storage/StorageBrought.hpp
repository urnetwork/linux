// Words of the pages that bring files into the network's storage and keep copies of it: what
// comes, how far it is, what it waits for and why something stays. The ids are the sdk's
// (sidecar_storage_brought.go), which counts, sorts and names it all.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/storage/StorageWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

inline std::string DeviceIn(const std::string& name) {
  return InSentence(name.empty() ? T_("remote_harnesses_unnamed", "Unnamed device")
                                 : account::Outside(name));
}

// Where bringing this computer's files in stands: what is asked, or what became of it. ""
// while it works, which a bar says.
inline std::string JoinText(const std::string& id, const std::string& holderKind,
                            const std::string& holderName) {
  const std::string holder = DeviceIn(holderName);
  if (id == urnet::SidecarStorageJoinAway)
    return Format(T_("storage_join_away",
                     "Your network’s storage is on {}, which isn’t online."),
                  holder);
  if (id == urnet::SidecarStorageJoinCompare || id == urnet::SidecarStorageJoinAsk)
    return holderKind == urnet::SidecarStorageHolderHosted
               ? T_("storage_join_about_hosted",
                    "This device has files of its own. Your network’s storage is with URnetwork. "
                    "Bring them in, and all your devices show them.")
               : Format(T_("storage_join_about",
                           "This device has files of its own. Your network’s storage is on {}. "
                           "Bring them in, and all your devices show them."),
                        holder);
  if (id == urnet::SidecarStorageJoinLetIn)
    return Format(T_("storage_join_let_in",
                     "Now let this device in on {}. It shows the same number."),
                  holder);
  if (id == urnet::SidecarStorageJoinDone)
    return T_("storage_join_done", "Everything is in your network’s storage.");
  if (id == urnet::SidecarStorageJoinDoneSome)
    return T_("storage_join_done_some", "The rest is in your network’s storage.");
  if (id == urnet::SidecarStorageJoinDeclined)
    return T_("storage_join_declined",
              "This device keeps its own storage. Your other devices don’t show its files.");
  return {};
}

// "3 repositories": the only kind that is counted. "" for one this build has no words for.
inline std::string BroughtText(const std::string& kind, int64_t count) {
  if (kind == urnet::SidecarStorageBroughtRepositories)
    return Format(TN_("storage_brought_repositories", "{} repository", "{} repositories", count),
                  CountText(count));
  if (kind == urnet::SidecarStorageBroughtMail) return T_("storage_brought_mail", "Mail");
  if (kind == urnet::SidecarStorageBroughtAddresses)
    return T_("storage_brought_addresses", "Mail addresses");
  if (kind == urnet::SidecarStorageBroughtVault)
    return T_("storage_brought_vault", "Logins, secrets and sessions");
  if (kind == urnet::SidecarStorageBroughtAgents) return T_("storage_brought_agents", "Agents");
  if (kind == urnet::SidecarStorageBroughtSettings)
    return T_("storage_brought_settings", "Device names");
  return {};
}

// What it waits for, "" while it goes on.
inline std::string WaitsText(const std::string& id, const std::string& holder) {
  if (id.empty()) return {};
  if (id == urnet::SidecarStorageBringWaitsHolder)
    return Format(T_("storage_brought_waits_holder", "Goes on when {} is online."),
                  DeviceIn(holder));
  if (id == urnet::SidecarStorageBringWaitsRoom)
    return T_("storage_brought_waits_room", "The storage is full. Goes on when there’s room.");
  if (id == urnet::SidecarStorageBringWaitsRoomHere)
    return T_("storage_brought_waits_room_here",
              "This device is full. Goes on when there’s room.");
  if (id == urnet::SidecarStorageBringWaitsApp)
    return T_("storage_brought_waits_app", "Goes on while the app is open.");
  if (id == urnet::SidecarStorageBringWaitsUnmetered)
    return T_("storage_brought_waits_unmetered", "Goes on over Wi-Fi.");
  if (id == urnet::SidecarStorageBringWaitsReaders)
    return T_("storage_brought_waits_readers", "Waits for your answer.");
  return T_("storage_brought_waits_retry", "That didn’t work. It’s tried again.");
}

inline std::string SizesText(int64_t done, int64_t total) {
  return Format(T_("storage_brought_progress", "{0} of {1}"), SizeInSentence(done),
                SizeInSentence(total));
}

// The bar of what comes over: its sizes, or what it waits for in their place.
template <typename Snapshot>
void ShowBringing(Progress& bar, const Snapshot& snapshot, const std::string& holder,
                  const std::string& doing) {
  const std::string waits = WaitsText(snapshot.waits_id, holder);
  const int64_t total = snapshot.total_byte_count;
  bar.Show(ProgressOfCount(snapshot.done_byte_count, 0, total),
           !waits.empty() ? waits
           : 0 < total    ? SizesText(snapshot.done_byte_count, total)
                          : std::string(),
           waits.empty() ? doing : std::string());
}

// Why a thing stays on this device.
inline std::string StaysText(const std::string& id) {
  if (id == urnet::SidecarStorageStaysOtherMember)
    return T_("storage_stays_other_member", "It’s another person’s. Their device brings it.");
  if (id == urnet::SidecarStorageStaysNotAdmin)
    return T_("storage_stays_not_admin", "Only its admin can bring it.");
  if (id == urnet::SidecarStorageStaysReaders)
    return T_("storage_stays_readers", "You left it here because of who could read it.");
  if (id == urnet::SidecarStorageStaysNewReaders)
    return T_("storage_stays_new_readers", "It stays out so that nobody new can read it.");
  if (id == urnet::SidecarStorageStaysRules)
    return T_("storage_stays_rules", "Your network’s rules don’t allow it.");
  if (id == urnet::SidecarStorageStaysDiffers)
    return T_("storage_stays_differs", "It can’t be combined with the one that’s there.");
  if (id == urnet::SidecarStorageStaysAccess)
    return T_("storage_stays_access",
              "It says who may do what. Add it in your network’s rules if you want it there.");
  if (id == urnet::SidecarStorageStaysLeftOut)
    return T_("storage_stays_left_out", "You left it out.");
  if (id == urnet::SidecarStorageStaysUnfinished)
    return T_("storage_stays_unfinished", "Another device never finished it here.");
  if (id == urnet::SidecarStorageStaysGit)
    return T_("storage_stays_git",
              "This version can’t bring its git history over yet. It stays where it is.");
  if (id == urnet::SidecarStorageStaysGitFile)
    return T_("storage_stays_git_file",
              "This version can’t bring git history back yet. The git file stays in the export. "
              "You can open it with git clone.");
  if (id.empty()) return {};
  return T_("storage_stays_unknown", "This version can’t explain why it stayed out.");
}

// Why this device goes on beside its network's storage, "" for nothing to say. That a store of
// its own can't join is said by no page here: its row brings the files in.
template <typename Names>
std::string ApartText(const std::string& id, const Names& names, int64_t moreCount) {
  if (id == urnet::SidecarStorageApartSignedOut)
    return T_("storage_apart_signed_out",
              "This device was signed out of your network. If another device went on with your "
              "storage, it doesn’t have what was saved only here. That is still on this device, "
              "and you can export it.");
  if (id == urnet::SidecarStorageApartFurther)
    return T_("storage_apart_further",
              "Another device keeps your network’s storage now. It doesn’t have everything this "
              "one has read, so this device stays with what it has. To use the storage there, "
              "first save elsewhere what only this device has, then sign out and sign in again.");
  if (id != urnet::SidecarStorageApartSomeLeft) return {};
  std::string text = T_("storage_apart_some_left",
                        "Not everything from this device could be added to your network’s "
                        "storage. It’s still on this device:");
  // a repository without a name is counted, so the list can be empty
  for (const std::string& name : ValuesOf(names)) text += "\n" + account::Outside(name);
  if (0 < moreCount)
    text += "\n" + Format(TN_("storage_copy_take_over_missing_more", "{} more repository",
                              "{} more repositories", moreCount),
                          CountText(moreCount));
  return text;
}

}  // namespace urnw::sidecar::storage
