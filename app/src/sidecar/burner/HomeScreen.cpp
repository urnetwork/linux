// Burner's home (B1): whether an indexer receives the mail, search, the Outbox while
// something waits in it, the inboxes, groups and categories with their unread counts,
// and a category's live codes. Before the first address it asks for one (B2), and Add
// inbox opens a sheet for another (B9). The logins that no category holds stand last, and
// while mail is off they are the page.
// SPDX-License-Identifier: MPL-2.0
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/compute/PlanParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/IndexerNotice.hpp"
#include "sidecar/settings/RemovedDeletions.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

namespace shipped = urnw::kit;

using Home = urnet::SidecarBurnerHomeViewController;
using HomeSnapshot = urnet::SidecarBurnerHomeSnapshot;
using Outbox = urnet::SidecarMailOutboxViewController;
using OutboxSnapshot = urnet::SidecarMailOutboxSnapshot;
using Records = urnet::SidecarMailRecordsViewController;
using RecordsSnapshot = urnet::SidecarMailRecordsSnapshot;
using InboxRow = urnet::SidecarBurnerInboxRow;
using CategoryRow = urnet::SidecarBurnerCategoryRow;
using Login = urnet::SidecarMailLogin;

// New inbox (B9): the address, what it is called and whether All inboxes takes its mail.
class NewInboxSheet : public Sheet {
 public:
  struct Acts {
    std::function<void(const std::string&)> edit;
    std::function<void()> checkAgain;
    std::function<void()> create;
    std::function<void(const std::string& name, bool inAll)> settings;
    std::function<void()> saveSettings;
    std::function<void(bool)> sendWhenApproved;
  };

  NewInboxSheet(Gtk::Widget& over, Acts acts)
      : Sheet(over, T_("burner_new_inbox", "New inbox")), acts_(std::move(acts)) {
    address_.onEdit = acts_.edit;
    address_.onCheckAgain = acts_.checkAgain;
    address_.onCreate = acts_.create;
    column().append(address_);
    name_.onEdit = [this](const std::string& name) { acts_.settings(name, inAll_); };
    column().append(name_);
    auto* rows = Gtk::make_managed<Group>();
    inAllRow_ = Gtk::make_managed<Row>(T_("burner_inbox_in_all", "Show in All inboxes"));
    rows->Add(*inAllRow_);
    approved_ = Gtk::make_managed<Row>();
    rows->Add(*approved_);
    column().append(*rows);
    failed_ = Gtk::make_managed<MessageCard>();
    failed_->Say(T_("burner_inbox_settings_failed", "Inbox created. Its settings weren’t saved."));
    column().append(*failed_);
    SetFoot({T_("burner_create_inbox", "Create inbox"), [this] {
               if (made_) {
                 acts_.saveSettings();
               } else {
                 acts_.create();
               }
             }});
  }

  void Show(const urnet::SidecarNewInbox& inbox, bool offered, bool on) {
    const urnet::SidecarAddressForm form = inbox.form.value_or(urnet::SidecarAddressForm{});
    made_ = !inbox.settings.empty();
    inAll_ = inbox.in_all_inboxes;
    address_.set_visible(!made_);
    address_.Show(form);
    // what the person types stays theirs
    if (!name_.entry().has_focus()) name_.Fill(inbox.display_name);
    name_.entry().set_sensitive(!form.creating);
    inAllRow_->SetSwitch(inAll_, [this](bool all) { acts_.settings(name_.text(), all); });
    inAllRow_->set_sensitive(!form.creating);
    ShowSendWhenApproved(*approved_, offered && !made_, on, acts_.sendWhenApproved);
    failed_->set_visible(inbox.settings == "failed");
    if (made_) {
      // the inbox stands: only its settings are sent again
      primary()->set_label(T_("retry", "Retry"));
      SetButtonBusy(*primary(), inbox.settings == "saving");
    } else {
      ShowCreate(*primary(), form, T_("burner_create_inbox", "Create inbox"));
    }
  }

 private:
  const Acts acts_;
  AddressField address_;
  TextField name_{T_("burner_inbox_name", "Name in Burner")};
  Row* inAllRow_ = nullptr;
  Row* approved_ = nullptr;
  MessageCard* failed_ = nullptr;
  bool inAll_ = false;
  bool made_ = false;
};

// Why nobody in the network can have an address (sdk, sidecar_mail_rules_older.go).
Glib::ustring MailRulesText(const std::string& state) {
  if (state == urnet::SidecarMailRulesTurnOn) {
    return T_("burner_rules_turn_on",
              "Nobody in this network can have an address yet. Turn addresses on once, for "
              "everyone.");
  }
  if (state == urnet::SidecarMailRulesAskAdmin) {
    return T_("burner_rules_ask_admin",
              "Nobody in this network can have an address yet. Ask an Owner or Admin of this "
              "network to turn addresses on.");
  }
  if (state == urnet::SidecarMailRulesWait) {
    return T_("burner_rules_wait",
              "Nobody in this network can have an address yet, because URnetwork’s servers "
              "aren’t ready for it. Try again later.");
  }
  if (state == urnet::SidecarMailRulesPolicy) {
    return T_("burner_rules_policy",
              "Your network’s policy gives you no address. An Owner or Admin can change that.");
  }
  // one this build does not know
  return T_("burner_unavailable", "Mail isn’t available right now.");
}

