// Lasting approvals: everything that the person allowed for longer than one time, on any of
// their devices, each with Take back, and what was taken back. What stands, how the list is
// drawn and what may be taken back here is the controller's to say.
// SPDX-License-Identifier: MPL-2.0
#include <map>
#include <set>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/LastingWords.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

// Why this device can't take it back, "" where it can.
std::string LastingBlocked(const urnet::SidecarStandingApproval& approval) {
  if (approval.blocked_id.empty()) return {};
  if (approval.blocked_id == urnet::SidecarStandingBlockedElsewhere &&
      !approval.ends_on_device_name.empty())
    return Format(T_("approvals_lasting_elsewhere", "Take this back on {}."),
                  InSentence(SanitizeExternalDisplayText(approval.ends_on_device_name)));
  if (approval.blocked_id == urnet::SidecarStandingBlockedAdmin)
    return T_("approvals_lasting_admin", "An admin of the network can take this back.");
  // another person of the Team gave it
  if (approval.blocked_id == "approver")
    return T_("approvals_lasting_approver", "The person who approved this can take it back.");
  return T_("approvals_lasting_device",
            "Take this back on another of your devices. This one can’t.");
}

// What came of a Take back. One that isn't known never reads as done.
std::string LastingOutcome(const std::string& id, const urnet::SidecarStandingApproval* approval) {
  if (id.empty()) return {};
  if (id == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  if (id == urnet::SidecarStandingOutcomeDone) return T_("approvals_lasting_done", "Taken back");
  if (id == urnet::SidecarStandingOutcomeDoneUntold)
    return T_("approvals_lasting_done_untold",
              "Taken back. Your other devices don’t show it yet.");
  // it stands until that yes, so it is never said to have ended
  if (id == urnet::SidecarStandingOutcomeAsks)
    return T_("approvals_lasting_asks",
              "Taking this back needs your approval too. The request waits under Approvals.");
  if (id == urnet::SidecarStandingOutcomeGone)
    return T_("approvals_lasting_gone", "This had already ended.");
  if (id == urnet::SidecarStandingOutcomeElsewhere || id == urnet::SidecarStandingOutcomeDevice) {
    if (const std::string words = approval ? LastingBlocked(*approval) : ""; !words.empty())
      return words;
  }
  if (id == urnet::SidecarStandingOutcomeUnread)
    return T_("approvals_lasting_unread",
              "This can’t be read right now, so nothing was taken back. Try again.");
  if (id == urnet::SidecarStandingOutcomeOffline)
    return T_("bot_thr_offline", "You’re offline. Nothing was done.");
  if (id == urnet::SidecarStandingOutcomeNotConfirmed)
    return T_("approvals_lasting_not_confirmed",
              "Your key didn’t confirm this, so nothing was taken back.");
  if (id == urnet::SidecarStandingOutcomeNoKey)
    return T_("other_device_no_key_here",
              "This needs a presence check, and this device has no key for it. Use another "
              "device.");
  if (id == urnet::SidecarStandingOutcomeUnsure)
    return T_("approvals_lasting_unsure", "No answer came. This may or may not have ended.");
  return T_("approvals_lasting_still", "This wasn’t taken back. Try again.");
}

LastingLine ApprovedLine(const urnet::SidecarStandingApproval& approval) {
  if (approval.approved_at_millis <= 0)
    return {T_("approvals_lasting_no_record", "You set this up yourself"), {}};
  const std::string day = DayText(approval.approved_at_millis);
  if (approval.approved_on_device_name.empty()) return {day, {}};
  return {Format(approval.approved_with_own_key
                     ? T_("approvals_lasting_own_key", "Approved with the key on {}")
                     : T_("approvals_lasting_on", "Approved on {}"),
                 InSentence(SanitizeExternalDisplayText(approval.approved_on_device_name))),
          day};
}

namespace {

using Controller = urnet::SidecarStandingApprovalsViewController;
using Snapshot = urnet::SidecarStandingApprovalsSnapshot;
using Approval = urnet::SidecarStandingApproval;
using Ended = urnet::SidecarStandingApprovalEnded;

// Each name in a row is somebody else's word, an agent's among them.
std::string Name(const std::string& name) { return SanitizeExternalDisplayText(name); }
std::string Said(const std::string& name) { return InSentence(Name(name)); }

// What it allows, in a few words. One of a kind that this version doesn't know is a right
// of a device, which can be taken back as any other.
std::string KindTitle(const Approval& approval) {
  const auto act = [](const char* id) {
    return ApprovalTitle(urnet::SidecarApprovalKindRequest, id);
  };
  const std::string& kind = approval.kind_id;
  if (kind == urnet::SidecarStandingKindAssistant) return act("assistant_use");
  if (kind == urnet::SidecarStandingKindProgramShare) return act("program_share");
  if (kind == urnet::SidecarStandingKindProgramSchedule) return act("program_schedule");
  if (kind == urnet::SidecarStandingKindRepository) return act("git_repository_use");
  if (kind == urnet::SidecarStandingKindAlwaysFinish)
    return T_("agent_prefs_standing", "Finish without asking");
  if (kind == urnet::SidecarStandingKindTemplate)
    return JoinFacts({ApprovalTitle(urnet::SidecarApprovalKindRequest, approval.action_id),
                      T_("approvals_lasting_several", "Several uses")});
  if (kind == urnet::SidecarStandingKindListen) return act("listen");
  if (kind == urnet::SidecarStandingKindPublish) return act("publish");
  if (kind == urnet::SidecarStandingKindForward) return act("forward");
  if (kind == urnet::SidecarStandingKindRoute)
    return T_("approvals_lasting_route", "Reach a private network");
  if (kind == urnet::SidecarStandingKindDevice)
    return T_("approvals_lasting_shell", "Open a shell");
  if (kind == urnet::SidecarStandingKindNetwork) return act("share");
  if (kind == urnet::SidecarStandingKindExpose) return act("expose");
  if (kind == urnet::SidecarStandingKindEgress)
    return T_("approval_field_internet", "Internet access");
  if (kind == urnet::SidecarStandingKindGroupAddress) return act("alias_create");
  if (kind == urnet::SidecarStandingKindSpendingLimit) return act("compute_budget_raise");
  if (kind == urnet::SidecarStandingKindMailServer) return act("mail_tls_unauthenticated");
  return act("access_request");
}

std::string GroupTitle(const std::string& id) {
  if (id == urnet::SidecarStandingGroupAssistants)
    return T_("assistants_title", "Assistants");
  if (id == urnet::SidecarStandingGroupPrograms) return T_("bot_programs_title", "Programs");
  if (id == urnet::SidecarStandingGroupRepositories)
    return T_("git_repositories", "Repositories");
  if (id == urnet::SidecarStandingGroupRepeated)
    return T_("approvals_lasting_several", "Several uses");
  if (id == urnet::SidecarStandingGroupDevices) return T_("devices", "Devices");
  if (id == urnet::SidecarStandingGroupNetworks)
    return T_("approvals_lasting_networks", "Other networks");
  return {};
}

// A device's access is to another computer, and the device that has it is named apart.
bool IsAccess(const Approval& approval) {
  return approval.group_id == urnet::SidecarStandingGroupDevices &&
         !approval.target_device_name.empty();
}

// The computer it is for, or the agent whose limit it is, "" for none on record.
std::string ForWhom(const Approval& approval) {
  if (approval.kind_id == urnet::SidecarStandingKindSpendingLimit &&
      !approval.for_agent_name.empty())
    return Format(T_("approvals_lasting_for", "For {}"), Said(approval.for_agent_name));
  const std::string& device =
      IsAccess(approval) ? approval.target_device_name : approval.device_name;
  return device.empty() ? std::string()
                        : Format(T_("approvals_lasting_for", "For {}"), Said(device));
}

std::string EndWords(const Approval& approval) {
  return approval.expires_at_millis <= 0
             ? T_("approvals_lasting_no_end", "Until you take it back")
             : Format(T_("bot_thr_until", "Until {}"), DayText(approval.expires_at_millis));
}

// How many times it can still be used, "" for one that isn't counted.
std::string UsesWords(const Approval& approval) {
  if (approval.kind_id != urnet::SidecarStandingKindTemplate || approval.use_count <= 0) return {};
  return Format(T_("approvals_lasting_uses", "Uses left: {0} of {1}"),
                CountText(approval.use_left_count), CountText(approval.use_count));
}

// How a device reaches the internet by it, "" for a way that this version doesn't know.
std::string EgressMode(const std::string& mode) {
  if (mode == urnet::SidecarStandingEgressExits) return ApprovalValueWords("internet_chosen");
  if (mode == urnet::SidecarStandingEgressNone) return ApprovalValueWords("internet_none");
  return {};
}

// Its name whole, and the host of a shared link under it.
std::string NameLines(const Approval& approval) {
  std::string lines = Name(approval.name);
  if (approval.kind_id == urnet::SidecarStandingKindEgress) {
    lines = EgressMode(approval.egress_mode_id);
  } else if (approval.kind_id == urnet::SidecarStandingKindSpendingLimit) {
    lines = JoinFacts({lines, approval.period_id == urnet::SidecarStandingPeriodDay
                                  ? ApprovalValueWords("per_day")
                              : approval.period_id == urnet::SidecarStandingPeriodMonth
                                  ? ApprovalValueWords("per_month")
                                  : std::string()});
  }
  if (!approval.host_name.empty()) lines += (lines.empty() ? "" : "\n") + Name(approval.host_name);
  return lines;
}

// What the person loses by it, in the question.
std::vector<std::string> QuestionWords(const Approval& approval) {
  const std::string& kind = approval.kind_id;
  if (kind == urnet::SidecarStandingKindAssistant)
    return {T_("assistants_remove_body",
               "It can’t use your network from then on. What it read before, it still has.")};
  if (kind == urnet::SidecarStandingKindProgramShare)
    // whatever answers the link
    return {Format(T_("programs_revoke_body",
                      "{} stops serving it. Copies already imported stay."),
                   Said(approval.host_name.empty() ? approval.device_name : approval.host_name))};
  if (kind == urnet::SidecarStandingKindProgramSchedule)
    return {T_("programs_unschedule_body",
               "It won’t start by itself any more. Its runs and its files stay.")};
  if (kind == urnet::SidecarStandingKindRepository)
    return {T_("git_repository_remove_note",
               "It stays at its host. An agent asks you again before it uses it."),
            T_("git_repository_remove_copies",
               "A copy in an open session stays there until you close or delete the session.")};
  if (kind == urnet::SidecarStandingKindAlwaysFinish || kind == urnet::SidecarStandingKindTemplate)
    return {T_("approvals_lasting_ask_body",
               "From now on, your agent asks you again. What it already did stays as it is.")};
  if (kind == urnet::SidecarStandingKindNetwork)
    return {T_("approvals_lasting_ask_network",
               "The other network and yours can’t reach each other this way any more.")};
  if (kind == urnet::SidecarStandingKindExpose)
    return {T_("approvals_lasting_ask_expose", "Your other devices can’t reach this any more.")};
  if (kind == urnet::SidecarStandingKindEgress)
    return {T_("approvals_lasting_ask_egress",
               "Internet access goes back to automatic. You’re asked to approve that.")};
  if (kind == urnet::SidecarStandingKindGroupAddress)
    return {T_("approvals_lasting_ask_address",
               "The address is deleted, and the group gets no more mail there. You’re asked to "
               "approve that.")};
  if (kind == urnet::SidecarStandingKindSpendingLimit)
    return {T_("approvals_lasting_ask_limit",
               "The earlier limit counts again. What was already spent stays spent.")};
  if (kind == urnet::SidecarStandingKindMailServer)
    return {T_("approvals_lasting_ask_mail_server",
               "Mail to this domain is sent only when its mail server can be authenticated.")};
  // the device that loses it
  const std::string& device =
      approval.device_name.empty() ? approval.target_device_name : approval.device_name;
  return {Format(T_("approvals_lasting_ask_access",
                    "{} loses this access. To get it again, it has to ask you."),
                 device.empty() ? T_("approval_field_device", "Device") : Said(device))};
}

std::vector<LastingLine> LinesOf(const Approval& approval) {
  std::vector<LastingLine> lines = {{KindTitle(approval), NameLines(approval)}};
  if (const std::string whom = ForWhom(approval); !whom.empty()) lines.push_back({whom, {}});
  if (IsAccess(approval) && !approval.device_name.empty())
    lines.push_back({T_("approval_field_device", "Device"), Name(approval.device_name)});
  lines.push_back(ApprovedLine(approval));
  if (!approval.agent_name.empty())
    lines.push_back({T_("approval_field_agent", "Agent"), Name(approval.agent_name)});
  lines.push_back({EndWords(approval), UsesWords(approval)});
  if (approval.cloud_computers)
    lines.push_back(
        {T_("approvals_lasting_cloud", "Agents on your cloud computers can use it too"), {}});
  return lines;
}

class LastingApprovalsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit LastingApprovalsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("approvals_lasting_title", "Lasting approvals")),
        filters_(T_("approvals_lasting_title", "Lasting approvals"),
                 [this](const std::string& id) {
                   // one at a time, and none for all
                   Act([to = id == filter_ ? std::string() : id](const Controller& c) {
                     c.setFilter(to);
                   });
                 }),
        question_(*this) {
    column().AddNote(T_("approvals_lasting_note",
                        "What you allowed for longer than one time. Take one back, and your "
                        "agents have to ask again."));
    column().AddCard(notice_);
    column().AddCard(unread_);
    read_.OnRetry([this] { Refresh(); });
    column().AddBlock(read_);
    search_ = MakeSearch(T_("approvals_lasting_search", "Search approvals"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setQuery(query); });
                         });
    column().AddBlock(*search_);
    column().AddBlock(filters_);
    none_ = column().AddNote({});
    column().AddCard(plain_);
    for (const char* id :
         {urnet::SidecarStandingGroupAssistants, urnet::SidecarStandingGroupPrograms, urnet::SidecarStandingGroupRepositories,
          urnet::SidecarStandingGroupRepeated, urnet::SidecarStandingGroupDevices,
          urnet::SidecarStandingGroupNetworks}) {
      Grouped& group = groups_[id];
      group.title = column().AddTitle(GroupTitle(id));
      group.card = Gtk::make_managed<KeyedGroup>();
      column().AddCard(*group.card);
    }
    more_ = AddMore([](const Controller& c) { c.loadMore(); });
    cut_ = column().AddNote(
        T_("approvals_lasting_cut", "You have older approvals that aren’t shown here."));
    endedTitle_ = column().AddTitle(T_("approvals_lasting_ended", "No longer allowed"));
    column().AddCard(ended_);
    moreEnded_ = AddMore([](const Controller& c) { c.loadMoreEnded(); });

    inner().AddCard(lines_);
    inner().AddCard(tainted_);
    outcome_ = inner().AddNote({});
    blocked_ = inner().AddNote({});
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStandingApprovalsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot,
        {T_("approvals_lasting_empty", "Nothing is allowed for longer than one time."),
         T_("approvals_failed", "Couldn’t load approvals.")});
    read_.Show(view);
    const Snapshot now = snapshot ? *snapshot : Snapshot{};
    const bool content = view.body == ReadBody::Content;
    filter_ = now.filter_id;
    unread_.Show(content && !ValuesOf(now.unread_kind_ids).empty()
                     ? T_("approvals_lasting_some_unread",
                          "Some approvals can’t be read right now, so this list isn’t complete.")
                     : "",
                 Action{T_("retry", "Retry"), [this] { Refresh(); }});
    ShowNotice(now);
    ShowList(now, content);
    // also where nothing stands any more
    ShowEnded(now, content || (now.read && now.read->state == urnet::SidecarReadEmpty));
    ShowSelected(now);
    ShowQuestion(now);
  }

  // The row whose page is open says so.
  void OnInner() override { ShowRows(); }

 private:
  struct Grouped {
    Gtk::Label* title = nullptr;
    KeyedGroup* card = nullptr;
  };

  void Refresh() {
    Act([](const Controller& c) { c.refresh(); });
  }

  Gtk::Button* AddMore(std::function<void(const Controller&)> load) {
    auto* more = MakeButton(ButtonKind::Text, {T_("bot_run_show_more", "Show more"),
                                               [this, load = std::move(load)] { Act(load); }});
    more->set_halign(Gtk::Align::START);
    column().AddBlock(*more);
    return more;
  }

  // Once: not while the question or the approval's own page says the same.
  void ShowNotice(const Snapshot& now) {
    std::string words;
    if (now.notice && !now.review) {
      const auto& approval = now.notice->approval;
      const bool onPage = approval && now.selected && now.selected->key == approval->key &&
                          !now.selected->outcome_id.empty();
      if (!onPage) words = LastingOutcome(now.notice->outcome_id, approval ? &*approval : nullptr);
    }
    if (!words.empty() && words != said_) Announce(*this, words);
    said_ = words;
    notice_.Show(words, Action{T_("got_it", "Got it"), [this] {
                                 Act([](const Controller& c) { c.dismissNotice(); });
                               }});
  }

  void ShowList(const Snapshot& now, bool content) {
    const bool searches = content && now.size_id == urnet::SidecarSizeLarge;
    search_->set_visible(searches);
    filters_.set_visible(searches);
    std::vector<Option> options;
    for (const auto& group : ValuesOf(now.groups)) {
      if (const std::string title = GroupTitle(group.group_id); !title.empty())
        options.push_back({group.group_id, JoinFacts({title, CountText(group.count)})});
    }
    filters_.Show(options, now.filter_id.empty() ? std::set<std::string>{}
                                                 : std::set<std::string>{now.filter_id});
    rows_ = content ? ValuesOf(now.approvals) : std::vector<Approval>{};
    grouped_ = now.size_id == urnet::SidecarSizeMedium;
    ShowRows();
    none_->set_visible(searches && rows_.empty());
    none_->set_text(now.query.empty()
                        ? std::string(T_("bot_agents_no_match", "Nothing here matches."))
                        : Format(T_("search_none_found", "Nothing matches “{}”."),
                                 InSentence(now.query)));
    more_->set_visible(content && now.more_approvals);
    cut_->set_visible(content && now.is_cut);
  }

  // Under its groups' names, or as one list. An approval of a group without a name here is
  // in the plain one, so that none is ever left out.
  void ShowRows() {
    std::vector<const Approval*> plain;
    std::map<std::string, std::vector<const Approval*>> sorted;
    for (const Approval& approval : rows_) {
      const bool named = grouped_ && groups_.count(approval.group_id) != 0;
      (named ? sorted[approval.group_id] : plain).push_back(&approval);
    }
    ShowCard(plain_, plain);
    for (auto& [id, group] : groups_) {
      const auto& approvals = sorted[id];
      group.title->set_visible(!approvals.empty());
      ShowCard(*group.card, approvals);
    }
  }

  void ShowCard(KeyedGroup& card, const std::vector<const Approval*>& approvals) {
    std::vector<std::string> keys;
    for (const Approval* approval : approvals) keys.push_back(approval->key);
    card.Show(keys, [this, &approvals](Row& row, size_t index) {
      const Approval& approval = *approvals[index];
      row.SetTitle(KindTitle(approval));
      row.SetNoteLines(-1);
      const std::string name = NameLines(approval);
      row.SetNote(name + (name.empty() ? "" : "\n") +
                  JoinFacts({ForWhom(approval), UsesWords(approval), EndWords(approval)}));
      row.SetGo();
      row.SetBusy(approval.is_taking_back);
      row.SetSelected(approval.key == openKey());
      row.OnPress(
          [this, key = approval.key] { Act([key](const Controller& c) { c.select(key); }); });
    });
  }

  void ShowEnded(const Snapshot& now, bool shown) {
    const std::vector<Ended> ended = shown ? ValuesOf(now.ended) : std::vector<Ended>{};
    std::vector<std::string> keys;
    for (const Ended& one : ended) keys.push_back(one.key);
    endedTitle_->set_visible(!ended.empty());
    ended_.Show(keys, [&ended](Row& row, size_t index) {
      const Ended& one = ended[index];
      const Approval was = one.approval ? *one.approval : Approval{};
      row.SetTitle(KindTitle(was));
      row.SetNoteLines(-1);
      const std::string name = NameLines(was);
      const std::string on = one.ended_on_name.empty()
                                 ? DayText(one.ended_at_millis)
                                 : Format(T_("approvals_lasting_ended_on", "Taken back on {0}, {1}"),
                                          Said(one.ended_on_name), DayText(one.ended_at_millis));
      row.SetNote(name + (name.empty() ? "" : "\n") + on);
    });
    moreEnded_->set_visible(shown && now.more_ended);
  }

  void ShowSelected(const Snapshot& now) {
    if (now.selected_gone && !openKey().empty()) Leave();
    if (!now.selected || now.selected_gone) {
      ShowFoot({});
      CloseInner();
      return;
    }
    const Approval& approval = *now.selected;
    tainted_.Show(approval.tainted
                      ? T_("approval_note_request_read_outside",
                           "The agent read content from outside before it asked. That content may "
                           "have told it to ask.")
                      : "");
    const std::vector<LastingLine> lines = LinesOf(approval);
    std::vector<std::string> keys;
    for (size_t i = 0; i < lines.size(); ++i) keys.push_back(std::to_string(i));
    lines_.Show(keys, [&lines](Row& row, size_t index) {
      row.SetTitle(lines[index].title);
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(lines[index].note);
    });
    const std::string outcome = LastingOutcome(approval.outcome_id, &approval);
    if (!outcome.empty() && outcome != outcome_->get_text().raw()) Announce(*this, outcome);
    outcome_->set_text(outcome);
    outcome_->set_visible(!outcome.empty());
    const std::string blocked = LastingBlocked(approval);
    blocked_->set_text(blocked);
    blocked_->set_visible(!blocked.empty() && blocked != outcome);
    if (approval.can_take_back || approval.is_taking_back) {
      ShowFoot({{ButtonKind::Secondary,
                 {T_("approvals_lasting_take_back", "Take back"),
                  [this, key = approval.key] {
                    Act([key](const Controller& c) { c.askTakeBack(key); });
                  },
                  true, approval.can_take_back && !approval.is_taking_back},
                 approval.is_taking_back}});
    } else {
      ShowFoot({});
    }
    OpenInner(approval.key, KindTitle(approval), [this] { Leave(); });
  }

  void Leave() {
    Act([](const Controller& c) { c.select(""); });
  }

  // Drawn from what the question is about, which can have changed since the row was: then
  // it is asked anew, under another revision.
  void ShowQuestion(const Snapshot& now) {
    if (!now.review || !now.review->approval) {
      question_.Show(std::nullopt);
      return;
    }
    const Approval& approval = *now.review->approval;
    account::ActSheet::Face face;
    face.phase = now.review->revision;
    face.title = approval.kind_id == urnet::SidecarStandingKindAssistant
                     ? Format(T_("assistants_remove_ask", "Remove {}?"), Said(approval.name))
                     : std::string(T_("approvals_lasting_ask", "Take this approval back?"));
    face.act = Action{T_("approvals_lasting_take_back", "Take back"),
                      [this, revision = now.review->revision] {
                        Act([revision](const Controller& c) { c.confirm(revision); });
                      },
                      true};
    face.left = [this] { Act([](const Controller& c) { c.cancelReview(); }); };
    if (!question_.Show(face)) return;
    auto* card = Gtk::make_managed<Group>();
    auto* row = Gtk::make_managed<Row>(KindTitle(approval));
    row->ShowWhole();
    row->SetNoteLines(-1);
    const std::string name = NameLines(approval);
    const std::string whom = ForWhom(approval);
    row->SetNote(name + (name.empty() || whom.empty() ? "" : "\n") + whom);
    card->Add(*row);
    question_.column().append(*card);
    for (const std::string& words : QuestionWords(approval))
      question_.column().append(*MakeParagraph(words));
  }

  MessageCard notice_;
  MessageCard unread_;
  HeadRead read_;
  Gtk::SearchEntry* search_ = nullptr;
  Filters filters_;
  Gtk::Label* none_ = nullptr;
  KeyedGroup plain_;
  std::map<std::string, Grouped> groups_;
  Gtk::Button* more_ = nullptr;
  Gtk::Label* cut_ = nullptr;
  Gtk::Label* endedTitle_ = nullptr;
  KeyedGroup ended_;
  Gtk::Button* moreEnded_ = nullptr;
  MessageCard tainted_;
  KeyedGroup lines_;
  Gtk::Label* outcome_ = nullptr;
  Gtk::Label* blocked_ = nullptr;
  account::ActSheet question_;
  std::vector<Approval> rows_;  // as they were last read
  bool grouped_ = false;
  std::string filter_;
  std::string said_;  // the notice that was read out
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kNow = 1'766'000'000'000;

