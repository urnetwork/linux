// The mail indexer: how to have one where none stands (B10), and the one that does, its
// machine if it is an enclave, and who answers searches (B11).
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/compute/Plans.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/IndexerNotice.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Indexer = urnet::SidecarMailIndexerViewController;
using IndexerSnapshot = urnet::SidecarMailIndexerSnapshot;
using Machine = urnet::SidecarMailIndexerMachine;
using Device = urnet::SidecarMailIndexerSearch;

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}
bool Finished(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskDone;
}

Words ErrorWords(const std::string& errorId) {
  if (errorId == urnet::SidecarMailErrorIndexerChanged)
    return {"burner_records_changed", "This changed since you opened it. Check it again."};
  if (errorId == urnet::SidecarMailErrorIndexerDisclosure)
    return {"burner_indexer_disclosure",
            "Read and accept this provider’s disclosure in Settings first."};
  if (errorId == urnet::SidecarMailErrorIndexerKeeper)
    return {"burner_indexer_keeper_refused", "That device can’t be the keeper."};
  if (errorId == urnet::SidecarMailErrorIndexerUnfunded)
    return {"burner_indexer_unfunded", "The balance doesn’t cover the next 30 days."};
  if (errorId == urnet::SidecarMailErrorIndexerPending)
    return {"burner_indexer_pending", "Done here. Another device still has to follow."};
  return {"burner_unavailable", "Mail isn’t available right now."};
}

std::string ActText(const std::optional<urnet::SidecarMailTask>& task) {
  // it was done, and another device is still to follow
  if (task && task->error_id == urnet::SidecarMailErrorIndexerPending) {
    return T_("burner_indexer_pending", "Done here. Another device still has to follow.");
  }
  return TaskText(task,
                  {{"burner_group_write_unknown", "Couldn’t confirm the change."}, ErrorWords});
}

// What the machine does. A state the device could not say is never said to run.
Words MachineWords(const Machine& machine) {
  const std::string& state = machine.state;
  if (state == "requested" || state == "provisioning")
    return {"sidecar_state_starting", "Starting…"};
  if (state == "running" && machine.unreachable)
    return {"burner_indexer_unreachable", "Indexer unreachable"};
  if (state == "running") return {"burner_indexer_running", "Running"};
  if (state == "stopping") return {"burner_indexer_stopping", "Stopping…"};
  if (state == "failed") return {"burner_indexer_lost", "Stopped: its machine was lost"};
  if (state != "stopped") return {"burner_indexer_unknown", "Couldn’t check for an indexer"};
  if (machine.stop_cause == "balance")
    return {"burner_indexer_stopped_balance", "Stopped: the balance ran out"};
  if (machine.stop_cause == "loss") return {"burner_indexer_lost", "Stopped: its machine was lost"};
  return {"burner_indexer_stopped", "Stopped"};
}

std::string MachineName(const Machine& machine) {
  const std::string name = TheirText(machine.name);
  return name.empty() ? std::string(T_("burner_indexer", "Indexer")) : name;
}

void AddNoteTo(Gtk::Box& column, const Glib::ustring& words) {
  auto* note = MakeNote(words);
  note->set_margin(0);
  column.append(*note);
}

// The computer that would hold the network's storage and receive its mail, and what
// that means.
class StoreSheet : public Sheet {
 public:
  StoreSheet(Gtk::Widget& over, std::function<void(const std::string& sidecarId)> choose,
             std::function<void()> again)
      : Sheet(over, T_("burner_provider_store_title", "Choose a store indexer")) {
    AddNoteTo(column(), T_("burner_provider_store_explain",
                           "A computer running ur can keep your network’s mail and files on "
                           "its disk and receive mail at any hour. Your other devices connect "
                           "to it with end-to-end encryption."));
    said_ = MakeNote({});
    said_->set_margin(0);
    column().append(*said_);
    body_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    auto* card = Gtk::make_managed<Group>();
    computer_ = Gtk::make_managed<Row>();
    card->Add(*computer_);
    body_->append(*card);
    AddNoteTo(*body_, T_("burner_provider_store_warning",
                         "This computer will hold the network’s storage. Review each storage "
                         "move separately. Keep the computer on so other devices can reach it."));
    read_ = Gtk::make_managed<ReadBox>(*body_, 1);
    read_->OnRetry(std::move(again));
    column().append(*read_);
    // the id it was drawn with, so another computer is never confirmed in its place
    SetFoot({T_("burner_provider_store_confirm", "Confirm store indexer"),
             [this, choose = std::move(choose)] { choose(sidecarId_); }});
  }