class HomeScreen : public Screen {
 public:
  HomeScreen(const ScreenContext& context, const MakesSuggestion& suggests)
      : Screen(context, T_("tab_burner", "Burner")) {
    EnsureBurnerCss();
    ShowsNetwork();
    recordsHolder_ = Gtk::make_managed<Gtk::Box>();
    column().AddBlock(*recordsHolder_);
    recordsHolder_->set_visible(false);
    column().AddCard(deletions_);

    page_ = MakeInner();
    notice_ = Gtk::make_managed<IndexerNotice>(IndexerNotice::Acts{
        [this] { Open({place::kIndexer}); },
        [this](const std::string& key) {
          if (home_) home_->Act([key](const Home& home) { home.dismissIndexerNotice(key); });
        }});
    read_ = Gtk::make_managed<ReadBox>(*page_, 6);
    column().AddBlock(*read_);

    off_ = Gtk::make_managed<MessageCard>();
    page_->AddCard(*off_);
    never_ = Gtk::make_managed<Gtk::Box>();
    page_->AddBlock(*never_);
    elsewhere_ = Gtk::make_managed<Gtk::Box>();
    page_->AddBlock(*elsewhere_);
    page_->AddCard(*notice_);
    MakeRules();
    mail_ = MakeInner();
    page_->AddBlock(*mail_);

    receiver_ = mail_->AddNote({});
    starts_ = mail_->AddNote({});
    MakeCreate();
    full_ = Gtk::make_managed<MessageCard>();
    full_->Say(T_("burner_storage_full", "Storage is full. New mail waits with its senders."));
    mail_->AddCard(*full_);
    top_ = Gtk::make_managed<KeyedRows>();
    mail_->AddCard(*top_);
    if (suggests) {
      suggestion_ = suggests(context, [this] { address_->Focus(); });
      mail_->AddCard(*suggestion_);
    }
    filter_ = MakeSearch(T_("burner_filter_home", "Find an inbox or category"),
                         [this](const std::string& query) {
                           if (home_) home_->Act([query](const Home& home) { home.search(query); });
                         });
    mail_->AddBlock(*filter_);
    inboxes_ = MakeList(*mail_, T_("burner_inboxes", "Inboxes"));
    groups_ = MakeList(*mail_, T_("burner_groups", "Groups"));
    groups_.none->Say(
        T_("burner_groups_empty", "Shared addresses for the people on your network."));
    categories_ = MakeList(*mail_, T_("burner_categories", "Categories"));
    categories_.none->Say(T_("burner_categories_empty",
                             "A separate address for each use, each with its own password, "
                             "one-time code and notes. Burn one and nothing else changes."));
    categories_.title->SetAction(
        Action{T_("burner_new_category", "New category"), [this] { Open({place::kNewCategory}); }});
    vault_ = Gtk::make_managed<MessageCard>();
    mail_->AddCard(*vault_);
    moreCategories_ = Gtk::make_managed<MoreRows>([this] {
      if (home_) home_->Act([](const Home& home) { home.loadMoreCategories(); });
    });
    mail_->AddBlock(*moreCategories_);
    burnedCard_ = mail_->AddGroup();
    burnedRow_ = Gtk::make_managed<Row>();
    burnedCard_->Add(*burnedRow_);
    burned_ = Gtk::make_managed<KeyedRows>();
    mail_->AddCard(*burned_);
    moreBurned_ = Gtk::make_managed<MoreRows>([this] {
      if (home_) home_->Act([](const Home& home) { home.loadMoreBurned(); });
    });
    mail_->AddBlock(*moreBurned_);
    // not a part of the mail: they stay where that is off
    find_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const Home& home) { home.search(query); });
    });
    page_->AddBlock(*find_);
    logins_ = MakeList(*page_, T_("burner_logins", "Logins"));
    logins_.none->Say(T_("bot_agents_no_match", "Nothing here matches."));
    moreLogins_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const Home& home) { home.loadMoreLogins(); }); });
    page_->AddBlock(*moreLogins_);
    auto* write = MakeButton(ButtonKind::Primary, {T_("burner_new_message", "New message"),
                                                   [this] { Open({place::kCompose}); }});
    write->set_hexpand(true);
    write_.append(*write);
    SetBarAction(MakeIconButton("emblem-system-symbolic", T_("burner_settings", "Burner settings"),
                                [this] { Open({place::kRecords}); }));
  }

  void Connect() {
    home_ = &Hold<Home, HomeSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openBurnerHomeViewController(api);
        },
        [this](const HomeSnapshot* snapshot) { DrawHome(snapshot); });
    read_->OnRetry([this] { Refresh(); });
    Hold<Outbox, OutboxSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailOutboxViewController(api);
        },
        [this](const OutboxSnapshot* snapshot) { DrawOutbox(snapshot); });
    Hold<Records, RecordsSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailRecordsViewController(api);
        },
        [this](const RecordsSnapshot* snapshot) { DrawRecords(snapshot); });
    Hold<settings::RemovedDeletionsController, settings::RemovedDeletionsSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openRemovedDeletionsViewController(api);
        },
        [this](const settings::RemovedDeletionsSnapshot* snapshot) { DrawDeletions(snapshot); });
  }

  // Logins and mail that a removed device had deleted wait for the person's answer. That
  // they couldn't be read is said on Other devices alone.
  void DrawDeletions(const settings::RemovedDeletionsSnapshot* snapshot) {
    deletions_.Show(snapshot, false, [this] {
      context().follow(Section::Account,
                       {Route{"other_devices"}, Route{settings::kRemovedDeletions}});
    });
  }

  // For a preview: nothing it draws needs a sidecar.
  void Alone() { ShowsWithoutSidecar(); }

  // The page a row opened stays marked under whatever it led to.
  void OnOpened(const std::vector<Route>& screens) override {
    const auto opened = screens.empty() ? std::nullopt : std::optional<Route>(screens.front());
    if (chosen_ == opened) return;
    chosen_ = opened;
    DrawTop();
    DrawLists();
    DrawLogins();
  }

  void DrawHome(const HomeSnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      if (suggestion_) suggestion_->Set(false, false);
      return;
    }
    // of the last one, whose lists are only what changed
    held_ = *snapshot;
    inboxRows_.Take(snapshot->inbox_list, snapshot->inboxes);
    groupRows_.Take(snapshot->group_list, snapshot->groups);
    categoryRows_.Take(snapshot->category_list, snapshot->categories);
    burnedRows_.Take(snapshot->burned_list, snapshot->burned);
    loginRows_.Take(snapshot->login_list, snapshot->logins);

    ReadWords words;
    words.empty = T_("burner_not_ready", "Mail isn’t ready on this device yet.");
    words.failed = T_("burner_unavailable", "Mail isn’t available right now.");
    words.unavailable = T_("burner_unavailable", "Mail isn’t available right now.");
    read_->Show(ViewOf(snapshot->read, words));
    DrawBody();
    DrawRules();
    DrawCreate();
    DrawTop();
    // having no form for an address can also mean that it isn't known yet whose the
    // addresses are: Burner is set up only where another one can be made
    if (suggestion_) {
      suggestion_->Set(held_.create.has_value() || held_.can_add_inbox, held_.can_add_inbox);
    }
    DrawLists();
    DrawLogins();
    DrawNewInbox();
    if (drawnWrite_.Changes(snapshot->can_write)) SetFoot(snapshot->can_write ? &write_ : nullptr);
  }