Approval SampleOf(const char* kind, const char* group, const char* name) {
  Approval approval;
  approval.key = std::string(kind) + " " + name;
  approval.kind_id = kind;
  approval.group_id = group;
  approval.name = name;
  approval.device_name = "studio";
  approval.approved_on_device_name = "sam-phone";
  approval.approved_at_millis = kNow;
  approval.can_take_back = true;
  return approval;
}

// One of every kind.
std::vector<Approval> EveryKind() {
  std::vector<Approval> all = {
      SampleOf(urnet::SidecarStandingKindProgramShare, urnet::SidecarStandingGroupPrograms,
               "Weekly report"),
      SampleOf(urnet::SidecarStandingKindProgramSchedule, urnet::SidecarStandingGroupPrograms,
               "Backup check"),
      SampleOf(urnet::SidecarStandingKindRepository, urnet::SidecarStandingGroupRepositories,
               "git.northwind.example/site"),
      SampleOf(urnet::SidecarStandingKindAlwaysFinish, urnet::SidecarStandingGroupRepositories,
               "git.northwind.example/tools"),
      SampleOf(urnet::SidecarStandingKindTemplate, urnet::SidecarStandingGroupRepeated,
               "status.northwind.example"),
      SampleOf(urnet::SidecarStandingKindListen, urnet::SidecarStandingGroupDevices, "web:8080"),
      SampleOf(urnet::SidecarStandingKindPublish, urnet::SidecarStandingGroupDevices,
               "demo.northwind.example"),
      SampleOf(urnet::SidecarStandingKindForward, urnet::SidecarStandingGroupDevices, "db:5432"),
      SampleOf(urnet::SidecarStandingKindRoute, urnet::SidecarStandingGroupDevices,
               "100.80.4.0/24"),
      SampleOf(urnet::SidecarStandingKindDevice, urnet::SidecarStandingGroupDevices, ""),
      SampleOf(urnet::SidecarStandingKindNetwork, urnet::SidecarStandingGroupNetworks,
               "Fabrikam"),
      SampleOf(urnet::SidecarStandingKindExpose, urnet::SidecarStandingGroupDevices, "8080"),
      SampleOf(urnet::SidecarStandingKindEgress, urnet::SidecarStandingGroupDevices, ""),
      SampleOf(urnet::SidecarStandingKindGroupAddress, urnet::SidecarStandingGroupDevices,
               "team@northwind.example"),
      SampleOf(urnet::SidecarStandingKindSpendingLimit, urnet::SidecarStandingGroupRepeated,
               "$20.00"),
      SampleOf(urnet::SidecarStandingKindMailServer, urnet::SidecarStandingGroupDevices,
               "old-mail.example"),
      SampleOf("one-of-a-later-version", "another-group", "printer")};
  all[0].host_name = "share.northwind.example";
  all[0].expires_at_millis = kNow + int64_t{30} * 86'400'000;
  all[2].cloud_computers = true;
  all[4].action_id = "fetch_unlisted_url";
  all[4].use_count = 10;
  all[4].use_left_count = 7;
  all[4].agent_name = "site-fix";
  all[4].tainted = true;
  all[9].target_device_name = "nas";
  all[9].approved_with_own_key = true;
  all[10].approved_at_millis = 0;
  all[12].egress_mode_id = urnet::SidecarStandingEgressNone;
  all[14].for_agent_name = "site-fix";
  all[14].period_id = urnet::SidecarStandingPeriodMonth;
  return all;
}

