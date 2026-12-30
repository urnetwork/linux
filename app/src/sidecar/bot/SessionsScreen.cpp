// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/SessionsScreen.hpp"

#include <mutex>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/settings/HiddenTexts.hpp"
#include "sidecar/settings/RecordErase.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarSessionsSnapshot;
using Controller = urnet::SidecarSessionsViewController;

// under this a button at the foot takes a row's place, and stands in the bar
constexpr int kLowHeight = 480;
// what a row's button does, kept on the row
constexpr const char* kActs = "ur-bot-acts";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string DeviceName(const std::string& name, bool here) {
  if (!name.empty()) return Shown(name);
  return here ? T_("bot_run_this_device", "This device")
              : T_("bot_sessions_another_device", "Another device");
}

// When today, yesterday and the past week began on this machine's calendar.
struct Days {
  int64_t today = 0;
  int64_t yesterday = 0;
  int64_t week = 0;
};
Days DaysNow() {
  const auto now = Glib::DateTime::create_now_local();
  const auto today = Glib::DateTime::create_local(now.get_year(), now.get_month(),
                                                  now.get_day_of_month(), 0, 0, 0);
  const auto start = [&today](int daysAgo) { return today.add_days(-daysAgo).to_unix() * 1000; };
  // today and the six days before it
  return {start(0), start(1), start(6)};
}

}  // namespace

// What the controller is told as it starts, on the worker.
struct SessionsScreen::Told {
  std::mutex lock;
  std::string agent;  // whose session shows on T1
  std::string query;
};

SessionsScreen::SessionsScreen(const ScreenContext& context, BotLinkPtr link)
    : ControllerScreen(context, T_("bot_sessions_title", "Sessions")),
      link_(std::move(link)),
      told_(std::make_shared<Told>()),
      rows_(ListWindow::Newest::Top, T_("bot_sessions_title", "Sessions")) {
  EnsureBotCss();
  told_->agent = link_->agentId();
  told_->query = route().argument;

  search_ = MakeSearch(T_("bot_sessions_search_field", "Search sessions"),
                       [this](const std::string& query) {
                         {
                           std::scoped_lock lock(told_->lock);
                           told_->query = query;
                         }
                         Act([query](const Controller& c) { c.setQuery(query); });
                       });
  search_->set_text(route().argument);
  // Enter looks again, at once
  search_->signal_activate().connect([this] { Act([](const Controller& c) { c.search(); }); });
  search_->set_visible(false);
  head_.AddBlock(*search_);
  devices_ = Gtk::make_managed<Filters>(
      T_("bot_sessions_title", "Sessions"), [this](const std::string& id) {
        const std::string device = id == device_ ? "" : id;
        Act([device](const Controller& c) { c.setDevice(device); });
      });
  devices_->set_visible(false);
  head_.AddBlock(*devices_);
  head_.AddCard(denied_);
  head_.AddCard(line_);
  hidden_ = Gtk::make_managed<settings::HiddenTextsDoor>();
  head_.AddBlock(*hidden_);
  head_.AddBlock(read_);
  head_.SetUnder(12);
  read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });

  rows_.failed = T_("bot_sessions_list_failed", "Sessions couldn’t be read.");
  rows_.MakeCards([](Row&, const RowT&) {},
                  [this](const RowT& row) { return GroupName(row.period); });
  rows_.draw = [this](Gtk::Widget& card, const RowT& row, const std::string&) {
    DrawRow(card, row);
  };
  rows_.SetHead(head_);
  rows_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  rows_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  rows_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
  watched_.onSize = [this] {
    const bool low = get_height() < kLowHeight * TextScale();
    if (low == low_) return;
    low_ = low;
    DrawFoot();
  };
  SetBody(watched_);

  auto* over = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  over->set_margin_top(12);
  over->set_margin_bottom(8);
  for (Gtk::Label* line : {&holder_, &work_, &files_}) {
    line->add_css_class("ur-sc-detail");
    line->set_xalign(0);
    line->set_wrap(true);
    over->append(*line);
  }
  joinedPage_.append(*InColumn(*over));
  joined_.set_vexpand(true);
  joinedPage_.append(joined_);
  joined_.rows().onOlder = [this] { Act([](const Controller& c) { c.loadOlderJoined(); }); };
  joined_.rows().onNewer = [this] { Act([](const Controller& c) { c.loadNewerJoined(); }); };
  joined_.rows().onAtNewest = [this](bool at) {
    joined_.ShowNewest(!at);
    Act([at](const Controller& c) { c.setAtNewestJoined(at); });
  };
  prompt_.onDraft = [this](const std::string&) { DrawPrompt(); };
  prompt_.onSend = [this] {
    const std::string text = prompt_.text();
    sent_.Send(text);
    Act([text](const Controller& c) { c.sendToJoined(text); });
  };
  prompt_.onPage = [this](bool up) { joined_.rows().ScrollPage(up); };

  // the rows and the switch read the bot's harness, which T1 holds open; without a T1
  // there is nobody else to
  if (!link_->run) {
    Hold<urnet::SidecarBotRunViewController, urnet::SidecarBotRunSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openBotRunViewController(api, "", false);
        },
        [](const urnet::SidecarBotRunSnapshot*) {});
  }
  Hold<settings::HiddenTextsController, settings::HiddenTextsSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openHiddenTextsViewController(api, "");
      },
      [this](const settings::HiddenTextsSnapshot* snapshot) {
        // that it couldn't be read is said on Other devices alone
        hidden_->Show(snapshot, false,
                      [this] { this->context().open(Route{settings::kHiddenTexts}); });
      });
  Open([](const urnet::Sidecar& sidecar,
          const urnet::Api& api) { return sidecar.openSessionsViewController(api); },
       [told = told_](const Controller& controller) {
         const Days days = DaysNow();
         controller.setDays(days.today, days.yesterday, days.week);
         std::scoped_lock lock(told->lock);
         controller.setCurrentAgent(told->agent);
         if (!told->query.empty()) controller.setQuery(told->query);
       });
  connections_.push_back(signal_map().connect([this] {
    const std::string agent = link_->agentId();
    {
      std::scoped_lock lock(told_->lock);
      told_->agent = agent;
    }
    Act([agent](const Controller& c) { c.setCurrentAgent(agent); });
    // back from the picker, where the switch still waits for its model
    if (switchSheet_) switchSheet_->present();
  }));
  // the rows' times, and at midnight the days they stand under
  connections_.push_back(Glib::signal_timeout().connect_seconds(
      [this] {
        if (get_mapped()) {
          TellDays();
          rows_.RedrawRows();
        }
        return true;
      },
      60));
}

