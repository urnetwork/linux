// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/CloudMachinesScreen.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/SignInPage.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/storage/Storage.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarCloudMachinesViewController;
using Machine = urnet::SidecarCloudMachine;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string NoticeWords(const urnet::SidecarCloudMachinesSnapshot& snapshot,
                        const std::string& cloud) {
  const std::string& notice = snapshot.notice_id;
  if (notice.empty()) return {};
  if (notice == urnet::SidecarCloudMachineNoticeSignedIn)
    return T_("cloud_notice_signed_in",
              "This device can manage it "
              "now.");
  if (notice == urnet::SidecarCloudMachineNoticeResized)
    return T_("cloud_notice_resized", "The machine was resized.");
  if (notice == urnet::SidecarCloudMachineNoticeDeleted)
    return T_("cloud_notice_deleted", "Deleted.");
  if (notice == urnet::SidecarCloudMachineNoticeForgotten)
    return T_("cloud_forget_done",
              "It’s off the list. If it still runs, it goes on costing money until you delete it "
              "in the cloud’s console.");
  if (notice == urnet::SidecarCloudMachineNoticeCheck)
    return T_("storage_act_check",
              "No answer came for that "
              "change. Check what’s shown "
              "here.");
  // the machine itself may be gone by then
  return CloudErrorWords(snapshot.notice_error_id,
                         snapshot.left_cloud_id.empty() ? cloud : snapshot.left_cloud_id);
}

// One that isn't made, or whose making failed, goes on in the setup. One that only a removed
// device wrote down is said to have failed too, and has nothing to go on with.
bool InSetup(const Machine& machine) {
  return !machine.is_unchecked && (machine.state_id == urnet::SidecarCloudMachineCreating ||
                                   machine.state_id == urnet::SidecarCloudMachineFailed);
}

// Who wrote such a machine down, and what it may cost.
std::string UncheckedLine(const Machine& machine) {
  const std::string device =
      machine.by_device_name.empty()
          ? std::string(T_("settings_confirm_no_device", "a device that was removed"))
          : InSentence(Shown(machine.by_device_name));
  return machine.by_device_removed
             ? Format(T_("cloud_unchecked_removed_line",
                         "Set up on {}, which was removed, and taken off the list there. Nobody "
                         "has checked it since, and it may still run and cost money."),
                      device)
             : Format(T_("cloud_unchecked_line",
                         "Set up on {}, which was removed. Nobody has checked it since, and it may "
                         "still run and cost money."),
                      device);
}

std::string UncheckedText(const Machine& machine) {
  return std::string(T_("cloud_unchecked_title", "Nobody has checked this server")) + "\n" +
         UncheckedLine(machine);
}

const Machine* MachineOf(const urnet::SidecarCloudMachinesSnapshot& snapshot,
                         const std::string& key) {
  if (key.empty()) return nullptr;
  if (snapshot.machine && snapshot.machine->key == key) return &*snapshot.machine;
  const auto& machines = ValuesOf(snapshot.machines);
  const auto found = std::find_if(machines.begin(), machines.end(),
                                  [&](const Machine& machine) { return machine.key == key; });
  return found == machines.end() ? nullptr : &*found;
}

// The machine that has a page now, "" for none: an unfinished machine has its card in the
// list alone.
std::string PageOf(const urnet::SidecarCloudMachinesSnapshot& snapshot) {
  const Machine* machine = MachineOf(snapshot, snapshot.machine_key);
  return machine && machine->is_unfinished ? std::string() : snapshot.machine_key;
}

}  // namespace

