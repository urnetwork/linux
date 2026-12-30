// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunScreen.hpp"

#include <adwaita.h>

#include <algorithm>
#include <functional>
#include <mutex>
#include <optional>
#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/CalendarOffers.hpp"
#include "sidecar/bot/SentDraft.hpp"
#include "sidecar/settings/RecordErase.hpp"
#include "sidecar/settings/Settings.hpp"
#include "sidecar/settings/ToConfirm.hpp"
#include "sidecar/storage/Storage.hpp"

namespace urnw::sidecar::bot {
namespace {

// Room counts by the text's size too: at twice the size a page is half as large. Under
// this one the head, the deadline and the composer leave no room to read,
constexpr int kLowHeight = 480;
// and under this one a card and its actions don't.
constexpr int kShortHeight = 640;
constexpr int kWideWidth = 600;
// on less, one line for all of the head leaves the session's name two letters
constexpr int kOneLineHead = 360;
// where the agents' feed stands beside the run, and what it takes there
constexpr int kFeedFrom = 840;
constexpr int kFeedWidth = 340;
// what waits: its own margins, and of what stands under a card there its edge
constexpr int kWaitingTop = 4;
constexpr int kWaitingBottom = 12;
constexpr int kMoreInView = 20;

// A part goes into another place, and the keyboard's focus stays in it.
template <typename Move>
void KeepFocus(Gtk::Widget& part, const Move& move) {
  auto* root = dynamic_cast<Gtk::Window*>(part.get_root());
  Gtk::Widget* focus = root ? root->get_focus() : nullptr;
  if (focus && focus != &part && !focus->is_ancestor(part)) focus = nullptr;
  move();
  if (focus) focus->grab_focus();
}

void MoveTo(Gtk::Box& place, Gtk::Widget& part) {
  auto* before = dynamic_cast<Gtk::Box*>(part.get_parent());
  if (before == &place) return;
  KeepFocus(part, [&] {
    if (before) before->remove(part);
    place.append(part);
  });
}

const urnet::SidecarRunCard* CardOf(const urnet::SidecarRunDeadlineSnapshot* snapshot) {
  return snapshot && snapshot->card ? &*snapshot->card : nullptr;
}

template <typename Snapshot>
bool HasContent(const std::optional<Snapshot>& snapshot) {
  return snapshot && snapshot->read && snapshot->read->state == urnet::SidecarReadContent;
}

// The enclaves whose making was cut off, from the network's own record. Its controller reads
// again only when it is asked.
class CloudsLeft {
 public:
  using Controller = urnet::SidecarCloudUnfinishedViewController;
  using Snapshot = urnet::SidecarCloudUnfinishedSnapshot;

  CloudsLeft() = default;
  explicit CloudsLeft(Controller controller) : controller_(std::move(controller)) {}

  explicit operator bool() const { return static_cast<bool>(controller_); }
  auto addListener(std::function<void()> changed) const {
    return controller_.addListener(std::move(changed));
  }
  // each time the page shows: the machines' page may have deleted one since
  void start() const {
    controller_.start();
    controller_.refresh();
  }
  void stop() const { controller_.stop(); }
  void close() const { controller_.close(); }
  std::optional<Snapshot> getSnapshot() const { return controller_.getSnapshot(); }

 private:
  Controller controller_;
};

}  // namespace

// ---- the run -----------------------------------------------------------------------------

// What a controller is told as it starts, on the worker: which session it follows, and
// what the person had typed before another sidecar was attached.
struct RunScreen::Told {
  void SetAgent(const std::string& agent) {
    std::scoped_lock lock(lock_);
    agent_ = agent;
  }
  void SetDraft(const std::string& draft) {
    std::scoped_lock lock(lock_);
    draft_ = draft;
  }
  std::string agent() {
    std::scoped_lock lock(lock_);
    return agent_;
  }
  std::string draft() {
    std::scoped_lock lock(lock_);
    return draft_;
  }