SessionsScreen::~SessionsScreen() {
  for (sigc::connection& connection : connections_) connection.disconnect();
}

void SessionsScreen::TellDays() {
  const Days days = DaysNow();
  Act([days](const Controller& c) { c.setDays(days.today, days.yesterday, days.week); });
}

// T1 is told, and shows.
void SessionsScreen::OpenRun(std::function<void(BotLink::Run&)> ask) {
  link_->Ask(std::move(ask));
  context().follow(Section::Bot, {});
}

Glib::ustring SessionsScreen::GroupName(const std::string& period) const {
  std::string name;
  if (period == "today") name = T_("burner_today", "Today");
  if (period == "yesterday") name = T_("burner_yesterday", "Yesterday");
  if (period == "past_week") name = T_("burner_search_past_week", "Past week");
  if (period == "earlier") name = T_("bot_sessions_earlier", "Earlier");
  if (name.empty()) return {};
  const auto count = groups_.find(period);
  return count == groups_.end() ? Glib::ustring(name)
                                : Glib::ustring(Format(T_("bot_sessions_group_count", "{0} ({1})"),
                                                       name, CountText(count->second)));
}

void SessionsScreen::Draw(const Snapshot* snapshot) {
  if (snapshot) {
    std::string shown;
    groups_.clear();
    for (const auto& group : ValuesOf(snapshot->groups)) {
      groups_[group.period] = group.count;
      shown += group.period + " " + std::to_string(group.count) + "\n";
    }
    const bool denies = snapshot->join_denied_by != joinDeniedBy_;
    joinDeniedBy_ = snapshot->join_denied_by;
    denied_.Show(DeniedWords(joinDeniedBy_));
    rows_.Show(*snapshot);
    if (denies) rows_.RedrawRows();
    if (shown != groupsShown_) {
      groupsShown_ = shown;
      rows_.NameGroups();
    }
    DrawFilters(*snapshot);
    DrawSearch(*snapshot);
  }
  const std::string unavailable = SessionErrorWords(
      snapshot && snapshot->read ? snapshot->read->error_id : "",
      T_("bot_sessions_history_unavailable", "Session history is unavailable on this device."));
  read_.Show(ReadViewFor(
      snapshot, ReadWords{T_("bot_sessions_empty",
                             "No sessions yet. Start a new one on this "
                             "device."),
                          T_("bot_sessions_list_failed", "Sessions couldn’t be read."), unavailable,
                          T_("bot_sessions_refused", "Session history access was refused.")}));
  ready_ = snapshot != nullptr;
  DrawJoined(snapshot);
  DrawFoot();
  DrawSwitch(snapshot);
  if (snapshot && !snapshot->open_agent_id.empty()) {
    Act([](const Controller& c) { c.openTaken(); });
    OpenRun([agent = snapshot->open_agent_id](BotLink::Run& run) { run.ShowAgent(agent); });
  }
}