  void Show(const urnet::SidecarMailStoreOffer& store) {
    sidecarId_ = store.sidecar_id;
    if (Finished(store.task)) {
      ShowSaid(*said_, T_("burner_provider_store_done",
                          "Store indexer designated. Review pending moves in Storage."));
      read_->set_visible(false);
      if (!std::exchange(done_, true))
        SetSheetDone(*this, {T_("done", "Done"), [this] { close(); }});
      return;
    }
    ShowSaid(*said_,
             TaskText(store.task, {{"burner_group_write_unknown", "Couldn’t confirm the change."},
                                   [](const std::string&) {
                                     return Words{"burner_provider_store_refused",
                                                  "The store indexer couldn’t be confirmed. "
                                                  "Check the computer and your permissions "
                                                  "before trying again."};
                                   }}));
    ReadWords words;
    words.empty = T_("burner_provider_store_unavailable",
                     "Burner couldn’t verify an eligible computer. Check that your mail "
                     "receiver is online and paired with this device.");
    words.failed = T_("burner_provider_store_unavailable",
                      "Burner couldn’t verify an eligible computer. Check that your mail "
                      "receiver is online and paired with this device.");
    words.unavailable = T_("burner_provider_store_unavailable",
                           "Burner couldn’t verify an eligible computer. Check that your mail "
                           "receiver is online and paired with this device.");
    read_->Show(ViewOf(store.read, words));
    const std::string name = TheirText(store.name);
    computer_->SetTitle(name.empty() ? AddressText(store.sidecar_id) : name);
    computer_->SetNote(
        Format(T_("burner_provider_store_free", "{} available"), StoredSize(store.free_bytes)));
    primary()->set_visible(!store.sidecar_id.empty());
    SetButtonBusy(*primary(), Running(store.task));
  }

 private:
  std::string sidecarId_;
  bool done_ = false;
  Gtk::Label* said_ = nullptr;
  Gtk::Box* body_ = nullptr;
  ReadBox* read_ = nullptr;
  Row* computer_ = nullptr;
};

// Which of the person's devices keeps the indexer. The device answers for the one that is
// chosen.
class KeeperSheet : public Sheet {
 public:
  KeeperSheet(Gtk::Widget& over, const Machine& machine, const std::vector<Device>& devices,
              std::function<void(const std::string& sidecarId)> choose)
      : Sheet(over, T_("burner_indexer_keeper", "Keeper")) {
    AddNoteTo(column(), T_("burner_indexer_keeper_line",
                           "An always-on device of yours that restarts this indexer if its "
                           "machine is lost."));
    auto* card = Gtk::make_managed<Group>();
    column().append(*card);
    const auto add = [&](const std::string& name, const std::string& id) {
      auto* row = Gtk::make_managed<Row>(name);
      row->SetChoice(id == machine.keeper_id);
      row->OnPress([choose, id] { choose(id); });
      card->Add(*row);
    };
    add(T_("none", "None"), {});
    for (const Device& device : devices) {
      if (device.own) add(TheirText(device.name), device.sidecar_id);
    }
  }
};

// What is to be confirmed, as the device said it, and what became of it. One that `allows`
// lets a machine read the person's mail: its button waits until the end of the text, the
// provider's own notice, was on the screen.
class ReviewSheet : public Sheet {
 public:
  ReviewSheet(Gtk::Widget& over, const Glib::ustring& title, const Glib::ustring& act, bool danger,
              bool allows, std::function<void(int64_t number)> confirm)
      : Sheet(over, title), allows_(allows) {
    body_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    column().append(*body_);
    said_ = MakeNote({});
    said_->set_margin(0);
    column().append(*said_);
    SetFoot({act,
             [this, confirm = std::move(confirm)] {
               if (isRead()) confirm(number_);
             },
             danger});
  }