 private:
  std::mutex lock_;
  std::string agent_;
  std::string draft_;
};

RunScreen::RunScreen(const ScreenContext& context, BotLinkPtr link)
    : Screen(context, T_("tab_bot", "Bot")),
      link_(std::move(link)),
      told_(std::make_shared<Told>()),
      files_(context.host.loops()) {
  EnsureBotCss();
  MakeParts();
  HoldAll();
  link_->run = this;
  if (const auto ask = std::exchange(link_->ask, {})) ask(*this);
}

RunScreen::~RunScreen() {
  if (link_->run == this) link_->run = nullptr;
  if (feed_) link_->writeTo = {};
  for (sigc::connection& connection : connections_) connection.disconnect();
}

void RunScreen::MakeParts() {
  const auto open = [this](const char* screen) {
    return [this, screen] { context().open({screen}); };
  };
  head_ = std::make_unique<RunHead>(
      HeadRoutes{open("T9"), open("T2"), open("T4"),
                 [this] { this->context().open(PersonalPlansRoute()); }, open("T5"), open("T7"), open("T35"),
                 open("T85")});

  links_->link = [](const std::string& url) {
    // a page of the web alone, in the person's own browser
    if (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0) ext_launch::OpenUri(url);
  };
  links_->output = [this](const std::string& key) {
    ActThread([key](const auto& c) { c.readOutput(key, 0); });
  };
  links_->leftOpen = [this](const std::string& item) {
    context().open(LeftOpenWorkRoute(run_, agent_, item));
  };
  links_->redact = [this]() -> std::function<void(const Glib::ustring&)> {
    if (!secrets_ || !secrets_->canRedact()) return {};
    return [this](const Glib::ustring& selected) { secrets_->Preview(selected); };
  };
  links_->erase = [this](const std::string& run, const std::string& entries) {
    this->context().open(settings::RecordEraseMessageRoute(run, entries));
  };
  links_->plan = [this] { context().open(PlanRoute(agent_, run_)); };
  links_->model = open("T4");
  links_->job = [this](const std::string& id) {
    return ThreadLinks::Job{bot_ && IsStoppingJob(bot_->acts, id), [this, id] {
                              ActRun([id](const auto& c) { c.stopJob(id); });
                            }};
  };
  links_->files = [this](const std::string& text, std::function<void()> came) {
    return files_.Of(text, agent_, std::move(came));
  };
  links_->openFile = [this](const std::string& path) { context().open(FileRoute(agent_, path)); };
  links_->calendars = [this] {
    context().follow(Section::Account, {Route{"settings"}, Route{"calendars"}});
  };
  links_->offers = [&host = context().host](const std::string& offer) -> Gtk::Widget* {
    return Gtk::make_managed<CalendarOffers>(host, offer);
  };
  links_->call = [this](const std::string& callId) -> std::function<bool()> {
    if (callId.empty() || !list_) return {};
    const auto* row = list_->rows().FindIf([&callId](const urnet::SidecarThreadRow& held) {
      return held.tool && held.tool->call_id == callId;
    });
    if (!row) return {};
    return [this, key = row->key] { return list_->rows().GoTo(key); };
  };
  links_->disclosure = [this](const std::string& id) -> std::optional<std::string> {
    const auto* requests = Of(requests_);
    if (!requests) return std::nullopt;
    for (const auto& line : ValuesOf(requests->disclosures)) {
      if (line.id == id) return line.summary;
    }
    return std::nullopt;
  };
  links_->readDisclosure = [this](const std::string& id) {
    ActRequests([id](const auto& c) { c.readDisclosure(id); });
  };

  DeadlineActions due;
  due.open = [this] {
    detailsOpen_ = true;
    DrawSheets();
  };
  due.review = [this](const std::string& run, int64_t revision) {
    ActDue([=](const auto& c) { c.review(run, revision); });
  };
  due.extend = [this](const std::string& run, int64_t revision, int64_t minutes) {
    ActDue([=](const auto& c) { c.extend(run, revision, minutes); });
  };
  due.stop = [this](const std::string& run, int64_t revision) {
    ActDue([=](const auto& c) { c.stopRun(run, revision); });
  };
  due.change = [this](const urnet::SidecarRunCard& card) {
    changing_ = card;
    DrawSheets();
  };
  due.removeDue = [this](const std::string& run, int64_t revision) {
    ActDue([=](const auto& c) { c.removeDue(run, revision); });
  };
  due.moveStep = [this](const std::string& run, int64_t revision, const std::string& step,
                        const std::string& before) {
    ActDue([=](const auto& c) { c.moveStep(run, revision, step, before); });
  };
  due.moveBack = [this](const std::string& run, int64_t revision, const std::string& step) {
    ActDue([=](const auto& c) { c.moveBack(run, revision, step); });
  };
  dueActions_ = due;

  work_ = Gtk::make_managed<WorkLine>([this] { context().open(PlanRoute(agent_, run_)); });
  due_ = std::make_unique<DeadlineCard>(due);
  over_.append(head_->under());
  enclave_ = Gtk::make_managed<storage::EnclaveCard>(storage::EnclaveCard::Acts{
      [this](std::function<void(const storage::EnclaveController&)> act) {
        if (enclaveHolder_) enclaveHolder_->Act(std::move(act));
      },
      [this] { return CanAskPassword(); },
      [this](const std::string& machine) { context().open(CloudMachinesRoute(machine)); },
      [this] {
        context().follow(Section::Account, {Route{"ST3"}, Route{"ST7", storage::kMoveToDevice}});
      }});
  over_.append(*enclave_);
  over_.append(unfinished_);
  // while no model, or none elsewhere, answers until the person confirmed their settings
  over_.append(*Gtk::make_managed<settings::ToConfirmRow>(context(), true));
  suggestion_ = Gtk::make_managed<FirstSuggestion>(context(), link_,
                                                   urnet::SidecarComputeSuggestionBot, open("T4"));
  over_.append(*suggestion_);
  over_.append(*work_);
  over_.append(*due_);
  over_.set_margin_top(4);
  over_.set_margin_bottom(8);
  overPlace_.append(over_);
  body_.append(*(overColumn_ = InColumn(overPlace_)));

  list_ = Gtk::make_managed<ThreadList>(links_);
  NoModelView::Acts ways;
  ways.models = [this] { this->context().open({"T4"}); };
  ways.plans = [this] { this->context().open(PersonalPlansRoute()); };
  ways.computers = [this] { this->context().open({"T2"}); };
  noModel_ = Gtk::make_managed<NoModelView>(std::move(ways));
  list_->AddOver(*noModel_);
  list_->set_vexpand(true);
  list_->rows().onOlder = [this] { ActThread([](const auto& c) { c.loadOlder(); }); };
  list_->rows().onNewer = [this] { ActThread([](const auto& c) { c.loadNewer(); }); };
  list_->rows().onAtNewest = [this](bool at) {
    list_->ShowNewest(!at);
    ActThread([at](const auto& c) { c.setAtNewest(at); });
  };
  page_ = std::make_unique<ThreadPage>(*list_);
  body_.append(*page_);

  CardActions act;
  act.decide = [this](const std::string& key, int64_t version, bool approve) {
    if (approvalsHolder_) {
      approvalsHolder_->Act([=](const urnet::SidecarAgentApprovalsViewController& c) {
        c.decide(key, version, approve ? "approve" : "deny");
      });
    }
  };
  act.canAskPassword = [this] { return CanAskPassword(); };
  act.sendDelivery = [this](const std::string& key, int64_t revision) {
    if (deliveriesHolder_) {
      deliveriesHolder_->Act(
          [=](const urnet::SidecarDeliveriesViewController& c) { c.send(key, revision); });
    }
  };
  act.refuseDelivery = [this](const std::string& key, int64_t revision) {
    if (deliveriesHolder_) {
      deliveriesHolder_->Act(
          [=](const urnet::SidecarDeliveriesViewController& c) { c.refuse(key, revision); });
    }
  };
  act.showDelivery = [this](const std::string& text) {
    delivery_ = text;
    DrawSheets();
  };
  act.choose = [this](const std::string& key, const std::string& option) {
    ActRequests([=](const auto& c) { c.choose(key, option); });
  };
  act.confirm = [this](const std::string& key, bool confirmed) {
    ActRequests([=](const auto& c) { c.confirm(key, confirmed); });
  };
  act.setText = [this](const std::string& key, const std::string& text) {
    ActRequests([=](const auto& c) { c.setText(key, text); });
  };
  act.sendText = [this](const std::string& key) {
    ActRequests([=](const auto& c) { c.sendText(key); });
  };
  act.cancel = [this](const std::string& key) {
    ActRequests([=](const auto& c) { c.cancel(key); });
  };
  act.seeTiers = [this](const std::string&) {
    tiersLeft_.clear();
    DrawSheets();
  };
  act.readNotice = [this](const std::string& key) {
    noticeKey_ = key;
    DrawSheets();
  };
  act.openKey = [this](const std::string& key) { context().open(ProviderKeyRoute(key)); };
  act.openService = [this](const urnet::SidecarRunRequestService& asked) {
    context().open(
        settings::ConnectAskedRoute(asked.service_id, asked.feature_ids, asked.connection));
  };
  act.addCredit = [this] { context().open({"T7"}); };
  act.openToConfirm = [this] { context().open({settings::kToConfirm}); };
  act.setAlwaysWait = [this](const std::string& plan, bool wait) {
    ActRequests([=](const auto& c) { c.setAlwaysWait(plan, wait); });
  };
  act.choosePart = [this](const std::string& key, int64_t part, int64_t option, bool chosen) {
    ActQuestions([=](const auto& c) { c.choose(key, part, option, chosen); });
  };
  act.setOther = [this](const std::string& key, int64_t part, bool chosen,
                        const std::string& text) {
    ActQuestions([=](const auto& c) { c.setOther(key, part, chosen, text); });
  };
  act.sendAnswer = [this](const std::string& key) {
    ActQuestions([=](const auto& c) { c.send(key); });
  };
  act.sendRecommended = [this](const std::string& key) {
    ActQuestions([=](const auto& c) { c.sendRecommended(key); });
  };
  cards_ = Gtk::make_managed<RunCards>(act);
  waiting_.append(*cards_);
  stopAsking_ = Gtk::make_managed<StopAskingRow>(
      [this] { ActThread([](const auto& c) { c.stopAskingAway(); }); });
  waiting_.append(*stopAsking_);
  secrets_ = std::make_unique<RunSecrets>(*this, context());
  waiting_.append(*secrets_);
  secrets_->property_visible().signal_changed().connect([this] { Place(); });
  attached_ = Gtk::make_managed<AttachedCards>(*this, context());
  waiting_.append(*attached_);
  attached_->property_visible().signal_changed().connect([this] { Place(); });
  asks_ = Gtk::make_managed<RunCards>(std::move(act));
  waiting_.append(*asks_);
  // Fit gives them their height once the page has its own. With all they need until then,
  // the end of a long request would count as seen for the one frame it stood whole.
  for (CardStack* stack : std::initializer_list<CardStack*>{
           cards_, &secrets_->questions(), &attached_->asks(), asks_}) {
    stack->SetRoom(0);
  }
  waiting_.set_margin_top(kWaitingTop);
  waiting_.set_margin_bottom(kWaitingBottom);
  waitingRoom_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  waitingRoom_.set_propagate_natural_height(true);
  waitingPlace_.append(*InColumn(waiting_));
  waitingRoom_.set_child(waitingPlace_);
  waitingRoom_.set_visible(false);
  body_.append(waitingRoom_);
  watched_.onSize = [this] { SetForm(); };
  SetBody(watched_);

  RunFoot::Actions foot;
  foot.dismissNotice = [this] { ActRun([](const auto& c) { c.dismissNotice(); }); };
  foot.models = [this] { context().open({"T4"}); };
  foot.goOn = [this](const std::string& words) {
    ActRun([words](const auto& c) { c.goOn(words); });
  };
  foot.chooseLocalModel = [this](const std::string& model) {
    ActRun([model](const auto& c) { c.chooseLocalModel(model); });
  };
  foot.command = [this](const std::string& id) {
    ActRun([id](const auto& c) { c.runCommand(id); });
  };
  foot.queue = [this] { ActRun([](const auto& c) { c.queue(); }); };
  foot.stop = [this] { ActRun([](const auto& c) { c.stopTurn(); }); };
  foot.takeBack = [this](const std::string& id) {
    ActRun([id](const auto& c) { c.takeBack(id); });
  };
  foot_ = std::make_unique<RunFoot>(std::move(foot));
  foot_->composer().onDraft = [this](const std::string& text) {
    told_->SetDraft(text);
    ActRun([text](const auto& c) { c.setDraft(text); });
  };
  foot_->composer().onSend = [this] { ActRun([](const auto& c) { c.send(); }); };
  foot_->composer().onPage = [this](bool up) { page_->ScrollPage(up); };
}

template <typename Controller, typename Snapshot>
ControllerHolder<Controller, Snapshot>* RunScreen::HoldFollower(
    Controller (urnet::Sidecar::*open)(const urnet::Api&) const, std::optional<Snapshot>& into,
    void (RunScreen::*drawn)(), bool everyAgent) {
  return &Hold<Controller, Snapshot>(
      [open](const urnet::Sidecar& sidecar, const urnet::Api& api) { return (sidecar.*open)(api); },
      [this, &into, drawn](const Snapshot* snapshot) {
        into = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
        (this->*drawn)();
      },
      [told = told_, everyAgent](const Controller& controller) {
        // no session is every agent to it, whose requests are the agents' feed's to show
        const std::string agent = told->agent();
        if (!everyAgent || !agent.empty()) controller.setAgent(agent);
      });
}

void RunScreen::HoldAll() {
  // first: it opens the harness that the others read
  runHolder_ = &Hold<urnet::SidecarBotRunViewController, urnet::SidecarBotRunSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openBotRunViewController(api, "", false);
      },
      [this](const urnet::SidecarBotRunSnapshot* snapshot) { DrawRun(snapshot); },
      [told = told_](const urnet::SidecarBotRunViewController& controller) {
        const std::string draft = told->draft();
        if (!draft.empty()) controller.setDraft(draft);
      });
  dueHolder_ = HoldFollower(&urnet::Sidecar::openRunDeadlineViewController, deadline_,
                            &RunScreen::DrawDue, false);
  questionsHolder_ = HoldFollower(&urnet::Sidecar::openRunQuestionsViewController, questions_,
                                  &RunScreen::DrawCards, false);
  requestsHolder_ = HoldFollower(&urnet::Sidecar::openRunRequestsViewController, requests_,
                                 &RunScreen::DrawRequests, false);
  approvalsHolder_ = HoldFollower(&urnet::Sidecar::openAgentApprovalsViewController, approvals_,
                                  &RunScreen::DrawCards, true);
  deliveriesHolder_ =
      &Hold<urnet::SidecarDeliveriesViewController, urnet::SidecarDeliveriesSnapshot>(
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openDeliveriesViewController(api);
          },
          [this](const urnet::SidecarDeliveriesSnapshot* snapshot) {
            deliveries_ = snapshot ? std::optional(*snapshot) : std::nullopt;
            DrawCards();
          });
  Hold<urnet::SidecarLeftOpenViewController, urnet::SidecarLeftOpenSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openLeftOpenViewController(api);
      },
      [this](const urnet::SidecarLeftOpenSnapshot* snapshot) {
        leftOpen_ = snapshot ? std::optional(*snapshot) : std::nullopt;
        if (leftOpen_) leftOpen_->rows.reset();
        DrawHead();
      });
  Hold<CloudsLeft, urnet::SidecarCloudUnfinishedSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return CloudsLeft(sidecar.openCloudUnfinishedViewController(api));
      },
      [this](const urnet::SidecarCloudUnfinishedSnapshot* snapshot) {
        unfinishedCount_ = snapshot ? snapshot->unfinished_count : 0;
        DrawUnfinished();
      });
  enclaveHolder_ = &Hold<storage::EnclaveController, urnet::SidecarStorageEnclaveSnapshot>(
      storage::OpenEnclave, [this](const urnet::SidecarStorageEnclaveSnapshot* now) {
        enclaveNow_ = now ? std::optional(*now) : std::nullopt;
        DrawEnclave();
      });

  files_.SetHolder(&Hold<FileNames, FileNames::Snapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return FileNames(sidecar.openFileEditorViewController(api));
      },
      [this](const FileNames::Snapshot*) { files_.Clear(); }));

  threadHolder_ = std::make_unique<ThreadHolder>(
      context().host.loops(),
      [this](const ThreadHolder::SnapshotPtr& snapshot) { DrawThread(snapshot.get()); });
  planHolder_ = std::make_unique<PlanHolder>(
      context().host.loops(), [this](const PlanHolder::SnapshotPtr& snapshot) {
        plan_ = snapshot ? std::optional(*snapshot) : std::nullopt;
        work_->Show(plan_ && plan_->status ? &*plan_->status : nullptr);
        Fit();
      });
  const auto show = [this](bool shown) {
    threadHolder_->SetShown(shown);
    planHolder_->SetShown(shown);
  };
  show(get_mapped());
  sight_ = std::make_unique<InSight>(*this, show);
  // the controllers of the one before are closed, and what they showed goes with them
  connections_.push_back(context().host.signal_sidecar().connect([this] {
    bot_.reset();
    deadline_.reset();
    questions_.reset();
    requests_.reset();
    approvals_.reset();
    deliveries_.reset();
    leftOpen_.reset();
    unfinishedCount_ = 0;
    enclaveNow_.reset();
    runKnown_ = false;
    draftVersion_ = 0;
    detailsOpen_ = false;
    noticeKey_.clear();
    changing_.reset();
    delivery_.clear();
    SetSession("", "");
    secrets_->SetRun("", "");
    DrawAll();
  }));
  DrawAll();
}

