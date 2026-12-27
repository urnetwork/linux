// Assistants: whether this computer lets in assistants from outside, the address they take,
// and every one that is let in on any of the person's computers, each with Remove. What may
// be done, in which order and by whom is the controller's to say
// (sidecar_assistants_view_controller.go). An assistant's name and site are its own words.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#include <optional>
#include <string>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/LastingWords.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarAssistantsViewController;
using Snapshot = urnet::SidecarAssistantsSnapshot;
using Here = urnet::SidecarAssistantsHere;
using Assistant = urnet::SidecarStandingApproval;

std::string Name(const std::string& name) { return SanitizeExternalDisplayText(name); }

std::string Refused(const std::string& id) {
  if (id == urnet::SidecarAssistantsRefusedApp)
    return T_("assistants_refused_app",
              "This app can’t serve assistants by itself. In Terminal on this computer, run: ur "
              "assistants on");
  if (id == urnet::SidecarAssistantsRefusedEnclave)
    return T_("assistants_refused_enclave",
              "This is a cloud computer. Turn this on at a computer of your own.");
  if (id == urnet::SidecarAssistantsRefusedNetwork)
    return T_("assistants_refused_network", "Sign in on this computer first.");
  if (id == urnet::SidecarAssistantsRefusedPage)
    return T_("assistants_refused_page",
              "A browser can’t serve assistants. Turn this on in the URnetwork app on your "
              "computer. You approve and remove assistants here.");
  if (id == urnet::SidecarAssistantsRefusedPhone)
    return T_("assistants_refused_phone",
              "A phone or tablet can’t serve assistants. Turn this on in URnetwork on your "
              "computer. You approve and remove assistants here.");
  return T_("assistants_refused_device",
            "This computer can’t serve assistants. It can only read your network, or your Team "
            "gives it no address.");
}

std::string StateText(const Here& here) {
  const std::string& id = here.state_id;
  if (id == urnet::SidecarAssistantsCantServe) return Refused(here.refusal_id);
  if (id == urnet::SidecarAssistantsConnecting)
    return T_("assistants_connecting", "On, but not reachable now. This computer is connecting.");
  if (id == urnet::SidecarAssistantsOn)
    return T_("assistants_on", "On. To let in another assistant, choose Connect an assistant.");
  if (id == urnet::SidecarAssistantsTaking)
    return Format(T_("assistants_taking",
                     "Taking new assistants until {}. Add this address to your assistant as a "
                     "connector, also called an MCP server, and sign in there. Then approve it "
                     "here."),
                  InSentence(account::DayAndTime(here.window_end_millis)));
  if (id == urnet::SidecarAssistantsUnread)
    return T_("assistants_unread",
              "This computer can’t read what it saved about its assistants, so none of them gets "
              "in. Turn it on to start again. Then connect each assistant again.");
  if (id == urnet::SidecarAssistantsOff)
    return T_("assistants_off", "Off. No assistant from outside reaches this computer.");
  return {};
}

std::string NoticeText(const urnet::SidecarAssistantsNotice& notice) {
  if (notice.id == urnet::SidecarAssistantsNoticeTurnedOff)
    return T_("assistants_turned_off", "Off. Every assistant of this computer was removed.");
  if (notice.id == urnet::SidecarAssistantsNoticeNotKept)
    return T_("assistants_not_kept",
              "It’s off now, but this computer couldn’t save that, so it may be on again after a "
              "restart. Turn it off once more.");
  if (notice.id == urnet::SidecarAssistantsNoticeRefused)
    return T_("assistants_refused", "Nothing changed.");
  if (notice.id == urnet::SidecarAssistantsNoticeUnanswered)
    return T_("assistants_unanswered",
              "URnetwork on this computer didn’t answer. This page shows how it is now.");
  if (notice.id != urnet::SidecarAssistantsNoticeRemove) return {};
  if (notice.outcome_id == urnet::SidecarStandingOutcomeDone ||
      notice.outcome_id == urnet::SidecarStandingOutcomeGone)
    return T_("assistants_removed", "Removed");
  return LastingOutcome(notice.outcome_id, notice.assistant ? &*notice.assistant : nullptr);
}

