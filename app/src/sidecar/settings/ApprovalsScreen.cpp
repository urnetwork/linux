// Pending approvals: what waits for this device's decision, and one of them whole.
// What it does stands before its decisions, which stay in view under it.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarApprovalsViewController;
using Snapshot = urnet::SidecarApprovalsSnapshot;
using Item = urnet::SidecarApprovalRow;
using Detail = urnet::SidecarApprovalDetail;
using Field = urnet::SidecarApprovalField;

std::string Name(const std::string& name) { return SanitizeExternalDisplayText(name); }

// The agent read text from outside before it asked.
bool IsTainted(const Field& field) {
  return field.label_id == urnet::SidecarApprovalFieldTainted && field.text == "true";
}

void AddFlags(std::vector<std::string>& warnings, const std::optional<urnet::StringList>& flags) {
  for (const std::string& flag : ValuesOf(flags)) {
    const std::string words = SanitizeExternalDisplayText(flag);
    if (!words.empty() && std::find(warnings.begin(), warnings.end(), words) == warnings.end())
      warnings.push_back(words);
  }
}

// What the item warns of. What one of its events warns of stands with the event.
std::vector<std::string> WarningsOf(const Detail& detail) {
  std::vector<std::string> warnings;
  const auto& fields = ValuesOf(detail.fields);
  if (std::any_of(fields.begin(), fields.end(), IsTainted)) {
    warnings.push_back(
        T_("private_outside", "This run read outside content. Check the destination."));
  }
  AddFlags(warnings, detail.flags);
  return warnings;
}

// All that the page says of the item, and nothing of what the person did there or of how
// long ago it was: the same request read again stays read.
std::string RequestOf(const Detail& detail) {
  std::string request;
  const auto add = [&request](const std::string& part) { request += part + "\n"; };
  const auto addFields = [&add](const std::optional<urnet::SidecarApprovalFieldList>& fields) {
    for (const Field& field : ValuesOf(fields)) {
      add(field.label_id);
      add(field.text);
      add(field.changes ? field.before : "");
    }
  };
  const auto addFlags = [&add](const std::optional<urnet::StringList>& flags) {
    for (const std::string& flag : ValuesOf(flags)) add(flag);
  };
  for (const std::string& part :
       {detail.key, detail.kind_id, detail.action_id, detail.approval_id, detail.device_id,
        detail.member_id, detail.device_name, detail.safety_number, detail.text}) {
    add(part);
  }
  add(std::to_string(detail.template_ ? 0 : detail.use_count));
  addFields(detail.fields);
  addFlags(detail.flags);
  for (const auto& event : ValuesOf(detail.events)) {
    add(event.operation_id);
    add(event.title);
    addFields(event.fields);
    addFlags(event.flags);
  }
  for (const auto& worker : ValuesOf(detail.workers)) add(worker.device_id);
  return request;
}

// The lines, each that changes something with what it replaces. An item's proposal
// is an id, and stands with the other ids.
void AddFields(FactsCard::Facts& facts,
               const std::optional<urnet::SidecarApprovalFieldList>& fields, bool proposal) {
  for (const Field& field : ValuesOf(fields)) {
    if ((field.label_id == urnet::SidecarApprovalFieldProposal) != proposal) continue;
    // a warning, which stands over all this
    if (IsTainted(field)) continue;
    std::string value = ApprovalFieldText(field.label_id, field.text);
    if (field.changes) {
      value += std::string("\n") + T_("settings_calendar_before", "Before") + ": " +
               ApprovalFieldText(field.label_id, field.before);
    }
    facts.emplace_back(ApprovalFieldLabel(field.label_id), value);
  }
}

FactsCard::Facts AboutOf(const Detail& detail) {
  FactsCard::Facts facts;
  const std::string act = UnnamedApprovalAct(detail.kind_id, detail.action_id);
  if (!act.empty()) facts.emplace_back(T_("approval_field_act", "Action"), act);
  if (!detail.device_name.empty())
    facts.emplace_back(T_("device", "Device"), Name(detail.device_name));
  if (detail.at_millis)
    facts.emplace_back(T_("approval_field_raised", "Requested"), AgoText(detail.at_millis));
  if (detail.template_ || detail.use_count > 1) {
    facts.emplace_back(T_("settings_approval_uses", "Number of uses"), CountText(detail.use_count));
  }
  if (detail.asks_presence) {
    facts.emplace_back(T_("approval_field_confirm", "Confirmation"),
                       T_("other_device_presence_required", "Presence check required"));
  }
  AddFields(facts, detail.fields, false);
  return facts;
}