template <typename Controller, typename Snapshot>
void RunScreen::Follow(ControllerHolder<Controller, Snapshot>* holder) {
  if (!holder) return;
  holder->Act([agent = agent_](const Controller& controller) { controller.setAgent(agent); });
}

std::string RunScreen::SessionName() const {
  return bot_ && bot_->session ? bot_->session->name : std::string();
}

// The run's controller shows another session: its transcript is another controller's,
// and the rest are told.
void RunScreen::SetSession(const std::string& agent, const std::string& run) {
  const bool another = agent != agent_;
  const bool anotherRun = another || run != run_;
  agent_ = agent;
  run_ = run;
  if (another) {
    told_->SetAgent(agent);
    Follow(dueHolder_);
    Follow(questionsHolder_);
    Follow(requestsHolder_);
    if (!agent.empty()) Follow(approvalsHolder_);
    thread_.reset();
    threadKnown_ = false;
    threadDigest_.clear();
    links_->unfolded.clear();
    files_.Clear();
    list_->Empty();
    detailsOpen_ = false;
    noticeKey_.clear();
    changing_.reset();
    delivery_.clear();
    const Attached attached = context().host.attached();
    if (agent.empty() || !attached.sidecar) {
      threadHolder_->Close();
    } else {
      threadHolder_->Open([attached, agent] {
        return attached.sidecar->openSessionThreadViewController(*attached.api, agent, "");
      });
    }
  }
  if (!anotherRun) return;
  plan_.reset();
  work_->Show(nullptr);
  const Attached attached = context().host.attached();
  if (agent.empty() || run.empty() || !attached.sidecar) {
    planHolder_->Close();
  } else {
    planHolder_->Open([attached, agent, run] {
      return attached.sidecar->openRunPlanViewController(*attached.api, agent, run);
    });
  }
}

