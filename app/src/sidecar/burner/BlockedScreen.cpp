// Blocked senders (B25): what the person decided about each sender, or their rule did, with
// its way back.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/LinkSheet.hpp"
#include "sidecar/burner/RuleWords.hpp"
#include "sidecar/burner/SenderWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using BlockedMail = urnet::SidecarMailBlockedViewController;
using BlockedSnapshot = urnet::SidecarMailBlockedSnapshot;
using Decision = urnet::SidecarMailBlocked;

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

Glib::ustring UnblockText(const std::optional<urnet::SidecarMailTask>& task) {
  return TaskText(task, {{"burner_group_write_unknown", "Couldn’t confirm the change."},
                         [](const std::string&) {
                           return Words{"burner_unavailable", "Mail isn’t available right now."};
                         }});
}

// What was decided about one sender and, before a list is unblocked, that it may not
// send again by itself.
class DecisionSheet : public Sheet {
 public:
  struct Does {
    std::function<void(const std::string& url)> page;
    std::function<void()> unblock;
    std::function<void()> change;
    std::function<void(bool keep)> keep;
  };

  DecisionSheet(Gtk::Widget& over, const Decision& decision, bool canChange, const Does& does)
      : Sheet(over, TheirText(decision.name)) {
    const auto say = [this](const std::string& words) {
      auto* note = MakeNote(words);
      note->set_margin(0);
      column().append(*note);
    };
    say(JoinFacts({Say_(KindWords(decision.kind)), Say_(StateWords(decision.state)),
                   decision.time_millis > 0 ? WhenText(decision.time_millis) : std::string()}));
    const std::string byRule = ByRuleWords(decision.rule_id);
    if (!byRule.empty()) say(byRule);
    if (!decision.failure_id.empty()) say(Say_(FailureWords(decision.failure_id)));
    if (decision.can_unblock && decision.kind == "list")
      say(T_("burner_cleanup_warning",
             "Lists often stop mailing an address that bounced. You may need to subscribe "
             "again."));
    const auto link = [this, page = does.page](const Glib::ustring& words, const std::string& url) {
      auto* button = MakeButton(ButtonKind::Text, {words, [page, url] { page(url); }});
      Flush(*button);
      column().append(*button);
    };
    if (!decision.unsubscribe_url.empty()) {
      link(T_("burner_cleanup_website", "Unsubscribe on the website"), decision.unsubscribe_url);
    }
    if (!decision.subscribe_url.empty() && (decision.can_unblock || decision.can_subscribe)) {
      link(T_("burner_cleanup_subscribe", "Subscribe again"), decision.subscribe_url);
    }
    const bool works = canChange && !Running(decision.task);
    if (!decision.change_to.empty()) {
      auto* change =
          MakeButton(ButtonKind::Secondary, {Say_(ChoiceWords(decision.change_to)), does.change});
      change->set_sensitive(works);
      column().append(*change);
    }
    // what the rule left the person can take back from it, and give back to it
    if (decision.can_keep || decision.kept) {
      auto* keep = MakeButton(
          ButtonKind::Secondary,
          {decision.kept ? T_("burner_rule_let", "Let the rule decide")
                         : T_("burner_rule_keep", "Keep this list"),
           [keep = does.keep, kept = decision.kept] { keep(!kept); }});
      keep->set_sensitive(works);
      column().append(*keep);
    }
    if (decision.can_unblock) {
      SetFoot({T_("burner_cleanup_unblock", "Unblock"), does.unblock});
      primary()->set_sensitive(works);
    }
  }
};