// An id tells a person nothing, and says to support which item it was.
FactsCard::Facts IdsOf(const Detail& detail) {
  FactsCard::Facts facts;
  if (!detail.approval_id.empty())
    facts.emplace_back(T_("settings_approval_id", "Approval ID"), detail.approval_id);
  if (!detail.device_id.empty())
    facts.emplace_back(T_("approval_field_device_id", "Device ID"), detail.device_id);
  if (!detail.member_id.empty())
    facts.emplace_back(T_("team_people_member_id", "Member ID"), detail.member_id);
  AddFields(facts, detail.fields, true);
  return facts;
}

class ApprovalsScreen : public ListScreen<Controller, Snapshot, Item> {
 public:
  explicit ApprovalsScreen(const ScreenContext& context)
      : ListScreen(context, T_("settings_pending_approvals", "Pending approvals")) {
    head().AddCard(outcome_);
    head().AddBlock(read());
    list().MakeCards([this](Row& row, const Item& item) {
      row.SetTitle(ApprovalTitle(item.kind_id, item.action_id));
      row.SetNote(JoinFacts(
          {UnnamedApprovalAct(item.kind_id, item.action_id), Name(item.device_name),
           AgoText(item.at_millis),
           item.refused ? T_("approval_refused_here", "This device can’t approve this") : ""}));
      row.SetGo();
      row.SetSelected(item.key == openKey());
      row.OnPress([this, key = item.key] { Act([key](const Controller& c) { c.open(key); }); });
    });
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };

    inner().AddCard(innerOutcome_);
    inner().AddCard(refused_);
    // before what they are about, so they are read first
    inner().AddBlock(warnings_);
    inner().AddCard(about_);
    safetyTitle_ = inner().AddTitle(T_("team_wait_number", "Safety number"));
    inner().AddCard(safety_);
    inner().AddCard(compare_);
    inner().AddCard(text_);
    inner().AddBlock(events_);
    workersTitle_ = inner().AddTitle(T_("approval_old_devices", "Devices to remove"));
    inner().AddCard(workers_);
    idsTitle_ = inner().AddTitle(T_("approval_for_support", "For support"));
    inner().AddCard(ids_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openApprovalsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, {T_("settings_approvals_empty", "Nothing waits for your approval."),
                        T_("approvals_failed", "Couldn’t load approvals.")});
    const std::string outcome =
        snapshot
            ? ApprovalOutcome(snapshot->outcome_id, snapshot->outcome_text, snapshot->closed_id)
            : "";
    const Action dismiss{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissOutcome(); }); }};
    outcome_.Show(outcome, dismiss);
    if (!snapshot || !snapshot->detail) {
      shown_ = 0;
      ShowFoot({});
      SetFootWarning({});
      SetFootRequest({});
      CloseInner();
      return;
    }
    innerOutcome_.Show(outcome, dismiss);
    ShowDetail(*snapshot->detail, snapshot->deciding_id);
  }

 private:
  void ShowDetail(const Detail& detail, const std::string& deciding) {
    const bool idle = deciding.empty();
    refused_.Show(detail.refused_text);
    warnings_.Show(WarningsOf(detail));
    about_.Show(AboutOf(detail));
    safety_.Show(detail.safety_number);
    safetyTitle_->set_visible(!detail.safety_number.empty());
    compare_.Show(
        detail.asks_compare ? std::vector<std::string>{"compare"} : std::vector<std::string>{},
        [&](Row& row, size_t) {
          row.SetTitle(
              T_("team_wait_compare", "I compared the safety number with the other device."));
          row.ShowWhole();
          row.SetSwitch(detail.compared, [this, version = detail.version](bool on) {
            Act([version, on](const Controller& c) { c.setCompared(version, on); });
          });
          row.set_sensitive(idle);
        });
    text_.Show(SanitizeExternalDisplayText(detail.text));
    ShowEvents(detail, idle);
    ShowWorkers(ValuesOf(detail.workers));
    const FactsCard::Facts ids = IdsOf(detail);
    ids_.Show(ids);
    idsTitle_->set_visible(!ids.empty());
    SetFootRequest(detail.offers_approve ? RequestOf(detail) : "");
    ShowDecisions(detail, deciding);
    shown_ = detail.version;
    OpenInner(detail.key, ApprovalTitle(detail.kind_id, detail.action_id),
              [this] { Act([](const Controller& c) { c.closeDetail(); }); });
    ShowWarningOverApprove(detail);
  }

  // An event far down warns there too, while the page goes on past the window.
  void ShowWarningOverApprove(const Detail& detail) {
    std::vector<std::string> warnings;
    if (detail.offers_approve) {
      warnings = WarningsOf(detail);
      for (const auto& event : ValuesOf(detail.events)) AddFlags(warnings, event.flags);
    }
    std::string words;
    for (const std::string& warning : warnings) words += (words.empty() ? "" : "\n") + warning;
    SetFootWarning(words);
  }

  // A calendar write's events, each a card of its own with the switch that says
  // whether it goes. A new version of the item makes them anew.
  void ShowEvents(const Detail& detail, bool idle) {
    const auto& events = ValuesOf(detail.events);
    events_.set_visible(!events.empty());
    const bool choose = detail.offers_approve && events.size() > 1;
    if (openKey() != detail.key || shown_ != detail.version || eventRows_.size() != events.size()) {
      while (auto* child = events_.get_first_child()) events_.remove(*child);
      eventRows_.clear();
      for (const auto& event : events) {
        auto* card = Gtk::make_managed<Group>();
        auto* row =
            Gtk::make_managed<Row>(event.title.empty() ? T_("none", "None") : Name(event.title));
        row->ShowWhole();
        row->SetNote(ApprovalOperation(event.operation_id));
        card->Add(*row);
        std::vector<std::string> flags;
        AddFlags(flags, event.flags);
        if (!flags.empty()) {
          auto* warnings = Gtk::make_managed<Warnings>();
          warnings->Show(flags);
          warnings->set_valign(Gtk::Align::CENTER);
          card->AddBlock(*warnings);
        }
        FactsCard::Facts facts;
        AddFields(facts, event.fields, false);
        if (!facts.empty()) card->AddBlock(*MakeFacts(facts));
        events_.append(*card);
        eventRows_.push_back(row);
      }
    }
    for (size_t i = 0; i < events.size(); ++i) {
      if (choose) {
        eventRows_[i]->SetSwitch(events[i].on, [this, index = events[i].index](bool on) {
          Act([index, on](const Controller& c) { c.setEventOn(index, on); });
        });
      }
      eventRows_[i]->set_sensitive(idle);
    }
  }

  void ShowWorkers(const std::vector<urnet::SidecarApprovalWorker>& workers) {
    std::vector<std::string> keys;
    for (const auto& worker : workers) keys.push_back(worker.device_id);
    workersTitle_->set_visible(!keys.empty());
    workers_.Show(keys, [&workers](Row& row, size_t index) {
      const auto& worker = workers[index];
      row.SetTitle(worker.device_id);
      row.ShowWhole();
      row.SetNote(JoinFacts({Format(T_("approval_device_added", "Added {}"),
                                    InSentence(AgoText(worker.admitted_at_millis))),
                             worker.changed_at_millis
                                 ? Format(T_("bot_sessions_last_active", "Last active {}"),
                                          InSentence(AgoText(worker.changed_at_millis)))
                                 : std::string()}));
    });
  }

  void Decide(int64_t version, const char* decision) {
    // the version goes with it, so a decision is of what the person read
    Act([version, decision = std::string(decision)](const Controller& c) {
      c.decide(version, decision);
    });
  }

  void ShowDecisions(const Detail& detail, const std::string& deciding) {
    const bool idle = deciding.empty();
    const int64_t version = detail.version;
    const FootButton deny{ButtonKind::Secondary,
                          {T_("bot_run_deny", "Deny"),
                           [this, version] { Decide(version, urnet::SidecarDecisionDeny); }, false,
                           detail.can_deny && idle},
                          deciding == urnet::SidecarDecisionDeny};
    const FootButton approve{ButtonKind::Primary,
                             {T_("bot_run_approve", "Approve"),
                              [this, version] { Decide(version, urnet::SidecarDecisionApprove); },
                              false,
                              detail.can_approve && idle,
                              {},
                              true},
                             deciding == urnet::SidecarDecisionApprove};
    const FootButton revoke{
        ButtonKind::Primary,
        {T_("agent_prefs_revoke", "Revoke"), [this, version] { AskRevoke(version); }, true, idle},
        deciding == urnet::SidecarDecisionRevoke};
    std::vector<FootButton> buttons;
    if (detail.can_revoke) {
      if (detail.can_deny) {
        buttons.push_back(deny);
      } else if (detail.offers_approve) {
        buttons.push_back(approve);
        buttons.back().kind = ButtonKind::Secondary;
      }
      buttons.push_back(revoke);
    } else {
      if (detail.can_deny) buttons.push_back(deny);
      if (detail.offers_approve) buttons.push_back(approve);
    }
    ShowFoot(buttons);
  }

  void AskRevoke(int64_t version) {
    Confirm(*this,
            {T_("approval_revoke_title", "Revoke this device?"),
             T_("other_device_lost_effect",
                "The device will receive nothing new and cannot act for you. It keeps what it "
                "already downloaded."),
             T_("agent_prefs_revoke", "Revoke"), true},
            [this, version] { Decide(version, urnet::SidecarDecisionRevoke); });
  }

  int64_t shown_ = 0;  // the open item's version, 0 for none
  MessageCard outcome_;
  MessageCard innerOutcome_;
  MessageCard refused_;
  FactsCard about_;
  Gtk::Label* safetyTitle_ = nullptr;
  TextCard safety_{true};
  KeyedGroup compare_;
  TextCard text_;
  Warnings warnings_;
  Gtk::Box events_{Gtk::Orientation::VERTICAL, kGapBlock};
  std::vector<Row*> eventRows_;
  Gtk::Label* workersTitle_ = nullptr;
  KeyedGroup workers_;
  Gtk::Label* idsTitle_ = nullptr;
  FactsCard ids_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(int count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  urnet::SidecarApprovalRowList rows;
  const std::pair<const char*, const char*> items[] = {{"request", "mail_send"},
                                                       {"request", "calendar_write"},
                                                       {"admission", ""},
                                                       {"request", "something_new"},
                                                       {"recovery_window", ""}};
  for (int i = 0; i < count; ++i) {
    Item item;
    item.key = std::to_string(i);
    item.kind_id = items[i % 5].first;
    item.action_id = items[i % 5].second;
    item.device_name = i % 2 ? "sam-phone" : "studio";
    item.at_millis = 1'766'000'000'000;
    item.refused = i % 7 == 3;
    rows.push_back(item);
  }
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}