std::string EndText(const Assistant& assistant) {
  return assistant.expires_at_millis <= 0
             ? std::string()
             : Format(T_("assistants_until", "Until {}"),
                      InSentence(DayText(assistant.expires_at_millis)));
}

std::string ThroughText(const Assistant& assistant) {
  return assistant.device_name.empty() ? std::string()
                                       : Format(T_("assistants_through", "Through {}"),
                                                InSentence(Name(assistant.device_name)));
}

std::vector<LastingLine> LinesOf(const Assistant& assistant) {
  std::string reads;
  const auto add = [&reads](bool on, const char* id) {
    if (on) reads += (reads.empty() ? "" : "\n") + ApprovalValueWords(id);
  };
  add(assistant.reads_files, "assistant_files");
  add(assistant.reads_mail, "assistant_mail");
  add(assistant.reads_sessions, "assistant_sessions");
  add(assistant.reads_network, "assistant_network");
  std::vector<LastingLine> lines = {
      {Name(assistant.name), T_("assistants_own_name",
                                "It calls itself that. URnetwork hasn’t checked the name.")},
      {T_("approval_field_assistant_site", "Returns to"), Name(assistant.assistant_site)},
      {T_("approval_field_assistant_reads", "Reads"), reads},
      {T_("approval_field_assistant_changes", "Changes"),
       ApprovalValueWords(assistant.may_change ? "assistant_also_changes"
                                               : "assistant_reads_only")}};
  for (const std::string& line : {ThroughText(assistant), EndText(assistant)}) {
    if (!line.empty()) lines.push_back({line, {}});
  }
  lines.push_back(ApprovedLine(assistant));
  return lines;
}

class AssistantsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit AssistantsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("assistants_title", "Assistants")), question_(*this) {
    column().AddNote(T_("assistants_note",
                        "Claude, ChatGPT and other assistants can use your network through a "
                        "computer of yours. You approve each one by itself, and can remove it here "
                        "at any time."));
    column().AddCard(notice_);
    column().AddBlock(read_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    hereTitle_ = column().AddTitle(T_("assistants_here", "This computer"));
    column().AddCard(state_);
    column().AddCard(address_);
    hereAwake_ = column().AddNote(Awake());
    column().AddCard(waiting_);
    column().AddBlock(buttons_);
    computersTitle_ =
        column().AddTitle(T_("assistants_computers", "Your other computers"));
    column().AddCard(computers_);
    computersNote_ = column().AddNote({});
    listTitle_ = column().AddTitle(T_("assistants_list", "Connected assistants"));
    column().AddCard(assistants_);
    listNote_ = column().AddNote({});

    inner().AddCard(lines_);
    outcome_ = inner().AddNote({});
    blocked_ = inner().AddNote({});
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openAssistantsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const Snapshot now = snapshot ? *snapshot : Snapshot{};
    const ReadView view = ReadViewFor(
        snapshot, ReadWords{"", T_("assistants_list_unread",
                                   "The connected assistants can’t be read now.")});
    read_.Show(view);
    const bool content = view.body == ReadBody::Content;
    notice_.Show(now.notice && !now.review ? NoticeText(*now.notice) : "",
                 Action{T_("got_it", "Got it"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    ShowHere(content && now.here ? &*now.here : nullptr, now.act_id);
    ShowComputers(now, content);
    rows_ = content ? ValuesOf(now.assistants) : std::vector<Assistant>{};
    ShowRows();
    listTitle_->set_visible(content);
    listNote_->set_visible(content && (now.assistants_unread || rows_.empty()));
    listNote_->set_text(now.assistants_unread
                            ? T_("assistants_list_unread",
                                 "The connected assistants can’t be read now.")
                            : T_("assistants_empty", "No assistant is connected."));
    ShowOpen();
    ShowQuestion(now);
  }

  // The row whose page is open says so.
  void OnInner() override { ShowRows(); }

 private:
  static std::string Awake() {
    return T_("assistants_awake",
              "Assistants reach a computer only while it’s awake and online.");
  }

  void ShowHere(const Here* here, const std::string& act) {
    hereTitle_->set_visible(here != nullptr);
    state_.Show(here ? StateText(*here) : std::string());
    const std::string address = here ? here->address : std::string();
    ShowAddress(address_, address.empty() ? std::vector<std::string>{}
                                          : std::vector<std::string>{address});
    hereAwake_->set_visible(!address.empty());
    waiting_.Show(
        here && here->waiting_count > 0 ? std::vector<std::string>{"waits"}
                                        : std::vector<std::string>{},
        [this, here](Row& row, size_t) {
          row.ShowWhole();
          row.SetTitle(Format(TN_("assistants_waiting", "{} request waits under Approvals",
                                  "{} requests wait under Approvals",
                                  static_cast<unsigned long>(here->waiting_count)),
                              CountText(here->waiting_count)));
          row.SetGo();
          row.OnPress([this] { context().open(Route{"pending_approvals"}); });
        });
    buttons_.Clear();
    if (!here) return;
    const auto add = [this, &act](bool can, const char* id, ButtonKind kind,
                                  const Glib::ustring& label,
                                  std::function<void(const Controller&)> run) {
      if (!can && act != id) return;
      auto* button = MakeButton(
          kind, {label, [this, run = std::move(run)] { Act(run); }, false, act.empty()});
      SetButtonBusy(*button, act == id);
      WrapButton(*button);
      buttons_.Append(*button);
    };
    add(here->can_connect, urnet::SidecarAssistantsActConnect, ButtonKind::Primary,
        T_("assistants_connect", "Connect an assistant"),
        [](const Controller& c) { c.connect(); });
    add(here->can_turn_on, urnet::SidecarAssistantsActTurnOn, ButtonKind::Primary,
        T_("assistants_turn_on", "Turn on"), [](const Controller& c) { c.askTurnOn(); });
    add(here->can_turn_off, urnet::SidecarAssistantsActTurnOff, ButtonKind::Secondary,
        T_("assistants_turn_off", "Turn off"), [](const Controller& c) { c.askTurnOff(); });
  }

  // Whole and exact, and Copy takes the address itself.
  static void ShowAddress(KeyedGroup& card, const std::vector<std::string>& addresses) {
    card.Show(addresses, [&addresses](Row& row, size_t at) {
      row.SetTitle(T_("assistants_address", "Address"));
      row.ShowWhole();
      row.SetExact(Name(addresses[at]));
      row.SetAction({T_("copy", "Copy"),
                     [&row, address = addresses[at]] { CopyText(row, address); }});
    });
  }

  void ShowComputers(const Snapshot& now, bool content) {
    const auto& computers = ValuesOf(now.computers);
    const bool any = content && (now.computers_unread || !computers.empty());
    computersTitle_->set_visible(any);
    std::vector<std::string> keys;
    if (any && !now.computers_unread) {
      for (const auto& computer : computers) keys.push_back(computer.device_id);
    }
    computers_.Show(keys, [&](Row& row, size_t at) {
      const auto& computer = computers[at];
      row.ShowWhole();
      row.SetTitle(computer.device_name.empty()
                       ? std::string(T_("remote_harnesses_unnamed", "Unnamed device"))
                       : Name(computer.device_name));
      row.SetNoteLines(-1);
      row.SetNote(Name(computer.address));
      row.SetAction({T_("copy", "Copy"),
                     [&row, address = computer.address] { CopyText(row, address); }});
    });
    computersNote_->set_visible(any);
    computersNote_->set_text(now.computers_unread
                                 ? std::string(T_("assistants_computers_unread",
                                                  "Your other computers can’t be read now."))
                                 : Awake());
  }

  void ShowRows() {
    std::vector<std::string> keys;
    for (const Assistant& assistant : rows_) keys.push_back(assistant.key);
    assistants_.Show(keys, [this](Row& row, size_t at) {
      const Assistant& assistant = rows_[at];
      const std::string outcome = LastingOutcome(assistant.outcome_id, &assistant);
      row.ShowWhole();
      row.SetTitle(Name(assistant.name));
      row.SetNoteLines(-1);
      row.SetNote(outcome.empty() ? JoinFacts({ThroughText(assistant), EndText(assistant)})
                                  : outcome);
      row.SetGo();
      row.SetBusy(assistant.is_taking_back);
      row.SetSelected(assistant.key == openKey());
      row.OnPress([this, key = assistant.key] {
        open_ = key;
        ShowOpen();
      });
    });
  }

  // One assistant's own page, until it is gone.
  void ShowOpen() {
    const Assistant* open = nullptr;
    for (const Assistant& assistant : rows_) {
      if (!open_.empty() && assistant.key == open_) open = &assistant;
    }
    if (!open) {
      open_.clear();
      ShowFoot({});
      CloseInner();
      return;
    }
    const std::vector<LastingLine> lines = LinesOf(*open);
    std::vector<std::string> keys;
    for (size_t i = 0; i < lines.size(); ++i) keys.push_back(std::to_string(i));
    lines_.Show(keys, [&lines](Row& row, size_t index) {
      row.SetTitle(lines[index].title);
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(lines[index].note);
    });
    const std::string outcome = LastingOutcome(open->outcome_id, open);
    if (!outcome.empty() && outcome != outcome_->get_text().raw()) Announce(*this, outcome);
    outcome_->set_text(outcome);
    outcome_->set_visible(!outcome.empty());
    const std::string blocked = LastingBlocked(*open);
    blocked_->set_text(blocked);
    blocked_->set_visible(!blocked.empty() && blocked != outcome);
    if (open->can_take_back || open->is_taking_back) {
      ShowFoot({{ButtonKind::Secondary,
                 {T_("assistants_remove", "Remove"),
                  [this, key = open->key] {
                    Act([key](const Controller& c) { c.askRemove(key); });
                  },
                  true, open->can_take_back && !open->is_taking_back},
                 open->is_taking_back}});
    } else {
      ShowFoot({});
    }
    OpenInner(open->key, Name(open->name), [this] {
      open_.clear();
      ShowOpen();
    });
  }

  void ShowQuestion(const Snapshot& now) {
    if (!now.review) {
      question_.Show(std::nullopt);
      return;
    }
    const auto& asked = *now.review;
    std::string title;
    std::string text;
    std::string yes;
    if (asked.act_id == urnet::SidecarAssistantsActTurnOn) {
      title = T_("assistants_turn_on_ask", "Let assistants use this computer?");
      text = T_("assistants_turn_on_body",
                "Assistants such as Claude or ChatGPT can then ask to read your files, mail, "
                "sessions or devices through this computer. You approve each one by itself, and "
                "choose what it reads and until when. What it reads goes to the company that runs "
                "it.");
      yes = T_("assistants_turn_on", "Turn on");
    } else if (asked.act_id == urnet::SidecarAssistantsActTurnOff) {
      title = T_("assistants_turn_off_ask", "Turn this off?");
      text = asked.assistant_count == 0
                 ? std::string(T_("assistants_turn_off_none",
                                  "No assistant can ask for access to this computer then."))
                 : Format(TN_("assistants_turn_off_body",
                              "{} assistant of this computer is removed at once. To use it again, "
                              "connect it again.",
                              "{} assistants of this computer are removed at once. To use them "
                              "again, connect them again.",
                              static_cast<unsigned long>(asked.assistant_count)),
                          CountText(asked.assistant_count));
      yes = T_("assistants_turn_off", "Turn off");
    } else if (asked.act_id == urnet::SidecarAssistantsActRemove && asked.assistant) {
      title = Format(T_("assistants_remove_ask", "Remove {}?"),
                     InSentence(Name(asked.assistant->name)));
      text = T_("assistants_remove_body",
                "It can’t use your network from then on. What it read before, it still has.");
      yes = T_("assistants_remove", "Remove");
    } else {
      question_.Show(std::nullopt);
      return;
    }
    account::ActSheet::Face face;
    face.phase = asked.revision;
    face.title = title;
    face.act = Action{yes,
                      [this, revision = asked.revision] {
                        Act([revision](const Controller& c) { c.confirm(revision); });
                      },
                      asked.act_id != urnet::SidecarAssistantsActTurnOn};
    // what lets others in is read to its end first
    face.act->approves = asked.act_id == urnet::SidecarAssistantsActTurnOn;
    face.left = [this] { Act([](const Controller& c) { c.cancelReview(); }); };
    if (question_.Show(face)) question_.column().append(*MakeNote(text));
  }

  std::vector<Assistant> rows_;
  std::string open_;  // the assistant whose page is open
  MessageCard notice_;
  HeadRead read_;
  Gtk::Label* hereTitle_ = nullptr;
  TextCard state_;
  KeyedGroup address_;
  Gtk::Label* hereAwake_ = nullptr;
  KeyedGroup waiting_;
  WrapBox buttons_;
  Gtk::Label* computersTitle_ = nullptr;
  KeyedGroup computers_;
  Gtk::Label* computersNote_ = nullptr;
  Gtk::Label* listTitle_ = nullptr;
  KeyedGroup assistants_;
  Gtk::Label* listNote_ = nullptr;
  KeyedGroup lines_;
  Gtk::Label* outcome_ = nullptr;
  Gtk::Label* blocked_ = nullptr;
  account::ActSheet question_;
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kSampleTime = 1'766'000'000'000;

Assistant SampleAssistant(const char* key, const char* name) {
  Assistant assistant;
  assistant.key = key;
  assistant.kind_id = urnet::SidecarStandingKindAssistant;
  assistant.name = name;
  assistant.assistant_site = "https://assistant.example";
  assistant.device_name = "sam-desktop";
  assistant.reads_files = assistant.reads_sessions = true;
  assistant.approved_on_device_name = "sam-phone";
  assistant.approved_at_millis = kSampleTime;
  assistant.expires_at_millis = kSampleTime + int64_t{90} * 24 * 3'600'000;
  assistant.can_take_back = true;
  return assistant;
}

Snapshot SampleAt(const char* state) {
  Snapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.here.emplace();
  sample.here->state_id = state;
  return sample;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview("assistants-" + name,
                     {Section::Account, {}, MakesSample<AssistantsScreen>(sample)});
  };
  Snapshot off = SampleAt(urnet::SidecarAssistantsOff);
  off.here->can_turn_on = true;
  add("off", off);
  Snapshot none = SampleAt(urnet::SidecarAssistantsCantServe);
  none.here->refusal_id = urnet::SidecarAssistantsRefusedDevice;
  add("cant-serve", none);
  Snapshot on = SampleAt(urnet::SidecarAssistantsTaking);
  on.here->address = "https://a-name-that-is-long.assistants.example/mcp";
  on.here->window_end_millis = kSampleTime;
  on.here->waiting_count = 2;
  on.here->can_turn_off = true;
  urnet::SidecarAssistantsComputer computer;
  computer.device_id = "d2";
  computer.address = "https://other.assistants.example/mcp";
  on.computers = std::vector<urnet::SidecarAssistantsComputer>{computer};
  Assistant blocked = SampleAssistant("a2", "An assistant whose name is long, by a company");
  blocked.can_take_back = false;
  blocked.blocked_id = urnet::SidecarStandingBlockedAdmin;
  on.assistants = std::vector<Assistant>{SampleAssistant("a1", "Helper"), blocked};
  add("taking", on);
  Snapshot asks = on;
  asks.review.emplace();
  asks.review->revision = "r1";
  asks.review->act_id = urnet::SidecarAssistantsActTurnOff;
  asks.review->assistant_count = 2;
  add("turn-off", asks);
}
#endif

}  // namespace

void AddAssistants(Areas& areas) {
  areas.AddScreen("assistants", MakesScreen<AssistantsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::settings
