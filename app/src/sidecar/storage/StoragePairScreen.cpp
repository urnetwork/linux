// ST18: the devices this one pairs with while each keeps its own storage, and the
// number two of them compare.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStoragePairingViewController;
using Snapshot = urnet::SidecarStoragePairingSnapshot;
using Device = urnet::SidecarStoragePairingRow;

std::string DeviceName(const std::string& name) {
  return name.empty() ? T_("remote_harnesses_unnamed", "Unnamed device")
                      : SanitizeExternalDisplayText(name);
}

Glib::ustring GroupTitle(const Device& device) {
  if (device.group_id == urnet::SidecarPairingGroupWaiting)
    return T_("bot_work_waiting", "Waiting");
  if (device.group_id == urnet::SidecarPairingGroupPaired)
    return T_("storage_pair_paired", "Paired");
  if (device.group_id == urnet::SidecarPairingGroupCandidate)
    return T_("storage_pair_nearby", "Ready to pair");
  if (device.group_id == urnet::SidecarPairingGroupEnded)
    return T_("storage_pair_ended", "Pairing ended");
  return device.group_id;
}

std::string StateWords(const Device& device) {
  if (device.ending_waits) return T_("storage_pair_wait", "Waiting for the other device");
  if (device.state_id == "incoming") return T_("storage_pair_asks", "Wants to pair");
  if (device.group_id == urnet::SidecarPairingGroupWaiting && device.action_id.empty()) {
    return T_("storage_pair_wait", "Waiting for the other device");
  }
  if (device.receives_mail) return T_("storage_pair_mail", "Receives your mail");
  return {};
}

std::string CannotPair(const std::string& reason) {
  if (reason == urnet::SidecarPairingReasonIndexer)
    return T_("storage_pair_replaced",
              "A store indexer replaces pairing with shared storage for all your devices.");
  if (reason == urnet::SidecarPairingReasonHosted)
    return T_("storage_hosted_line",
              "Compute plans and Team keep a hosted copy of your storage, encrypted so only your "
              "devices can read it.");
  return T_("storage_unread", "Your storage couldn’t be read.");
}