Snapshot Sample(std::vector<Approval> approvals, const char* size) {
  Snapshot sample;
  sample.read = SampleRead<urnet::SidecarReadState>(approvals.empty() ? "empty" : "content");
  sample.size_id = size;
  sample.approval_count = sample.match_count = static_cast<int64_t>(approvals.size());
  std::vector<urnet::SidecarStandingApprovalGroup> groups;
  for (const char* id :
       {urnet::SidecarStandingGroupPrograms, urnet::SidecarStandingGroupRepositories,
        urnet::SidecarStandingGroupRepeated, urnet::SidecarStandingGroupDevices,
        urnet::SidecarStandingGroupNetworks}) {
    urnet::SidecarStandingApprovalGroup group;
    group.group_id = id;
    for (const Approval& approval : approvals) group.count += approval.group_id == id;
    groups.push_back(group);
  }
  sample.groups = std::move(groups);
  sample.approvals = std::move(approvals);
  return sample;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<LastingApprovalsScreen>(sample)});
  };
  add("lasting-empty", Sample({}, urnet::SidecarSizeSmall));
  const Snapshot every = Sample(EveryKind(), urnet::SidecarSizeSmall);
  add("lasting", every);

  std::vector<Approval> many;
  for (int i = 0; i < 5; ++i) {
    for (Approval approval : EveryKind()) {
      approval.key += std::to_string(i);
      many.push_back(std::move(approval));
    }
  }
  add("lasting-groups", Sample(many, urnet::SidecarSizeMedium));
  Snapshot large = Sample(many, urnet::SidecarSizeLarge);
  large.approval_count = large.match_count = 240;
  large.more_approvals = large.is_cut = true;
  add("lasting-large", large);
  large.filter_id = urnet::SidecarStandingGroupPrograms;
  large.query = "backup";
  large.approvals = std::vector<Approval>{EveryKind()[1]};
  large.more_approvals = false;
  add("lasting-search", large);

  Snapshot offline = every;
  offline.read = SampleRead<urnet::SidecarReadState>("content", "offline");
  offline.unread_kind_ids = urnet::StringList{urnet::SidecarStandingKindNetwork};
  add("lasting-offline", offline);

  Snapshot ended = Sample({}, urnet::SidecarSizeSmall);
  Ended one;
  one.key = "1";
  one.approval = EveryKind()[0];
  one.ended_on_name = "sam-phone";
  one.ended_at_millis = kNow;
  ended.ended = std::vector<Ended>{one};
  ended.notice = urnet::SidecarStandingNotice{};
  ended.notice->outcome_id = urnet::SidecarStandingOutcomeDone;
  ended.notice->approval = one.approval;
  add("lasting-ended", ended);

  Snapshot open = every;
  open.selected = EveryKind()[4];
  add("lasting-page", open);
  open.review = urnet::SidecarStandingApprovalReview{};
  open.review->revision = "1";
  open.review->approval = open.selected;
  add("lasting-question", open);
  open.review.reset();
  open.selected->is_taking_back = true;
  open.selected->can_take_back = false;
  add("lasting-taking", open);
  for (const char* outcome :
       {urnet::SidecarStandingOutcomeOffline, urnet::SidecarStandingOutcomeNotConfirmed,
        urnet::SidecarStandingOutcomeUnsure, urnet::SidecarStandingOutcomeStillThere}) {
    Snapshot failed = every;
    failed.selected = EveryKind()[4];
    failed.selected->outcome_id = outcome;
    add(std::string("lasting-told-") + outcome, failed);
  }
  for (const char* blocked :
       {urnet::SidecarStandingBlockedElsewhere, urnet::SidecarStandingBlockedAdmin,
        urnet::SidecarStandingBlockedDevice, "approver"}) {
    Snapshot shut = every;
    shut.selected = EveryKind()[9];
    shut.selected->can_take_back = false;
    shut.selected->blocked_id = blocked;
    shut.selected->ends_on_device_name = "nas";
    add(std::string("lasting-blocked-") + blocked, shut);
  }
}
#endif

}  // namespace

void AddLastingApprovals(Areas& areas) {
  areas.AddScreen("lasting_approvals", MakesScreen<LastingApprovalsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::settings
