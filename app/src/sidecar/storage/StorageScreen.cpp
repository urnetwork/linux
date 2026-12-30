// ST3 with ST2, ST4 and ST5: where the network's data lives, this device's part of
// it and its cap, and a sealed copy in a folder of the person's.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <utility>

#include "I18n.hpp"
#include "Ui.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/storage/EnclaveCard.hpp"
#include "sidecar/storage/GoCompiler.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/storage/LeftStorage.hpp"
#include "sidecar/storage/Repositories.hpp"
#include "sidecar/storage/RepositoryAccess.hpp"
#include "sidecar/storage/RepositoryFolders.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageBrought.hpp"
#include "sidecar/storage/StorageLines.hpp"
#include "sidecar/storage/StorageWords.hpp"
#include "sidecar/storage/Takeout.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStorageViewController;
using Snapshot = urnet::SidecarStorageSnapshot;
using LeftController = urnet::SidecarKeptStorageViewController;
using LeftSnapshot = urnet::SidecarKeptStorageSnapshot;
using CompilerController = urnet::SidecarGoCompilerViewController;
using CompilerSnapshot = urnet::SidecarGoCompilerSnapshot;
using TakeoutController = urnet::SidecarTakeoutViewController;
using TakeoutSnapshot = urnet::SidecarTakeoutSnapshot;
using AccessController = urnet::SidecarTeamProjectsViewController;
using Repository = urnet::SidecarStorageRepository;

// The key of the repository that a route opens the page for, "" for none.
std::string OneOf(const std::string& argument) {
  const std::string mark = kOneRepository;
  return argument.compare(0, mark.size(), mark) == 0 ? argument.substr(mark.size())
                                                     : std::string();
}

bool IsStore(const urnet::SidecarStoragePart& part) {
  return part.id == urnet::SidecarStoragePartStore;
}

std::string CapWords(int64_t byteCount) {
  return byteCount == 0 ? T_("storage_cap_none", "No cap")
                        : Format(T_("storage_cap_of", "Cap {}"), SizeInSentence(byteCount));
}

std::string WhereTitle(const urnet::SidecarStorageWhere& where) {
  if (where.id == urnet::SidecarStorageWhereHosted) return T_("storage_hosted", "Hosted storage");
  if (where.id == urnet::SidecarStorageWhereIsland)
    return T_("storage_on_this_device", "On this device");
  if (where.id == urnet::SidecarStorageWhereIndexer) {
    return Format(T_("storage_on_indexer", "On {}, your store indexer"),
                  InSentence(where.holder_name));
  }
  if (where.id == urnet::SidecarStorageWhereCloudVm) {
    return SanitizeExternalDisplayText(where.holder_name);
  }
  return T_("storage_on_enclave", "On your storage enclave");
}

// ST2: "12 changes waiting for nas", or that nas is away. What holds them all up stands in
// nas's place where the person can do something about it.
std::string SyncLine(const urnet::SidecarStorageSync& sync) {
  const std::string holder = InSentence(sync.holder_name);
  if (sync.waits_id == urnet::SidecarStorageWaitsFull)
    return Format(TN_("unsaved_waits_full", "{} change waits until your storage has room",
                      "{} changes wait until your storage has room", sync.queued_count),
                  sync.queued_count);
  if (sync.waits_id == urnet::SidecarStorageWaitsLocked)
    return Format(TN_("unsaved_waits_locked", "{} change waits until this device is unlocked",
                      "{} changes wait until this device is unlocked", sync.queued_count),
                  sync.queued_count);
  if (sync.state_id != urnet::SidecarStorageSyncOffline) {
    return Format(TN_("storage_sync_waiting_for_holder", "{0} change waiting for {1}",
                      "{0} changes waiting for {1}", sync.queued_count),
                  sync.queued_count, holder);
  }
  if (sync.queued_count == 0) return Format(T_("storage_sync_offline", "{} is offline"), holder);
  return Format(TN_("storage_sync_offline_waiting", "{0} is offline · {1} change waiting",
                    "{0} is offline · {1} changes waiting", sync.queued_count),
                holder, sync.queued_count);
}

std::string WhereNote(const Snapshot& storage) {
  const auto& where = *storage.where;
  std::string machine;
  if (where.id == urnet::SidecarStorageWhereCloudVm) {
    machine =
        Format(where.cloud_id == urnet::SidecarStorageCloudAws
                   ? T_("storage_on_cloud_vm_aws", "On {0}, your VM in AWS account {1}")
                   : T_("storage_on_cloud_vm_gcp", "On {0}, your VM in Google Cloud project {1}"),
               InSentence(where.holder_name), InSentence(where.account_name));
  }
  return JoinFacts({machine, storage.sync ? SyncLine(*storage.sync) : std::string()});
}

// What the place means for the person's data: who else sees what of it, and until
// when it is there.
std::vector<std::string> About(const Snapshot& storage) {
  const auto& where = *storage.where;
  const bool aws = where.cloud_id == urnet::SidecarStorageCloudAws;
  std::vector<std::string> lines;
  if (storage.joined_after_start_over)
    lines.push_back(Format(T_("storage_start_joined",
                              "Your network’s storage is on {}. This device uses it from now on."),
                           InSentence(where.holder_name)));
  if (where.id == urnet::SidecarStorageWhereHosted) {
    lines.push_back(InAppDirection(T_("storage_hosted_line",
                                      "Compute plans and Team keep a hosted copy of your storage, "
                                      "encrypted so only your devices can read it.")));
  } else if (where.id == urnet::SidecarStorageWhereIsland) {
    lines.push_back(T_("storage_where_devices_only", "Your data lives on your devices."));
  } else if (where.id == urnet::SidecarStorageWhereCloudVm) {
    lines.push_back(InAppDirection(
        aws ? T_("storage_cloud_vm_memory_aws",
                 "AWS can read that VM’s memory, as any rented server’s, while what it stores "
                 "stays sealed.")
            : T_("storage_cloud_vm_memory_gcp",
                 "Google Cloud can read that VM’s memory, as any rented server’s, while what it "
                 "stores stays sealed.")));
  } else if (where.id == urnet::SidecarStorageWhereProviderEnclave) {
    lines.push_back(Format(T_("storage_enclave_provider",
                              "Your data lives on your indexer enclave, on its disk at {0}. It’s "
                              "sealed: {0} sees its sizes and timing, never what’s in it."),
                           InSentence(where.provider_name)));
  } else if (where.id == urnet::SidecarStorageWhereCloudEnclave) {
    lines.push_back(
        Format(aws ? T_("storage_enclave_cloud_aws",
                        "Your data lives on your confidential VM in AWS account {}. It’s sealed: "
                        "Amazon sees its sizes and timing, never what’s in it.")
                   : T_("storage_enclave_cloud_gcp",
                        "Your data lives on your confidential VM in Google Cloud project {}. It’s "
                        "sealed: Google sees its sizes and timing, never what’s in it."),
               InSentence(where.account_name)));
  }
  if (0 < storage.included_byte_count)
    lines.push_back(Format(T_("storage_included", "{0} of {1} included"),
                           SizeInSentence(storage.hosted_byte_count),
                           SizeInSentence(storage.included_byte_count)));
  const int64_t ends = where.ends_at_millis ? where.ends_at_millis : where.grace_ends_at_millis;
  if (ends)
    lines.push_back(Format(T_("storage_ends_on", "This storage ends on {} unless you move it."),
                           InSentence(DayText(ends))));
  if (storage.can_pair)
    lines.push_back(T_("storage_devices_own",
                       "Each of your devices keeps its own. Pair them, or keep everything on one "
                       "of them."));
  return lines;
}