// ---- what the Bot's other screens ask -------------------------------------------------

void RunScreen::ShowAgent(const std::string& agent) {
  ActRun([agent](const auto& c) { c.setAgent(agent); });
}
void RunScreen::NewSession() {
  ActRun([](const auto& c) { c.runCommand(urnet::SidecarBotCommandNew); });
  foot_->composer().FocusField();
}
void RunScreen::OpenCompact() {
  ActRun([](const auto& c) { c.openCompact(); });
}
void RunScreen::SetFallback(const std::string& model) {
  ActRun([model](const auto& c) { c.setFallback(model); });
}
void RunScreen::SetTask(const std::string& task) {
  ActRun([task](const auto& c) { c.setTask(task); });
}

void RunScreen::ActRun(std::function<void(const urnet::SidecarBotRunViewController&)> act) {
  if (runHolder_) runHolder_->Act(std::move(act));
}
void RunScreen::ActThread(
    std::function<void(const urnet::SidecarSessionThreadViewController&)> act) {
  if (threadHolder_) threadHolder_->Act(std::move(act));
}
void RunScreen::ActDue(std::function<void(const urnet::SidecarRunDeadlineViewController&)> act) {
  if (dueHolder_) dueHolder_->Act(std::move(act));
}
void RunScreen::ActRequests(
    std::function<void(const urnet::SidecarRunRequestsViewController&)> act) {
  if (requestsHolder_) requestsHolder_->Act(std::move(act));
}
void RunScreen::ActQuestions(
    std::function<void(const urnet::SidecarRunQuestionsViewController&)> act) {
  if (questionsHolder_) questionsHolder_->Act(std::move(act));
}

// ---- the snapshots -------------------------------------------------------------------

