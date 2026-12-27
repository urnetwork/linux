// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/HarnessesScreen.hpp"

#include <set>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarHarnessesSnapshot;
using Controller = urnet::SidecarHarnessesViewController;

// the design's small size: a list of this many has no search and no filters
constexpr int64_t kSmallCount = 12;
constexpr const char* kComputer = "computer-symbolic";
constexpr const char* kMachine = "network-server-symbolic";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string HarnessName(const urnet::SidecarHarnessRow& row) {
  return row.name.empty() ? std::string(T_("remote_harnesses_unnamed", "Unnamed device"))
                          : Shown(row.name);
}

// What the person may leave without an answer.
bool KeyShows(const urnet::SidecarHarnessKey& key) {
  return key.state == urnet::SidecarHarnessKeyReview ||
         key.state == urnet::SidecarHarnessKeySending;
}

}  // namespace

HarnessesScreen::HarnessesScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("bot_harnesses_title", "Harnesses"), std::move(link)),
      plans_(&PlansFor(link_, context)),
      rows_(ListWindow::Newest::Top, T_("remote_harnesses_devices", "Your other devices")),
      asked_(context.route.argument) {
  auto* here = head_.AddGroup();
  here_ = Gtk::make_managed<Row>(T_("bot_run_this_device", "This device"));
  here_->SetIcon(kComputer);
  here->Add(*here_);
  key_ = Gtk::make_managed<Row>(T_("bot_harnesses_key_review", "Review SSH key"));
  here->Add(*key_);

  head_.AddTitle(T_("remote_harnesses_devices", "Your other devices"));
  search_ = MakeSearch(
      T_("bot_harnesses_search", "Search harnesses and sessions"), [this](const std::string& query) {
        query_ = query;
        Act([filter = filter_, query](const Controller& c) { c.search(filter, query); });
      });
  search_->set_visible(false);
  head_.AddBlock(*search_);
  counts_ = Gtk::make_managed<Filters>(
      T_("bot_harnesses_title", "Harnesses"), [this](const std::string& id) {
        Act([filter = id == filter_ ? std::string() : id, query = query_](const Controller& c) {
          c.search(filter, query);
        });
      });
  counts_->set_visible(false);
  head_.AddBlock(*counts_);
  head_.AddCard(denied_);
  head_.AddCard(none_);
  hint_ =
      head_.AddNote(T_("remote_harnesses_join_hint", "Open Sessions to join an active session."));
  hint_->set_visible(false);
  head_.AddBlock(read_);
  head_.SetUnder(12);
  read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });

  rows_.failed = T_("remote_harnesses_failed", "Couldn’t load your other devices.");
  rows_.MakeCards([this](Row& row, const RowT& value) { DrawRow(row, value); });
  rows_.SetHead(head_);
  rows_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  rows_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  rows_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
  SetBody(rows_);

  HoldHarness();
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openHarnessesViewController(api);
  });
  plansChanged_ = plans_->signal_changed().connect([this] { ShowCreate(plans_->snapshot()); });
  ShowCreate(plans_->snapshot());
}

HarnessesScreen::~HarnessesScreen() { plansChanged_.disconnect(); }

void HarnessesScreen::Draw(const Snapshot* snapshot) {
  if (snapshot) rows_.Show(*snapshot);
  // the harness that the page was opened at, once it is listed
  if (!asked_.empty() && rows_.Find(asked_)) open_ = std::exchange(asked_, {});
  const bool content =
      snapshot && snapshot->read && snapshot->read->state == urnet::SidecarReadContent;
  DrawHere(snapshot);

  const int64_t count = content ? snapshot->device_count + snapshot->enclave_count : 0;
  const bool large = count > kSmallCount;
  search_->set_visible(large || !query_.empty());
  counts_->set_visible(large);
  if (snapshot) filter_ = snapshot->filter;
  if (large) {
    const auto option = [](const char* id, const std::string& words, int64_t of) {
      return Option{id, JoinFacts({words, CountText(of)})};
    };
    counts_->Show(
        {option(urnet::SidecarHarnessFilterWorking, T_("bot_harnesses_working", "Working"),
                snapshot->working_count),
         option(urnet::SidecarHarnessFilterReady, T_("bot_harnesses_ready", "Ready"),
                snapshot->ready_count),
         option(urnet::SidecarHarnessFilterAway,
                T_("remote_harnesses_state_not_answering", "Not answering"), snapshot->away_count)},
        filter_.empty() ? std::set<std::string>{} : std::set<std::string>{filter_});
  }
  none_.Show(content && snapshot->no_match ? T_("bot_harnesses_no_match", "No matching harnesses.")
                                           : "");
  // said where the devices stand, and then no list is told as empty
  const std::string denied = snapshot ? DeniedWords(snapshot->devices_denied_by) : "";
  denied_.Show(denied);
  hint_->set_visible(content && snapshot->working_count > 0 && denied.empty());

  const bool refused =
      snapshot && snapshot->read && snapshot->read->error_id == urnet::SidecarHarnessErrorRefused;
  const std::string refusal = T_("remote_harnesses_refused",
                                 "Your other devices can’t be listed for this account right now.");
  read_.Show(ReadViewFor(
      snapshot,
      ReadWords{
          refused ? refusal
                  : T_("remote_harnesses_none", "None of your other devices is running ur."),
          T_("remote_harnesses_failed", "Couldn’t load your other devices."),
          refused ? refusal : T_("remote_harnesses_failed", "Couldn’t load your other devices."),
          refusal}));
  if (!denied.empty() && count == 0) read_.set_visible(false);
  DrawKey();
  DrawAgents();
}