CloudDelete::CloudDelete(Gtk::Widget& over, const Machine& machine, std::function<void()> move,
                         std::function<void(bool)> confirmed, std::function<void()> left)
    : LiveSheet(over, T_("cloud_delete_ask", "Delete this machine?"), std::move(left)) {
  column().append(*MakeParagraph(machine.holds_store ? T_("cloud_error_holds_store",
                                                          "Your network’s storage is on it. "
                                                          "Move the storage first.")
                                                     : T_("cloud_delete_means",
                                                          "This deletes the machine and its "
                                                          "disk in your cloud. It can’t be "
                                                          "undone.")));
  if (machine.ends_indexer)
    column().append(*MakeParagraph(
        T_("cloud_delete_ends_indexer",
           "Your network then has no indexer until you set up another one.")));
  SetFoot(Action{T_("delete", "Delete"),
                 [this, confirmed = std::move(confirmed)] {
                   const bool with = withStore_;
                   const auto run = confirmed;
                   close();
                   run(with);
                 },
                 true});
  if (!machine.holds_store) return;
  // each time anew, never kept with the page
  primary()->set_sensitive(false);
  store_.Show({"move", "too"}, [&](Row& row, size_t index) {
    row.ShowWhole();
    if (index == 0) {
      row.SetTitle(T_("storage_move_title", "Move storage"));
      row.SetGo();
      row.OnPress([this, move = std::move(move)] {
        const auto run = move;
        close();
        run();
      });
    } else {
      row.SetTitle(T_("cloud_delete_store_too", "Delete the store too"));
      row.SetNote(T_("cloud_delete_means",
                     "This deletes the machine and its disk in your cloud. It can’t be undone."));
      row.SetNoteLines(-1);
      row.SetSwitch(false, [this](bool on) {
        withStore_ = on;
        primary()->set_sensitive(on);
      });
    }
  });
  column().append(store_);
}

CloudRemoved::CloudRemoved(Gtk::Widget& over, const Machine& machine,
                           std::function<void(bool)> confirmed, std::function<void()> left)
    : LiveSheet(over,
                T_("cloud_deleted_in_console", "I’ve already deleted it in the cloud’s console"),
                std::move(left)) {
  facts_.Show(CloudFacts(machine, true));
  column().append(facts_);
  SetFoot(Action{T_("remove", "Remove"),
                 [this, confirmed = std::move(confirmed)] {
                   const bool with = withStore_;
                   const auto run = confirmed;
                   close();
                   run(with);
                 },
                 true});
  if (!machine.holds_store) return;
  // each time anew, never kept with the page
  primary()->set_sensitive(false);
  store_.Show({"too"}, [this](Row& row, size_t) {
    row.ShowWhole();
    row.SetTitle(T_("cloud_delete_store_too", "Delete the store too"));
    row.SetSwitch(false, [this](bool on) {
      withStore_ = on;
      primary()->set_sensitive(on);
    });
  });
  column().append(store_);
}

CloudMachinesScreen::CloudMachinesScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("cloud_machines_title", "Cloud machines"), std::move(link)) {
  const auto refresh = [this] { Act([](const Controller& c) { c.refresh(); }); };
  column().AddBlock(unfinished_);
  column().AddCard(notice_);
  column().AddBlock(left_);
  column().AddCard(leftIndexer_);
  column().AddBlock(read_);
  read_.OnRetry(refresh);
  column().AddCard(machines_);
  column().AddCard(new_);

  inner().AddCard(openNotice_);
  inner().AddCard(signIn_);
  inner().AddBlock(link_);
  inner().AddCard(gone_);
  stoppedBy_ = inner().AddNote({});
  inner().AddBlock(machineRead_);
  machineRead_.OnRetry(refresh);
  inner().AddCard(unchecked_);
  inner().AddCard(state_);
  inner().AddCard(emptied_);
  inner().AddCard(facts_);
  inner().AddBlock(parts_);
  label_ = inner().AddNote({});
  bills_ = inner().AddNote({});
  inner().AddCard(size_);

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openCloudMachinesViewController(api);
  });
}

void CloudMachinesScreen::Draw(const Snapshot* snapshot) {
  if (snapshot && !std::exchange(asked_, true) && !route().argument.empty()) {
    Act([key = route().argument](const Controller& c) { c.open(key); });
  }
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  DrawUnfinished(snapshot);
  DrawList(snapshot);
  const std::string page = snapshot ? PageOf(*snapshot) : std::string();
  if (!page.empty()) {
    DrawMachine(*snapshot);
    OpenInner(page,
              snapshot->machine ? Glib::ustring(CloudKindWords(snapshot->machine->kind_id))
                                : T_("cloud_machines_title", "Cloud machines"),
              [this] { Act([](const Controller& c) { c.closeMachine(); }); });
  } else {
    picking_.clear();
    CloseInner();
  }
  DrawPick();
  KeepTiers(tiers_, snapshot && snapshot->needs_tiers, *this, context().host,
            [this] { Act([](const Controller& c) { c.cancelStart(); }); });
  DrawFoot(snapshot);
  // the menu of the machine that is open, made again only when it changed: it may be open
  const bool deletes = !page.empty() && snapshot->machine && !snapshot->needs_sign_in &&
                       snapshot->machine->state_id != urnet::SidecarCloudMachineEmptied &&
                       !snapshot->machine->is_unchecked;
  const std::string menu = !deletes ? "" : snapshot->act_id.empty() ? "delete" : "busy";
  if (menu == menu_) return;
  menu_ = menu;
  SetMenu(!deletes ? std::vector<Action>{}
                   : std::vector<Action>{{T_("delete", "Delete"),
                                          [this, page] {
                                            deletes_ = page;
                                            DrawPick();
                                          },
                                          true, menu == "delete"}});
}