void RunScreen::DrawRun(const urnet::SidecarBotRunSnapshot* snapshot) {
  runKnown_ = true;
  bot_ = snapshot ? std::optional(*snapshot) : std::nullopt;
  const auto* session = bot_ && bot_->session ? &*bot_->session : nullptr;
  SetSession(session ? session->agent_id : "", session ? session->run_id : "");
  secrets_->SetRun(run_, SessionName());
  FollowDraft();
  DrawAll();
  // the row of a job says that it is being stopped
  std::vector<std::string> stops;
  if (bot_ && bot_->acts) stops = ValuesOf(bot_->acts->stopping_job_ids);
  if (stops != jobStops_) {
    jobStops_ = std::move(stops);
    list_->rows().RedrawRows();
  }
  if (!snapshot) return;
  if (snapshot->open) {
    // said first: what opens may take this screen out of sight
    ActRun([](const auto& c) { c.screenOpened(); });
    OpenCommand(*snapshot->open);
  }
  if (snapshot->first_pass) {
    TellFirstPass(*snapshot->first_pass);
  }
}

// Sent, or taken for a command: the controller's draft takes the place of what was
// typed. What the person types is never written over by what they typed before.
void RunScreen::FollowDraft() {
  if (!bot_ || bot_->draft_version == draftVersion_) return;
  if (bot_->draft_version > draftVersion_) {
    foot_->composer().SetText(bot_->draft);
    told_->SetDraft(bot_->draft);
  }
  draftVersion_ = bot_->draft_version;
}

void RunScreen::DrawThread(const urnet::SidecarThreadSnapshot* snapshot) {
  threadKnown_ = true;
  if (!snapshot) {
    thread_.reset();
    threadDigest_.clear();
  } else {
    list_->rows().Show(*snapshot);
    // a streamed answer changes the rows alone, many times a second: the rest of the
    // page is drawn only where something else changed
    urnet::SidecarThreadSnapshot rest = *snapshot;
    rest.version = 0;
    rest.list.reset();
    rest.rows.reset();
    rest.texts.reset();
    const std::string digest =
        nlohmann::json(rest).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    if (thread_ && digest == threadDigest_) return;
    threadDigest_ = digest;
    thread_ = std::move(rest);
  }
  DrawTranscriptHead();
  DrawFoot();
  DrawDeadline();
  DrawCards();
  DrawSheets();
}

void RunScreen::DrawRequests() {
  // a web search's results show with the words of who saw it
  std::string words;
  if (const auto* requests = Of(requests_)) {
    for (const auto& line : ValuesOf(requests->disclosures)) {
      words += line.id + "\n" + line.summary + "\n";
    }
  }
  if (words != disclosed_) {
    disclosed_ = words;
    list_->rows().RedrawRows();
  }
  DrawCards();
  DrawSheets();
}

void RunScreen::DrawAll() {
  // without a sidecar the screen says why, and nothing else of the run is there
  const bool shows = sample_ || context().host.attached().sidecar;
  if (partsShown_ != shows) {
    partsShown_ = shows;
    SetTitleWidget(shows ? &head_->line() : nullptr);
    ShowFeed();
  }
  const Field field = !shows || !bot_ || !bot_->read
                          ? Field::None
                          : FieldOf(bot_->read->state, !foot_->composer().text().empty());
  foot_->composer().SetTakes(field == Field::Open);
  foot_->composer().set_visible(field != Field::None);
  // what went wrong with a message is said without a field too
  const bool foot = field != Field::None || (shows && bot_ && bot_->notice);
  if (footShown_ != foot) {
    footShown_ = foot;
    SetFoot(footShown_ ? foot_.get() : nullptr);
  }
  const std::string read = shows && bot_ && bot_->read ? bot_->read->state : "";
  suggestion_->Set(read == urnet::SidecarReadContent || read == urnet::SidecarReadEmpty,
                   bot_ && bot_->session);
  DrawMenu();
  DrawHead();
  DrawUnfinished();
  DrawEnclave();
  DrawTranscriptHead();
  DrawFoot();
  DrawDeadline();
  DrawCards();
  DrawSheets();
}

LeftOpenFact RunScreen::LeftOpenWords() const {
  if (!leftOpen_) return {};
  const auto& open = *leftOpen_;
  // said whatever the counts say, and where they weren't read
  const std::string kept = KeptWords(open.kept_id);
  if (open.nothing_left) {
    // somebody may wipe the computer on this: only the sdk says so, and never a count of 0
    const std::string none = T_("bot_thr_zero", "Nothing left behind");
    return {none, none, open.amber, kept};
  }
  const std::string state = open.read ? open.read->state : "";
  if ((state != urnet::SidecarReadContent && state != urnet::SidecarReadEmpty) ||
      open.open_count == 0) {
    return {{}, {}, false, kept};
  }
  const auto count = [](int64_t n) { return static_cast<unsigned long>(n); };
  const std::string all =
      Format(TN_("bot_thr_open", "{} to check", "{} to check", count(open.open_count)),
             open.open_count);
  const std::string facts = JoinFacts(
      {open.question_count > 0 ? Format(TN_("bot_thr_questions", "{} question", "{} questions",
                                            count(open.question_count)),
                                        open.question_count)
                               : "",
       open.work_count > 0
           ? Format(TN_("bot_thr_unmerged", "{} unmerged", "{} unmerged", count(open.work_count)),
                    open.work_count)
           : "",
       open.problem_count > 0
           ? Format(TN_("bot_thr_problems", "{} problem", "{} problems", count(open.problem_count)),
                    open.problem_count)
           : ""});
  return {facts.empty() ? all : facts, all, open.amber, kept};
}

void RunScreen::DrawHead() { head_->Show(bot_ ? &*bot_ : nullptr, LeftOpenWords()); }

void RunScreen::DrawUnfinished() {
  unfinished_.Show(partsShown_ && unfinishedCount_ > 0 && !low_ ? std::vector<std::string>{"left"}
                                                                : std::vector<std::string>{},
                   [this](Row& row, size_t) {
                     row.ShowWhole();
                     row.SetTitle(T_("cloud_unfinished_title", "An unfinished machine is left"));
                     row.SetGo();
                     row.OnPress([this] { context().open(CloudMachinesRoute()); });
                   });
}

void RunScreen::DrawEnclave() {
  enclave_->Show(partsShown_ && enclaveNow_ && !low_ ? &*enclaveNow_ : nullptr);
}