// This device's harness, and the key it goes out with.
void HarnessesScreen::DrawHere(const Snapshot* snapshot) {
  const auto* here = snapshot && snapshot->here ? &*snapshot->here : nullptr;
  const bool open = here && here->status != urnet::SidecarHarnessNotOpen;
  here_->SetNote(open ? SessionsText(here->agent_count, here->status) : "");
  if (!here) {
    here_->SetValue("");
  } else if (here->status == urnet::SidecarHarnessWorking) {
    here_->SetStatus(Dot::Working, T_("bot_harnesses_working", "Working"));
  } else if (here->status == urnet::SidecarHarnessReady) {
    here_->SetStatus(Dot::Good, T_("bot_harnesses_ready", "Ready"));
  } else {
    here_->SetStatus(Dot::Offline, T_("bot_harnesses_not_ready", "Not ready"));
  }

  ssh_ = snapshot && snapshot->key ? *snapshot->key : urnet::SidecarHarnessKey{};
  key_->set_visible(snapshot != nullptr);
  key_->SetNote(ssh_.state == urnet::SidecarHarnessKeyRegistered
                    ? T_("bot_harnesses_key_registered", "SSH key registered")
                : ssh_.state == urnet::SidecarHarnessKeyFailed ? T_("bot_harnesses_key_failed",
                                                                    "The SSH key wasn’t "
                                                                    "registered. Try again.")
                                                               : "");
  key_->SetGo();
  key_->OnPress(
      open ? std::function<void()>([this] { Act([](const Controller& c) { c.reviewKey(); }); })
           : std::function<void()>());
  key_->SetBusy(ssh_.state == urnet::SidecarHarnessKeyReading ||
                ssh_.state == urnet::SidecarHarnessKeySending);
  key_->set_sensitive(open);
}

// One harness: its name, how many sessions are there, how it stands. A press opens them.
void HarnessesScreen::DrawRow(Row& row, const RowT& value) {
  const auto count = static_cast<int64_t>(ValuesOf(value.agents).size());
  row.SetIcon(value.kind == urnet::SidecarHarnessEnclave ? kMachine : kComputer);
  row.SetTitle(HarnessName(value));
  row.SetNoteLines(-1);
  SetTier(row, value.tier_id);
  const std::string facts =
      JoinFacts({SessionsText(count, value.status), DeniedWords(value.denied_by)});
  const std::string off = TierOffWords(value.tier_off);
  row.SetNote(facts + (facts.empty() || off.empty() ? "" : "\n") + off);
  if (value.status == urnet::SidecarHarnessWorking) {
    row.SetStatus(Dot::Working, T_("bot_harnesses_working", "Working"));
  } else if (value.status == urnet::SidecarHarnessReady) {
    row.SetStatus(Dot::Good, T_("remote_harnesses_state_reachable", "Reachable"));
  } else if (value.status == urnet::SidecarHarnessDenied) {
    row.SetStatus(Dot::Offline, T_("bot_run_denied", "Denied"));
  } else if (value.status == urnet::SidecarHarnessNotAnswering) {
    row.SetStatus(Dot::Offline, T_("remote_harnesses_state_not_answering", "Not answering"));
  } else if (value.status == urnet::SidecarHarnessStopped) {
    row.SetStatus(Dot::Idle, T_("bot_harnesses_not_ready", "Not ready"));
  } else {
    row.SetStatus(Dot::Idle, T_("remote_harnesses_state_unknown", "Status unknown"));
  }
  row.OnPress(count == 0 ? std::function<void()>() : [this, key = value.key] {
    open_ = key;
    DrawAgents();
  });
}

void HarnessesScreen::DrawAgentsLater() {
  Glib::signal_idle().connect_once([this, alive = alive()] {
    if (!alive.expired()) DrawAgents();
  });
}