// ---- the list --------------------------------------------------------------------------

void SessionsScreen::DrawFilters(const Snapshot& snapshot) {
  search_->set_visible(snapshot.session_count > 0 || !snapshot.query.empty());
  devices_->set_visible(snapshot.can_filter);
  if (!snapshot.can_filter) return;
  device_ = snapshot.device_id;
  std::vector<Option> options;
  for (const auto& device : ValuesOf(snapshot.devices)) {
    options.push_back({device.device_id,
                       JoinFacts({DeviceName(device.name, device.here), CountText(device.count)})});
  }
  devices_->Show(options,
                 device_.empty() ? std::set<std::string>{} : std::set<std::string>{device_});
}

// What the search came to, where its rows alone don't say it.
void SessionsScreen::DrawSearch(const Snapshot& snapshot) {
  const bool none = !snapshot.list || snapshot.list->total_count == 0;
  std::string words;
  if (snapshot.search == urnet::SidecarSessionSearchFailed)
    words = T_("bot_sessions_failed",
               "Could not search "
               "session history.");
  if (snapshot.search == urnet::SidecarSessionSearchUnavailable) {
    words =
        T_("bot_sessions_history_unavailable", "Session history is unavailable on this device.");
  }
  if (snapshot.search == urnet::SidecarSessionSearchPartial)
    words = T_("bot_sessions_partial",
               "Some session history "
               "could not be searched.");
  if (snapshot.search == urnet::SidecarSessionSearchComplete && none && !snapshot.query.empty()) {
    words = T_("bot_sessions_no_matches", "No matching sessions on this device.");
  }
  if (snapshot.can_retry_search) {
    line_.Show(words, Action{T_("retry", "Retry"),
                             [this] { Act([](const Controller& c) { c.search(); }); }});
  } else {
    line_.Show(words, Action{T_("clear", "Clear"), [this] { search_->set_text(""); }});
  }
}