void RunScreen::DrawMenu() {
  const std::string id = !partsShown_     ? "none"
                         : agent_.empty() ? "no session"
                         : run_.empty()   ? "session"
                                          : "session with a run";
  if (id == menuId_) return;
  menuId_ = id;
  if (!partsShown_) {
    SetMenu({});
    return;
  }
  const auto details = [this] {
    detailsOpen_ = true;
    DrawSheets();
  };
  const Action programs{T_("bot_programs_title", "Programs"), [this] { context().open({"T13"}); }};
  if (agent_.empty()) {
    SetMenu({programs, {T_("amp_title", "Amplifiers: get more from your AI"), details}});
    return;
  }
  std::vector<Action> menu = {{T_("bot_run_new_session", "New session"), [this] { NewSession(); }},
                              {T_("bot_run_compact", "Compact"), [this] { OpenCompact(); }},
                              programs,
                              {T_("burner_details", "Details"), details},
                              {T_("amp_title", "Amplifiers: get more from your AI"),
                               [this] { context().open({"T31", agent_}); }}};
  if (!run_.empty())
    menu.push_back({T_("record_erase_menu", "Erase…"), [this] {
                      context().open(settings::RecordEraseSessionRoute(run_));
                    }});
  SetMenu(menu);
}

void RunScreen::DrawTranscriptHead() {
  const std::string empty = T_("bot_run_ask", "What would you like to do?");
  const auto retry = [this] {
    ActRun([](const auto& c) { c.retry(); });
    ActRequests([](const auto& c) { c.retry(); });
  };
  std::string note;
  // what the person writes under it stays in its field
  const bool none = HasContent(bot_) && agent_.empty() && bot_->no_model;
  noModel_->Show(none ? bot_->no_model : std::nullopt);
  if (!HasContent(bot_)) {
    // what the device can't do is said over a transcript that is still here to read
    ReadView view;  // on its way
    if (runKnown_) {
      view = ReadViewFor(bot_ ? &*bot_ : nullptr,
                         ReadWords{empty, T_("bot_run_open_failed",
                                             "This device couldn’t get ready to run sessions")});
    }
    list_->ShowRead(view, retry);
  } else if (agent_.empty()) {
    ReadView whole;
    whole.body = ReadBody::Content;
    list_->ShowRead(whole, {});
    if (!none) note = empty;
  } else {
    ReadView view;
    if (threadKnown_) {
      view = ReadViewFor(thread_ ? &*thread_ : nullptr,
                         ReadWords{empty, T_("something_went_wrong", "Something went wrong."),
                                   T_("bot_run_gone_away",
                                      "This part is on a device that can’t be reached now.")});
    }
    list_->ShowRead(view, [this] { ActThread([](const auto& c) { c.goToNewest(); }); });
  }
  if (thread_ && thread_->older_unavailable)
    note = T_("bot_run_trimmed", "Earlier output isn’t kept here");
  list_->ShowNote(note);
}

void RunScreen::DrawFoot() {
  if (bot_) foot_->Show(*bot_);
  foot_->ShowThread(thread_ ? &*thread_ : nullptr);
}

void RunScreen::DrawDeadline() {
  due_->Show(Of(deadline_), thread_ && thread_->running);
  Place();
}

void RunScreen::DrawCards() {
  const auto* approvals = Of(approvals_);
  const auto* requests = Of(requests_);
  const auto* questions = Of(questions_);
  cards_->Begin();
  std::vector<std::string> here;
  if (approvals) {
    for (const auto& approval : ValuesOf(approvals->approvals)) {
      cards_->Show(approval);
      here.push_back(approval.key);
    }
  }
  if (deliveries_ && !run_.empty()) {
    for (const auto& delivery : ValuesOf(deliveries_->deliveries)) {
      if (delivery.run_id != run_) continue;
      cards_->Show(delivery);
      here.push_back(delivery.key);
    }
  }
  // what waits for a decision that this device can't make is said, with where it can
  if (thread_) {
    for (const auto& row : ValuesOf(thread_->waiting)) {
      if (!row.approval) continue;
      if (std::find(here.begin(), here.end(), row.approval->approval_id) != here.end()) continue;
      cards_->Show(*row.approval);
    }
  }
  asks_->Begin();
  if (requests) {
    for (const auto& request : ValuesOf(requests->requests)) asks_->Show(request);
  }
  if (questions) {
    for (const auto& question : ValuesOf(questions->questions)) {
      if (question.state != urnet::SidecarRunQuestionWaiting &&
          question.state != urnet::SidecarRunQuestionSending) {
        continue;
      }
      asks_->Show(question);
    }
  }
  const bool came = cards_->End();
  if (asks_->End() || came) {
    Announce(*this, Format(T_("program_status_needs_you", "Needs you ({})"),
                           CountText(cards_->count() + asks_->count())));
  }
  cards_->set_visible(cards_->count() > 0);
  stopAsking_->Show(thread_ && cards_->count() > 0 ? thread_->stop_asking_id : "");
  asks_->set_visible(asks_->count() > 0);
  Place();
}

// ---- the room each part has -------------------------------------------------------------

// The deadline heads the run, and in a low window it stands over the message field. Where
// something waits for the person there, that and the head scroll with the transcript: a
// long request is read on the whole page then, and its buttons come after it.
void RunScreen::Place() {
  const bool waits = cards_->count() + asks_->count() > 0 || attached_->get_visible() ||
                     secrets_->get_visible();
  MoveTo(low_ ? waiting_ : over_, *due_);
  MoveTo(low_ && waits ? waiting_ : overPlace_, over_);
  const bool came = low_ && waits && !under_;
  if (under_ != (low_ && waits)) {
    under_ = low_ && waits;
    KeepFocus(waitingPlace_, [this] {
      if (under_) {
        waitingRoom_.unset_child();
        page_->SetUnder(&waitingPlace_);
      } else {
        page_->SetUnder(nullptr);
        waitingRoom_.set_child(waitingPlace_);
      }
    });
  }
  waitingRoom_.set_visible(!under_ && (waits || (low_ && due_->get_visible())));
  Fit();
  if (came) page_->GoTo(*FirstWaiting());
}

Gtk::Widget* RunScreen::FirstWaiting() const {
  for (Gtk::Widget* part :
       {static_cast<Gtk::Widget*>(cards_), static_cast<Gtk::Widget*>(secrets_.get()),
        static_cast<Gtk::Widget*>(attached_)}) {
    if (part->get_visible()) return part;
  }
  return asks_;
}