Detail SampleDetail(const char* kind, const char* action) {
  Detail detail;
  detail.version = 1;
  detail.key = "0";
  detail.kind_id = kind;
  detail.action_id = action;
  detail.approval_id = "0e61c1f2-7f3a-4a53-9a7e-2b8f6f1b6a10";
  detail.device_name = "studio";
  detail.at_millis = 1'766'000'000'000;
  detail.use_count = 1;
  detail.can_deny = detail.offers_approve = detail.can_approve = true;
  return detail;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<ApprovalsScreen>(sample)});
  };
  add("approvals", Sample(5));
  add("approvals-many", Sample(400));
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  add("approvals-none", none);

  Snapshot mail = Sample(5);
  mail.detail = SampleDetail("request", "mail_send");
  mail.detail->text =
      "Send mail\nTo: billing@example.com\nSubject: Invoice 4417\n\nHello, please find the invoice "
      "for November attached. It is due in 30 days.";
  add("approval", mail);

  // it warns though the text goes on past the window
  Snapshot outside = mail;
  for (int i = 1; i <= 24; ++i)
    outside.detail->text += "\nLine " + std::to_string(i) + " of a long message.";
  outside.detail->fields =
      urnet::SidecarApprovalFieldList{Field{urnet::SidecarApprovalFieldTainted, "true", "", false}};
  add("approval-outside", outside);

  Snapshot calendar = Sample(5);
  calendar.detail = SampleDetail("request", "calendar_write");
  calendar.detail->asks_presence = true;
  urnet::SidecarApprovalEventList events;
  for (int i = 0; i < 2; ++i) {
    urnet::SidecarApprovalEvent event;
    event.index = i;
    event.on = i == 0;
    event.operation_id = i ? "change" : "add";
    event.title = i ? "Dentist" : "Planning";
    event.fields = urnet::SidecarApprovalFieldList{
        Field{urnet::SidecarApprovalFieldStart, "2027-01-04 10:00", "2027-01-04 09:00", i == 1},
        Field{urnet::SidecarApprovalFieldAllDay, "false", "", false},
        Field{urnet::SidecarApprovalFieldAttendees, "", "", false}};
    if (i == 1)
      event.flags = urnet::StringList{"events[1].title holds characters shown escaped as \\u{...}"};
    events.push_back(event);
  }
  calendar.detail->events = events;
  add("approval-calendar", calendar);

  Snapshot admission = Sample(5);
  admission.detail = SampleDetail("admission", "");
  admission.detail->safety_number =
      "04271 55830 19962 70418\n88105 32764 90031 45527\n61390 07745 22816 53904";
  admission.detail->asks_compare = true;
  admission.detail->can_approve = false;
  admission.detail->device_id = "a81f27c0-88f1-4a4f-9c5e-4a1f0c6bb0e4";
  add("approval-admission", admission);

  Snapshot revoke = Sample(5);
  revoke.detail = SampleDetail("recovery_unseen", "");
  revoke.detail->can_revoke = true;
  revoke.detail->offers_approve = false;
  revoke.outcome_id = "refused";
  add("approval-revoke", revoke);
}
#endif

}  // namespace

void AddApprovals(Areas& areas) {
  areas.AddScreen("pending_approvals", MakesScreen<ApprovalsScreen>());
  // the sdk's name for where the menu's and a notification's "Needs you" lands
  areas.AddScreen("needs_you", MakesScreen<ApprovalsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::settings
