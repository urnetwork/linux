// N5: a case about a network's name, for either side of it: where it stands, what was said
// in it, and what this side can do now. The words in it are somebody's own.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/account/NameWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarNameCaseViewController;
using Snapshot = urnet::SidecarNameCaseSnapshot;
using Entry = urnet::SidecarNameCaseEntry;

std::string Said(const std::string& name) { return InSentence(Outside(name)); }

class NameCaseScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit NameCaseScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("name_cases", "Cases")) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(error_);
    column().AddCard(state_);
    column().AddCard(take_);
    linksTitle_ = column().AddTitle(T_("name_case_links", "Public links"));
    column().AddCard(links_);
    column().AddCard(token_);
    column().AddCard(decision_);
    column().AddCard(appeal_);
    search_ = MakeSearch(T_("name_case_search",
                            "Search this case"), [this](const std::string& query) {
      Act([query](const Controller& c) { c.setQuery(query); });
    });
    column().AddBlock(*search_);
    column().AddBlock(entries_);
    writesTitle_ = column().AddTitle({});
    writesLine_ = column().AddNote({});
    const auto changed = [this] { Wrote(); };
    text_ = Gtk::make_managed<ReasonFields>(T_("name_case_answer",
                                               "Your answer"), /*links=*/true, changed);
    readers_ = Gtk::make_managed<ReadersBox>(changed);
    column().AddBlock(*text_);
    column().AddBlock(*readers_);
    column().AddCard(acts_);
    OpenByApi([id = context.route.argument](const urnet::Api& api) {
      return api.openSidecarNameCaseViewController(id, {});
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    static const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    const std::string failed = T_("something_went_wrong", "Something went wrong.");
    const std::string absent = T_("name_case_none", "This case isn’t there, or isn’t yours.");
    read_.Show(ReadViewFor(snapshot, ReadWords{absent, failed, absent}));
    if (!now.name.empty()) SetTitle(Format(T_("name_case_title", "Case about {}"), Said(now.name)));
    // what went wrong with the text stands at the button that sends it
    error_.Show(now.writes_id.empty() ? NameErrorText(now.error_id) : std::string());
    ShowState(now);
    ShowTake(now);
    const auto& links = ValuesOf(now.links);
    linksTitle_->set_visible(!links.empty());
    ShowWebLinks(links_, links);
    token_.Show(now.profile_token.empty() ? std::vector<std::string>{}
                                          : std::vector<std::string>{now.profile_token},
                [&](Row& row, size_t) {
                  ShowCopyRow(row, T_("name_case_token_title",
                                      "Show that the page is yours"), now.profile_token,
                              now.profile_token + "\n" + std::string(T_("name_case_token_line",
                                                                        "Put this text on the "
                                                                        "official page you "
                                                                        "linked, and leave it "
                                                                        "there until we’ve "
                                                                        "checked.")),
                              false);
                });
    ShowDecision(decision_, T_("name_case_decision",
                               "Decision"), now.decision ? &*now.decision : nullptr);
    ShowAppeal(now);
    ShowEntries(now);
    ShowWriting(now);
    ShowActs(now);
  }

 private:
  static int64_t DayOf(const Snapshot& now) {
    return now.state_id == urnet::SidecarNameCaseDeciding ? now.decide_by_millis
                                                          : now.answer_by_millis;
  }

  void ShowState(const Snapshot& now) {
    std::vector<std::string> keys;
    if (!now.state_id.empty()) keys.push_back("state");
    state_.Show(keys, [&](Row& row, size_t) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetTitle(NameCaseStateText(now.state_id, now.role_id, DayOf(now)));
      const std::string ground = NameCaseGround(now);
      row.SetNote(NameCaseKind(now.kind_id) + (ground.empty() ? "" : "\n" + ground));
    });
  }

  void ShowTake(const Snapshot& now) {
    std::vector<std::string> keys;
    if (now.take_by_millis != 0) keys.push_back(now.can_take ? "take" : "by");
    take_.Show(keys, [&](Row& row, size_t) {
      row.ShowWhole();
      if (!now.can_take) {
        row.SetTitle(Format(T_("name_case_take_by",
                               "{0} waits for you until {1}. Sign in to the network that "
                               "should have it, then open this link again."), Said(now.name),
                            InSentence(DayText(now.take_by_millis))));
        return;
      }
      row.SetTitle(Format(T_("name_case_take", "Use {} for my network"), Said(now.name)));
      row.SetGo();
      row.SetBusy(now.working);
      row.OnPress([this, name = now.name] {
        Question question;
        question.title = Format(T_("name_case_take_title", "Use {} for this network?"), Said(name));
        question.body = T_("name_case_take_line", "Your network’s present name goes.");
        question.act = Format(T_("name_case_take", "Use {} for my network"), Said(name));
        Confirm(*this, question, [this, alive = alive()] {
          if (!alive.expired()) Act([](const Controller& c) { c.take(); });
        });
      });
    });
  }

  static void ShowDecision(KeyedGroup& card, const std::string& title,
                           const urnet::SidecarNameDecision* decision) {
    card.Show(decision ? std::vector<std::string>{"decision"} : std::vector<std::string>{},
              [&](Row& row, size_t) {
                row.ShowWhole();
                row.SetNoteLines(-1);
                row.SetTitle(title);
                std::string text = NameDecisionText(*decision);
                if (!decision->reason.empty()) text += "\n" + Outside(decision->reason);
                if (0 < decision->move_at_millis)
                  text += "\n" + Format(T_("name_case_moves_on", "The name moves on {}."),
                                        InSentence(DayText(decision->move_at_millis)));
                row.SetNote(text);
              });
  }

  void ShowAppeal(const Snapshot& now) {
    std::vector<std::string> keys;
    if (now.appeal) keys.push_back("appeal");
    if (now.appeal && now.appeal->decision) keys.push_back("decision");
    appeal_.Show(keys, [&](Row& row, size_t at) {
      const urnet::SidecarNameAppeal& appeal = *now.appeal;
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (keys[at] == "appeal") {
        row.SetTitle(T_("name_case_appeal", "Appeal"));
        row.SetNote(JoinFacts({NameCaseBy(appeal.by_id), DayAndTime(appeal.time_millis)}) + "\n" +
                    Outside(appeal.text));
        return;
      }
      row.SetTitle(T_("name_case_decision", "Decision"));
      row.SetNote(NameDecisionText(*appeal.decision) +
                  (appeal.decision->reason.empty() ? ""
                                                   : "\n" + Outside(appeal.decision->reason)));
    });
  }

  // Oldest first. One that is there stays as it is: an entry never changes.
  void ShowEntries(const Snapshot& now) {
    const auto& entries = ValuesOf(now.entries);
    search_->set_visible(now.size_id == urnet::SidecarNameSizeLarge);
    std::string shown = now.size_id;
    for (const Entry& entry : entries)
      shown += "\n" + entry.id + (entry.starts_stage ? " starts" : "");
    if (shown == shown_) return;
    shown_ = shown;
    while (Gtk::Widget* child = entries_.get_first_child()) entries_.remove(*child);
    for (const Entry& entry : entries) {
      if (entry.starts_stage && now.size_id != urnet::SidecarNameSizeSmall)
        entries_.append(*MakeSectionTitle(NameCaseStage(entry.stage_id)));
      entries_.append(*MakeEntry(entry));
    }
  }

  static Gtk::Widget* MakeEntry(const Entry& entry) {
    auto* card = Gtk::make_managed<KeyedGroup>();
    const std::vector<std::string>& links = ValuesOf(entry.links);
    std::vector<std::string> keys{""};
    keys.insert(keys.end(), links.begin(), links.end());
    card->Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      if (0 < at) {
        row.SetTitle(Outside(links[at - 1]));
        row.SetGo();
        row.OnPress([url = links[at - 1]] { OpenWebLink(url); });
        return;
      }
      const std::string what = NameCaseEntryText(entry.kind_id);
      row.SetNoteLines(-1);
      row.SetTitle(what.empty() ? NameCaseBy(entry.by_id) : what);
      row.SetNote(JoinFacts({what.empty() ? std::string() : NameCaseBy(entry.by_id),
                             DayAndTime(entry.time_millis)}) +
                  (entry.text.empty() ? "" : "\n" + Outside(entry.text)));
    });
    return card;
  }

  // ---- an answer or an appeal ----

  void Wrote() {
    Act([text = text_->text(), links = text_->links(),
         accepted = readers_->accepted()](const Controller& c) {
      c.setText(text, links, accepted);
    });
  }

  void ShowWriting(const Snapshot& now) {
    const bool answers = now.writes_id == urnet::SidecarNameWritesAnswer;
    const bool writes = answers || now.writes_id == urnet::SidecarNameWritesAppeal;
    writesTitle_->set_visible(writes);
    writesLine_->set_visible(writes);
    text_->set_visible(writes);
    readers_->set_visible(writes);
    if (std::exchange(sent_, now.sent_version) < now.sent_version) {
      text_->Clear();
      readers_->Set(false);
    }
    if (!writes) {
      ShowFoot({});
      return;
    }
    writesTitle_->set_text(answers ? T_("name_case_answer", "Your answer") : T_("name_case_appeal",
                                                                                "Appeal"));
    writesLine_->set_text(answers ? std::string(T_("name_case_answer_line",
                                                   "Say how you use the name, and link to "
                                                   "pages that show it. Leave out documents and "
                                                   "personal details."))
                                  : Format(T_("name_case_appeal_line",
                                              "Either side can appeal until {}. A different "
                                              "person reads it. The name doesn’t move meanwhile."),
                                           InSentence(DayText(now.appeal_by_millis))));
    text_->ShowState(now.left_over, NameErrorText(now.text_error_id));
    ShowFoot({{ButtonKind::Primary,
               {answers ? T_("name_case_send_answer", "Send answer") : T_("name_case_send_appeal",
                                                                          "Send appeal"),
                [this, writes = now.writes_id] {
                  Act([writes](const Controller& c) { c.send(writes); });
                },
                false, now.can_send && !now.working},
               now.working}},
             NameErrorText(now.error_id));
  }

  void ShowActs(const Snapshot& now) {
    std::vector<std::string> keys;
    if (now.can_extend) keys.push_back("extend");
    if (now.can_withdraw) keys.push_back("withdraw");
    acts_.Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetBusy(now.working);
      if (keys[at] == "extend") {
        row.SetTitle(T_("name_case_extend", "Ask for 7 more days"));
        row.OnPress([this] { Act([](const Controller& c) { c.extend(); }); });
        return;
      }
      row.SetTitle(T_("name_case_withdraw", "Take back the claim"));
      row.SetDanger(true);
      row.OnPress([this, name = now.name] {
        Question question;
        question.title = Format(T_("name_case_withdraw_title",
                                   "Take back your claim on {}?"), Said(name));
        question.body = T_("name_case_withdraw_line",
                           "The case closes and the name stays where it is.");
        question.act = T_("name_case_withdraw", "Take back the claim");
        question.danger = true;
        Confirm(*this, question, [this, alive = alive()] {
          if (!alive.expired()) Act([](const Controller& c) { c.withdraw(); });
        });
      });
    });
  }

  HeadRead read_;
  MessageCard error_;
  KeyedGroup state_;
  KeyedGroup take_;
  Gtk::Label* linksTitle_ = nullptr;
  KeyedGroup links_;
  KeyedGroup token_;
  KeyedGroup decision_;
  KeyedGroup appeal_;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Box entries_{Gtk::Orientation::VERTICAL, 12};
  std::string shown_ = "\n";
  Gtk::Label* writesTitle_ = nullptr;
  Gtk::Label* writesLine_ = nullptr;
  ReasonFields* text_ = nullptr;
  ReadersBox* readers_ = nullptr;
  KeyedGroup acts_;
  int64_t sent_ = 0;
};

