// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/LeftStorage.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/storage/StorageWords.hpp"

namespace urnw::sidecar::storage {
namespace {

using Storage = urnet::SidecarKeptStorageRow;

bool IsOldDevices(const Storage& storage) {
  return storage.reason_id == urnet::SidecarKeptStorageStartOver;
}

}  // namespace

LeftStorage::LeftStorage(Column& into, std::function<void(const std::string& key)> deletes)
    : over_(into), deletes_(std::move(deletes)) {
  title_ = into.AddTitle(T_("storage_on_this_device", "On this device"));
  into.AddCard(own_);
  startedOwn_ = into.AddNote(
      T_("storage_start_own",
         "This device was the only one with your network’s storage, so it started a new one. The "
         "old storage stays here until you open it again or delete it."));
  into.AddCard(theirs_);
  person_ = into.AddNote(T_("storage_left_person",
                            "Only the person who left it here can open or delete it, after "
                            "signing in on this device."));
  Show(nullptr);
}

void LeftStorage::Show(const urnet::SidecarKeptStorageSnapshot* snapshot) {
  std::vector<const Storage*> own;
  std::vector<const Storage*> theirs;
  bool startedOver = false;
  if (snapshot) {
    for (const Storage& storage : ValuesOf(snapshot->rows)) {
      const bool another = storage.reason_id == urnet::SidecarKeptStorageLeftSignedIn;
      (another ? theirs : own).push_back(&storage);
      startedOver = startedOver || (IsOldDevices(storage) && storage.can_delete);
    }
  }
  const auto draw = [this](KeyedGroup& card, const std::vector<const Storage*>& storages) {
    std::vector<std::string> keys;
    for (const Storage* storage : storages) keys.push_back(storage->key);
    card.Show(keys, [&](Row& row, size_t index) { DrawRow(row, *storages[index]); });
  };
  draw(own_, own);
  draw(theirs_, theirs);
  title_->set_visible(!own.empty() || !theirs.empty());
  // why there are two storages here. It says that the old one can be deleted
  startedOwn_->set_visible(startedOver);
  person_->set_visible(!theirs.empty());
}

void LeftStorage::DrawRow(Row& row, const Storage& storage) {
  row.SetTitle(IsOldDevices(storage) ? T_("storage_old_row", "Storage of the old device")
                                     : T_("storage_left_row", "Storage from an earlier sign-in"));
  row.ShowWhole();
  row.SetNoteLines(-1);
  // when another person's was used last, and when this device left the others. Of one that
  // couldn't be read nothing more is known than that it is here
  const std::string when =
      storage.last_used_at_millis != 0
          ? Format(T_("sessions_last_used", "Last used {}"),
                   InSentence(DayText(storage.last_used_at_millis)))
          : DayText(storage.kept_at_millis);
  row.SetNote(JoinFacts(
      {when, storage.byte_count > 0 ? Size(storage.byte_count) : std::string(),
       storage.error_id.empty()
           ? std::string()
           : std::string(T_("storage_act_refused", "That change didn’t go through."))}));
  if (storage.can_delete) {
    row.SetAction(
        {T_("delete", "Delete"), [this, storage] { AskDelete(storage); }, true, !storage.deleting});
  } else {
    row.SetValue({});
  }
  row.SetBusy(storage.deleting);
}

void LeftStorage::AskDelete(const Storage& storage) {
  std::string body =
      IsOldDevices(storage)
          ? T_("storage_old_delete_body",
               "It holds what this device stored before it started over: files, mail, saved logins "
               "and sessions.")
          : T_("storage_left_delete_body",
               "It’s from an earlier sign-in and may belong to someone else who used this device. "
               "Other devices may still need it.");
  if (storage.can_use) {
    body += "\n\n";
    body += T_("storage_old_delete_final", "After this, your recovery code can’t bring it back.");
  }
  // one that went meanwhile takes no act: the controller knows the key no more
  Confirm(over_,
          {T_("storage_left_delete_title", "Delete this storage for good?"), body,
           T_("delete", "Delete"), true},
          [deletes = deletes_, key = storage.key] { deletes(key); });
}

#ifdef UR_DEVELOPER_SHELL
urnet::SidecarKeptStorageSnapshot SampleLeftStorage() {
  const auto sample = [](const char* key, const char* reason, int64_t byteCount) {
    Storage storage;
    storage.key = key;
    storage.reason_id = reason;
    storage.byte_count = byteCount;
    storage.can_delete = storage.reason_id == urnet::SidecarKeptStorageSignOut;
    const bool another = storage.reason_id == urnet::SidecarKeptStorageLeftSignedIn;
    (another ? storage.last_used_at_millis : storage.kept_at_millis) = 1'766'000'000'000;
    return storage;
  };
  urnet::SidecarKeptStorageSnapshot kept;
  // as the core has it: nothing deletes the old device's yet
  kept.rows = urnet::SidecarKeptStorageRowList{
      sample("a", urnet::SidecarKeptStorageStartOver, 3'400'000'000),
      sample("b", urnet::SidecarKeptStorageSignOut, 0),
      sample("c", urnet::SidecarKeptStorageLeftSignedIn, 120'000'000)};
  kept.rows->front().can_use = true;
  kept.rows->at(1).error_id = "refused";
  return kept;
}
#endif

}  // namespace urnw::sidecar::storage