// What runs on one harness. The names and models are other people's and models' text.
void HarnessesScreen::DrawAgents() {
  const RowT* harness = open_.empty() ? nullptr : rows_.Find(open_);
  if (!harness || ValuesOf(harness->agents).empty()) open_.clear();
  Keep(
      agentsSheet_, !open_.empty(),
      [&] {
        auto sheet = std::make_unique<LiveSheet>(*this, HarnessName(*harness), [this] {
          open_.clear();
          DrawAgentsLater();
        });
        agents_ = Gtk::make_managed<KeyedGroup>();
        sheet->column().append(*agents_);
        return sheet;
      },
      [&](LiveSheet&) {
        const auto& agents = ValuesOf(harness->agents);
        std::vector<std::string> keys;
        for (const auto& agent : agents) keys.push_back(agent.agent_id);
        agents_->Show(keys, [&](Row& row, size_t index) {
          const auto& agent = agents[index];
          row.SetTitle(Shown(agent.name.empty() ? agent.agent_id : agent.name));
          row.SetNoteLines(-1);
          row.SetNote(JoinFacts({NameOfModel(agent.model_name, agent.model),
                                 agent.agent_count > 1 ? AgentsText(agent.agent_count)
                                                       : std::string()}));
          // an agent that says nothing here has nothing to do
          const bool known = agent.status == urnet::SidecarHarnessAgentWorking ||
                             agent.status == urnet::SidecarHarnessAgentWaiting ||
                             agent.status == urnet::SidecarHarnessAgentBlocked ||
                             agent.status == urnet::SidecarHarnessAgentOffline;
          const std::string state = known ? agent.status : urnet::SidecarHarnessAgentIdle;
          // the session it has open, where this device may read it
          const bool opens = !agent.run_id.empty() && harness->denied_by.empty();
          row.SetStatus(AgentDot(state), AgentStateWords(state), opens);
          row.OnPress(
              opens ? std::function<void()>(
                          [this, session = RemoteSession{harness->key, agent.agent_id, agent.run_id,
                                                         harness->name, agent.name}] {
                            open_.clear();
                            DrawAgentsLater();
                            context().open(RemoteRoute(session));
                          })
                    : std::function<void()>());
        });
      });
}

// What is registered, whole, before the person agrees to exactly it.
void HarnessesScreen::DrawKey() {
  Keep(
      keySheet_, KeyShows(ssh_),
      [this] {
        auto sheet = std::make_unique<LiveSheet>(
            *this, T_("bot_harnesses_key_confirm", "Register SSH key"), [this] {
              if (ssh_.state != urnet::SidecarHarnessKeyReview) return;
              Act([review = ssh_.review](const Controller& c) { c.decideKey(review, false); });
            });
        auto* facts = Gtk::make_managed<Group>();
        facts->AddBlock(*MakeFacts({{T_("network", "Network"), Shown(ssh_.network_id)},
                                    {T_("device", "Device"), Shown(ssh_.device_id)},
                                    {T_("bot_harnesses_key_fingerprint", "SHA-256 fingerprint"),
                                     Shown(ssh_.fingerprint)}}));
        sheet->column().append(*facts);
        sheet->column().append(*MakeWords(T_("bot_harnesses_key_scope",
                                             "For outgoing connections to remote harnesses. "
                                             "Registration grants no access to other devices.")));
        // the review the sheet shows is the one that is agreed to
        sheet->SetFoot(
            {T_("bot_harnesses_key_confirm", "Register SSH key"), [this, review = ssh_.review] {
               Act([review](const Controller& c) { c.decideKey(review, true); });
             }});
        return sheet;
      },
      [this](LiveSheet& sheet) {
        SetButtonBusy(*sheet.primary(), ssh_.state == urnet::SidecarHarnessKeySending);
      });
}

// ---- a new one in the cloud (T3) -----------------------------------------------------------

// Where nothing can be bought there is no button.
void HarnessesScreen::ShowCreate(bool can) {
  if (!can) {
    ShowButton(std::nullopt);
    return;
  }
  ShowButton(Action{T_("bot_harnesses_create", "Create remote harness"),
                    [this] { plans_->OpenEnclave(false); }});
}

#ifdef UR_DEVELOPER_SHELL
void HarnessesScreen::ShowSample(const Sample& sample) {
  ShowsWithoutSidecar();
  if (sample.page) Draw(&*sample.page);
  open_ = sample.open;
  // over a window that is there
  signal_map().connect([this, plans = sample.plans] {
    Glib::signal_idle().connect_once([this, plans, alive = alive()] {
      if (alive.expired()) return;
      DrawAgents();
      if (!plans) return;
      const auto nothing = [](std::function<void(const PlanSheet::Controller&)>) {};
      sampleSheet_ = std::make_unique<PlanSheet>(
          *this, PlanSheet::Actions{nothing, [](const std::string&) {}, [] {}, [] {}});
      sampleSheet_->Show(*plans);
      sampleSheet_->present();
    });
  });
  ShowCreate(true);
}
#endif

}  // namespace urnw::sidecar::bot