// One session: its name, who has it in use or where it last ran, when, and the one
// thing to do with it, which a press anywhere on the row does. Under it are the files
// that a search found named in it, by their exact paths.
void SessionsScreen::DrawRow(Gtk::Widget& card, const RowT& value) {
  auto& group = static_cast<Group&>(card);
  auto& row = static_cast<Row&>(*group.get_first_child());
  while (Gtk::Widget* file = row.get_next_sibling()) group.remove(*file);

  row.SetTitle(SessionName(value.label, value.key));
  // the current one is in use here, which that word says already
  std::string where =
      value.current ? "" : DeviceName(value.here ? "" : value.device_name, value.here);
  if (!value.current && !value.holder_device_id.empty()) {
    where = Format(T_("bot_sessions_join_holder", "In use on {}"),
                   InSentence(DeviceName(value.holder_name, false)));
  } else if (!value.current && value.in_use_here) {
    where = T_("bot_sessions_in_use_here", "In use on this device");
  }
  // why it can't be joined stands over the list, and to ask again changes nothing
  const bool denied = !value.holder_device_id.empty() && !joinDeniedBy_.empty();
  const bool unknown = value.action == urnet::SidecarSessionActionUnavailable && !denied;
  row.SetNoteLines(-1);
  std::string note = JoinFacts(
      {AgoText(value.last_millis), value.current ? T_("bot_sessions_current", "Current") : "",
       unknown ? T_("remote_harnesses_state_unknown", "Status unknown") : "", where,
       value.not_checked ? T_("sessions_not_checked", "Not checked") : "",
       // how full its context is shows only once it is a reason to compact
       value.context_near_full ? Format(T_("bot_sessions_context_used", "{} of its context used"),
                                        PercentText(value.context_percent))
                               : ""});
  if (value.cut_off) {
    if (!note.empty()) note += "\n";
    note += T_("bot_session_cut_off", "This stopped when the app closed.");
  }
  row.SetNote(note);

  std::function<void()> press;
  std::string act;
  if (value.action == "compact") {
    act = T_("bot_run_compact", "Compact");
    press = [this] { OpenRun([](BotLink::Run& run) { run.OpenCompact(); }); };
  } else if (value.action == "join" || value.action == "open" || value.action == "switch") {
    act = value.action == "join" ? T_("bot_sessions_join", "Join")
                                 : T_("bot_sessions_switch", "Switch");
    press = [this, key = value.key, version = value.version] {
      Act([key, version](const Controller& c) { c.choose(key, version); });
    };
  } else if (unknown) {
    act = T_("retry", "Retry");
    press = [this] { Act([](const Controller& c) { c.retry(); }); };
  }
  if (act.empty()) g_object_set_data(G_OBJECT(row.gobj()), kActs, nullptr);
  if (value.action == "working") {
    row.SetStatus(Dot::Working, T_("bot_harnesses_working", "Working"));
  } else if (!act.empty()) {
    // made anew only where it does something else, so the focus stays on it
    const std::string does = act + "\n" + value.key + "\n" + std::to_string(value.version);
    const auto* held = static_cast<const char*>(g_object_get_data(G_OBJECT(row.gobj()), kActs));
    if (!held || does != held) row.SetAction({act, press});
    g_object_set_data_full(G_OBJECT(row.gobj()), kActs, g_strdup(does.c_str()), g_free);
  } else {
    row.SetValue("");
  }
  row.OnPress(press);
  row.SetMore(value.key, {{T_("record_erase_menu", "Erase…"), [this, key = value.key] {
                             context().open(settings::RecordEraseSessionRoute(key));
                           }}});
  row.SetSelected(join_ && join_->key == value.key);

  for (const auto& file : ValuesOf(value.files)) {
    const size_t slash = file.path.find_last_of('/');
    auto* named = Gtk::make_managed<Row>(
        Shown(slash == std::string::npos ? file.path : file.path.substr(slash + 1)));
    named->SetNoteLines(-1);
    named->SetNote(Shown(file.path));
    named->SetGo();
    named->OnPress([this, file] { context().open(FileRoute(file.agent_id, file.path)); });
    group.Add(*named);
  }
}

// The page's one button: at the foot, and in a window too low for it as words in the
// bar. A joined session has its composer there, and Leave in the bar.
void SessionsScreen::DrawFoot() {
  const bool live = join_ && join_->state == urnet::SidecarSessionJoinLive;
  const std::string id = live ? "prompt" : join_ ? "joined" : !ready_ ? "" : low_ ? "bar" : "foot";
  if (id == footId_) return;
  footId_ = id;
  const Action start{T_("bot_run_new_session", "New session"),
                     [this] { OpenRun([](BotLink::Run& run) { run.NewSession(); }); }};
  SetFoot(nullptr);
  SetBarAction(nullptr);
  if (id == "prompt") SetFoot(&prompt_);
  if (id == "prompt" || id == "joined") {
    SetBarAction(MakeButton(ButtonKind::Text, {T_("bot_sessions_leave", "Leave"), [this] {
                                                 Act([](const Controller& c) { c.leaveJoined(); });
                                               }}));
  }
  if (id == "bar") SetBarAction(MakeButton(ButtonKind::Text, start));
  if (id == "foot") {
    auto* button = MakeButton(ButtonKind::Primary, start);
    button->set_hexpand(true);
    SetFoot(button);
  }
}

// ---- a joined session --------------------------------------------------------------------