// Elsewhere what waits scrolls by itself. Two lines of the transcript stay in view over
// the field, unless a card had no room for its buttons then.
void RunScreen::Fit() {
  const int page = watched_.get_height();
  const int width = watched_.get_width();
  if (page <= 0 || width <= 0) return;
  const CardStack* first = nullptr;
  bool more = false;  // something stands under the first card
  const std::vector<std::pair<Gtk::Widget*, CardStack*>> parts = {
      {cards_, cards_},
      {secrets_.get(), &secrets_->questions()},
      {attached_, &attached_->asks()},
      {asks_, asks_},
  };
  int cards = 0;
  for (const auto& [part, stack] : parts) {
    if (!part->get_visible()) continue;
    for (auto* card = stack->get_first_child(); card; card = card->get_next_sibling()) ++cards;
    if (!first && stack->get_visible() && stack->get_first_child()) first = stack;
    // the secrets' own head, and the other sessions
    more = more || part != stack;
  }
  more = more || cards > 1 || stopAsking_->get_visible();
  // the column counts by the text's size, as the kit's pages do
  const int column =
      std::min(width, ScaledDip(kReadableWidth, TextScale())) - 2 * kColumnEdge;
  const int over = MeasureOf(*overColumn_, Gtk::Orientation::VERTICAL, width, true);
  if (under_) {
    page_->SetHeight(page - over);
    for (const auto& [part, stack] : parts) stack->SetRoom(-1);
    return;
  }
  const int left = page - over - LinesHigh(2);
  const int edges = kWaitingTop + kWaitingBottom + (more ? kMoreInView : 0);
  const int most =
      std::max(std::min(page / 2, left), (first ? first->Least(column) : LinesHigh(2)) + edges);
  waitingRoom_.set_max_content_height(most);
  for (const auto& [part, stack] : parts) stack->SetRoom(most - edges);
}

// ---- the sheets -----------------------------------------------------------------------

// From a sheet's own button: it can't let itself go.
void RunScreen::DrawSheetsLater() {
  Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_)] {
    if (!alive.expired()) DrawSheets();
  });
}

void RunScreen::DrawSheets() {
  Keep(
      compactSheet_, bot_ && bot_->compact,
      [this] {
        return std::make_unique<CompactSheet>(
            *this,
            [this](const std::string& focus) {
              ActRun([focus](const auto& c) { c.compact(focus); });
            },
            [this] { ActRun([](const auto& c) { c.closeCompact(); }); });
      },
      [this](CompactSheet& sheet) { sheet.Show(*bot_->compact); });
  Keep(
      modelSheet_, bot_ && bot_->model_change,
      [this] {
        return std::make_unique<ModelChangeSheet>(
            *this,
            [this](int64_t version) {
              ActRun([version](const auto& c) { c.confirmModel(version); });
            },
            [this] { ActRun([](const auto& c) { c.cancelModel(); }); });
      },
      [this](ModelChangeSheet& sheet) { sheet.Show(*bot_->model_change); });

  // who can read the work, once, over the session that waits to know that it was seen
  const urnet::SidecarRunRequest* asking = nullptr;
  if (const auto* requests = Of(requests_)) {
    for (const auto& request : ValuesOf(requests->requests)) {
      if (request.kind == urnet::SidecarRunRequestModelTiers) asking = &request;
    }
  }
  if (!asking) tiersLeft_.clear();
  KeepTiers(tiers_, asking && asking->key != tiersLeft_ && (tiers_ || get_mapped()), *this,
            context().host, [this, key = asking ? asking->key : std::string()] {
              // its card stays until the run knows
              tiersLeft_ = key;
              ActRequests([key](const auto& c) { c.cancel(key); });
              DrawSheetsLater();
            });

  const urnet::SidecarRunRequest* notice = nullptr;
  if (const auto* requests = Of(requests_); requests && !noticeKey_.empty()) {
    for (const auto& request : ValuesOf(requests->requests)) {
      if (request.key == noticeKey_) notice = &request;
    }
  }
  if (!notice) noticeKey_.clear();
  Keep(
      noticeSheet_, notice != nullptr,
      [&] {
        NoticeSheet::Actions actions;
        actions.acknowledge = [this](const urnet::SidecarRunRequest& request) {
          if (!request.disclosure) return;
          ActRequests([key = request.key, read = *request.disclosure](const auto& c) {
            c.acknowledge(key, read.text_version, read.text_revision, read.locale);
          });
        };
        actions.cancel = [this](const std::string& key) {
          ActRequests([key](const auto& c) { c.cancel(key); });
        };
        actions.retry = [this] { ActRequests([](const auto& c) { c.retry(); }); };
        // its subject is over it once it is read
        const std::string& title = notice->title;
        return std::make_unique<NoticeSheet>(*this,
                                             title.empty() ? T_("bot_run_notice_asks",
                                                                "The run needs you to "
                                                                "read a notice before it "
                                                                "goes on")
                                                           : title,
                                             std::move(actions), [this] {
                                               noticeKey_.clear();
                                               DrawSheetsLater();
                                             });
      },
      [&](NoticeSheet& sheet) { sheet.Show(*notice); });

  Keep(
      outputSheet_, thread_ && thread_->output,
      [this] {
        return std::make_unique<OutputSheet>(
            *this,
            [this](int64_t offset) {
              if (!thread_ || !thread_->output) return;
              ActThread([key = thread_->output->key, offset](const auto& c) {
                c.readOutput(key, offset);
              });
            },
            [this] { ActThread([](const auto& c) { c.closeOutput(); }); });
      },
      [this](OutputSheet& sheet) { sheet.Show(*thread_->output); });

  // the run that is being changed is still the one here
  const auto* card = CardOf(Of(deadline_));
  if (changing_ && (!card || card->run_id != changing_->run_id)) changing_.reset();
  Keep(
      dueSheet_, changing_.has_value(),
      [this] {
        return std::make_unique<DueSheet>(
            *this, changing_->due_millis,
            [this](int64_t millis) {
              if (!changing_) return;
              ActDue([run = changing_->run_id, revision = changing_->revision,
                      millis](const auto& c) { c.setDue(run, revision, millis); });
            },
            [this] {
              changing_.reset();
              DrawSheetsLater();
            });
      },
      [](DueSheet&) {});

  const auto closeDetails = [this] {
    detailsOpen_ = false;
    DrawSheetsLater();
  };
  Keep(
      detailsSheet_, detailsOpen_ && !agent_.empty(),
      [&] {
        auto sheet =
            std::make_unique<LiveSheet>(*this, T_("burner_details", "Details"), closeDetails);
        details_ = Gtk::make_managed<RunDetails>(dueActions_);
        sheet->column().append(*details_);
        return sheet;
      },
      [this](LiveSheet&) {
        details_->Show(bot_ && bot_->session ? &*bot_->session : nullptr, Of(deadline_));
      });
  Keep(
      nextSheet_, detailsOpen_ && agent_.empty() && bot_,
      [&] {
        // a page that opens from the sheet takes its place
        const auto leave = [this, closeDetails](Route route) {
          nextSheet_->Finish();
          closeDetails();
          context().open(std::move(route));
        };
        NextSessionSheet::Actions actions;
        actions.setSingleAttempt = [this](bool single) {
          ActRun([single](const auto& c) { c.setSingleAttempt(single); });
        };
        actions.chooseFallback = [this, leave] {
          link_->takesModel = [this,
                               alive = std::weak_ptr<bool>(alive_)](const std::string& model) {
            if (!alive.expired()) SetFallback(model);
          };
          leave(ModelChoiceRoute());
        };
        actions.dropFallback = [this] { SetFallback(""); };
        actions.amplifiers = [leave] { leave({"T31"}); };
        return std::make_unique<NextSessionSheet>(*this, std::move(actions), closeDetails);
      },
      [this](NextSessionSheet& sheet) { sheet.Show(bot_->next ? &*bot_->next : nullptr); });

  Keep(
      deliverySheet_, !delivery_.empty(),
      [this] {
        auto sheet =
            std::make_unique<LiveSheet>(*this, T_("delivery_request", "The whole request"), [this] {
              delivery_.clear();
              DrawSheetsLater();
            });
        sheet->column().append(*MakeExact(delivery_));
        return sheet;
      },
      [](LiveSheet&) {});
}