class StoragePairScreen : public ListScreen<Controller, Snapshot, Device> {
 public:
  explicit StoragePairScreen(const ScreenContext& context)
      : ListScreen(context, T_("storage_pair_title", "Paired devices")) {
    head().AddCard(notice_);
    intro_ = head().AddNote({});
    open_ = head().AddNote(
        T_("storage_pair_open", "Pairing is open. Choose a device or wait for an offer."));
    head().AddBlock(read());
    list().MakeCards([this](Row& row, const Device& device) { DrawDevice(row, device); },
                     GroupTitle);
    check_ = inner().AddNote({});
    inner().AddCard(number_);
    // what stands here before a first snapshot is the read alone
    intro_->set_visible(false);
    open_->set_visible(false);
    ShowMenu();
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStoragePairingViewController(api);
    });
  }

 protected:
  void OnInner() override {
    ListScreen::OnInner();
    ShowMenu();
  }

  void Draw(const Snapshot* snapshot) override {
    const std::string acting = snapshot ? snapshot->acting_key : "";
    const bool marks = acting != acting_;
    acting_ = acting;
    ShowRows(snapshot, {T_("storage_pair_none", "No paired devices yet"),
                        T_("storage_unread", "Your storage couldn’t be read.")});
    if (marks) list().RedrawRows();
    notice_.Show(snapshot ? NoticeText(snapshot->notice_id, snapshot->notice_text) : "",
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    intro_->set_visible(snapshot != nullptr);
    open_->set_visible(snapshot && snapshot->open);
    if (!snapshot) {
      ShowFoot({});
      CloseInner();
      return;
    }
    intro_->set_text(
        snapshot->can_pair
            ? T_("storage_pair_intro",
                 "Paired devices can reach each other’s services and agents and read mail from the "
                 "receiving device. Each keeps its own storage. Keep the app open on both devices.")
            : CannotPair(snapshot->reason_id));
    if (!snapshot->can_pair) read().set_visible(false);
    if (snapshot->number) {
      ShowNumber(*snapshot->number, snapshot->acting_key == snapshot->number->key);
      return;
    }
    number_.Show({});
    CloseInner();
    if (snapshot->can_pair && !snapshot->open) {
      ShowFoot({{ButtonKind::Primary,
                 {T_("storage_pair_start", "Pair a device"),
                  [this] { Act([](const Controller& c) { c.openPairing(); }); }},
                 snapshot->opening}});
    } else {
      ShowFoot({});
    }
  }

 private:
  // Of the list, not of the number: one storage in pairing's place, which is Burner's,
  // where an indexer is set up.
  void ShowMenu() {
    if (!openKey().empty()) return SetMenu({});
    SetMenu({{T_("storage_pair_choose", "Choose a store indexer"),
              [this] { this->context().follow(Section::Burner, {Route{"B10"}}); }}});
  }

  void DrawDevice(Row& row, const Device& device) {
    const std::string name = DeviceName(device.device_name);
    row.SetTitle(name);
    row.ShowWhole();
    row.SetNote(JoinFacts({StateWords(device), AgoText(device.since_millis)}));
    const std::string key = device.key;
    if (device.action_id == urnet::SidecarPairingActionOffer) {
      row.SetAction({T_("storage_pair_act", "Pair"),
                     [this, key] { Act([key](const Controller& c) { c.offer(key); }); }});
    } else if (device.action_id == urnet::SidecarPairingActionCompare) {
      row.SetAction({T_("storage_pair_compare", "Compare"),
                     [this, key] { Act([key](const Controller& c) { c.compare(key); }); }});
    } else if (device.action_id == urnet::SidecarPairingActionUnpair) {
      row.SetAction(
          {T_("storage_pair_unpair", "Unpair"), [this, key, name] { AskUnpair(key, name); }, true});
    } else {
      row.SetValue({});
    }
    row.SetSelected(key == openKey());
    row.SetBusy(key == acting_);
  }

  void AskUnpair(const std::string& key, const std::string& name) {
    Confirm(*this,
            {Format(T_("storage_pair_unpair_title", "Unpair {}?"), InSentence(name)),
             T_("storage_pair_unpair_body",
                "After that, neither device reaches the other’s services, agents or mail. Each "
                "keeps its own storage."),
             T_("storage_pair_unpair", "Unpair"), true},
            // a pairing that ended by itself meanwhile takes no act: the controller
            // knows the key no more
            [this, key] { Act([key](const Controller& c) { c.unpair(key); }); });
  }

  // The number both devices show. Only the person can say that they are the same.
  void ShowNumber(const urnet::SidecarStoragePairingNumber& number, bool confirming) {
    check_->set_text(Format(T_("storage_pair_check", "Check that {} shows the same number."),
                            InSentence(DeviceName(number.device_name))));
    number_.Show(number.number_text);
    const auto confirm = [this, version = number.version](bool matches) {
      return [this, version, matches] {
        Act([version, matches](const Controller& c) { c.confirm(version, matches); });
      };
    };
    ShowFoot({{ButtonKind::Secondary,
               {T_("storage_pair_mismatch", "Doesn’t match"), confirm(false), false, !confirming}},
              {ButtonKind::Primary,
               {T_("storage_pair_match", "Numbers match"), confirm(true)},
               confirming}});
    OpenInner(number.key, T_("storage_pair_compare", "Compare"),
              [this] { Act([](const Controller& c) { c.closeNumber(); }); });
  }

  std::string acting_;
  MessageCard notice_;
  Gtk::Label* intro_ = nullptr;
  Gtk::Label* open_ = nullptr;
  Gtk::Label* check_ = nullptr;
  TextCard number_{true};
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.can_pair = true;
  urnet::SidecarStoragePairingRowList rows;
  const auto add = [&rows](const char* key, const char* group, const char* name, const char* state,
                           const char* action) -> Device& {
    Device device;
    device.key = key;
    device.group_id = group;
    device.device_name = name;
    device.state_id = state;
    device.action_id = action;
    device.since_millis = 1'766'000'000'000;
    rows.push_back(device);
    return rows.back();
  };
  add("1", urnet::SidecarPairingGroupWaiting, "sam-phone", "incoming",
      urnet::SidecarPairingActionCompare);
  add("2", urnet::SidecarPairingGroupWaiting, "studio", "offered", "");
  add("3", urnet::SidecarPairingGroupPaired, "nas", "paired", urnet::SidecarPairingActionUnpair)
      .receives_mail = true;
  add("4", urnet::SidecarPairingGroupPaired, "", "paired", urnet::SidecarPairingActionUnpair);
  add("5", urnet::SidecarPairingGroupCandidate, "travel-laptop-with-a-long-name-from-the-office",
      "", urnet::SidecarPairingActionOffer);
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<StoragePairScreen>(sample)});
  };
  add("pair", Sample());
  Snapshot number = Sample();
  number.number = urnet::SidecarStoragePairingNumber{
      4, "1", "sam-phone",
      "04271 55830 19962 70418\n88105 32764 90031 45527\n61390 07745 22816 53904"};
  add("pair-number", number);
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  none.can_pair = true;
  add("pair-none", none);
  Snapshot off;
  off.read = SampleRead<urnet::SidecarReadState>("empty");
  off.reason_id = urnet::SidecarPairingReasonIndexer;
  add("pair-replaced", off);
}
#endif

}  // namespace

void AddPairedDevices(Areas& areas) {
  areas.AddScreen("ST18", MakesScreen<StoragePairScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