void SessionsScreen::DrawJoined(const Snapshot* snapshot) {
  const std::string before = join_ ? join_->key : "";
  join_ = snapshot ? snapshot->join : std::nullopt;
  if (!join_) {
    if (before.empty()) return;
    PasswordRefused(false);
    joined_.Empty();
    prompt_.SetText("");
    CloseInner();
    return;
  }
  const std::string name = SessionName(join_->label, join_->key);
  if (before != join_->key) {
    if (!before.empty()) joined_.Empty();
    prompt_.SetText("");
    sent_.Begin(join_->sent_count);
  }
  if (snapshot->join_list) {
    joined_.rows().ShowRows(*snapshot->join_list, snapshot->join_rows);
    joined_.rows().ShowTexts(snapshot->join_texts);
  }
  SetWords(holder_, Format(T_("bot_sessions_join_holder", "In use on {}"),
                           InSentence(DeviceName(join_->device_name, false))));
  // its agent and its plan are on that device, and whether there is one isn't known here
  const std::string on = InSentence(Shown(join_->device_name));
  SetWords(work_, on.empty() ? T_("bot_work_on_other_device",
                                  "Any plan for this session is on another device.")
                             : Format(T_("bot_work_on_device",
                                         "Any plan for this session is on {}."),
                                      on));
  work_.set_visible(join_->state == urnet::SidecarSessionJoinLive);
  SetWords(files_, on.empty() ? T_("bot_session_files_elsewhere_unnamed",
                                   "The files of this session are on the other device. Open "
                                   "them there.")
                              : Format(T_("bot_session_files_elsewhere",
                                          "The files of this session are on {}. Open them there."),
                                       on));
  files_.set_visible(join_->files_elsewhere);
  ReadView view;  // on its way
  const std::string ended = T_("bot_agents_live_unavailable", "Live updates stopped");
  if (join_->state == urnet::SidecarSessionJoinLive) view.body = ReadBody::Content;
  if (join_->state == urnet::SidecarSessionJoinEnded) {
    view.body = ReadBody::Message;
    const std::string denied = DeniedWords(join_->error_id, join_->device_name);
    view.message = denied.empty() ? ended : denied;
  }
  joined_.ShowRead(view, {});
  PasswordRefused(join_->state == urnet::SidecarSessionJoinEnded &&
                  join_->error_id == urnet::SidecarUnlockNotInstalled);
  joined_.ShowNote(join_->state == urnet::SidecarSessionJoinLive ? T_("bot_sessions_join_scope",
                                                                      "Watch messages and "
                                                                      "send prompts. If the "
                                                                      "session is busy, your "
                                                                      "prompt waits.")
                                                                 : "");
  // the draft goes once its prompt arrived, and stays where it didn't, or where the
  // person typed on
  if (sent_.Empties(join_->sent_count, prompt_.text())) prompt_.SetText("");
  OpenInner(
      join_->key, name, [this] { Act([](const Controller& c) { c.leaveJoined(); }); },
      &joinedPage_);
  DrawPrompt();
}

void SessionsScreen::DrawPrompt() {
  if (!join_) return;
  const std::string draft = prompt_.text();
  const bool blank = draft.find_first_not_of(" \t\r\n") == std::string::npos;
  prompt_.Show({Format(T_("bot_run_reply_to", "Reply to {}"),
                       InSentence(SessionName(join_->label, join_->key))),
                "", !blank && !join_->sending, join_->sending});
}

// ---- going on with one here ----------------------------------------------------------------

void SessionsScreen::DrawSwitch(const Snapshot* snapshot) {
  if (!snapshot || !snapshot->switching) {
    switchSheet_.reset();
    return;
  }
  const bool opens = !switchSheet_;
  if (opens) {
    SwitchSheet::Actions actions;
    actions.chooseModel = [this] {
      // the picker shows in the page's place, and the switch waits for it
      link_->takesModel = [this, alive = alive()](const std::string& model) {
        if (alive.expired()) return;
        Act([model](const Controller& c) { c.chooseModel(model); });
      };
      switchSheet_->Finish();
      context().open(ModelChoiceRoute());
    };
    actions.confirm = [this](int64_t plan) {
      Act([plan](const Controller& c) { c.confirmSwitch(plan); });
    };
    actions.fromLastChecked = [this] {
      Act([](const Controller& c) { c.planFromLastChecked(); });
    };
    switchSheet_ = std::make_unique<SwitchSheet>(
        *this, *snapshot->switching, std::move(actions),
        [this] { Act([](const Controller& c) { c.dismissSwitch(); }); });
  }
  switchSheet_->Show(*snapshot->switching);
  if (opens) switchSheet_->present();
}

}  // namespace urnw::sidecar::bot