// ---- the page of a command, and what is told ----------------------------------------------

void RunScreen::OpenCommand(const urnet::SidecarBotRunOpen& open) {
  if (open.id == urnet::SidecarBotCommandModel) context().open({"T4"});
  if (open.id == urnet::SidecarBotCommandOpen) context().open({"T9", open.text});
  if (open.id == urnet::SidecarBotOpenFile) context().open(FilesRoute(agent_, open.text));
  if (open.id == urnet::SidecarBotCommandSkills) context().open({"T54", open.text});
  if (open.id == urnet::SidecarBotCommandTemplates) context().open({"T50", open.text});
}

// Wherever the person is by now. It says nothing of the run: a notification shows on a
// locked screen too.
void RunScreen::TellFirstPass(const urnet::SidecarBotRunFirstPass& first) {
  // where nobody could be told, it is told another time
  if (!context().notices.Post("bot-first-pass", T_("bot_deadline_ready", "First pass ready"), {},
                              Section::Bot, {})) {
    return;
  }
  ActRun(
      [agent = first.agent_id, run = first.run_id](const auto& c) { c.firstPassTold(agent, run); });
}

// ---- how it stands in its place --------------------------------------------------------

void RunScreen::SetForm() {
  const int width = get_width();
  const int height = get_height();
  if (width <= 0 || height <= 0) return;
  ShowFeed();
  const double scale = TextScale();
  const double across = width / scale - (feed_ ? kFeedWidth : 0);
  const bool wide = across >= kWideWidth;
  const bool low = height / scale < kLowHeight;
  const bool isShort = height / scale < kShortHeight;
  const bool words = std::exchange(wide_, wide) != wide;
  head_->SetForm(wide, low && across >= kOneLineHead);
  if (std::exchange(low_, low) != low) {
    DrawUnfinished();
    DrawEnclave();
  }
  work_->SetLow(low);
  if (std::exchange(short_, isShort) != isShort) {
    due_->SetFolded(isShort);
    DrawDeadline();
  }
  if (words) DrawHead();
  Place();
  list_->ShowNewest(!list_->rows().atNewest());
}

// The agents' feed beside the run, where there is room for both. What is typed there
// stays with the link as it comes and goes.
void RunScreen::ShowFeed() {
  // the run keeps the width it needs, in the language and the text size it is read in
  const double feedWidth = kFeedWidth * TextScale();
  bool beside = partsShown_ && get_width() >= kFeedFrom * TextScale() &&
                get_width() >= LeastWidth(*get_first_child()) +
                                   (feed_ ? LeastWidth(*feed_) : static_cast<int>(feedWidth));
#ifdef UR_DEVELOPER_SHELL
  if (sample_ && !feedSample_) beside = false;
#endif
  if (beside == (feed_ != nullptr)) return;
  if (!beside) {
    link_->writeTo = {};
    remove(*std::exchange(feed_, nullptr));
    return;
  }
  ScreenContext context = this->context();
  context.route = FeedRoute();
  feed_ = Gtk::make_managed<FeedScreen>(context, link_);
  feed_->add_css_class("ur-bot-pane");
  feed_->set_size_request(static_cast<int>(feedWidth), -1);
  feed_->set_hexpand(false);
  // the run, and the feed at its end
  set_orientation(Gtk::Orientation::HORIZONTAL);
  get_first_child()->set_hexpand(true);
  append(*feed_);
  link_->writeTo = [this](const std::string& agent) { feed_->WriteTo(agent); };
#ifdef UR_DEVELOPER_SHELL
  if (feedSample_) feed_->ShowSample(*feedSample_);
#endif
}

#ifdef UR_DEVELOPER_SHELL
void RunScreen::ShowSample(const Sample& sample) {
  ShowsWithoutSidecar();
  sample_ = true;
  bot_ = sample.run;
  runKnown_ = true;
  deadline_ = sample.deadline;
  questions_ = sample.questions;
  requests_ = sample.requests;
  approvals_ = sample.approvals;
  deliveries_ = sample.deliveries;
  leftOpen_ = sample.leftOpen;
  unfinishedCount_ = sample.unfinished ? sample.unfinished->unfinished_count : 0;
  enclaveNow_ = sample.enclave;
  feedSample_ = sample.feed;
  if (bot_ && bot_->session) {
    agent_ = bot_->session->agent_id;
    run_ = bot_->session->run_id;
  }
  if (bot_) foot_->composer().SetText(bot_->draft);
  if (sample.plan && sample.plan->status) work_->Show(&*sample.plan->status);
  if (sample.thread) DrawThread(&*sample.thread);
  if (sample.attached) attached_->ShowSample(*sample.attached);
  if (sample.secrets) secrets_->ShowSample(*sample.secrets, SessionName());
  detailsOpen_ = sample.sheet == "details" || sample.sheet == "next";
  if (sample.sheet == "due" && deadline_) changing_ = deadline_->card;
  noticeKey_ = sample.sheet;
  // over a window that is there
  signal_map().connect([this] { DrawSheetsLater(); });
  DrawAll();
}
#endif

}  // namespace urnw::sidecar::bot