// What was made of a machine before the app closed: what it may cost, and its Delete. It
// can't be put away. Only the machine that is open has an act or a notice.
void CloudMachinesScreen::DrawUnfinished(const Snapshot* snapshot) {
  std::vector<Machine> left;
  if (snapshot) {
    for (const Machine& machine : ValuesOf(snapshot->machines)) {
      if (machine.is_unfinished) left.push_back(machine);
    }
  }
  const bool same = std::equal(
      left.begin(), left.end(), cards_.begin(), cards_.end(),
      [](const Machine& machine, const auto& card) { return machine.key == card.first; });
  if (!same) {
    for (const auto& card : cards_) unfinished_.remove(*card.second);
    cards_.clear();
    for (const Machine& machine : left) {
      auto* card = Gtk::make_managed<AttentionCard>();
      unfinished_.append(*card);
      cards_.emplace_back(machine.key, card);
    }
  }
  unfinished_.set_visible(!cards_.empty());

  std::string said;
  for (size_t i = 0; i < left.size(); ++i) {
    const Machine& machine = left[i];
    const std::string& key = machine.key;
    const bool open = snapshot->machine_key == key;
    const std::string cloud = InSentence(CloudName(machine.cloud_id));
    const bool signsIn = open && snapshot->needs_sign_in &&
                         snapshot->act_id != urnet::SidecarCloudMachineActDelete;
    const bool idle = snapshot->act_id.empty();

    std::string words =
        signsIn
            ? Format(T_("cloud_unfinished_signin", "Sign in to {} to delete all of it."), cloud)
            : Format(T_("cloud_unfinished_line",
                        "Its setup didn’t finish. It may cost money in your {} account until you "
                        "delete it."),
                     cloud);
    const bool paged = open && snapshot->sign_in_page_id != urnet::SidecarSignInPageNone;
    const std::string note = paged  ? SignInPageText()
                             : open ? NoticeWords(*snapshot, machine.cloud_id)
                                    : std::string();
    if (open) said = words + "\n" + note;
    // which one it is, where the record has something to tell it by
    words += "\n" + JoinFacts({CloudKindWords(machine.kind_id), Shown(machine.region_id),
                               Shown(machine.account_name)});
    if (!note.empty()) words += "\n" + note;

    std::vector<Action> acts;
    if (signsIn) {
      acts.push_back({T_("cloud_sign_in_here", "Sign in here"),
                      [this, key] { Act([key](const Controller& c) { c.signInHere(key); }); },
                      false, idle});
    } else {
      acts.push_back({T_("delete", "Delete"),
                      [this, key] {
                        deletes_ = key;
                        DrawPick();
                      },
                      true, idle});
    }
    if (paged) {
      acts.push_back(OpenSignInPageAgain([this] {
        Act([](const Controller& c) { c.openSignInPageAgain(); });
      }));
    }
    if (open && snapshot->can_delete_removed) {
      acts.push_back(
          {T_("cloud_deleted_in_console", "I’ve already deleted it in the cloud’s console"),
           [this, key] {
             removes_ = key;
             DrawPick();
           },
           false, idle});
    }
    cards_[i].second->Show(T_("cloud_unfinished_title", "An unfinished machine is left"), words, {},
                           std::move(acts));
  }
  // what came of the person's own press is said once, and never the list as it opens
  if (!said.empty() && !said_.empty() && said != said_) Announce(*this, said);
  said_ = said;
}

