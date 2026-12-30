// Rules (Mail tools, B18): what a model on this computer does with the person's mail by
// itself. Each rule has its switch; turning one on first shows the lists that it would leave.
// SPDX-License-Identifier: MPL-2.0
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/RuleWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Rules = urnet::SidecarMailRulesViewController;
using RulesSnapshot = urnet::SidecarMailRulesSnapshot;
using Rule = urnet::SidecarMailRule;
using Preview = urnet::SidecarMailRulePreview;
using Acts = std::function<void(std::function<void(const Rules&)>)>;

std::string LoadFailed() {
  return T_("load_failed", "Couldn't load. Check your connection and try again.");
}

std::string TodayWords(int64_t count) {
  return Format(TN_("burner_rule_today", "{} today", "{} today", count), CountText(count));
}

// Why the last act wasn't done, until the person has read it.
void ShowError(MessageCard& card, const std::string& errorId, const Acts& act) {
  card.set_visible(!errorId.empty());
  if (errorId.empty()) return;
  card.Say(errorId == urnet::SidecarMailRuleErrorChanged
               ? T_("burner_rule_changed", "Your lists changed. Look again before you turn it on.")
               : T_("burner_rule_failed", "That didn’t work. Try again."),
           Action{T_("got_it", "Got it"), [act] { act([](const Rules& c) { c.clearError(); }); }});
}

// The lists that a rule would leave, each of which the person can take out, and the one
// press that turns it on. What it names is the version that stands here.
class RuleSheet : public LiveSheet {
 public:
  RuleSheet(Gtk::Widget& over, Acts act, std::function<void()> left)
      : LiveSheet(over, T_("burner_rule_preview_title", "Lists it would leave today"), std::move(left)),
        act_(std::move(act)) {
    EnsureBurnerCss();
    set_default_size(560, 640);
    error_ = Gtk::make_managed<MessageCard>();
    column().append(*error_);
    line_ = Say(T_("burner_rule_preview_line", "Take out the ones you want to keep."));
    checking_ = Say({});
    lists_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*lists_, 5);
    read_->OnRetry([this] { act_([](const Rules& c) { c.refresh(); }); });
    column().append(*read_);
    rows_ = Gtk::make_managed<KeyedRows>();
    lists_->AddCard(*rows_);
    more_ = Gtk::make_managed<MoreRows>([this] { act_([](const Rules& c) { c.loadMore(); }); });
    lists_->AddBlock(*more_);
    today_ = Say({});
    Say(T_("burner_rule_after",
           "After that it looks once a day and doesn’t ask again. You can turn it off at any "
           "time."));
    auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    turnOn_ = MakeButton(ButtonKind::Primary,
                         {T_("turn_on", "Turn on"), [this] {
                            act_([id = ruleId_, version = version_](const Rules& c) {
                              c.turnOn(id, version);
                            });
                          }});
    turnOn_->set_hexpand(true);
    foot->append(*turnOn_);
    SetFoot(*foot);
  }

  void Show(const Preview& preview, const std::string& errorId) {
    ruleId_ = preview.rule_id;
    version_ = preview.version;
    held_.Take(preview.list, preview.rows);
    ShowError(*error_, errorId, act_);
    Put(*checking_, preview.checked_count < preview.to_check_count
                        ? Format(T_("burner_rule_checking", "Looking through your mail: {0} of {1}"),
                                 CountText(preview.checked_count),
                                 CountText(preview.to_check_count))
                        : std::string());
    ReadWords words;
    words.empty = T_("burner_rule_none_today", "There’s no list to leave today.");
    words.failed = LoadFailed();
    read_->Show(ViewOf(preview.read, words));
    line_->set_visible(!held_.empty());
    std::vector<KeyedRows::Item> rows;
    for (const auto& list : held_.rows()) {
      rows.push_back({list.key, std::to_string(list.version) + (preview.working ? "w" : ""),
                      [this, list, working = preview.working](Row& row) {
                        DrawList(row, list);
                        row.SetSaving(working);
                      }});
    }
    rows_->Show(rows);
    more_->Show(held_.end());
    // more than a day's: how many of them go at once
    Put(*today_, preview.today_count == 0 || preview.today_count >= preview.leave_count
                     ? std::string()
                     : TodayWords(preview.today_count));
    turnOn_->set_label(preview.leave_count == 0
                           ? std::string(T_("turn_on", "Turn on"))
                           : Format(TN_("burner_rule_turn_on_count", "Turn on and leave {} list",
                                        "Turn on and leave {} lists", preview.leave_count),
                                    CountText(preview.leave_count)));
    SetButtonBusy(*turnOn_, preview.working);
    turnOn_->set_sensitive(preview.can_turn_on && !preview.working);
  }

 private:
  // Whom it leaves is what the person decides by, so nothing of it is cut.
  void DrawList(Row& row, const urnet::SidecarMailRuleSender& list) {
    const std::string name = TheirText(list.name);
    const std::string address = AddressText(list.address);
    row.SetTitle(name.empty() ? address : name);
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetNote((name.empty() || address.empty() ? std::string() : address + "\n") +
                Format(TN_("burner_rule_sender_line", "{0} email, the last on {1}",
                           "{0} emails, the last on {1}", list.message_count),
                       CountText(list.message_count), DateText(list.last_millis)));
    row.SetSwitch(list.leave, [this, key = list.key](bool leave) {
      act_([key, leave](const Rules& c) { c.leave(key, leave); });
    });
    const std::string does = T_("burner_rule_leave", "Unsubscribe from this list");
    gtk_accessible_update_property(GTK_ACCESSIBLE(row.gobj()),
                                   GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, does.c_str(), -1);
  }

  Gtk::Label* Say(const std::string& words) {
    auto* label = MakeNote(words);
    label->set_margin(0);
    label->set_visible(!words.empty());
    column().append(*label);
    return label;
  }
  static void Put(Gtk::Label& label, const std::string& words) {
    if (label.get_text().raw() != words) label.set_text(words);
    label.set_visible(!words.empty());
  }

  const Acts act_;
  std::string ruleId_;
  int64_t version_ = 0;
  HeldRows<urnet::SidecarMailRuleSender> held_;
  MessageCard* error_ = nullptr;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* checking_ = nullptr;
  Column* lists_ = nullptr;
  ReadBox* read_ = nullptr;
  KeyedRows* rows_ = nullptr;
  MoreRows* more_ = nullptr;
  Gtk::Label* today_ = nullptr;
  Gtk::Button* turnOn_ = nullptr;
};