  // Who could read the mail there stands right under the first line, by the review's own word:
  // the notice that says it too may be missing.
  void Show(const urnet::SidecarMailIndexerReview& review, const std::vector<std::string>& lines) {
    number_ = review.number;
    std::vector<std::string> said = lines;
    if (const std::string warns = ReadersText(review.readers); !warns.empty())
      said.insert(said.begin() + (said.empty() ? 0 : 1), warns);
    if (drawn_.Changes(said)) {
      while (auto* child = body_->get_first_child()) body_->remove(*child);
      for (size_t at = 0; at < lines.size(); ++at) {
        AddNoteTo(*body_, lines[at]);
        if (at > 0) continue;
        if (auto* warning = MakeReadersWarning(review.readers)) body_->append(*warning);
      }
    }
    const std::string why =
        review.error_id.empty() ? std::string() : std::string(Say_(ErrorWords(review.error_id)));
    const std::string became = ActText(review.task);
    ShowSaid(*said_, JoinFacts({why, became == why ? std::string() : became}));
    // the device is still asked what it would do, or does it
    const bool busy = Running(review.task) || (review.number == 0 && review.error_id.empty());
    SetButtonBusy(*primary(), busy);
    const bool can = review.can_confirm && !busy;
    if (!allows_) {
      primary()->set_sensitive(can);
      return;
    }
    std::string asked;
    for (const std::string& line : said) asked += line + "\n";
    SetAccept(*primary(), asked, can);
  }

 private:
  const bool allows_;
  int64_t number_ = 0;
  Gtk::Box* body_ = nullptr;
  Gtk::Label* said_ = nullptr;
  Drawn<std::vector<std::string>> drawn_;
};