void CloudMachinesScreen::DrawList(const Snapshot* snapshot) {
  const ReadView view = ReadViewFor(
      snapshot, ReadWords{T_("cloud_machines_none", "This device manages no cloud machines."),
                          T_("cloud_machines_unread",
                             "Your cloud machines couldn’t be "
                             "read.")});
  notice_.Show(
      snapshot && snapshot->machine_key.empty() ? NoticeWords(*snapshot, {}) : std::string(),
      Action{T_("dismiss", "Dismiss"),
             [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
  left_.ShowLeft(snapshot ? snapshot->left_cloud_id : std::string(),
                 snapshot ? snapshot->left : std::nullopt);
  leftIndexer_.Show(snapshot && snapshot->left_indexer
                        ? T_("cloud_left_indexer",
                             "Your network still counts this machine as its indexer. An Owner or "
                             "Admin has to end that before another one can be set up.")
                        : "");
  read_.Show(view);
  std::vector<Machine> machines;
  if (snapshot && view.body == ReadBody::Content) {
    for (const Machine& machine : ValuesOf(snapshot->machines)) {
      if (!machine.is_unfinished) machines.push_back(machine);
    }
  }
  // the controller has one machine at a time, and keeps to it while it works on it
  const bool held =
      snapshot && !snapshot->act_id.empty() && PageOf(*snapshot) != snapshot->machine_key;
  std::vector<std::string> keys;
  for (const Machine& machine : machines) keys.push_back(machine.key);
  machines_.Show(keys, [&](Row& row, size_t index) {
    const Machine& machine = machines[index];
    row.ShowWhole();
    row.SetTitle(CloudKindWords(machine.kind_id));
    SetTier(row, machine.tier_id);
    const std::string where = JoinFacts(
        {CloudName(machine.cloud_id), Shown(machine.region_id), Shown(machine.account_name)});
    row.SetNote(machine.is_unchecked ? UncheckedText(machine) + "\n" + where : where);
    row.SetNoteLines(-1);
    if (machine.is_unchecked) {
      row.SetGo();
    } else {
      ShowCloudState(row, machine.state_id);
    }
    row.SetSelected(snapshot->machine_key == machine.key);
    row.set_sensitive(!held);
    row.OnPress([this, machine] {
      if (InSetup(machine)) {
        context().open(CloudSetupRoute(machine.kind_id == urnet::SidecarCloudKindAgentsEnclave
                                           ? urnet::SidecarCloudForAgents
                                           : urnet::SidecarCloudForIndexer,
                                       machine.key));
      } else {
        Act([key = machine.key](const Controller& c) { c.open(key); });
      }
    });
  });
  const bool empty = snapshot && snapshot->read && snapshot->read->state == "empty";
  new_.Show(view.body == ReadBody::Content || empty ? std::vector<std::string>{"new"}
                                                    : std::vector<std::string>{},
            [&](Row& row, size_t) {
              row.SetTitle(T_("cloud_setup_entry", "In your own cloud"));
              row.SetGo();
              row.OnPress([this] { context().open(CloudSetupRoute()); });
            });
}

void CloudMachinesScreen::DrawMachine(const Snapshot& snapshot) {
  const Machine* machine = snapshot.machine ? &*snapshot.machine : nullptr;
  const bool signsIn = snapshot.needs_sign_in;
  const std::string cloud = machine ? machine->cloud_id : std::string();
  openNotice_.Show(NoticeWords(snapshot, cloud),
                   Action{T_("dismiss", "Dismiss"),
                          [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
  if (snapshot.sign_in_page_id != urnet::SidecarSignInPageNone) {
    signIn_.Show(SignInPageText(), OpenSignInPageAgain([this] {
                   Act([](const Controller& c) { c.openSignInPageAgain(); });
                 }));
  } else {
    signIn_.Show(signsIn ? T_("cloud_error_sign_in", "This device isn’t signed in to manage it.")
                         : Glib::ustring());
  }
  link_.Show(snapshot.can_paste_link, snapshot.link_error_id);
  gone_.Show(machine && snapshot.can_delete_removed ? std::vector<std::string>{"gone"}
                                                    : std::vector<std::string>{},
             [&](Row& row, size_t) {
               row.ShowWhole();
               row.SetTitle(T_("cloud_deleted_in_console",
                               "I’ve already deleted it in the cloud’s console"));
               row.OnPress([this, key = machine->key] {
                 removes_ = key;
                 DrawPick();
               });
               row.set_sensitive(snapshot.act_id.empty());
             });
  const std::string stopped =
      machine && !machine->reason_text.empty()
          ? Format(T_("cloud_stopped_by", "{0} stopped it: {1}"), InSentence(CloudName(cloud)),
                   InSentence(Shown(machine->reason_text)))
          : std::string();
  SetWords(*stoppedBy_, stopped);
  stoppedBy_->set_visible(!stopped.empty());

  // what the list knows of it stands while it is read, and when it can't be
  const std::string unread = T_("cloud_machines_unread", "Your cloud machines couldn’t be read.");
  ReadView view = snapshot.machine_read
                      ? ReadViewOf(*snapshot.machine_read, ReadWords{unread, unread})
                      : UnavailableView(ReadWords{unread, unread});
  if (machine && view.body != ReadBody::Content) {
    const bool quiet = view.body == ReadBody::Loading || signsIn;
    const bool retry = view.retry;
    view = ReadView{};
    view.body = ReadBody::Content;
    if (!quiet) view.stale = Staleness::RefreshFailed;
    view.retry = !quiet && retry;
  }
  machineRead_.set_visible(machine || !signsIn);
  machineRead_.Show(view);

  // what a removed device wrote down says nothing of the machine as it is now
  const bool unchecked = machine && machine->is_unchecked;
  unchecked_.Show(unchecked ? UncheckedText(*machine) : std::string());
  const std::vector<std::string> none;
  // what is left of it costs nothing: no state, no size and no price
  const bool emptied = machine && machine->state_id == urnet::SidecarCloudMachineEmptied;
  std::string left;
  if (emptied) {
    left = Format(T_("cloud_emptied_line",
                     "The machine and its disk are deleted and cost nothing now. Some free parts "
                     "are left at {}."),
                  InSentence(CloudName(cloud)));
    if (snapshot.can_finish_delete && snapshot.finish_signs_in)
      left += std::string("\n") + T_("cloud_emptied_google_line",
                                     "Deleting them needs your Google sign-in once more.");
  }
  emptied_.Show(left);
  parts_.ShowParts(cloud, machine ? machine->parts : std::nullopt);
  state_.Show(machine && !unchecked && !emptied ? std::vector<std::string>{"state"} : none, [&](Row& row, size_t) {
    row.SetTitle(CloudName(cloud));
    SetTier(row, machine->tier_id);
    row.SetNote(TierOffWords(machine->tier_off));
    row.SetNoteLines(-1);
    ShowCloudState(row, machine->state_id);
  });
  Machine told = machine ? *machine : Machine{};
  if (emptied) {
    told.size_id.clear();
    told.monthly_micros = 0;
  }
  facts_.Show(machine ? CloudFacts(told, false) : FactsCard::Facts{});
  const std::string label =
      machine && !unchecked && !emptied
          ? CloudLabelWords(machine->kind_id, cloud, machine->confidential_id)
          : std::string();
  SetWords(*label_, label);
  label_->set_visible(!label.empty());
  SetWords(*bills_, machine && !unchecked && !emptied ? CloudBillWords(cloud) : std::string());
  bills_->set_visible(machine && !unchecked && !emptied);
  DrawSize(snapshot);
}

// The size and the disk to change to, with the price of that, and the change itself once it
// differs from what is there.
void CloudMachinesScreen::DrawSize(const Snapshot& snapshot) {
  const Machine* machine = snapshot.machine ? &*snapshot.machine : nullptr;
  const bool idle = snapshot.act_id.empty();
  std::vector<std::string> keys;
  if (machine && !machine->is_unchecked && !snapshot.needs_sign_in &&
      machine->state_id != urnet::SidecarCloudMachineEmptied &&
      !ValuesOf(snapshot.size_ids).empty()) {
    keys = {"size", "disk"};
    if (snapshot.size_id != machine->size_id ||
        snapshot.disk_gib != machine->disk_byte_count >> 30) {
      keys.push_back("resize");
    }
  }
  size_.Show(keys, [&](Row& row, size_t index) {
    if (index < 2) {
      row.SetTitle(index == 0 ? T_("storage_move_size", "Size") : T_("cloud_disk", "Disk"));
      row.SetGo(index == 0 ? CloudSizeWords(snapshot.size_id) : CloudDiskWords(snapshot.disk_gib));
      row.OnPress([this, pick = keys[index]] {
        picking_ = pick;
        DrawPick();
      });
      row.set_sensitive(idle);
      return;
    }
    row.ShowWhole();
    row.SetTitle(T_("cloud_resize", "Resize"));
    row.SetNote(snapshot.price ? Format(T_("cloud_cost_month", "About {} a month"),
                                        CloudMoney(snapshot.price->monthly_micros))
                : snapshot.price_read && snapshot.price_read->can_retry
                    ? std::string(T_("cloud_price_unread", "The price couldn’t be read."))
                    : std::string(T_("cloud_price_reading", "Reading the price…")));
    const bool resizes = snapshot.act_id == urnet::SidecarCloudMachineActResize;
    row.SetAction({T_("change", "Change"),
                   [this] {
                     if (!shown_ || !shown_->price || !shown_->machine) return;
                     const auto& price = *shown_->price;
                     // the price that was shown is the one that is agreed to
                     Confirm(*this,
                             {T_("cloud_resize_ask", "Resize this machine?"),
                              Format(T_("cloud_resize_means",
                                        "The machine restarts. It will cost about {0} a month, "
                                        "billed by {1}."),
                                     CloudMoney(price.monthly_micros),
                                     InSentence(CloudName(shown_->machine->cloud_id))),
                              T_("cloud_resize", "Resize")},
                             [this, version = price.version] {
                               Act([version](const Controller& c) { c.resize(version); });
                             });
                   },
                   false, snapshot.can_resize && snapshot.price.has_value()});
    row.SetBusy(resizes);
  });
}

void CloudMachinesScreen::DrawPick() {
  const Machine* machine = shown_ && shown_->machine ? &*shown_->machine : nullptr;
  if (!machine || shown_->needs_sign_in || !shown_->act_id.empty()) picking_.clear();
  // the one on a card needn't be open, and one that is gone or at work isn't asked about
  const bool idle = shown_ && shown_->act_id.empty();
  const Machine* deletes = idle ? MachineOf(*shown_, deletes_) : nullptr;
  if (!deletes || (shown_->needs_sign_in && shown_->machine_key == deletes_)) {
    deletes_.clear();
    deletes = nullptr;
  }
  const Machine* removes =
      idle && shown_->can_delete_removed && shown_->machine_key == removes_
          ? MachineOf(*shown_, removes_)
          : nullptr;
  if (!removes) removes_.clear();
  Keep(
      pick_, !picking_.empty(),
      [&] {
        return std::make_unique<CloudPick>(
            *this, picking_ == "size" ? T_("storage_move_size", "Size") : T_("cloud_disk", "Disk"),
            [this, what = picking_](const std::string& id) {
              if (!shown_) return;
              const std::string size = what == "size" ? id : shown_->size_id;
              const int64_t disk = what == "size" ? shown_->disk_gib : std::stoll(id);
              Act([size, disk](const Controller& c) { c.setSize(size, disk); });
            },
            [this] { picking_.clear(); });
      },
      [&](CloudPick& sheet) {
        if (picking_ == "size") {
          sheet.Show(CloudSizes(ValuesOf(shown_->size_ids)), shown_->size_id);
        } else {
          sheet.Show(CloudDisks(shown_->disk_gib, machine->disk_byte_count >> 30),
                     std::to_string(shown_->disk_gib));
        }
      });
  Keep(
      deleting_, deletes != nullptr,
      [&] {
        return std::make_unique<CloudDelete>(
            *this, *deletes, [this] { context().open(Route{"ST7", storage::kMoveToDevice}); },
            [this, key = deletes->key, card = deletes->is_unfinished](bool withStore) {
              Act([key, withStore, card](const Controller& c) {
                if (card) {
                  // opened anew: one that was opened before the list was read isn't known to
                  // the controller, which would do nothing
                  c.closeMachine();
                  c.open(key);
                }
                c.delete_(key, withStore);
              });
            },
            [this] { deletes_.clear(); });
      },
      [](CloudDelete&) {});
  Keep(
      removing_, removes != nullptr,
      [&] {
        return std::make_unique<CloudRemoved>(
            *this, *removes,
            [this, key = removes->key](bool withStore) {
              Act([key, withStore](const Controller& c) { c.deleteRemoved(key, withStore); });
            },
            [this] { removes_.clear(); });
      },
      [](CloudRemoved&) {});
}

void CloudMachinesScreen::DrawFoot(const Snapshot* snapshot) {
  std::vector<FootButton> buttons;
  if (snapshot && !PageOf(*snapshot).empty()) {
    const std::string& act = snapshot->act_id;
    const std::string state = snapshot->machine ? snapshot->machine->state_id : std::string();
    const auto add = [&](ButtonKind kind, const Glib::ustring& label, const char* own,
                         std::function<void()> run, bool can) {
      buttons.push_back({kind, {label, std::move(run), false, can}, act == own});
    };
    const auto idle = [&](const char* own) { return act.empty() || act == own; };
    // a machine whose first read was refused is known by its key alone
    const std::string key = snapshot->machine_key;
    if (snapshot->machine && snapshot->machine->is_unchecked) {
      // nothing here can act on it: the cloud's own page can, and the list can let it go
      add(
          ButtonKind::Secondary, T_("cloud_forget", "Take it off the list"),
          urnet::SidecarCloudMachineActForget, [this, key] { AskForget(key); }, act.empty());
      if (const std::string& console = snapshot->machine->console_url;
          console.rfind("https://", 0) == 0) {
        add(
            ButtonKind::Primary, T_("cloud_unchecked_console", "Look at it in the cloud’s console"),
            "console", [console] { ext_launch::OpenUri(console); }, true);
      }
    } else if (state == urnet::SidecarCloudMachineEmptied) {
      // nothing that costs money or holds data is left, so it asks nothing
      if (snapshot->can_finish_delete || act == urnet::SidecarCloudMachineActDelete)
        add(
            ButtonKind::Primary, T_("cloud_finish_delete", "Delete the rest"),
            urnet::SidecarCloudMachineActDelete,
            [this, key] { Act([key](const Controller& c) { c.finishDelete(key); }); },
            snapshot->can_finish_delete);
    } else if (snapshot->needs_sign_in) {
      add(
          ButtonKind::Primary, T_("cloud_sign_in_here", "Sign in here"),
          urnet::SidecarCloudMachineActSignIn,
          [this, key] { Act([key](const Controller& c) { c.signInHere(key); }); },
          snapshot->can_sign_in);
    } else if (state == urnet::SidecarCloudMachineStopped) {
      add(
          ButtonKind::Primary, T_("svc_start_action", "Start"), urnet::SidecarCloudMachineActStart,
          [this, key] { Act([key](const Controller& c) { c.startMachine(key); }); },
          idle(urnet::SidecarCloudMachineActStart));
    } else if (state == urnet::SidecarCloudMachineRunning) {
      add(
          ButtonKind::Secondary, T_("bot_run_stop", "Stop"), urnet::SidecarCloudMachineActStop,
          [this, key, cloud = snapshot->machine->cloud_id] {
            Confirm(*this,
                    {T_("cloud_stop_ask", "Stop this machine?"),
                     Format(T_("cloud_stop_means",
                               "It stops serving your network until you start it again. {} "
                               "still bills for its disk."),
                            InSentence(CloudName(cloud))),
                     T_("bot_run_stop", "Stop"), true},
                    [this, key] { Act([key](const Controller& c) { c.stopMachine(key); }); });
          },
          idle(urnet::SidecarCloudMachineActStop));
    }
  }
  ShowFoot(buttons);
}

void CloudMachinesScreen::AskForget(const std::string& key) {
  Confirm(*this,
          {T_("cloud_forget_ask", "Take this server off the list?"),
           T_("cloud_forget_means",
              "This deletes nothing. If the server still runs, it goes on costing money until you "
              "delete it in the cloud’s console."),
           T_("cloud_forget", "Take it off the list"), true},
          [this, key] { Act([key](const Controller& c) { c.forget(key); }); });
}

}  // namespace urnw::sidecar::bot
