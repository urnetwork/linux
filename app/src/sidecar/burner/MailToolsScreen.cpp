// Mail tools (B18): the senders an inbox could do without, the calendars its events can
// go to, and what is asked before they do.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Tools = urnet::SidecarMailToolsViewController;
using ToolsSnapshot = urnet::SidecarMailToolsSnapshot;

class MailToolsScreen : public Screen {
 public:
  explicit MailToolsScreen(const ScreenContext& context)
      : Screen(context, T_("burner_mail_tools", "Mail tools")), chosen_(!route().argument.empty()) {
    EnsureBurnerCss();
    if (chosen_) {
      MakeTools();
    } else {
      MakeInboxes();
    }
  }

  void Connect() {
    tools_ = &Hold<Tools, ToolsSnapshot>(
        [to = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          Tools tools = sidecar.openMailToolsViewController(api);
          if (tools) tools.show(PartOf(to, 0), PartOf(to, 1));
          return tools;
        },
        [this](const ToolsSnapshot* snapshot) { Draw(snapshot); });
    if (chosen_)
      Hold<urnet::SidecarMailSpamViewController, urnet::SidecarMailSpamSnapshot>(
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openMailSpamViewController(api);
          },
          [this](const urnet::SidecarMailSpamSnapshot* spam) {
            const bool known =
                spam && spam->read && spam->read->state == urnet::SidecarReadContent;
            spam_->set_visible(known);
            if (known) spam_->SetGo(SpamChosenWords(*spam));
          });
    // the person's cleanup may have ended, or a rule been turned on, on the page they come
    // back from
    signal_map().connect([this] {
      if (std::exchange(seen_, true) && chosen_) {
        Act([](const Tools& tools) {
          tools.countCleanup();
          tools.countRules();
          tools.readForwarding();
        });
      }
    });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const ToolsSnapshot* snapshot) {
    if (!snapshot) {
      if (!chosen_) read_->Show(ViewOf(std::nullopt, {}));
      return;
    }
    if (chosen_) {
      DrawTools(*snapshot);
    } else {
      DrawInboxes(*snapshot);
    }
  }

 private:
  void Act(std::function<void(const Tools&)> act) {
    if (tools_) tools_->Act(std::move(act));
  }

  // ---- which inbox ----
  void MakeInboxes() {
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 5);
    read_->OnRetry([this] { Act([](const Tools& tools) { tools.refresh(); }); });
    column().AddBlock(*read_);
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const Tools& tools) { tools.search(query); });
    });
    page_->AddBlock(*search_);
    inboxes_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*inboxes_);
    more_ =
        Gtk::make_managed<MoreRows>([this] { Act([](const Tools& tools) { tools.loadMore(); }); });
    page_->AddBlock(*more_);
  }

  void DrawInboxes(const ToolsSnapshot& snapshot) {
    held_.Take(snapshot.list, snapshot.inboxes);
    ReadWords words;
    words.empty = T_("burner_unavailable", "Mail isn’t available right now.");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    read_->Show(ViewOf(snapshot.read, words));
    search_->set_visible(snapshot.can_search);
    std::vector<KeyedRows::Item> rows;
    for (const auto& inbox : held_.rows()) {
      rows.push_back({inbox.key, std::to_string(inbox.version), [this, inbox](Row& row) {
                        const std::string name = TheirText(inbox.name);
                        row.SetTitle(name.empty() ? AddressText(inbox.address) : name);
                        row.ShowWhole();
                        row.SetNote(name.empty() ? std::string() : AddressText(inbox.address));
                        row.SetGo();
                        row.OnPress([this, to = JoinParts({inbox.address, inbox.group_repo_id})] {
                          context().open({place::kMailTools, to});
                        });
                      }});
    }
    inboxes_->Show(rows);
    more_->Show(held_.end());
  }

  // ---- one inbox's ----
  void MakeTools() {
    checking_ = MakeInner();
    checking_->AddNote(T_("burner_mail_tools_checking_access", "Checking access to mail tools"));
    checking_->AddBlock(*MakeSkeletonRows(3));
    column().AddBlock(*checking_);
    unavailable_ = Gtk::make_managed<MessageCard>();
    column().AddCard(*unavailable_);
    page_ = MakeInner();
    column().AddBlock(*page_);

    senders_ = page_->AddGroup();
    wizard_ = Gtk::make_managed<Row>(T_("burner_cleanup_title", "Block Wizard"));
    senders_->Add(*wizard_);
    auto* blocked = Gtk::make_managed<Row>(T_("burner_cleanup_history", "Blocked senders"));
    blocked->SetGo();
    blocked->OnPress([this] { this->context().open({place::kBlocked}); });
    senders_->Add(*blocked);
    auto* unsubscribe =
        Gtk::make_managed<Row>(T_("approval_act_mail_unsubscribe", "Unsubscribe from mail"));
    unsubscribe->SetNote(T_("burner_cleanup_from_list", "Open a list message to unsubscribe"));
    senders_->Add(*unsubscribe);

    ruling_ = page_->AddGroup();
    rules_ = Gtk::make_managed<Row>(T_("burner_rules", "Rules"));
    rules_->OnPress([this] { this->context().open({place::kRules}); });
    ruling_->Add(*rules_);
    spam_ = Gtk::make_managed<Row>(T_("burner_spam_title", "Spam"));
    spam_->OnPress([this] { this->context().open({place::kSpam}); });
    spam_->set_visible(false);
    ruling_->Add(*spam_);
    sending_ = page_->AddGroup();
    forwarding_ = Gtk::make_managed<Row>(T_("burner_forwarding", "Forwarding"));
    forwarding_->OnPress([this] { this->context().open({place::kForwarding}); });
    sending_->Add(*forwarding_);

    page_->AddTitle(T_("calendar_links_title", "Calendars"));
    calendars_ = Gtk::make_managed<KeyedRows>();
    read_ = Gtk::make_managed<ReadBox>(*calendars_, 1);
    read_->OnRetry([this] { Act([](const Tools& tools) { tools.refresh(); }); });
    page_->AddBlock(*read_);
    auto* card = page_->AddGroup();
    // adding one and taking one away
    auto* all = Gtk::make_managed<Row>(T_("calendar_links_title", "Calendars"));
    all->SetGo();
    all->OnPress([this] {
      this->context().follow(Section::Account, {Route{"settings"}, Route{"calendars"}});
    });
    card->Add(*all);
    events_ = Gtk::make_managed<Row>(T_("burner_mail_tools_events", "Add events from mail"));
    events_->OnPress([this] {
      this->context().follow(Section::Account, {Route{"settings"}, Route{"automatic_approvals"}});
    });
    card->Add(*events_);
    unavailable_->set_visible(false);
    page_->set_visible(false);
  }

  void DrawTools(const ToolsSnapshot& snapshot) {
    const std::string name =
        snapshot.name.empty() ? AddressText(snapshot.address) : InSentence(snapshot.name);
    if (!name.empty()) SetTitle(name);
    const bool available = snapshot.target == urnet::SidecarMailToolsAvailable;
    const bool unavailable = snapshot.target == urnet::SidecarMailToolsUnavailable;
    page_->set_visible(available);
    unavailable_->set_visible(unavailable);
    const std::string& mode = snapshot.events_mode_id;
    events_->SetGo(mode == urnet::SidecarAutoApprovalAsk
                       ? T_("settings_auto_approval_ask", "Ask every time")
                   : mode == urnet::SidecarAutoApprovalAuto ? T_("auto", "Auto")
                                                            : "");
    checking_->set_visible(!available && !unavailable);
    if (unavailable) {
      unavailable_->Say(snapshot.group_repo_id.empty()
                            ? T_("burner_unavailable", "Mail isn’t available right now.")
                            : T_("burner_group_unavailable", "Group isn’t available."),
                        Action{T_("retry", "Retry"),
                               [this] { Act([](const Tools& tools) { tools.refresh(); }); }});
    }
    if (!available) return;
    senders_->set_visible(snapshot.can_clean);
    if (snapshot.can_clean) DrawWizard(snapshot);
    ruling_->set_visible(snapshot.can_rule);
    sending_->set_visible(snapshot.can_forward);
    forwarding_->SetGo(ForwardingWords(snapshot.forwarding_id));
    rules_->SetGo(snapshot.rules_on_count == 0
                      ? std::string()
                      : Format(TN_("burner_rules_on", "{} on", "{} on", snapshot.rules_on_count),
                               CountText(snapshot.rules_on_count)));

    ReadWords words;
    words.empty = T_("calendar_links_empty", "No linked calendars");
    words.failed = T_("calendar_links_failed", "Couldn’t load calendars");
    words.notAllowed = T_("calendar_links_refused", "This device can’t read calendar links");
    read_->Show(ViewOf(snapshot.calendar_read, words));
    std::vector<KeyedRows::Item> rows;
    if (snapshot.calendars) {
      for (const auto& calendar : *snapshot.calendars) {
        rows.push_back(
            {calendar.repo_id, StampOf(calendar), [calendar](Row& row) {
               const std::string label = TheirText(calendar.label);
               const std::string own = TheirText(calendar.calendar);
               row.SetTitle(label.empty() ? own : label);
               row.SetNote(JoinFacts(
                   {label.empty() ? std::string() : own, AddressText(calendar.host),
                    calendar.writable ? T_("calendar_links_writable", "Reads and adds events")
                                      : T_("calendar_links_read_only", "Read only"),
                    calendar.default_ ? T_("calendar_links_default", "Default calendar") : ""}));
             }});
      }
    }
    calendars_->Show(rows);
  }

  void DrawWizard(const ToolsSnapshot& snapshot) {
    const std::string state = snapshot.cleanup_read ? snapshot.cleanup_read->state : "loading";
    if (!drawnWizard_.Changes(state + std::to_string(snapshot.cleanup_count))) return;
    const bool counted = state == "content";
    const bool none = state == "empty";
    const bool reading = state == "loading";
    wizard_->SetTitle(
        counted ? Format(T_("burner_cleanup_count", "Block Wizard · {} senders to review"),
                         CountText(snapshot.cleanup_count))
                : std::string(T_("burner_cleanup_title", "Block Wizard")));
    wizard_->SetNote(none                 ? T_("burner_cleanup_empty", "Nothing to clean up")
                     : counted || reading ? ""
                                          : T_("load_failed",
                                               "Couldn't load. Check your connection and try "
                                               "again."));
    wizard_->OnPress(counted ? std::function<void()>([this] { context().open({place::kCleanup}); })
                             : std::function<void()>());
    wizard_->SetBusy(reading);
    if (reading) return;
    if (counted) {
      wizard_->SetGo();
    } else if (none) {
      wizard_->SetValue("");
    } else {
      wizard_->SetAction({T_("retry", "Retry"),
                          [this] { Act([](const Tools& tools) { tools.countCleanup(); }); }});
    }
  }

  const bool chosen_;
  bool seen_ = false;
  ControllerHolder<Tools, ToolsSnapshot>* tools_ = nullptr;
  HeldRows<urnet::SidecarMailToolsInbox> held_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows* inboxes_ = nullptr;
  MoreRows* more_ = nullptr;
  Column* checking_ = nullptr;
  MessageCard* unavailable_ = nullptr;
  Row* events_ = nullptr;
  Group* senders_ = nullptr;
  Row* wizard_ = nullptr;
  Group* ruling_ = nullptr;
  Row* rules_ = nullptr;
  Row* spam_ = nullptr;
  Group* sending_ = nullptr;
  Row* forwarding_ = nullptr;
  KeyedRows* calendars_ = nullptr;
  Drawn<std::string> drawnWizard_;
};

}  // namespace

Screen* MakeMailTools(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<MailToolsScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewMailTools(const ScreenContext& context, const std::string& tools) {
  auto* screen = Gtk::make_managed<MailToolsScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<ToolsSnapshot>(tools);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