#ifdef UR_DEVELOPER_SHELL
  void PreviewSuggestion() {
    if (suggestion_) suggestion_->ShowSample(urnet::SidecarComputeSuggestionBurner);
  }
#endif

  void DrawOutbox(const OutboxSnapshot* snapshot) {
    outboxCount_ = snapshot ? snapshot->count : 0;
    outboxState_ = snapshot ? snapshot->state : std::string();
    DrawTop();
  }

  void DrawRecords(const RecordsSnapshot* snapshot) {
    // also in the place of a device that began it and is gone
    canTurnOn_ = snapshot && (snapshot->can_turn_on ||
                              (snapshot->unfinished && snapshot->unfinished->can_start_again));
    // not while it isn't known yet, nor while it is being turned on
    asksToTurnOn_ = snapshot && !canTurnOn_ &&
                    snapshot->mail_state == urnet::SidecarNetworkMailOff &&
                    !(snapshot->task && snapshot->task->state == urnet::SidecarMailTaskRunning);
    const int64_t need = snapshot ? snapshot->need_count : 0;
    if (drawnRecords_.Changes(need)) {
      while (auto* child = recordsHolder_->get_first_child()) recordsHolder_->remove(*child);
      if (need > 0) {
        auto* attention = MakeAttention(
            {Format(T_("burner_records_fix_count", "Mail records to fix · {}"), CountText(need)),
             {},
             {},
             {{T_("burner_records_fix", "Fix"), [this] { Open({place::kRecords}); }}}});
        attention->set_hexpand(true);
        recordsHolder_->append(*attention);
      }
      recordsHolder_->set_visible(need > 0);
    }
    DrawBody();
  }

 private:
  // One of the home's lists: its name, what stands in for it, and its rows.
  struct List {
    TitleLine* title = nullptr;
    MessageCard* failed = nullptr;
    MessageCard* none = nullptr;
    KeyedRows* rows = nullptr;
  };

  List MakeList(Column& page, const Glib::ustring& title) {
    List list;
    list.title = Gtk::make_managed<TitleLine>(title);
    page.AddTitle(*list.title);
    list.failed = Gtk::make_managed<MessageCard>();
    list.failed->Say(T_("load_failed", "Couldn't load. Check your connection and try again."),
                     Action{T_("retry", "Retry"), [this] { Refresh(); }});
    page.AddCard(*list.failed);
    list.none = Gtk::make_managed<MessageCard>();
    page.AddCard(*list.none);
    list.rows = Gtk::make_managed<KeyedRows>();
    page.AddCard(*list.rows);
    return list;
  }

  // In the place of Create your address, and of turning mail on: why nobody in this
  // network has an address yet, and who changes that. It stands over the mail, or where
  // the line that mail is off would.
  void MakeRules() {
    rules_ = page_->AddGroup();
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    rulesWords_ = MakeNote({});
    rulesDevices_ = MakeNote(
        T_("burner_rules_older_devices",
           "Devices with an older version of URnetwork stop syncing until they’re updated."));
    rulesFailed_ = MakeNote({});
    for (auto* line : {rulesWords_, rulesDevices_, rulesFailed_}) {
      line->set_margin(0);
      box->append(*line);
    }
    rulesButton_ = MakeButton(ButtonKind::Primary,
                              {T_("burner_rules_turn_on_button", "Turn on addresses"), [this] {
                                 Act([](const Home& home) { home.turnOnMailRules(); });
                               }});
    box->append(*rulesButton_);
    rules_->AddBlock(*box);
  }

  void DrawRules() {
    rules_->set_visible(held_.rules.has_value());
    if (!held_.rules) return;
    const urnet::SidecarMailRules& rules = *held_.rules;
    const bool turnsOn = rules.state_id == urnet::SidecarMailRulesTurnOn;
    rulesWords_->set_text(MailRulesText(rules.state_id));
    rulesDevices_->set_visible(turnsOn && (rules.pausing_count > 0 || rules.pausing_more));
    rulesFailed_->set_visible(turnsOn && !rules.error_id.empty());
    if (rulesFailed_->get_visible()) {
      rulesFailed_->set_text(
          rules.error_id == urnet::SidecarMailRulesErrorOffline
              ? T_("compute_pay_offline", "You’re offline. Connect, then try again.")
              : T_("burner_rules_failed", "Couldn’t turn on addresses. Try again."));
    }
    rulesButton_->set_visible(turnsOn);
    rulesButton_->set_sensitive(rules.can_turn_on);
    SetButtonBusy(*rulesButton_, rules.turning_on);
  }

  void MakeCreate() {
    create_ = mail_->AddGroup();
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    auto* title = Gtk::make_managed<Gtk::Label>(T_("burner_create_title", "Create your address"));
    g_object_set(title->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
    title->add_css_class("ur-sc-body");
    title->set_xalign(0);
    title->set_wrap(true);
    box->append(*title);
    auto* line = MakeNote(T_("burner_create_line", "Choose the name people will write to."));
    line->set_margin(0);
    box->append(*line);
    address_ = Gtk::make_managed<AddressField>();
    address_->onEdit = [this](const std::string& name) {
      if (home_) home_->Act([name](const Home& home) { home.editName(name); });
    };
    address_->onCheckAgain = [this] {
      if (home_) home_->Act([](const Home& home) { home.checkNameAgain(); });
    };
    address_->onCreate = [this] { Create(); };
    box->append(*address_);
    createButton_ = MakeButton(
        ButtonKind::Primary, {T_("burner_create_button", "Create address"), [this] { Create(); }});
    box->append(*createButton_);
    create_->AddBlock(*box);
    createApproved_ = Gtk::make_managed<Row>();
    create_->Add(*createApproved_);
  }

  void Open(Route route) { context().open(std::move(route)); }
  bool Chosen(const Route& route) const { return chosen_ && *chosen_ == route; }
  void Refresh() {
    if (home_) home_->Act([](const Home& home) { home.refresh(); });
  }
  void Create() {
    if (home_) home_->Act([](const Home& home) { home.createAddress(); });
  }

  // What stands where the lists do: the lists, or why there are none.
  void DrawBody() {
    const std::string& body = held_.body;
    mail_->set_visible(body == urnet::SidecarBurnerHomeMail);
    elsewhere_->set_visible(body == urnet::SidecarBurnerHomeElsewhere);
    const bool off = body == urnet::SidecarBurnerHomeOff;
    const bool never = off && held_.logins_need_mail && !held_.turned_off && !held_.rules;
    never_->set_visible(never);
    // turned off for the network, which keeps its addresses and saved mail: over them
    const bool offOverMail = mail_->get_visible() && held_.turned_off;
    off_->set_visible(offOverMail || (!mail_->get_visible() && !elsewhere_->get_visible() &&
                                      !never && !(off && held_.rules)));
    const Action turnOn{Say_(TurnOnMailWords(held_.turned_off)),
                        [this] { Open({place::kRecords}); }};
    if (never) {
      // mail was never on, so there is no place for a login either: it says what it gives
      if (drawnNever_.Changes(canTurnOn_)) {
        while (auto* child = never_->get_first_child()) never_->remove(*child);
        AttentionParts parts;
        parts.title = T_("burner_mail_off", "Mail isn’t on for this network yet");
        parts.text =
            T_("burner_mail_off_gives", "Mail gives you an address and a place for your logins.");
        if (canTurnOn_) parts.actions.push_back({turnOn.label, turnOn.run});
        auto* attention = MakeAttention(parts);
        attention->set_hexpand(true);
        never_->append(*attention);
      }
    } else if ((off || offOverMail) && off_->get_visible()) {
      off_->Say(MailOffText(held_.turned_off, asksToTurnOn_),
                canTurnOn_ ? std::optional<Action>(turnOn) : std::nullopt);
    } else if (off_->get_visible()) {
      // one this build does not know is not drawn as an empty mailbox
      off_->Say(T_("burner_unavailable", "Mail isn’t available right now."));
    }
    const auto& receiver = held_.receiver;
    if (elsewhere_->get_visible() &&
        drawnElsewhere_.Changes(receiver ? std::make_tuple(receiver->name, receiver->can_pair,
                                                           receiver->can_store_indexer)
                                         : std::make_tuple(std::string(), false, false))) {
      while (auto* child = elsewhere_->get_first_child()) elsewhere_->remove(*child);
      auto* attention = MakeMailElsewhere(
          receiver, [this] { OpenPairing(context()); }, [this] { OpenStoreIndexer(context()); });
      attention->set_hexpand(true);
      elsewhere_->append(*attention);
    }
    receiver_->set_visible(receiver.has_value());
    if (receiver) receiver_->set_text(ReceiverText(*receiver));
    starts_->set_visible(held_.starts_at_millis > 0);
    starts_->set_text(StartsAtText(held_.starts_at_millis));
    full_->set_visible(held_.storage_full);
    notice_->Show(held_.indexer_notice);
  }

  void DrawCreate() {
    create_->set_visible(held_.create.has_value());
    if (!held_.create) return;
    address_->Show(*held_.create);
    ShowCreate(*createButton_, *held_.create, T_("burner_create_button", "Create address"));
    ShowSendWhenApproved(*createApproved_, held_.offers_send_when_approved,
                         held_.send_when_approved, [this](bool on) { SetSendWhenApproved(on); });
  }

  void SetSendWhenApproved(bool on) {
    if (home_) home_->Act([on](const Home& home) { home.setSendWhenApproved(on); });
  }

  void DrawTop() {
    std::vector<KeyedRows::Item> rows;
    // before the first address there is nothing to search
    if (!held_.create && (!held_.rules || held_.inbox_count > 0)) {
      const Route route{place::kSearch};
      rows.push_back({"search", Chosen(route) ? "1" : "0", [this, route](Row& row) {
                        row.SetTitle(T_("burner_search_hint", "Search mail and categories"));
                        row.ShowWhole();
                        row.SetIcon("system-search-symbolic");
                        row.SetSelected(Chosen(route));
                        row.OnPress([this, route] { Open(route); });
                      }});
    }
    // a message that waits for the person comes before their mail
    if (outboxCount_ > 0) {
      const Route route{place::kOutbox};
      rows.push_back(
          {"outbox",
           outboxState_ + "\n" + std::to_string(outboxCount_) + (Chosen(route) ? "+" : ""),
           [this, route](Row& row) {
             row.SetTitle(T_("burner_outbox", "Outbox"));
             row.SetNote(Say_(OutboxState(outboxState_).words));
             row.SetGo(CountText(outboxCount_));
             row.SetSelected(Chosen(route));
             row.OnPress([this, route] { Open(route); });
           }});
    }
    const Route route{place::kIndexer};
    rows.push_back({"indexer",
                    held_.indexer + "\n" + held_.indexer_ask + (Chosen(route) ? "+" : ""),
                    [this, route](Row& row) { DrawIndexer(row, route); }});
    top_->Show(rows);
  }

  // Where none stands mail waits for nobody, so the row says what to do. One whose state
  // is not known offers nothing but its page.
  void DrawIndexer(Row& row, const Route& route) {
    const bool none = held_.indexer == urnet::SidecarMailIndexerNone;
    const bool loading = held_.indexer.empty() || held_.indexer == urnet::SidecarMailIndexerLoading;
    const Glib::ustring says = Say_(IndexerWords(loading ? "loading" : held_.indexer));
    const bool asks = none && held_.indexer_ask == urnet::SidecarBurnerAskAdmin;
    // that there is none is a sentence, which a row has room for under its title
    row.SetTitle(none ? Glib::ustring(T_("burner_indexer", "Indexer")) : says);
    row.SetNote(none ? JoinFacts({says, asks ? T_("burner_indexer_ask",
                                                  "Ask an Owner or Admin of this network to set "
                                                  "one up.")
                                             : ""})
                     : std::string());
    row.SetGo(none && held_.indexer_ask == urnet::SidecarBurnerAskSetUp
                  ? Glib::ustring(T_("burner_indexer_set_up", "Set up"))
                  : Glib::ustring());
    row.SetSelected(Chosen(route));
    row.OnPress([this, route] { Open(route); });
    row.SetBusy(loading);
  }

  void DrawLists() {
    const bool first = held_.create.has_value();
    filter_->set_visible(TierOf(held_.category_count + held_.inbox_count + held_.group_count +
                                held_.login_count) == Tier::Large);

    // before the first address the field above is where one is made
    const bool inboxesFailed = !held_.inboxes_error_id.empty();
    inboxes_.title->set_visible(!inboxRows_.empty() || inboxesFailed);
    inboxes_.title->SetAction(
        held_.can_add_inbox ? std::optional<Action>(Action{T_("burner_add_inbox", "Add inbox"),
                                                           [this] {
                                                             if (home_)
                                                               home_->Act([](const Home& home) {
                                                                 home.openNewInbox();
                                                               });
                                                           }})
                            : std::nullopt);
    inboxes_.failed->set_visible(inboxesFailed);
    inboxes_.none->set_visible(false);
    ShowInboxes(*inboxes_.rows, inboxRows_.rows(), false);

    const bool groupsFailed = !held_.groups_error_id.empty();
    const bool noGroups = held_.group_count == 0 && !groupsFailed;
    // before the first address there is nobody to share one with yet
    const bool groupsShown = !(noGroups && first) && !(groupRows_.empty() && !held_.query.empty());
    groups_.title->set_visible(groupsShown);
    groups_.title->SetAction(
        first ? std::nullopt
              : std::optional<Action>(Action{T_("burner_new_group", "New group"),
                                             [this] { Open({place::kNewGroup}); }}));
    groups_.failed->set_visible(groupsShown && groupsFailed);
    groups_.none->set_visible(groupsShown && noGroups);
    ShowInboxes(*groups_.rows, groupRows_.rows(), true);

    const bool categoriesFailed = !held_.categories_error_id.empty();
    const bool categoriesShown =
        !(categoryRows_.empty() && burnedRows_.empty() && !held_.query.empty());
    categories_.title->set_visible(categoriesShown);
    categories_.failed->set_visible(categoriesShown && categoriesFailed);
    categories_.none->set_visible(categoriesShown && held_.category_count == 0 &&
                                  !categoriesFailed);
    vault_->set_visible(categoriesShown && !held_.logins_error_id.empty());
    if (vault_->get_visible()) SayVault(*vault_);
    ShowCategories(*categories_.rows, categoryRows_.rows(), true);
    moreCategories_->Show(categoryRows_.end());

    burnedCard_->set_visible(categoriesShown && held_.burned_count > 0);
    if (drawnBurned_.Changes({held_.burned_count, held_.burned_open})) {
      burnedRow_->SetTitle(Format(
          TN_("burner_burned", "{} burned category", "{} burned categories", held_.burned_count),
          CountText(held_.burned_count)));
      burnedRow_->SetAction({held_.burned_open ? T_("bittensor_key_hide", "Hide")
                                               : T_("burner_category_show", "Show"),
                             [this, open = !held_.burned_open] {
                               if (home_)
                                 home_->Act([open](const Home& home) { home.setBurnedOpen(open); });
                             }});
    }
    ShowCategories(*burned_, burnedRows_.rows(), false);
    moreBurned_->Show(burnedRows_.end());
  }

  // Why the saved logins are not here. One this device may not read is not read by trying
  // again.
  void SayVault(MessageCard& card) {
    const bool again = held_.logins_error_id != urnet::SidecarMailErrorNotConsented;
    card.Say(VaultText(held_.logins_error_id),
             again ? std::optional<Action>(Action{T_("retry", "Retry"), [this] { Refresh(); }})
                   : std::nullopt);
  }

  // The logins that no category holds, and every one of them while mail is off. Each opens
  // on a page of its own (B6).
  void DrawLogins() {
    const bool off = held_.body == urnet::SidecarBurnerHomeOff;
    const bool here = off || held_.body == urnet::SidecarBurnerHomeMail;
    // with mail on, the categories above say why a site could not be read
    const bool failed = off && !held_.logins_error_id.empty();
    const bool adds = here && !held_.add_login_key.empty();
    const bool none = off && !failed && loginRows_.empty() && held_.login_count > 0;
    const Tier size = off ? TierOf(held_.login_count) : Tier::Empty;
    find_->set_visible(size == Tier::Medium || size == Tier::Large);
    logins_.title->set_visible(here && (failed || none || adds || !loginRows_.empty()));
    logins_.title->SetAction(
        adds ? std::optional<Action>(Action{T_("burner_category_add_site", "Add site"),
                                            [this, key = held_.add_login_key] {
                                              Open({place::kCategory, JoinParts({key, "add"})});
                                            }})
             : std::nullopt);
    logins_.failed->set_visible(failed);
    if (failed) SayVault(*logins_.failed);
    logins_.none->set_visible(none);
    std::vector<KeyedRows::Item> items;
    if (here) {
      items.reserve(loginRows_.rows().size());
      for (const Login& login : loginRows_.rows()) {
        const Route route{place::kCategory, login.page_key};
        items.push_back({login.key, std::to_string(login.version) + (Chosen(route) ? "+" : ""),
                         [this, login, route](Row& made) {
                           const bool archived = login.group == urnet::SidecarMailLoginArchived;
                           made.SetTitle(LoginTitle(login.name, login.username, login.address));
                           made.ShowWhole();
                           made.SetNote(JoinFacts(
                               {login.name.empty() ? std::string() : AddressText(login.username),
                                archived ? T_("burner_category_burned", "Burned") : "",
                                HoldsText(login.has_password, login.has_passkey, login.has_code,
                                          login.has_notes)}));
                           made.SetGo();
                           made.SetSelected(Chosen(route));
                           made.OnPress([this, route] { Open(route); });
                         }});
      }
    }
    logins_.rows->Show(items);
    moreLogins_->Show(here ? loginRows_.end() : ListEnd::None);
  }

  void ShowInboxes(KeyedRows& card, const std::vector<InboxRow>& rows, bool groups) {
    std::vector<KeyedRows::Item> items;
    items.reserve(rows.size());
    for (const InboxRow& row : rows) {
      const Route route = groups ? Route{place::kGroup, row.address}
                          : row.kind == urnet::SidecarMailInboxAll
                              ? Route{place::kAllInboxes}
                              : Route{place::kInbox, row.address};
      items.push_back({row.key, std::to_string(row.version) + (Chosen(route) ? "+" : ""),
                       [this, row, route, groups](Row& made) {
                         made.SetTitle(InboxTitle(row));
                         made.ShowWhole();
                         made.SetNote(groups && row.receives ? GroupPeople(row) : InboxNote(row));
                         ShowUnread(made, row.unread, true);
                         made.SetSelected(Chosen(route));
                         made.OnPress([this, route] { Open(route); });
                       }});
    }
    card.Show(items);
  }

  // The categories, and a live code right under its own.
  void ShowCategories(KeyedRows& card, const std::vector<CategoryRow>& rows, bool codes) {
    std::map<std::string, std::vector<const urnet::SidecarBurnerCode*>> live;
    if (codes && held_.codes) {
      for (const auto& code : *held_.codes) live[code.category_key].push_back(&code);
    }
    std::vector<KeyedRows::Item> items;
    items.reserve(rows.size());
    for (const CategoryRow& row : rows) {
      const Route route{place::kCategory, row.key};
      items.push_back({"category:" + row.key,
                       std::to_string(row.version) + (Chosen(route) ? "+" : ""),
                       [this, row, route](Row& made) {
                         DrawCategory(made, row);
                         made.SetSelected(Chosen(route));
                         made.OnPress([this, route] { Open(route); });
                       }});
      const auto own = live.find(row.key);
      if (own == live.end()) continue;
      // its place among its category's codes: a key is no place for a code
      for (size_t i = 0; i < own->second.size(); ++i) {
        const urnet::SidecarBurnerCode code = *own->second[i];
        items.push_back(
            {"code:" + std::to_string(i) + ":" + row.key, code.code, [this, code](Row& made) {
               made.SetTitle(AddressText(code.code_text));
               made.SetAction({T_("burner_copy_code", "Copy code"),
                               [this, value = code.code] { CopyText(*this, value, true); }});
             }});
      }
    }
    card.Show(items);
  }

  static void DrawCategory(Row& made, const CategoryRow& row) {
    std::vector<std::string> sites;
    if (row.sites) {
      for (const std::string& site : *row.sites) sites.push_back(TheirText(site));
    }
    const std::string names = NamesText(sites, row.more_sites_count);
    made.SetTitle(names.empty() ? AddressText(row.key) : names);
    made.SetNote(JoinFacts(
        {row.paused ? T_("burner_paused", "Paused") : "",
         row.address != row.key || !names.empty() ? AddressText(row.address) : std::string(),
         HoldsText(row.has_password, row.has_passkey, row.has_code, row.has_notes)}));
    ShowUnread(made, row.unread, false);
  }

  // The count at a row's end, where `zero` says whether none is worth a word.
  static void ShowUnread(Row& made, const std::optional<urnet::SidecarMailCount>& unread,
                         bool zero) {
    made.SetGo(unread && (zero || unread->count > 0 || unread->more) ? UnreadText(*unread)
                                                                     : std::string());
    gtk_accessible_update_property(GTK_ACCESSIBLE(made.gobj()), GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                   unread ? Format(TN_("burner_unread", "{} unread message",
                                                       "{} unread messages", unread->count),
                                                   CountText(unread->count))
                                                .c_str()
                                          : "",
                                   -1);
  }

  static std::string InboxTitle(const InboxRow& row) {
    if (row.kind == urnet::SidecarMailInboxAll) return T_("burner_all_inboxes", "All inboxes");
    if (!row.name.empty() && row.name != row.address) return TheirText(row.name);
    return AddressText(row.address);
  }

  static std::string InboxNote(const InboxRow& row) {
    std::string what;
    if (!row.receives) {
      what = T_("burner_not_receiving", "Not receiving mail");
    } else if (row.kind == urnet::SidecarMailInboxMain) {
      what = T_("burner_inbox_main", "Main");
    } else if (row.kind == urnet::SidecarMailInboxAgent) {
      what = T_("burner_inbox_agent", "One of your agents");
    } else if (row.kind == urnet::SidecarMailInboxAdmin) {
      what = Format(T_("burner_inbox_admin", "Admin. Mail to {0} and {1} lands here."),
                    AddressText("postmaster@"), AddressText("abuse@"));
    }
    return JoinFacts(
        {!row.name.empty() && row.name != row.address ? AddressText(row.address) : std::string(),
         what});
  }

  void DrawNewInbox() {
    if (!held_.new_inbox) {
      sheet_.Drop();
      return;
    }
    if (!sheet_.get()) {
      sheet_.Open([this] { Act([](const Home& home) { home.closeNewInbox(); }); }, *this,
                  NewInboxSheet::Acts{
                      [this](const std::string& name) {
                        Act([name](const Home& home) { home.editNewInbox(name); });
                      },
                      [this] { Act([](const Home& home) { home.checkNewInboxAgain(); }); },
                      [this] { Act([](const Home& home) { home.createInbox(); }); },
                      [this](const std::string& name, bool all) {
                        Act([name, all](const Home& home) { home.setNewInboxSettings(name, all); });
                      },
                      [this] { Act([](const Home& home) { home.saveNewInboxSettings(); }); },
                      [this](bool on) { SetSendWhenApproved(on); }});
    }
    sheet_.get()->Show(*held_.new_inbox, held_.offers_send_when_approved, held_.send_when_approved);
  }

  void Act(std::function<void(const Home&)> act) {
    if (home_) home_->Act(std::move(act));
  }

  ControllerHolder<Home, HomeSnapshot>* home_ = nullptr;
  HomeSnapshot held_;
  HeldRows<InboxRow> inboxRows_;
  HeldRows<InboxRow> groupRows_;
  HeldRows<CategoryRow> categoryRows_;
  HeldRows<CategoryRow> burnedRows_;
  HeldRows<Login> loginRows_;
  int64_t outboxCount_ = 0;
  std::string outboxState_;
  bool canTurnOn_ = false;
  bool asksToTurnOn_ = false;  // somebody who may
  std::optional<Route> chosen_;

  Gtk::Box* recordsHolder_ = nullptr;
  settings::RemovedDeletionsRow deletions_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  MessageCard* off_ = nullptr;
  IndexerNotice* notice_ = nullptr;
  Gtk::Box* never_ = nullptr;
  Gtk::Box* elsewhere_ = nullptr;
  Group* rules_ = nullptr;
  Gtk::Label* rulesWords_ = nullptr;
  Gtk::Label* rulesDevices_ = nullptr;
  Gtk::Label* rulesFailed_ = nullptr;
  Gtk::Button* rulesButton_ = nullptr;
  Column* mail_ = nullptr;
  Gtk::Label* receiver_ = nullptr;
  Gtk::Label* starts_ = nullptr;
  Group* create_ = nullptr;
  AddressField* address_ = nullptr;
  Gtk::Button* createButton_ = nullptr;
  Row* createApproved_ = nullptr;
  MessageCard* full_ = nullptr;
  KeyedRows* top_ = nullptr;
  Gtk::SearchEntry* filter_ = nullptr;
  bot::FirstSuggestion* suggestion_ = nullptr;
  List inboxes_;
  List groups_;
  List categories_;
  MessageCard* vault_ = nullptr;
  MoreRows* moreCategories_ = nullptr;
  Group* burnedCard_ = nullptr;
  Row* burnedRow_ = nullptr;
  KeyedRows* burned_ = nullptr;
  MoreRows* moreBurned_ = nullptr;
  Gtk::SearchEntry* find_ = nullptr;
  List logins_;
  MoreRows* moreLogins_ = nullptr;
  SheetSlot<NewInboxSheet> sheet_;

  Gtk::Box write_{Gtk::Orientation::HORIZONTAL, 0};
  Drawn<bool> drawnWrite_;
  Drawn<int64_t> drawnRecords_;
  Drawn<bool> drawnNever_;
  Drawn<std::tuple<std::string, bool, bool>> drawnElsewhere_;
  Drawn<std::pair<int64_t, bool>> drawnBurned_;
};

}  // namespace

Screen* MakeHome(const ScreenContext& context, const MakesSuggestion& suggests) {
  auto* screen = Gtk::make_managed<HomeScreen>(context, suggests);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewHome(const ScreenContext& context, const std::string& home,
                    const std::string& outbox, const std::string& records,
                    const MakesSuggestion& suggests) {
  auto* screen = Gtk::make_managed<HomeScreen>(context, suggests);
  screen->Alone();
  const auto drawn = SnapshotOf<HomeSnapshot>(home);
  screen->DrawHome(drawn ? &*drawn : nullptr);
  if (const auto waiting = SnapshotOf<OutboxSnapshot>(outbox)) screen->DrawOutbox(&*waiting);
  if (const auto need = SnapshotOf<RecordsSnapshot>(records)) screen->DrawRecords(&*need);
  screen->PreviewSuggestion();
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