class BlockedScreen : public Screen {
 public:
  explicit BlockedScreen(const ScreenContext& context)
      : Screen(context, T_("burner_cleanup_history", "Blocked senders")) {
    EnsureBurnerCss();
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 6);
    read_->OnRetry([this] { Act([](const BlockedMail& mail) { mail.refresh(); }); });
    column().AddBlock(*read_);
    capacity_ = page_->AddNote({});
    oldest_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*oldest_);
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const BlockedMail& mail) { mail.search(query); });
    });
    page_->AddBlock(*search_);
    filters_ = Gtk::make_managed<Filters>(
        T_("burner_cleanup_history", "Blocked senders"), [this](const std::string& filter) {
          Act([filter](const BlockedMail& mail) { mail.setFilter(filter); });
        });
    page_->AddBlock(*filters_);
    rows_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*rows_);
    more_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const BlockedMail& mail) { mail.loadMore(); }); });
    page_->AddBlock(*more_);
  }

  void Connect() {
    mail_ = &Hold<BlockedMail, BlockedSnapshot>(
        [filter = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          BlockedMail mail = sidecar.openMailBlockedViewController(api);
          if (mail && !filter.empty()) mail.show(filter);
          return mail;
        },
        [this](const BlockedSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const BlockedSnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      return;
    }
    held_.Take(snapshot->list, snapshot->rows);
    canChange_ = snapshot->can_change;
    ReadWords words;
    words.empty = T_("burner_cleanup_empty", "Nothing to clean up");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    read_->Show(ViewOf(snapshot->read, words));
    capacity_->set_text(
        snapshot->full
            ? std::string(T_("burner_cleanup_limit", "Limit reached. Review your oldest blocks."))
            : Format(T_("burner_cleanup_capacity", "{} blocked of 5,000"),
                     CountText(snapshot->blocked_count)));
    std::vector<Decision> oldest;
    if (snapshot->oldest) oldest.assign(snapshot->oldest->begin(), snapshot->oldest->end());
    ShowRows(*oldest_, oldest);
    search_->set_visible(snapshot->can_search);
    filters_->set_visible(snapshot->can_search);
    const auto counted = [](const char* words, int64_t count) {
      return std::string(words) + " " + CountText(count);
    };
    std::vector<Option> filters = {
        {urnet::SidecarMailBlockedFilterAll, T_("burner_all", "All")},
         {urnet::SidecarMailBlockedFilterBlocked,
          counted(T_("blocked", "Blocked"), snapshot->blocked_count)},
         {urnet::SidecarMailBlockedFilterKept,
          counted(T_("burner_cleanup_kept", "Kept"), snapshot->kept_count)},
         {urnet::SidecarMailBlockedFilterUnblocked,
          counted(T_("burner_cleanup_unblocked", "Unblocked"), snapshot->unblocked_count)}};
    if (snapshot->rule_count > 0 || snapshot->filter == urnet::SidecarMailBlockedFilterRule) {
      filters.push_back({urnet::SidecarMailBlockedFilterRule,
                         counted(T_("burner_rule_filter", "By a rule"), snapshot->rule_count)});
    }
    filters_->Show(filters, {snapshot->filter});
    ShowRows(*rows_, held_.rows());
    more_->Show(held_.end());
  }

 private:
  void Act(std::function<void(const BlockedMail&)> act) {
    if (mail_) mail_->Act(std::move(act));
  }

  void ShowRows(KeyedRows& card, const std::vector<Decision>& decisions) {
    std::vector<KeyedRows::Item> rows;
    for (const Decision& decision : decisions) {
      rows.push_back({decision.key, std::to_string(decision.version) + (canChange_ ? "c" : ""),
                      [this, decision](Row& row) {
                        row.SetTitle(TheirText(decision.name));
                        row.SetNote(
                            JoinFacts({decision.kept && !decision.rule_id.empty()
                                           ? std::string(T_("burner_rule_kept", "You keep this list"))
                                           : std::string(Say_(StateWords(decision.state))),
                                       ByRuleWords(decision.rule_id),
                                       decision.failure_id.empty()
                                           ? std::string()
                                           : std::string(Say_(FailureWords(decision.failure_id))),
                                       UnblockText(decision.task)}));
                        row.SetBusy(Running(decision.task));
                        if (!Running(decision.task)) row.SetGo();
                        row.OnPress([this, decision] { Open(decision); });
                      }});
    }
    card.Show(rows);
  }

  void Open(const Decision& decision) {
    DecisionSheet::Does does;
    does.page = [this](const std::string& url) {
      sheet_.get()->close();
      link_.Open({}, *this, url, std::string());
    };
    does.unblock = [this, key = decision.key] {
      sheet_.get()->close();
      Act([key](const BlockedMail& mail) { mail.unblock(key); });
    };
    does.change = [this, to = JoinParts({decision.key, decision.change_to})] {
      sheet_.get()->close();
      context().open({place::kChangeSender, to});
    };
    does.keep = [this, key = decision.key](bool keep) {
      sheet_.get()->close();
      Act([key, keep](const BlockedMail& mail) { mail.keep(key, keep); });
    };
    sheet_.Open({}, *this, decision, canChange_, does);
  }

  ControllerHolder<BlockedMail, BlockedSnapshot>* mail_ = nullptr;
  HeldRows<Decision> held_;
  bool canChange_ = false;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::Label* capacity_ = nullptr;
  KeyedRows* oldest_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* filters_ = nullptr;
  KeyedRows* rows_ = nullptr;
  MoreRows* more_ = nullptr;
  SheetSlot<DecisionSheet> sheet_;
  SheetSlot<LinkSheet> link_;
};

}  // namespace

Screen* MakeBlocked(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<BlockedScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewBlocked(const ScreenContext& context, const std::string& blocked) {
  auto* screen = Gtk::make_managed<BlockedScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<BlockedSnapshot>(blocked);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