class RulesScreen : public Screen {
 public:
  explicit RulesScreen(const ScreenContext& context)
      : Screen(context, T_("burner_rules", "Rules")) {
    EnsureBurnerCss();
    error_ = Gtk::make_managed<MessageCard>();
    column().AddCard(*error_);
    error_->set_visible(false);
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 2);
    read_->OnRetry([this] { Do([](const Rules& c) { c.refresh(); }); });
    column().AddBlock(*read_);
  }

  void Connect() {
    rules_ = &Hold<Rules, RulesSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailRulesViewController(api);
        },
        [this](const RulesSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const RulesSnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      DrawPreview(nullptr, {});
      return;
    }
    ReadWords words;
    words.empty = words.failed = LoadFailed();
    read_->Show(ViewOf(snapshot->read, words));
    // the preview says it where one is open
    ShowError(*error_, snapshot->preview ? std::string() : snapshot->error_id, Does());
    std::vector<Rule> rules;
    std::string stamp;
    if (snapshot->rules) {
      for (const Rule& rule : *snapshot->rules) {
        // one that this build doesn't know has no words here
        if (RuleName(rule.id).empty()) continue;
        rules.push_back(rule);
        stamp += StampOf(rule) + "\n";
      }
    }
    if (drawn_.Changes(stamp)) DrawRules(rules);
    DrawPreview(snapshot->preview ? &*snapshot->preview : nullptr, snapshot->error_id);
  }

 private:
  void Do(std::function<void(const Rules&)> act) {
    if (rules_) rules_->Act(std::move(act));
  }
  Acts Does() {
    return [this, alive = std::weak_ptr<bool>(alive_)](std::function<void(const Rules&)> act) {
      if (!alive.expired()) Do(std::move(act));
    };
  }

  // The widgets stay while the same rules are listed, so a rule's switch is the
  // same element for the keyboard and a screen reader through its change.
  void DrawRules(const std::vector<Rule>& rules) {
    std::string ids;
    for (const Rule& rule : rules) ids += rule.id + "\n";
    if (ids != ids_) {
      ids_ = ids;
      page_->Clear();
      blocks_.clear();
      for (const Rule& rule : rules) blocks_.push_back(MakeBlock());
    }
    for (size_t i = 0; i < rules.size(); ++i) DrawRule(blocks_[i], rules[i]);
  }

  struct Block {
    KeyedGroup* card = nullptr;
    Gtk::Label* notHere = nullptr;
    Gtk::Label* lists = nullptr;
  };

  Block MakeBlock() {
    Block block;
    block.card = Gtk::make_managed<KeyedGroup>();
    page_->AddCard(*block.card);
    block.notHere = page_->AddNote({});
    block.lists = page_->AddNote({});
    page_->AddNote(T_("burner_rule_private",
                      "A model on your own device decides. Nothing of your mail leaves the "
                      "device for this."));
    page_->AddNote(T_("burner_rule_never",
                      "It never touches mail from people, receipts, sign-in codes, categories or "
                      "groups."));
    return block;
  }

  // One rule: its switch and what it did, and under its card what it does and never does.
  void DrawRule(const Block& block, const Rule& rule) {
    std::vector<std::string> keys = {"switch"};
    if (!rule.on && rule.can_turn_on) keys.push_back("lists");
    if (rule.done_count > 0) keys.push_back("done");
    if (rule.can_get_model) keys.push_back("model");
    if (rule.not_here_id == urnet::SidecarMailRuleModelUnread) keys.push_back("again");
    block.card->Show(keys, [this, &keys, &rule](Row& row, size_t index) {
      const std::string& key = keys[index];
      if (key == "switch") {
        row.SetTitle(RuleName(rule.id));
        row.ShowWhole();
        row.SetNoteLines(-1);
        row.SetNote(!rule.on ? Glib::ustring() : Glib::ustring(JoinFacts(
            {rule.today_count == 0 ? std::string() : TodayWords(rule.today_count),
             rule.last_run_millis == 0 ? std::string()
                                       : Format(T_("burner_rule_last_run", "Last checked: {}"),
                                                AgoText(rule.last_run_millis))})));
        ShowSwitch(row, rule.id, rule.on);
        row.SetBusy(rule.working);
        row.set_sensitive(rule.working || (rule.on ? rule.can_turn_off : rule.can_turn_on));
      } else if (key == "lists") {
        row.SetTitle(T_("burner_rule_see_lists", "See lists"));
        row.SetGo();
        row.set_sensitive(!rule.working);
        row.OnPress([this, id = rule.id] { Do([id](const Rules& c) { c.preview(id); }); });
      } else if (key == "done") {
        row.SetTitle(Format(TN_("burner_rule_done", "Unsubscribed from {} list",
                                "Unsubscribed from {} lists", rule.done_count),
                            CountText(rule.done_count)));
        row.ShowWhole();
        row.SetGo();
        row.OnPress(
            [this] { context().open({place::kBlocked, urnet::SidecarMailBlockedFilterRule}); });
      } else if (key == "model") {
        row.SetTitle(T_("burner_rule_get_model", "Download a model for this device"));
        row.SetGo();
        row.OnPress([this] {
          context().follow(Section::Account, {Route{"settings"}, Route{"models"}});
        });
      } else {
        row.SetTitle(T_("try_again", "Try again"));
        row.OnPress([this] { Do([](const Rules& c) { c.refresh(); }); });
      }
    });
    const std::string notHere = NotHereWords(rule);
    block.notHere->set_text(notHere);
    block.notHere->set_visible(!notHere.empty());
    block.lists->set_text(Format(T_("burner_rule_unopened_lists_line",
                                    "Lists that sent you at least {0} emails in {1} days and you "
                                    "opened none of. At most {2} a day."),
                                 CountText(rule.message_min_count), CountText(rule.window_days),
                                 CountText(rule.day_max_count)));
  }

  // On is only what the controller says: a press to turn it on shows the lists first.
  void ShowSwitch(Row& row, const std::string& id, bool on) {
    row.SetSwitch(on, [this, id, &row](bool turned) {
      if (!turned) {
        Do([id](const Rules& c) { c.turnOff(id); });
        return;
      }
      ShowSwitch(row, id, false);
      Do([id](const Rules& c) { c.preview(id); });
    });
  }

  void DrawPreview(const Preview* preview, const std::string& errorId) {
    if (!preview) {
      if (sheet_) sheet_->Finish();
      sheet_.reset();
      return;
    }
    if (sheet_) {
      // one that the person closed stays so until the controller let its preview go
      if (sheet_->get_visible()) sheet_->Show(*preview, errorId);
      return;
    }
    sheet_ = std::make_unique<RuleSheet>(
        *this, Does(), [this] { Do([](const Rules& c) { c.cancelPreview(); }); });
    sheet_->Show(*preview, errorId);
    sheet_->present();
  }

  ControllerHolder<Rules, RulesSnapshot>* rules_ = nullptr;
  MessageCard* error_ = nullptr;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Drawn<std::string> drawn_;
  std::string ids_;
  std::vector<Block> blocks_;
  std::unique_ptr<RuleSheet> sheet_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace

Screen* MakeRules(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<RulesScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewRules(const ScreenContext& context, const std::string& rules) {
  auto* screen = Gtk::make_managed<RulesScreen>(context);
  screen->Alone();
  // a sheet stands over the window that the page is in
  screen->signal_map().connect([screen, rules] {
    const auto drawn = SnapshotOf<RulesSnapshot>(rules);
    screen->Draw(drawn ? &*drawn : nullptr);
  });
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