// This device changes over to the network's store: until it has, its reads and its saves
// fail and none is lost. The same lines as for one that failed (StorageLine).
std::string MovingText(const urnet::SidecarStorageMoving& moving) {
  if (moving.state_id == urnet::SidecarStorageMovingFinishes)
    return T_("storage_finishing_writes",
              "Your storage is moving. The last upload is being finished.");
  const bool waits = moving.state_id == urnet::SidecarStorageMovingWaits ||
                     moving.state_id == urnet::SidecarStorageMovingWaitsUnnamed;
  return StorageLine(waits ? urnet::SidecarStorageSwitchingWaits : urnet::SidecarStorageSwitching,
                     moving.holder_name);
}

// Why the storage on this device isn't open. It is tried again by itself.
std::string NotOpenText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarStorageNotOpenUnsupported)
    return T_("storage_not_open_unsupported", "This device can’t keep your storage.");
  if (id == urnet::SidecarStorageNotOpenHeld)
    return T_("storage_not_open_held",
              "Another program on this device has your storage open. Close it, then start this app "
              "again.");
  if (id == urnet::SidecarStorageNotOpenDiskFull)
    return T_("storage_not_open_disk_full",
              "Your storage can’t open: this device has no room left. Make some room.");
  if (id == urnet::SidecarStorageNotOpenUnreachable)
    return T_("storage_not_open_unreachable",
              "Your storage stopped right after it opened. We try it again soon.");
  return T_("storage_not_open_failed",
            "Your storage couldn’t be opened on this device. We keep trying.");
}

// Where bringing this computer's files in stands, as its page says it.
std::string JoinLine(const Snapshot& storage) {
  const std::string& id = storage.join_state_id;
  if (id == urnet::SidecarStorageJoinLooking)
    return T_("storage_join_looking", "Reading your network’s storage");
  if (id == urnet::SidecarStorageJoinBringing)
    return T_("storage_join_bringing", "Bringing your files in");
  return JoinText(id, storage.join_holder_kind_id, storage.join_holder_name);
}

class StorageScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  // `signedOut`: this computer is out of the network and still keeps its storage. The
  // page is then `ur daemon`'s own, which reads and exports and nothing else.
  explicit StorageScreen(const ScreenContext& context, bool signedOut = false)
      : ControllerScreen(context, T_("account_storage", "Storage")),
        signedOut_(signedOut),
        read_(content_) {
    ShowsNetwork();
    column().AddCard(notice_);
    // over the read, which fails while the enclave is locked
    column().AddCard(enclaveCard_);
    column().AddCard(planEnd_);
    column().AddCard(moving_);
    column().AddCard(notOpen_);
    column().AddBlock(read_);
    // there also while the network's own storage can't be read
    left_.emplace(
        column(),
        [this](const std::string& key) {
          if (leftHolder_) leftHolder_->Act([key](const LeftController& c) { c.delete_(key); });
        },
        [this](const std::string& device) {
          this->context().open({account::kTakeBack, device});
        });
    read_.OnRetry([this] { Refresh(); });

    content_.set_margin(0);
    content_.SetUnder(0);
    content_.AddCard(attention_);
    content_.AddCard(partsUnread_);
    content_.AddCard(where_);
    content_.AddCard(whereUnread_);
    content_.AddBlock(about_);
    partTitle_ = content_.AddTitle(T_("manage_devices_this_device", "This device"));
    content_.AddCard(part_);
    compiler_.emplace(content_, [this] {
      if (compilerHolder_) compilerHolder_->Act([](const CompilerController& c) { c.remove(); });
    });
    content_.AddCard(more_);
    repositories_.emplace(
        *this, content_,
        Repositories::Acts{
            [this](const std::string& name, bool forTeam) {
              Act([name, forTeam](const Controller& c) { c.makeRepository(name, forTeam); });
            },
            [this] { Act([](const Controller& c) { c.dismissRepositoryAnswer(); }); },
            [this] { Refresh(); },
            [this](const std::string& key) {
              repository_ = key;
              Go(Page::Repository);
            }});

    inner().AddCard(innerNotice_);
    repositoryFacts_ = inner().AddNote({});
    inner().AddCard(repositoryAddress_);
    inner().AddCard(repositoryKept_);
    inner().AddCard(repositoryFolders_);
    access_.emplace(*this, inner(), [this](std::function<void(const AccessController&)> act) {
      if (accessHolder_) accessHolder_->Act(std::move(act));
    });
    capUsed_ = inner().AddNote({});
    inner().AddCard(sizes_);
    capEffect_ = inner().AddNote({});
    exportAbout_ =
        inner().AddNote(T_("storage_export_about",
                           "A sealed copy of all your network’s storage in a folder you choose. It "
                           "stays encrypted, so only your network’s keys open it. You can restore it "
                           "only while your network’s storage is on your own devices, not once it is "
                           "on our servers."));
    exportWaits_ = inner().AddNote({});
    exportProgress_.set_margin_top(8);
    exportProgress_.set_margin_bottom(4);
    exportCard_.AddBlock(exportProgress_);
    exportLeftOut_.add_css_class("ur-sc-row");
    exportLeftOut_.append(*MakeStatus(Dot::Caution, LeftOutText()));
    exportCard_.AddBlock(exportLeftOut_);
    inner().AddCard(exportCard_);
    inner().AddCard(exportStopped_);
    exportOpen_ =
        inner().AddNote(T_("storage_export_open_app",
                           "It runs while the app is open, and goes on when you open it again."));

    if (signedOut_) {
      OpenByDaemon([api = context.host.api()](const urnet::SidecarDaemon& daemon) {
        const urnet::Api now = api();
        return now ? daemon.openSignedOutStorageViewController(now) : Controller();
      });
      return;
    }
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStorageViewController(api);
    });
    leftHolder_ = &HoldByDaemon<LeftController, LeftSnapshot>(
        [](const urnet::SidecarDaemon& daemon) { return daemon.openKeptStorageViewController(); },
        [this](const LeftSnapshot* left) { left_->Show(left); });
    compilerHolder_ = &Hold<CompilerController, CompilerSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openGoCompilerViewController(api);
        },
        [this](const CompilerSnapshot* compiler) { ShowCompiler(compiler); });
    enclave_ = &Hold<EnclaveCard::Controller, EnclaveCard::Snapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openStorageEnclaveViewController(api);
        },
        [this](const EnclaveCard::Snapshot* enclave) {
          enclaveShown_ = enclave ? std::optional<EnclaveCard::Snapshot>(*enclave) : std::nullopt;
          ShowEnclave();
          ShowPassword();
        });
    // its state alone, for its row: the page itself counts what there is
    Hold<TakeoutController, TakeoutSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openTakeoutViewController(api);
        },
        [this](const TakeoutSnapshot* takeout) {
          takeoutLine_ = TakeoutLine(takeout);
          if (shown_) DrawMore(*shown_);
        });
  }