class IndexerScreen : public Screen {
 public:
  // `link` for the plans, whose sheet offers a machine; a preview has none
  explicit IndexerScreen(const ScreenContext& context, const bot::BotLinkPtr& link = nullptr)
      : Screen(context, T_("burner_indexer", "Indexer")),
        plans_(link ? &bot::PlansFor(link, context) : nullptr) {
    EnsureBurnerCss();
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Refresh(); });
    column().AddBlock(*read_);
    off_ = Gtk::make_managed<MessageCard>();
    off_->set_visible(false);
    column().AddCard(*off_);
    unknown_ = Gtk::make_managed<MessageCard>();
    // never offers another: a person could buy a second one
    unknown_->Say(T_("burner_indexer_unknown", "Couldn’t check for an indexer"),
                  Action{T_("retry", "Retry"), [this] { Refresh(); }});
    page_->AddCard(*unknown_);
    MakeSetup();
    MakeStanding();
    // whether the network's plan has a machine already
    if (plans_) plansRead_ = plans_->signal_changed().connect([this] { DrawWays(); });
  }
  ~IndexerScreen() override { plansRead_.disconnect(); }

  void Connect() {
    indexer_ = &Hold<Indexer, IndexerSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailIndexerViewController(api);
        },
        [this](const IndexerSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const IndexerSnapshot* snapshot) {
    if (!snapshot) {
      store_.Drop();
      keeper_.Drop();
      review_.Drop();
      off_->set_visible(false);
      read_->Show(ViewOf(std::nullopt, {}));
      return;
    }
    held_ = *snapshot;
    // without mail there is nothing to receive or search, whatever the read says
    if (snapshot->mail_off) {
      store_.Drop();
      keeper_.Drop();
      review_.Drop();
      read_->set_visible(false);
      ShowOff();
      return;
    }
    off_->set_visible(false);
    read_->set_visible(true);
    ReadWords words;
    words.empty = T_("burner_indexer_unknown", "Couldn’t check for an indexer");
    words.failed = T_("burner_indexer_unknown", "Couldn’t check for an indexer");
    read_->Show(ViewOf(snapshot->read, words));
    const bool none = snapshot->indexer == urnet::SidecarMailIndexerNone;
    const bool stands = snapshot->indexer == urnet::SidecarMailIndexerStanding;
    unknown_->set_visible(!none && !stands);
    setup_->set_visible(none);
    standing_->set_visible(stands);
    if (none) DrawSetup();
    if (stands) DrawStanding();
    DrawReview();
  }

 private:
  // The network's mail is off, and who can turn it on.
  void ShowOff() {
    const bool turnedOff = held_.mail_turned_off;
    std::string text = turnedOff ? T_("burner_mail_turned_off",
                                      "An Owner or Admin turned off mail for this network.")
                                 : T_("burner_mail_off", "Mail isn’t on for this network yet");
    std::optional<Action> act;
    if (held_.mail_off_ask == urnet::SidecarBurnerAskSetUp) {
      act = Action{turnedOff ? T_("burner_mail_turn_on_again", "Turn on mail again")
                             : T_("burner_records_enable", "Turn on mail"),
                   [this] { context().open(Route{place::kRecords}); }};
    } else if (held_.mail_off_ask == urnet::SidecarBurnerAskAdmin) {
      text += "\n";
      text += turnedOff
                  ? T_("burner_mail_turned_off_ask", "An Owner or Admin can turn it on again.")
                  : T_("burner_mail_off_ask", "An Owner or Admin can turn it on.");
    }
    off_->Say(text, act);
    off_->set_visible(true);
  }

  void Act(std::function<void(const Indexer&)> act) {
    if (indexer_) indexer_->Act(std::move(act));
  }
  void Refresh() {
    Act([](const Indexer& indexer) { indexer.refresh(); });
  }

  // ---- B10: why an indexer, and the ways to one that this network has ----
  void MakeSetup() {
    setup_ = MakeInner();
    page_->AddBlock(*setup_);
    setup_->AddNote(T_("burner_indexer_why",
                       "An indexer receives your mail and searches it while your devices are "
                       "off."));
    receiver_ = setup_->AddNote({});
    ask_ = Gtk::make_managed<MessageCard>();
    ask_->Say(T_("burner_indexer_ask", "Ask an Owner or Admin of this network to set one up."));
    setup_->AddCard(*ask_);
    ways_ = Gtk::make_managed<KeyedRows>();
    waysRead_ = Gtk::make_managed<ReadBox>(*ways_, 3);
    waysRead_->OnRetry([this] { Refresh(); });
    setup_->AddBlock(*waysRead_);
    ownStorage_ = setup_->AddNote(
        T_("burner_indexer_own_computer",
           "This network keeps its own storage. To receive mail while your devices are off, it "
           "needs an always-on computer of its own running ur, with mail turned on."));
    askOwner_ = setup_->AddNote(
        T_("burner_indexer_own_computer_owner", "An Owner of this network can set it up."));
  }

  void DrawSetup() {
    receiver_->set_visible(!held_.receiver.empty());
    receiver_->set_text(
        Format(T_("burner_provider_elsewhere", "Mail is on {}."), InSentence(held_.receiver)));
    // its mail needs a computer of the network's own, which no rented one is
    const bool ownStorage = !held_.computer_ask.empty();
    ownStorage_->set_visible(ownStorage);
    askOwner_->set_visible(held_.computer_ask == urnet::SidecarBurnerAskOwner);
    ask_->set_visible(!ownStorage && held_.ask == urnet::SidecarBurnerAskAdmin);
    waysRead_->Show(ViewOf(held_.options_read, {}));
    DrawWays();
    if (!store_.get()) return;
    if (held_.store) {
      store_.get()->Show(*held_.store);
    } else {
      store_.Drop();
    }
  }

  void DrawWays() {
    std::vector<KeyedRows::Item> rows;
    if (held_.options) {
      for (const auto& option : *held_.options) {
        if (Known(option.id)) rows.push_back(WayOf(option.id));
      }
    }
    ways_->Show(rows);
  }

  // Compute Mini has the indexer's machine in it: only a network that is known to be on it
  // is told so.
  std::string Included() const {
    const auto* plans = plans_ ? plans_->snapshot() : nullptr;
    return plans && plans->current_plan == "mini"
               ? T_("compute_tier_indexer", "cpu-1 · Included in Compute Mini")
               : "";
  }

  // a way this app does not know is not offered
  static bool Known(const std::string& way) {
    return way == urnet::SidecarMailIndexerComputer || way == urnet::SidecarMailIndexerCloud ||
           way == urnet::SidecarMailIndexerSellers || way == urnet::SidecarMailIndexerPair ||
           way == urnet::SidecarMailIndexerMove;
  }

  KeyedRows::Item WayOf(const std::string& way) {
    const std::string computer = held_.store ? TheirText(held_.store->name) : "";
    const std::string included = Included();
    return {way, computer + "\n" + included, [this, way, computer, included](Row& row) {
              row.SetGo();
              if (way == urnet::SidecarMailIndexerComputer) {
                row.SetTitle(T_("burner_provider_store", "Set up a store indexer"));
                row.SetNote(computer);
                row.OnPress([this] { OpenStore(); });
              } else if (way == urnet::SidecarMailIndexerCloud) {
                row.SetTitle(T_("cloud_setup_entry", "In your own cloud"));
                row.SetNote(T_("cloud_setup_entry_line",
                               "An indexer or an enclave in your Google Cloud or AWS account, "
                               "billed there."));
                row.OnPress([this] {
                  context().follow(Section::Account,
                                   {Route{"CL1", held_.store ? "store" : "indexer"}});
                });
              } else if (way == urnet::SidecarMailIndexerSellers) {
                row.SetTitle(T_("compute_service_enclaves", "Enclaves"));
                row.SetNote(included);
                row.OnPress([this] {
                  if (!plans_) return;
                  plans_->Use(context());
                  plans_->OpenEnclave(true);
                });
              } else if (way == urnet::SidecarMailIndexerPair) {
                row.SetTitle(T_("burner_provider_pair", "Pair with the receiver"));
                row.OnPress([this] { OpenPairing(context()); });
              } else {
                row.SetTitle(T_("burner_indexer_move", "Move your mail to another device"));
                // Storage, whose own steps move the mail
                row.OnPress([this] { context().follow(Section::Account, {Route{"ST3"}}); });
              }
            }};
  }

  void OpenStore() {
    if (!held_.store) return;
    store_.Open(
        {}, *this,
        [this](const std::string& id) {
          Act([id](const Indexer& indexer) { indexer.setUpStore(id); });
        },
        [this] { Refresh(); });
    store_.get()->Show(*held_.store);
  }

  // ---- B11: the indexer that stands ----
  void MakeStanding() {
    standing_ = MakeInner();
    page_->AddBlock(*standing_);
    notice_ = Gtk::make_managed<IndexerNotice>();
    standing_->AddCard(*notice_);
    auto* card = standing_->AddGroup();
    status_ = Gtk::make_managed<Row>(T_("burner_indexer_standing", "Indexer set up"));
    card->Add(*status_);
    full_ = Gtk::make_managed<MessageCard>();
    full_->Say(T_("burner_storage_full", "Storage is full. New mail waits with its senders."));
    standing_->AddCard(*full_);
    problem_ = Gtk::make_managed<MessageCard>();
    problem_->Say(T_("burner_indexer_problem", "It can’t receive mail right now."));
    standing_->AddCard(*problem_);
    machines_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    standing_->AddBlock(*machines_);
    // every member's own, also of one who may not see the computer
    saved_ = Gtk::make_managed<KeyedRows>();
    standing_->AddCard(*saved_);
    standing_->AddTitle(T_("burner_search_indexers", "Search indexers"));
    devices_ = Gtk::make_managed<KeyedRows>();
    searchRead_ = Gtk::make_managed<ReadBox>(*devices_, 2);
    searchRead_->OnRetry([this] { Refresh(); });
    standing_->AddBlock(*searchRead_);
  }

  void DrawStanding() {
    std::string domains;
    if (held_.domains) {
      for (const std::string& domain : *held_.domains) {
        domains += (domains.empty() ? "" : ", ") + AddressText(domain);
      }
    }
    status_->SetNote(domains.empty()
                         ? std::string()
                         : Format(T_("burner_indexer_receives", "Receives mail for {}"), domains));
    full_->set_visible(held_.storage_full);
    problem_->set_visible(held_.receiver_problem);
    notice_->Show(held_.notice, held_.saved_mail == urnet::SidecarMailSavedShared);
    DrawMachines();
    DrawSaved();

    const ReadView view = ViewOf(held_.search_read, {});
    searchRead_->set_visible(held_.search_read.has_value());
    searchRead_->Show(view);
    std::vector<KeyedRows::Item> rows;
    if (held_.search) {
      const bool works = view.stale == Staleness::None;
      for (const Device& device : *held_.search) rows.push_back(RowOf(device, works));
    }
    devices_->Show(rows);
  }

  KeyedRows::Item RowOf(const Device& device, bool works) {
    return {
        device.sidecar_id, StampOf(device) + (works ? "w" : ""), [this, device, works](Row& row) {
          const char* state = device.state == "online"
                                  ? T_("burner_indexer_online", "Indexer online")
                              : device.state == "busy" ? T_("burner_indexer_busy", "Indexer busy")
                              : device.state == "unreachable"
                                  ? T_("burner_indexer_unreachable", "Indexer unreachable")
                                  : "";
          row.SetTitle(TheirText(device.name));
          row.SetNote(JoinFacts({state, TheirText(device.member), ActText(device.task)}));
          const bool running = Running(device.task);
          row.SetBusy(running);
          if (running) return;
          if (device.own) {
            row.SetValue("");
            return;
          }
          row.SetSwitch(device.allowed, [this, member = device.member_id](bool allow) {
            Act([member, allow](const Indexer& indexer) { indexer.allowSearch(member, allow); });
          });
          row.set_sensitive(works);
        }};
  }

  // The switch asks first, both ways, and shows what the core has: it stays as it was until
  // the person confirmed and the machine has it.
  void DrawSaved() {
    const bool shared = held_.saved_mail == urnet::SidecarMailSavedShared;
    std::vector<KeyedRows::Item> rows;
    if (shared || held_.saved_mail == urnet::SidecarMailSavedNotShared) {
      const std::string task = ActText(held_.mailbox_task);
      const bool busy = Running(held_.mailbox_task);
      rows.push_back({"saved",
                      (shared ? "1" : "0") + std::string(held_.can_share_mail ? "c" : "") +
                          std::string(held_.can_change ? "t" : "") +
                          (busy ? "b" : "") + task + std::to_string(held_.version),
                      [this, shared, task, busy](Row& row) {
                        row.SetTitle(shared ? T_("burner_indexer_mail_shared",
                                                 "You let it search your saved mail")
                                            : T_("burner_indexer_mail_allow",
                                                 "Let it read your mail"));
                        row.ShowWhole();
                        row.SetNoteLines(-1);
                        row.SetNote(task);
                        SetSavedSwitch(row, shared);
                        row.SetBusy(busy);
                        // it is let in only where it is known who can read it there, and taken
                        // back without that
                        const bool can = held_.can_share_mail || (shared && held_.can_change);
                        row.set_sensitive(can && !busy);
                      }});
    }
    saved_->Show(rows);
  }

  void SetSavedSwitch(Row& row, bool shared) {
    row.SetSwitch(shared, [this, &row, shared](bool on) {
      SetSavedSwitch(row, shared);
      Act([on](const Indexer& indexer) { indexer.reviewMailbox(on); });
    });
  }

  void DrawMachines() {
    if (!drawnMachines_.Changes(StampOf(held_.machines) + (held_.can_change ? "c" : ""))) {
      return;
    }
    while (auto* child = machines_->get_first_child()) machines_->remove(*child);
    const bool any = held_.machines && !held_.machines->empty();
    machines_->set_visible(any);
    if (!any) return;
    for (const Machine& machine : *held_.machines) {
      auto* card = Gtk::make_managed<Group>();
      machines_->append(*card);
      AddMachine(*card, machine);
      if (!machine.disclosure.empty()) {
        machines_->append(*MakeNote(TheirText(machine.disclosure)));
      }
    }
  }

  void AddMachine(Group& card, const Machine& machine) {
    const bool busy = Running(machine.task);
    const auto add = [&card](const Glib::ustring& title, const Glib::ustring& note = {}) {
      auto* row = Gtk::make_managed<Row>(title);
      row->SetNote(note);
      card.Add(*row);
      return row;
    };
    const std::string off = bot::TierOffWords(machine.tier_off);
    Row* head = add(MachineName(machine),
                    JoinFacts({Say_(MachineWords(machine)), TheirText(machine.shape),
                               TheirText(machine.provider),
                               bot::WithoutTier(machine.tier_id, TheirText(machine.label))}) +
                        (off.empty() ? "" : "\n" + off));
    head->SetNoteLines(-1);
    bot::SetTier(*head, machine.tier_id);
    if (busy) {
      head->SetBusy(true);
    } else {
      head->SetMenu(MachineActions(machine));
    }
    const std::string said = ActText(machine.task);
    if (!said.empty()) {
      Row* row = add(said);
      if (machine.task->error_id == urnet::SidecarMailErrorIndexerUnfunded) {
        row->SetGo(T_("compute_add_credit", "Add credit"));
        row->OnPress([this] { context().follow(Section::Bot, {Route{"T7"}}); });
      }
    }
    if (machine.month_nano_usd > 0) {
      add(Format(T_("compute_per_month", "{} a month"),
                 MoneyText(machine.month_nano_usd, Money::Price)));
    }
    const bool works = held_.can_change && !busy;
    if (machine.reserve_known) {
      Row* row = add(T_("burner_indexer_reserve", "Reserve each month"),
                     machine.reserved_until_millis == 0
                         ? std::string(T_("burner_indexer_reserve_line",
                                          "Set aside from your balance for this indexer alone. "
                                          "If it stops early, the rest comes back."))
                         : Format(T_("burner_indexer_reserved", "Reserved until {}"),
                                  DateText(machine.reserved_until_millis)));
      row->SetSwitch(machine.reserve_renews, [this, id = machine.enclave_id](bool on) {
        Act([id, on](const Indexer& indexer) { indexer.setReserve(id, on); });
      });
      row->set_sensitive(works);
    }
    Row* keeper =
        add(T_("burner_indexer_keeper", "Keeper"), T_("burner_indexer_keeper_line",
                                                      "An always-on device of yours that "
                                                      "restarts this indexer if its machine is "
                                                      "lost."));
    keeper->SetGo(machine.keeper_id.empty() ? std::string(T_("none", "None"))
                                            : TheirText(machine.keeper_name));
    keeper->OnPress([this, machine] { ChooseKeeper(machine); });
    keeper->set_sensitive(works);
  }

  std::vector<Action> MachineActions(const Machine& machine) {
    const bool stopped =
        machine.state == "stopped" || machine.state == "stopping" || machine.state == "failed";
    std::vector<Action> actions;
    if (!stopped) {
      actions.push_back({T_("burner_indexer_stop", "Stop the indexer"),
                         [this, id = machine.enclave_id] {
                           Act([id](const Indexer& indexer) { indexer.reviewStop(id); });
                         },
                         true, held_.can_change});
    }
    actions.push_back({T_("burner_indexer_delete", "Delete the indexer"),
                       [this, id = machine.enclave_id] {
                         Act([id](const Indexer& indexer) { indexer.reviewDelete(id); });
                       },
                       true, held_.can_change});
    return actions;
  }

  void ChooseKeeper(const Machine& machine) {
    std::vector<Device> devices;
    if (held_.search) devices.assign(held_.search->begin(), held_.search->end());
    keeper_.Open(
        {}, *this, machine, devices,
        [this, id = machine.enclave_id, now = machine.keeper_id](const std::string& chosen) {
          keeper_.get()->close();
          if (chosen == now) return;
          Act([id, chosen](const Indexer& indexer) { indexer.reviewKeeper(id, chosen); });
        });
  }

  // ---- what is asked before it is done ----
  void DrawReview() {
    if (!held_.review) {
      review_.Drop();
      return;
    }
    const auto& review = *held_.review;
    if (Finished(review.task)) {
      // its machine shows the change
      if (review_.get()) {
        review_.Drop();
        Act([](const Indexer& indexer) { indexer.closeReview(); });
      }
      return;
    }
    const bool stop = review.kind == urnet::SidecarMailIndexerStop;
    const bool remove = review.kind == urnet::SidecarMailIndexerDelete;
    const bool keeper = review.kind == urnet::SidecarMailIndexerKeeper;
    const char* title = stop        ? T_("burner_indexer_stop", "Stop the indexer")
                        : remove    ? T_("burner_indexer_delete", "Delete the indexer")
                        : keeper    ? T_("burner_indexer_keeper", "Keeper")
                        : review.on ? T_("burner_indexer_mail_allow", "Let it read your mail")
                                    : T_("burner_indexer_mail_stop", "Stop it reading your mail");
    if (!review_.get()) {
      const bool allows = !keeper && !stop && !remove && review.on;
      const char* act = keeper   ? T_("change", "Change")
                        : allows ? T_("hotspot_proxy_allow", "Allow")
                                 : title;
      review_.Open([this] { Act([](const Indexer& indexer) { indexer.closeReview(); }); }, *this,
                   title, act, stop || remove, allows,
                   [this](int64_t number) {
                     Act([number](const Indexer& indexer) { indexer.confirm(number); });
                   });
    }
    std::vector<std::string> lines;
    if (stop)
      lines.push_back(T_("burner_indexer_stop_line",
                         "While it’s stopped, it receives no mail and answers no searches."));
    if (remove)
      lines.push_back(T_("burner_indexer_delete_line",
                         "It stops, and its name and settings are deleted. This can’t be "
                         "undone."));
    if (keeper) {
      std::string name = T_("none", "None");
      if (held_.search) {
        for (const Device& device : *held_.search) {
          if (!review.keeper_id.empty() && device.sidecar_id == review.keeper_id) {
            name = TheirText(device.name);
          }
        }
      }
      lines.push_back(name);
      if (review.on && !review.keeper_id.empty())
        lines.push_back(Format(T_("burner_indexer_keeper_terms",
                                  "If Cathedral loses this computer, {} starts a new one by "
                                  "itself, at most twice a week. Owners and Admins are told each "
                                  "time."),
                               InSentence(name)));
    }
    if (!stop && !remove && !keeper) {
      lines.push_back(review.on ? T_("burner_indexer_mail_allow_line",
                                     "It can then read and search everything in your mailbox, "
                                     "now and later.")
                                : T_("burner_indexer_mail_stop_line",
                                     "It can no longer open or search your mailbox."));
    }
    const std::string which = JoinFacts({TheirText(review.name), TheirText(review.shape),
                                         TheirText(review.provider), TheirText(review.label)});
    if (!which.empty()) lines.push_back(which);
    if (review.kind == urnet::SidecarMailIndexerMailbox && review.on && held_.machines) {
      for (const Machine& machine : *held_.machines) {
        if (machine.provider != review.provider || machine.disclosure.empty()) continue;
        lines.push_back(TheirText(machine.disclosure));
        break;
      }
    }
    if (review.commitment_nano_usd > 0) {
      lines.push_back(Format(T_("burner_indexer_commitment",
                                "{} is already set aside for it. This doesn’t change that."),
                             MoneyText(review.commitment_nano_usd, Money::Price)));
    }
    review_.get()->Show(review, lines);
  }

  ControllerHolder<Indexer, IndexerSnapshot>* indexer_ = nullptr;
  bot::Plans* const plans_;
  sigc::connection plansRead_;
  IndexerSnapshot held_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  MessageCard* off_ = nullptr;
  MessageCard* unknown_ = nullptr;
  Column* setup_ = nullptr;
  Gtk::Label* receiver_ = nullptr;
  MessageCard* ask_ = nullptr;
  ReadBox* waysRead_ = nullptr;
  KeyedRows* ways_ = nullptr;
  Column* standing_ = nullptr;
  Row* status_ = nullptr;
  MessageCard* full_ = nullptr;
  MessageCard* problem_ = nullptr;
  Gtk::Box* machines_ = nullptr;
  IndexerNotice* notice_ = nullptr;
  KeyedRows* saved_ = nullptr;
  Gtk::Label* ownStorage_ = nullptr;
  Gtk::Label* askOwner_ = nullptr;
  ReadBox* searchRead_ = nullptr;
  KeyedRows* devices_ = nullptr;
  Drawn<std::string> drawnMachines_;
  SheetSlot<StoreSheet> store_;
  SheetSlot<KeeperSheet> keeper_;
  SheetSlot<ReviewSheet> review_;
};

}  // namespace

Screen* MakeIndexer(const ScreenContext& context, const std::shared_ptr<bot::BotLink>& link) {
  auto* screen = Gtk::make_managed<IndexerScreen>(context, link);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewIndexer(const ScreenContext& context, const std::string& indexer) {
  auto* screen = Gtk::make_managed<IndexerScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<IndexerSnapshot>(indexer);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