#ifdef UR_DEVELOPER_SHELL
void AddPreviews(Areas& areas) {
  const int64_t now = g_get_real_time() / 1000;
  const int64_t day = int64_t{24} * 3600 * 1000;
  Snapshot sample;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.id = "1";
  sample.name = "northwind";
  sample.kind_id = urnet::SidecarNameCaseRights;
  sample.role_id = urnet::SidecarNameCaseRoleHolder;
  sample.state_id = urnet::SidecarNameCaseAnswering;
  sample.ground_id = urnet::SidecarNameGroundRegistered;
  sample.mark = "Northwind";
  sample.mark_office = "EUIPO";
  sample.mark_number = "018000000";
  sample.links = std::vector<std::string>{"https://northwind.example/about"};
  sample.answer_by_millis = now + 14 * day;
  sample.size_id = urnet::SidecarNameSizeSmall;
  sample.left_over = 2000;
  sample.writes_id = urnet::SidecarNameWritesAnswer;
  sample.can_extend = true;
  Entry opened;
  opened.id = "1";
  opened.time_millis = now - 6 * day;
  opened.by_id = urnet::SidecarNameCaseByTeam;
  opened.kind_id = urnet::SidecarNameCaseEntryOpened;
  Entry notice = opened;
  notice.id = "2";
  notice.kind_id = urnet::SidecarNameCaseEntryNotice;
  sample.entries = std::vector<Entry>{opened, notice};
  sample.entry_count = 2;
  areas.AddPreview("name-case", {Section::Account, {}, MakesSample<NameCaseScreen>(sample)});
  Snapshot decided = sample;
  decided.state_id = urnet::SidecarNameCaseDecided;
  decided.can_extend = false;
  decided.writes_id = urnet::SidecarNameWritesAppeal;
  decided.appeal_by_millis = now + 14 * day;
  decided.decision = urnet::SidecarNameDecision{};
  decided.decision->outcome_id = urnet::SidecarNameDecisionUpheld;
  decided.decision->reason = "The mark was registered before the network took the name.";
  decided.decision->time_millis = now;
  decided.decision->move_at_millis = now + 14 * day;
  areas.AddPreview("name-case-decided",
                   {Section::Account, {}, MakesSample<NameCaseScreen>(decided)});
}
#endif

}  // namespace

void AddNameCase(Areas& areas) {
  areas.AddScreen(kNameCase, MakesScreen<NameCaseScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