#ifdef UR_DEVELOPER_SHELL
  void OpenSample(bool cap) {
    page_ = cap ? Page::Cap : Page::Export;
    ShowPage();
  }
  void ShowRepositorySample(const Snapshot& sample, const RepositoryAccess::Snapshot& access) {
    ShowSample(sample);
    repository_ = access.page->key;
    Go(Page::Repository);
    access_->Show(&access);
  }
  void ShowCompilerSample(const CompilerSnapshot& compiler) { ShowCompiler(&compiler); }
  void ShowEnclaveSample(const EnclaveCard::Snapshot& enclave) {
    enclaveShown_ = enclave;
    ShowEnclave();
  }
  void ShowNewRepositorySample(const Snapshot& sample, const std::string& name) {
    ShowSample(sample);
    repositories_->ShowNewSample(*sample.repositories, name);
  }
  void ShowLeftSample() {
    const LeftSnapshot left = SampleLeftStorage();
    left_->Show(&left);
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    // the storage is gone, the person signed out, or this computer is back in the network
    if (signedOut_ && snapshot && snapshot->read &&
        snapshot->read->state == urnet::SidecarReadNotAllowed) {
      if (const auto leave = context().back) leave();
      return;
    }
    const ReadWords words{T_("storage_unread", "Your storage couldn’t be read."),
                          T_("storage_unread", "Your storage couldn’t be read.")};
    shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    read_.Show(ReadViewFor(snapshot, words));
    const std::string notice =
        snapshot ? NoticeText(snapshot->notice_id, snapshot->notice_text) : "";
    const Action dismiss{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissNotice(); }); }};
    notice_.Show(notice, dismiss);
    planEnd_.Show(snapshot ? snapshot->plan_end : std::nullopt);
    ShowEnclave();
    ShowPassword();
    moving_.Show(snapshot && snapshot->moving ? MovingText(*snapshot->moving) : "");
    notOpen_.Show(snapshot ? NotOpenText(snapshot->not_open_id) : "");
    innerNotice_.Show(notice, dismiss);
    if (snapshot) {
      DrawAttention(*snapshot);
      DrawWhere(*snapshot);
      DrawPart(*snapshot);
      DrawMore(*snapshot);
    }
    repositories_->Show(!signedOut_ && snapshot && snapshot->repositories ? &*snapshot->repositories
                                                                          : nullptr);
    if (opensNew_ && snapshot && snapshot->repositories && snapshot->repositories->can_make) {
      opensNew_ = false;
      repositories_->OpenNew();
    }
    // what the open page was of is no longer there
    if (page_ == Page::Cap && !(shown_ && shown_->part)) page_ = Page::Home;
    if (opensExport_ && shown_ && shown_->can_export) page_ = Page::Export;
    if (shown_) opensExport_ = false;
    if (page_ == Page::Export && !(shown_ && shown_->can_export)) page_ = Page::Home;
    if (!wanted_.empty()) OpenWanted();
    if (page_ == Page::Repository && !OpenRepository()) {
      page_ = Page::Home;
      cameToIt_ = false;
    }
    ShowPage();
  }

  void OnInner() override {
    if (!shown_) return;
    DrawPart(*shown_);
    DrawMore(*shown_);
  }

 private:
  enum class Page { Home, Cap, Export, Repository };

  // It stands also while the storage itself can't be read. Its "Move" looks for a device:
  // without a look that page only has a move that stands already.
  void ShowEnclave() {
    enclaveCard_.Show(enclaveShown_ ? &*enclaveShown_ : nullptr, Route{"ST7", kMoveToDevice});
  }

  void Refresh() {
    Act([](const Controller& c) { c.refresh(); });
  }

  void Go(Page page) {
    page_ = page;
    if (page == Page::Cap && shown_ && shown_->part) chosen_ = shown_->part->cap_byte_count;
    ShowPage();
  }

  // Two controllers have a reason for the banner: neither's snapshot takes the other's away.
  void ShowPassword() {
    PasswordRefused(shown_ && shown_->notice_id == urnet::SidecarStorageNoticeNoUnlock);
    if (enclaveShown_ && enclaveShown_->can_unlock) AsksPassword(true);
  }

  void DrawAttention(const Snapshot& storage) {
    AttentionParts parts;
    if (storage.keys_missing) {
      parts.title = T_("sidecar_state_keystore_lost", "This device lost its keys for this network");
      parts.text = T_("storage_keys_missing_computer",
                      "This computer’s storage came back from its backup, but its keys didn’t. Your "
                      "recovery brings them back; without it, this storage can’t be read.");
    } else if (!storage.full_holder_name.empty()) {
      parts.title = Format(T_("storage_full_on_holder", "Storage full on {}"),
                           InSentence(storage.full_holder_name));
      parts.text = T_("storage_full_body",
                      "New files, mail and history aren’t saved there until there’s room. Reading "
                      "and deleting still work, and incoming mail waits with its senders.");
      if (storage.part && IsStore(*storage.part)) {
        parts.actions.push_back(
            {T_("storage_cap_change", "Change cap"), [this] { Go(Page::Cap); }});
      }
    }
    attention_.set_visible(!parts.title.empty());
    if (attentionTitle_ == parts.title) return;
    attentionTitle_ = parts.title;
    while (auto* child = attention_.get_first_child()) attention_.remove(*child);
    if (!parts.title.empty()) attention_.append(*MakeAttention(parts));
  }

  void DrawWhere(const Snapshot& storage) {
    const Action retry{T_("retry", "Retry"), [this] { Refresh(); }};
    const bool unread = !ValuesOf(storage.unread_part_ids).empty();
    partsUnread_.Show(
        unread ? T_("storage_part_unread", "Part of your storage couldn’t be read.") : "", retry);
    if (!storage.where && storage.where_not_known) {
      // nothing failed, and it goes by itself
      whereUnread_.Show(T_("storage_where_not_known", "It isn’t known yet where your data lives."));
    } else {
      whereUnread_.Show(storage.where ? "" : T_("storage_unread", "Your storage couldn’t be read."),
                        retry);
    }
    where_.Show(storage.where ? std::vector<std::string>{"where"} : std::vector<std::string>{},
                [this, &storage](Row& row, size_t) {
                  row.SetTitle(WhereTitle(*storage.where));
                  row.SetNote(WhereNote(storage));
                  const std::string& where = storage.where->id;
                  // no page of it opens from a computer that is out of the network
                  if (storage.apart_id == urnet::SidecarStorageApartSignedOut ||
                      (where != urnet::SidecarStorageWhereCloudVm &&
                       where != urnet::SidecarStorageWhereCloudEnclave)) {
                    row.SetValue({});
                    row.OnPress({});
                    return;
                  }
                  // the person's own machine has a page
                  row.SetGo();
                  row.OnPress([this] { context().open(Route{"CL10"}); });
                });
    std::vector<std::string> about = storage.where ? About(storage) : std::vector<std::string>{};
    // said also where nothing else of the storage is left to say
    if (const std::string apart = ApartText(storage.apart_id, storage.apart_names, storage.apart_more_count);
        !apart.empty())
      about.insert(about.begin(), apart);
    if (about != aboutShown_) {
      aboutShown_ = about;
      while (auto* child = about_.get_first_child()) about_.remove(*child);
      for (const std::string& line : about) about_.append(*MakeNote(line));
    }
    about_.set_visible(!about.empty());
  }

  // of this device too, whatever part of the storage it has
  void ShowCompiler(const CompilerSnapshot* compiler) {
    compiler_->Show(compiler);
    partTitle_->set_visible(compiler_->isShown() || (shown_ && shown_->part));
  }

  void DrawPart(const Snapshot& storage) {
    std::vector<std::string> keys;
    if (storage.part) keys.push_back(storage.part->id);
    partTitle_->set_visible(!keys.empty() || compiler_->isShown());
    part_.Show(keys, [this, &storage](Row& row, size_t) {
      const auto& part = *storage.part;
      const bool store = IsStore(part);
      row.SetTitle(store ? T_("storage_part_store", "Stored on this device")
                         : T_("storage_part_cache", "Copies on this device"));
      row.SetNote(store && part.disk_byte_count != 0
                      ? Format(T_("storage_size_and_room", "{0} stored · {1} free on its disk"),
                               SizeInSentence(part.used_byte_count),
                               SizeInSentence(part.disk_free_byte_count))
                      : Size(part.used_byte_count));
      row.SetGo(CapWords(part.cap_byte_count));
      row.SetSelected(openKey() == "cap");
      row.OnPress([this] { Go(Page::Cap); });
      row.SetBusy(storage.act_id == urnet::SidecarStorageActCap);
    });
  }

  void DrawMore(const Snapshot& storage) {
    // this computer is out of the network and keeps its storage: every other page refuses
    if (storage.apart_id == urnet::SidecarStorageApartSignedOut) {
      DrawMoreRows(storage, storage.can_export ? std::vector<std::string>{"export"}
                                               : std::vector<std::string>{});
      return;
    }
    // what makes room is there on every device
    std::vector<std::string> keys = {"versions"};
    // what is only on this device stands first
    if (0 < storage.conflict_count) keys.insert(keys.begin(), "unsent");
    if (!storage.join_state_id.empty()) keys.insert(keys.begin(), "join");
    if (storage.can_move_to_hosted) keys.push_back("move");
    if (storage.can_move_home) keys.push_back("home");
    if (storage.can_move_to_device) keys.push_back("device");
    if (storage.can_pair) keys.push_back("pair");
    if (storage.can_choose_indexer) keys.push_back("indexer");
    if (storage.can_keep_copies) keys.push_back("copies");
    if (storage.can_export) keys.push_back("export");
    if (storage.can_bring_back) keys.push_back("back");
    // on every plan, and after one has ended
    keys.push_back("takeout");
    DrawMoreRows(storage, keys);
  }

  void DrawMoreRows(const Snapshot& storage, const std::vector<std::string>& keys) {
    more_.Show(keys, [this, &storage, &keys](Row& row, size_t index) {
      if (keys[index] == "unsent") {
        row.ShowWhole();
        row.SetTitle(Format(TN_("unsent_row", "{} change made here isn’t in your storage",
                                "{} changes made here aren’t in your storage",
                                storage.conflict_count),
                            CountText(storage.conflict_count)));
        row.SetGo();
        row.OnPress([this] { context().open(Route{"ST20"}); });
      } else if (keys[index] == "join") {
        row.SetTitle(T_("storage_join_title", "Bring this device’s files in"));
        row.SetNoteLines(-1);
        row.SetNote(JoinLine(storage));
        row.SetGo();
        row.OnPress([this] { context().open(Route{kStorageJoin}); });
      } else if (keys[index] == "copies") {
        row.SetTitle(T_("storage_copy_title", "Full copies"));
        row.SetNoteLines(-1);
        row.SetNote(storage.copy_count <= 0
                        ? T_("storage_copy_none", "Your files are on one device only.")
                        : Format(TN_("storage_copy_count", "{} full copy", "{} full copies",
                                     storage.copy_count),
                                 CountText(storage.copy_count)));
        row.SetGo();
        row.OnPress([this] { context().open(Route{kStorageCopies}); });
      } else if (keys[index] == "back") {
        row.SetTitle(T_("storage_back_title", "Bring files back"));
        row.SetGo();
        row.OnPress([this] { context().open(Route{kStorageBringBack}); });
      } else if (keys[index] == "versions") {
        row.SetTitle(T_("old_versions_title", "Old versions of files"));
        row.SetNoteLines(-1);
        row.SetNote(T_("old_versions_row_line",
                       "See how much room they take, and delete them to make room"));
        row.SetGo();
        row.OnPress([this] { context().open(Route{"ST19"}); });
      } else if (keys[index] == "move") {
        row.SetTitle(T_("storage_move_to_urnetwork", "Move to URnetwork"));
        row.SetGo();
        row.OnPress([this] { context().open(Route{"ST7", kMoveForPro}); });
      } else if (keys[index] == "home") {
        row.ShowWhole();
        row.SetTitle(T_("storage_home_row", "Move to this device"));
        row.SetGo();
        row.OnPress([this] { context().open(Route{"ST7", kMoveHome}); });
      } else if (keys[index] == "device") {
        row.SetTitle(T_("storage_device_row", "Move to another device"));
        row.SetGo();
        row.OnPress([this] { context().open(Route{"ST7", kMoveToDevice}); });
      } else if (keys[index] == "pair") {
        row.SetTitle(T_("storage_pair_title", "Paired devices"));
        row.SetGo(storage.paired_count ? CountText(storage.paired_count) : std::string());
        row.OnPress([this] { context().open(Route{"ST18"}); });
      } else if (keys[index] == "indexer") {
        row.SetTitle(T_("storage_indexer", "Store indexer"));
        const std::string holder = storage.where ? storage.where->holder_name : std::string();
        row.SetGo(holder.empty() ? T_("none", "None") : SanitizeExternalDisplayText(holder));
        // Burner's, where an indexer is set up
        row.OnPress([this] { context().follow(Section::Burner, {Route{"B10"}}); });
      } else if (keys[index] == "takeout") {
        row.SetTitle(T_("takeout_title", "Take everything out"));
        row.SetNoteLines(-1);
        row.SetNote(takeoutLine_);
        row.SetGo();
        row.OnPress([this] { context().open(Route{kTakeout}); });
      } else {
        row.SetTitle(T_("programs_export", "Export"));
        row.SetNote(ExportLine(storage));
        row.SetGo();
        row.SetSelected(openKey() == "export");
        row.OnPress([this] { Go(Page::Export); });
      }
    });
  }

  static std::string WaitsLine(const Snapshot& storage) {
    if (storage.export_waits_for_name.empty()) return {};
    return Format(T_("storage_export_waits", "Waiting for {}"),
                  InSentence(storage.export_waits_for_name));
  }

  static std::string ExportLine(const Snapshot& storage) {
    const std::string state = storage.export_ ? storage.export_->state_id : std::string();
    if (state == urnet::SidecarStorageExportRunning) {
      return Format(T_("storage_exporting", "Copying · {}"),
                    SizeInSentence(storage.export_->byte_count));
    }
    if (state == urnet::SidecarStorageExportFailed)
      return T_("storage_export_stopped", "The export stopped");
    return WaitsLine(storage);
  }

  // The page over the first, or none, as the last snapshot has it.
  void ShowPage() {
    const bool cap = page_ == Page::Cap;
    const bool exports = page_ == Page::Export;
    const Repository* repository = page_ == Page::Repository ? OpenRepository() : nullptr;
    for (Gtk::Widget* part : std::initializer_list<Gtk::Widget*>{capUsed_, &sizes_, capEffect_}) {
      part->set_visible(cap);
    }
    exportAbout_->set_visible(exports);
    ShowRepository(repository);
    for (Gtk::Widget* part : std::initializer_list<Gtk::Widget*>{exportWaits_, &exportCard_,
                                                                 &exportStopped_, exportOpen_}) {
      part->set_visible(false);
    }
    if (cap) {
      ShowCap();
      OpenInner("cap", T_("storage_cap", "Storage cap"), [this] { Go(Page::Home); });
    } else if (exports) {
      ShowExport();
      OpenInner("export", T_("programs_export", "Export"), [this] { Go(Page::Home); });
    } else if (repository) {
      ShowFoot({});
      OpenInner("repository " + repository->key, RepositoryName(*repository), [this] {
        // back to the page that led to this one, and else to the list
        const auto back = cameToIt_ ? context().back : nullptr;
        if (back) {
          back();
        } else {
          Go(Page::Home);
        }
      });
    } else {
      ShowFoot({});
      CloseInner();
    }
  }

  // The repository that the page was opened for, once its list is here: it stays the list
  // where the repository isn't in it.
  void OpenWanted() {
    if (!shown_ || !shown_->repositories || !shown_->repositories->read) return;
    if (shown_->repositories->read->state == urnet::SidecarReadLoading) return;
    repository_ = std::exchange(wanted_, {});
    cameToIt_ = OpenRepository() != nullptr;
    if (cameToIt_) page_ = Page::Repository;
  }

  // The finished repository whose page is open, null where it is gone.
  const Repository* OpenRepository() const {
    if (!shown_ || !shown_->repositories) return nullptr;
    for (const Repository& each : ValuesOf(shown_->repositories->rows)) {
      if (each.key == repository_ && !each.unfinished) return &each;
    }
    return nullptr;
  }

  // Its address, and who may use it: read once a page is open, never for the list.
  void ShowRepository(const Repository* repository) {
    const std::string facts = repository ? RepositoryFacts(*repository) : std::string();
    repositoryFacts_->set_text(facts);
    repositoryFacts_->set_visible(!facts.empty());
    repositoryAddress_.Show(repository && !repository->address.empty()
                                ? std::vector<std::string>{repository->key}
                                : std::vector<std::string>{},
                            [&](Row& row, size_t) { DrawRepositoryAddress(row, *repository); });
    DrawKept(repository);
    repositoryFolders_.Show(repository && repository->can_open_folders
                                ? std::vector<std::string>{repository->key}
                                : std::vector<std::string>{},
                            [&](Row& row, size_t) {
                              row.SetTitle(T_("repo_folders_title", "Rules for folders"));
                              row.SetGo();
                              row.OnPress([this, key = repository->key, name = repository->name] {
                                context().open(FoldersRoute(key, name));
                              });
                            });
    if (repository && !accessHolder_) {
      accessHolder_ = &Hold<AccessController, RepositoryAccess::Snapshot>(
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openTeamProjectsViewController(api);
          },
          [this](const RepositoryAccess::Snapshot* access) { access_->Show(access); });
    }
    access_->Open(repository ? repository->key : std::string(),
                  repository ? repository->name : std::string());
  }

  // Whether what is opened from it stays on this device. The switch shows what the core has,
  // never the press alone.
  void DrawKept(const Repository* repository) {
    repositoryKept_.Show(repository && repository->can_keep_offline
                             ? std::vector<std::string>{repository->key}
                             : std::vector<std::string>{},
                         [&](Row& row, size_t) {
                           row.SetTitle(T_("storage_keep_offline", "Keep offline"));
                           row.SetNoteLines(-1);
                           row.SetNote(T_("storage_keep_offline_note",
                                          "What you open from it stays on this device, so it opens "
                                          "while the device that holds your storage is away. "
                                          "Nothing is downloaded ahead."));
                           row.SetSwitch(repository->keeps_offline,
                                         [this, key = repository->key](bool keep) {
                                           Act([key, keep](const Controller& c) {
                                             c.setRepositoryKeptOffline(key, keep);
                                           });
                                           DrawKept(OpenRepository());
                                         });
                           row.SetBusy(shown_->act_id == urnet::SidecarStorageActOffline);
                         });
  }

  // ST4: no cap or a size, with what follows from one below what is used.
  void ShowCap() {
    const urnet::SidecarStoragePart& part = *shown_->part;
    if (capWas_ != part.cap_byte_count) {
      // the choice is of the cap it was made over
      capWas_ = part.cap_byte_count;
      chosen_ = part.cap_byte_count;
    }
    const bool saving = shown_->act_id == urnet::SidecarStorageActCap;
    capUsed_->set_text(
        Format(T_("storage_used_now", "{} used now"), SizeInSentence(part.used_byte_count)));
    std::vector<int64_t> choices = ValuesOf(part.cap_choices);
    if (part.has_usual_cap) choices.insert(choices.begin(), urnet::SidecarStorageCapUsual);
    std::vector<std::string> keys;
    for (const int64_t size : choices) keys.push_back(std::to_string(size));
    sizes_.Show(keys, [this, &choices, saving](Row& row, size_t index) {
      const int64_t size = choices[index];
      row.SetTitle(size == urnet::SidecarStorageCapUsual
                       ? std::string(T_("storage_cache_default", "The usual size"))
                   : size == 0 ? std::string(T_("storage_cap_none", "No cap"))
                               : Size(size));
      row.SetChoice(size == chosen_);
      row.OnPress([this, size] {
        chosen_ = size;
        ShowPage();
      });
      row.set_sensitive(!saving);
    });
    const std::string partId = part.id;
    ShowFoot({{ButtonKind::Primary,
               {T_("save", "Save"),
                [this, partId] {
                  Act([partId, size = chosen_](const Controller& c) { c.saveCap(partId, size); });
                },
                false, chosen_ != part.cap_byte_count},
               saving}});
    ShowEffect(IsStore(part), {});
    Ask<std::string>([size = chosen_](const Controller& c) { return c.getCapEffect(size); },
                     [this, size = chosen_](const std::string& effect) {
                       if (page_ != Page::Cap || size != chosen_ || !shown_ || !shown_->part)
                         return;
                       ShowEffect(IsStore(*shown_->part), effect);
                     });
  }

  void ShowEffect(bool store, const std::string& effect) {
    capEffect_->set_text(effect == urnet::SidecarStorageCapRefuses
                             ? T_("storage_cap_refuses",
                                  "That’s less than is used now. New files, mail and history "
                                  "aren’t saved until there’s room. Nothing is deleted.")
                         : effect == urnet::SidecarStorageCapLetsGo
                             ? T_("storage_cap_lets_go",
                                  "That’s less than is used now, so copies used longest ago leave "
                                  "this device. What waits to sync or is kept offline stays.")
                         : store ? T_("storage_cap_store_note",
                                      "At the cap, new files, mail and history aren’t saved until "
                                      "there’s room. Reading and deleting still work.")
                                 : T_("storage_cap_cache_note",
                                      "Copies used longest ago leave first. What waits to sync or "
                                      "is kept offline never does."));
  }

  // ST5: a sealed copy of the store in a folder the person chose.
  void ShowExport() {
    const std::string waits = WaitsLine(*shown_);
    exportWaits_->set_text(waits);
    exportWaits_->set_visible(!waits.empty());
    const std::string state = shown_->export_ ? shown_->export_->state_id : std::string();
    const bool running = state == urnet::SidecarStorageExportRunning;
    const bool failed = state == urnet::SidecarStorageExportFailed;
    const bool done = state == urnet::SidecarStorageExportDone;
    exportLeftOut_.set_visible(done && 0 < shown_->export_->left_out_count);
    if (running || done) {
      const std::string size = SizeInSentence(shown_->export_->byte_count);
      exportCard_.set_visible(true);
      if (running) {
        exportProgress_.Show({}, size, T_("storage_export_copying", "Copying"));
      } else {
        exportProgress_.Show(ProgressOfCount(1, 0, 1),
                             Format(T_("storage_export_done", "Exported · {}"), size));
      }
    }
    if (failed) {
      const std::string& why = shown_->export_->error_text;
      exportStopped_.Show(why.empty() ? T_("storage_export_stopped", "The export stopped") : why);
    }
    exportOpen_->set_visible(running);
    if (running) {
      ShowFoot({});
    } else if (failed) {
      ShowFoot({{ButtonKind::Primary, {T_("templates_resume", "Resume"), [this] {
                                         Act([](const Controller& c) { c.resumeExport(); });
                                       }}}});
    } else {
      ShowFoot({{ButtonKind::Primary,
                 {T_("storage_export_choose", "Choose a folder"), [this] { ChooseFolder(); }, false,
                  waits.empty()}}});
    }
  }

  void ChooseFolder() {
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(T_("storage_export_choose", "Choose a folder"));
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    dialog->select_folder(
        *window, [this, dialog, alive = alive()](const Glib::RefPtr<Gio::AsyncResult>& result) {
          std::string path;
          try {
            if (const auto folder = dialog->select_folder_finish(result)) path = folder->get_path();
          } catch (const Glib::Error&) {
            return;  // closed without a choice
          }
          if (alive.expired()) return;
          // one on a phone or a server that has no path here
          if (path.empty()) {
            ShowToast(*this, T_("takeout_error_folder",
                                "The folder can’t be written to. Choose another one."));
            return;
          }
          Act([path](const Controller& c) { c.startExport(path); });
        });
  }

  const bool signedOut_;  // out of the network, keeping its storage
  std::optional<Snapshot> shown_;
  Page page_ = Page::Home;
  bool opensNew_ = route().argument == kNewRepository;
  bool opensExport_ = route().argument == kExport;  // what the page was opened for
  std::string wanted_ = OneOf(route().argument);
  bool cameToIt_ = false;  // to the open repository, from a page that led here
  PlanEndCard planEnd_{[this](const Route& route) { OpenAction(context(), route); }};
  int64_t chosen_ = 0;
  std::optional<int64_t> capWas_;
  std::string takeoutLine_ = TakeoutLine(nullptr);

  MessageCard notice_;
  EnclaveCard enclaveCard_{{[this](std::function<void(const EnclaveCard::Controller&)> act) {
                              if (enclave_) enclave_->Act(std::move(act));
                            },
                            [this] { return CanAskPassword(); },
                            [this](const Route& route) { this->context().open(route); }}};
  ControllerHolder<EnclaveCard::Controller, EnclaveCard::Snapshot>* enclave_ = nullptr;
  std::optional<EnclaveCard::Snapshot> enclaveShown_;
  MessageCard moving_;
  MessageCard notOpen_;
  Column content_;
  ReadBox read_;
  std::optional<LeftStorage> left_;
  ControllerHolder<LeftController, LeftSnapshot>* leftHolder_ = nullptr;
  std::optional<GoCompiler> compiler_;
  ControllerHolder<CompilerController, CompilerSnapshot>* compilerHolder_ = nullptr;
  Gtk::Box attention_{Gtk::Orientation::VERTICAL, 0};
  Glib::ustring attentionTitle_;
  MessageCard partsUnread_;
  KeyedGroup where_;
  MessageCard whereUnread_;
  Gtk::Box about_{Gtk::Orientation::VERTICAL, kGapTight};
  std::vector<std::string> aboutShown_;
  Gtk::Label* partTitle_ = nullptr;
  KeyedGroup part_;
  KeyedGroup more_;
  std::optional<Repositories> repositories_;
  // the open one
  std::string repository_;
  Gtk::Label* repositoryFacts_ = nullptr;
  KeyedGroup repositoryAddress_;
  KeyedGroup repositoryKept_;
  KeyedGroup repositoryFolders_;
  std::optional<RepositoryAccess> access_;
  ControllerHolder<AccessController, RepositoryAccess::Snapshot>* accessHolder_ = nullptr;

  MessageCard innerNotice_;
  Gtk::Label* capUsed_ = nullptr;
  KeyedGroup sizes_;
  Gtk::Label* capEffect_ = nullptr;
  Gtk::Label* exportAbout_ = nullptr;
  Gtk::Label* exportWaits_ = nullptr;
  Group exportCard_;
  Progress exportProgress_;
  Gtk::Box exportLeftOut_{Gtk::Orientation::VERTICAL, 0};
  MessageCard exportStopped_;
  Gtk::Label* exportOpen_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const std::string& where) {
  Snapshot storage;
  storage.read = SampleRead<urnet::SidecarReadState>("content");
  storage.where = urnet::SidecarStorageWhere{};
  storage.where->id = where;
  storage.where->holder_name = "nas";
  storage.part = urnet::SidecarStoragePart{};
  storage.part->id = urnet::SidecarStoragePartStore;
  storage.part->used_byte_count = 12'400'000'000;
  storage.part->cap_byte_count = 50'000'000'000;
  storage.part->disk_byte_count = 512'000'000'000;
  storage.part->cap_choices = urnet::Int64List{
      0, 10'000'000'000, 20'000'000'000, 50'000'000'000, 100'000'000'000, 500'000'000'000};
  storage.part->disk_free_byte_count = 201'000'000'000;
  storage.can_export = true;
  storage.can_choose_indexer = true;
  return storage;
}

// Three people: one until a day, one on one device alone, and one with no end.
RepositoryAccess::Snapshot SampleAccess(const std::string& key) {
  RepositoryAccess::Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.page.emplace();
  auto& page = *snapshot.page;
  page.key = key;
  page.read_id = urnet::SidecarReadContent;
  page.can_manage = page.can_show = page.shown = true;
  const auto add = [&page](const char* person, const char* access, int64_t until, bool one) {
    urnet::SidecarTeamProjectAccess each;
    each.key = person;
    each.person_name = person;
    each.device_name = "sam-laptop";
    each.access_id = access;
    each.until_millis = until;
    each.one_device = one;
    if (!page.access) page.access.emplace();
    page.access->push_back(each);
  };
  add("sam@example.com", urnet::SidecarAccessReader, 1'798'300'000'000, false);
  add("a-person-with-a-long-address-of-their-own@example.com", urnet::SidecarAccessWriter,
      1'798'300'000'000, true);
  add("", urnet::SidecarAccessReader, 0, false);
  return snapshot;
}

urnet::SidecarStorageRepositories SampleRepositories() {
  urnet::SidecarStorageRepositories repositories;
  repositories.read = SampleRead<urnet::SidecarReadState>("content");
  repositories.can_make = repositories.has_team = true;
  const auto add = [&repositories](const char* name, const char* access) {
    urnet::SidecarStorageRepository one;
    one.key = "0193c2f0-7a1b-7c3d-9e4f-5a6b7c8d9e0" +
              std::to_string(repositories.rows ? repositories.rows->size() : 0);
    one.name = name;
    one.access_id = access;
    one.address = "https://git.example/" + one.key;
    if (!repositories.rows) repositories.rows.emplace();
    repositories.rows->push_back(one);
  };
  add("notes", urnet::SidecarStorageRepositoryWrites);
  add("a-repository-with-a-very-long-name-of-its-own", urnet::SidecarStorageRepositoryReads);
  add("begun-here", urnet::SidecarStorageRepositoryWrites);
  add("begun-there", urnet::SidecarStorageRepositoryClosed);
  add("", urnet::SidecarStorageRepositoryClosed);
  auto& rows = *repositories.rows;
  rows[1].for_team = rows[2].unfinished = rows[3].unfinished = true;
  rows[3].device_name = "office-desktop";
  rows[2].address = rows[3].address = rows[4].address = {};
  return repositories;
}

Areas::Factory Inner(Snapshot sample, bool cap) {
  return [sample = std::move(sample), cap](const ScreenContext& context) -> Screen* {
    auto* screen = Gtk::make_managed<StorageScreen>(context);
    screen->ShowSample(sample);
    screen->OpenSample(cap);
    return screen;
  };
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, Areas::Factory factory) {
    areas.AddPreview(name, {Section::Account, {}, std::move(factory)});
  };
  Snapshot island = Sample(urnet::SidecarStorageWhereIsland);
  island.can_pair = true;
  island.paired_count = 2;
  add("storage", MakesSample<StorageScreen>(island));
  const auto left = [&add](const char* name, Snapshot sample) {
    add(name, [sample = std::move(sample)](const ScreenContext& context) -> Screen* {
      auto* screen = Gtk::make_managed<StorageScreen>(context);
      screen->ShowSample(sample);
      screen->ShowLeftSample();
      return screen;
    });
  };
  left("storage-left", island);
  // a restarted enclave of the person's own cloud: nothing opens before their yes
  add("storage-enclave-locked", [](const ScreenContext& context) -> Screen* {
    auto* screen = Gtk::make_managed<StorageScreen>(context);
    Snapshot unread;
    unread.read = SampleRead<urnet::SidecarReadState>("failed", "none", true);
    screen->ShowSample(unread);
    screen->ShowEnclaveSample(SampleEnclave(urnet::SidecarStorageEnclaveLocked));
    return screen;
  });

  const auto compiler = [&add, island](const std::string& name, const std::string& error) {
    add(name, [island, error](const ScreenContext& context) -> Screen* {
      CompilerSnapshot kept;
      kept.kept_byte_count = 412'000'000;
      kept.can_remove = true;
      kept.error_id = error;
      auto* screen = Gtk::make_managed<StorageScreen>(context);
      screen->ShowSample(island);
      screen->ShowCompilerSample(kept);
      return screen;
    });
  };
  compiler("storage-compiler", {});
  compiler("storage-compiler-busy", urnet::SidecarGoAppErrorNotAllowed);

  Snapshot git = island;
  git.repositories.emplace();
  git.repositories->read = SampleRead<urnet::SidecarReadState>("empty");
  git.repositories->can_make = true;
  add("storage-repositories-none", MakesSample<StorageScreen>(git));
  git.repositories = SampleRepositories();
  add("storage-repositories", MakesSample<StorageScreen>(git));
  git.repositories->rows->front().can_keep_offline = true;
  git.repositories->rows->front().keeps_offline = true;
  const auto access = [&add, &git](const std::string& name,
                                   const RepositoryAccess::Snapshot& sample) {
    add(name, [git, sample](const ScreenContext& context) -> Screen* {
      auto* screen = Gtk::make_managed<StorageScreen>(context);
      screen->ShowRepositorySample(git, sample);
      return screen;
    });
  };
  RepositoryAccess::Snapshot open = SampleAccess(git.repositories->rows->front().key);
  access("storage-repository", open);
  open.page->end.emplace();
  open.page->end->id = 1;
  open.page->end->access = open.page->access->front();
  access("storage-repository-end", open);
  open.page->end.reset();
  open.notice.emplace();
  open.notice->act_id = urnet::SidecarTeamProjectActEnd;
  open.notice->error_id = urnet::SidecarTeamProjectErrorUnsure;
  access("storage-repository-unsure", open);
  open.notice.reset();
  open.page->shown = false;
  open.page->access.reset();
  access("storage-repository-off", open);
  open.page->can_manage = open.page->can_show = false;
  open.page->answered_on_name = "office-desktop";
  access("storage-repository-elsewhere", open);
  const auto newRepository = [&add](const std::string& name, const Snapshot& sample,
                                    const std::string& asked) {
    add(name, [sample, asked](const ScreenContext& context) -> Screen* {
      auto* screen = Gtk::make_managed<StorageScreen>(context);
      screen->ShowNewRepositorySample(sample, asked);
      return screen;
    });
  };
  newRepository("storage-repository-new", git, {});
  git.repositories->making = true;
  newRepository("storage-repository-making", git, "notes");
  git.repositories->making = false;
  git.repositories->answer.emplace();
  git.repositories->answer->name = "notes";
  add("storage-repository-made", MakesSample<StorageScreen>(git));
  git.repositories->answer->refusal_id = urnet::SidecarRepositoryRefusedUnfinished;
  newRepository("storage-repository-unfinished", git, "notes");
  git.repositories->answer->refusal_id = urnet::SidecarRepositoryRefusedTaken;
  git.repositories->answer->repository = git.repositories->rows->front();
  newRepository("storage-repository-taken", git, "notes");

  Snapshot apart = island;
  apart.join_state_id = urnet::SidecarStorageJoinCompare;
  apart.can_bring_back = apart.can_keep_copies = true;
  apart.conflict_count = 3;
  add("storage-apart", MakesSample<StorageScreen>(apart));
  Snapshot signedOut = island;
  signedOut.apart_id = urnet::SidecarStorageApartSignedOut;
  add("storage-apart-signed-out", MakesSample<StorageScreen>(signedOut));
  Snapshot someLeft = island;
  someLeft.apart_id = urnet::SidecarStorageApartSomeLeft;
  someLeft.apart_names = std::vector<std::string>{"notes", "projects/a-website"};
  someLeft.apart_more_count = 2;
  add("storage-apart-some-left", MakesSample<StorageScreen>(someLeft));
  apart.not_open_id = urnet::SidecarStorageNotOpenHeld;
  add("storage-not-open", MakesSample<StorageScreen>(apart));

  Snapshot pro = island;
  pro.included_byte_count = 10'000'000'000;
  pro.can_move_to_hosted = true;
  add("storage-pro", MakesSample<StorageScreen>(pro));
  Snapshot hosted = Sample(urnet::SidecarStorageWhereHosted);
  hosted.part->id = "cache";
  hosted.hosted_byte_count = 3'200'000'000;
  hosted.included_byte_count = 10'000'000'000;
  add("storage-included", MakesSample<StorageScreen>(hosted));

  Snapshot indexer = Sample(urnet::SidecarStorageWhereIndexer);
  indexer.part->id = "cache";
  indexer.part->cap_byte_count = 0;
  indexer.moving = urnet::SidecarStorageMoving{urnet::SidecarStorageMovingWaits, "nas"};
  indexer.sync = urnet::SidecarStorageSync{urnet::SidecarStorageSyncOffline, "nas", 12};
  indexer.full_holder_name = "nas";
  indexer.can_export = false;
  indexer.read = SampleRead<urnet::SidecarReadState>("content", "offline", true);
  add("storage-indexer", MakesSample<StorageScreen>(indexer));
  indexer.sync->state_id = urnet::SidecarStorageSyncWaiting;
  indexer.sync->waits_id = urnet::SidecarStorageWaitsFull;
  indexer.conflict_count = 1;
  add("storage-waits", MakesSample<StorageScreen>(indexer));

  Snapshot cloud = Sample(urnet::SidecarStorageWhereCloudVm);
  cloud.where->account_name = "side-project-4417";
  cloud.where->cloud_id = urnet::SidecarStorageCloudGoogle;
  cloud.where->grace_ends_at_millis = 1'799'000'000'000;
  cloud.full_holder_name = "nas";
  cloud.notice_id = "refused";
  cloud.unread_part_ids = urnet::StringList{"cache"};
  add("storage-cloud", MakesSample<StorageScreen>(cloud));

  Snapshot loading;
  loading.read = SampleRead<urnet::SidecarReadState>("loading");
  add("storage-loading", MakesSample<StorageScreen>(loading));
  Snapshot failed;
  failed.read = SampleRead<urnet::SidecarReadState>("failed", "none", true);
  add("storage-failed", MakesSample<StorageScreen>(failed));
  left("storage-failed-left", failed);

  add("storage-cap", Inner(island, true));
  Snapshot running = island;
  running.export_ = urnet::SidecarStorageExport{};
  running.export_->state_id = urnet::SidecarStorageExportRunning;
  running.export_->byte_count = 3'100'000'000;
  add("storage-export", Inner(running, false));
  running.export_->state_id = urnet::SidecarStorageExportFailed;
  add("storage-export-stopped", Inner(running, false));
}
#endif

}  // namespace

void AddStorageHome(Areas& areas) {
  areas.AddScreen("ST3", MakesScreen<StorageScreen>());
  areas.AddScreen(kSignedOutStorage, [](const ScreenContext& context) -> Screen* {
    return Gtk::make_managed<StorageScreen>(context, true);
  });
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
