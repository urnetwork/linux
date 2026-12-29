// The Bot's first screen (T1): the run around its transcript, over the sdk's
// controllers. The run's own says which session shows; its transcript, deadline, plan,
// approvals, requests and questions each follow it, and what one still has of the last
// session isn't drawn. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/InSight.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/bot/AttachedParts.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/FeedScreen.hpp"
#include "sidecar/bot/RunCards.hpp"
#include "sidecar/bot/RunComposer.hpp"
#include "sidecar/bot/RunDeadline.hpp"
#include "sidecar/bot/RunHead.hpp"
#include "sidecar/bot/RunSecrets.hpp"
#include "sidecar/bot/RunSheets.hpp"
#include "sidecar/bot/ThreadRow.hpp"
#include "sidecar/bot/files/AnswerFiles.hpp"
#include "sidecar/bot/Transcript.hpp"
#include "sidecar/bot/WorkLine.hpp"
#include "sidecar/bot/compute/NoModel.hpp"
#include "sidecar/bot/compute/PlanParts.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "sidecar/storage/StorageEnclave.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class RunScreen final : public Screen, private BotLink::Run {
 public:
  RunScreen(const ScreenContext& context, BotLinkPtr link);
  ~RunScreen() override;

#ifdef UR_DEVELOPER_SHELL
  // Snapshots written in a preview, with no controller behind them.
  struct Sample {
    std::optional<urnet::SidecarBotRunSnapshot> run;
    std::optional<urnet::SidecarThreadSnapshot> thread;
    std::optional<urnet::SidecarPlanSnapshot> plan;
    std::optional<urnet::SidecarRunDeadlineSnapshot> deadline;
    std::optional<urnet::SidecarRunQuestionsSnapshot> questions;
    std::optional<urnet::SidecarRunRequestsSnapshot> requests;
    std::optional<urnet::SidecarAgentApprovalsSnapshot> approvals;
    std::optional<urnet::SidecarDeliveriesSnapshot> deliveries;
    std::optional<urnet::SidecarLeftOpenSnapshot> leftOpen;
    std::optional<urnet::SidecarCloudUnfinishedSnapshot> unfinished;
    std::optional<urnet::SidecarStorageEnclaveSnapshot> enclave;
    std::optional<urnet::SidecarPrivacySnapshot> secrets;
    std::optional<urnet::SidecarAttachedRunsSnapshot> attached;
    // beside the run, where the window has room for it
    std::optional<FeedScreen::Sample> feed;
    // "details", "next", "due" or a request's key, for a sheet that the person opens
    std::string sheet;
  };
  void ShowSample(const Sample& sample);
#endif

 private:
  using ThreadHolder =
      ControllerHolder<urnet::SidecarSessionThreadViewController, urnet::SidecarThreadSnapshot>;
  using PlanHolder = ControllerHolder<urnet::SidecarPlanViewController, urnet::SidecarPlanSnapshot>;
  struct Told;

  // BotLink::Run
  void ShowAgent(const std::string& agent) override;
  void NewSession() override;
  void OpenCompact() override;
  void SetFallback(const std::string& model) override;
  void SetTask(const std::string& task) override;
  std::string agentId() const override { return agent_; }

  void MakeParts();
  void HoldAll();
  void SetSession(const std::string& agent, const std::string& run);
  void SetForm();
  void ShowFeed();
  std::string SessionName() const;

  // each snapshot of a controller, or null where there is none to be had
  void DrawRun(const urnet::SidecarBotRunSnapshot* snapshot);
  void DrawThread(const urnet::SidecarThreadSnapshot* snapshot);
  void DrawAll();
  void DrawMenu();
  void DrawHead();
  void DrawTranscriptHead();
  void DrawDeadline();
  void DrawCards();
  void DrawDue() {
    DrawDeadline();
    DrawSheets();
  }
  void DrawRequests();
  // Where the head and the deadline stand, and how much of the page each part takes.
  void Place();
  void Fit();
  Gtk::Widget* FirstWaiting() const;
  void DrawFoot();
  void DrawUnfinished();
  void DrawEnclave();
  void DrawSheets();
  void DrawSheetsLater();
  void FollowDraft();
  void OpenCommand(const urnet::SidecarBotRunOpen& open);
  void TellFirstPass(const urnet::SidecarBotRunFirstPass& first);
  LeftOpenFact LeftOpenWords() const;

  // a follower's snapshot, where it is of the session that shows
  template <typename Snapshot>
  const Snapshot* Of(const std::optional<Snapshot>& snapshot) const {
    return snapshot && !agent_.empty() && snapshot->agent_id == agent_ ? &*snapshot : nullptr;
  }
  template <typename Controller, typename Snapshot>
  ControllerHolder<Controller, Snapshot>* HoldFollower(
      Controller (urnet::Sidecar::*open)(const urnet::Api&) const, std::optional<Snapshot>& into,
      void (RunScreen::*drawn)(), bool everyAgent);
  template <typename Controller, typename Snapshot>
  void Follow(ControllerHolder<Controller, Snapshot>* holder);

  void ActRun(std::function<void(const urnet::SidecarBotRunViewController&)> act);
  void ActThread(std::function<void(const urnet::SidecarSessionThreadViewController&)> act);
  void ActDue(std::function<void(const urnet::SidecarRunDeadlineViewController&)> act);
  void ActRequests(std::function<void(const urnet::SidecarRunRequestsViewController&)> act);
  void ActQuestions(std::function<void(const urnet::SidecarRunQuestionsViewController&)> act);

  const BotLinkPtr link_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  const std::shared_ptr<Told> told_;  // what a controller is told anew as it starts
  std::vector<std::string> jobStops_;  // the jobs that are being stopped
  const std::shared_ptr<ThreadLinks> links_ = std::make_shared<ThreadLinks>();
  AnswerFiles files_;

  // the session that shows, "" for none
  std::string agent_;
  std::string run_;

  std::optional<urnet::SidecarBotRunSnapshot> bot_;
  std::optional<urnet::SidecarThreadSnapshot> thread_;  // without its rows
  std::optional<urnet::SidecarPlanSnapshot> plan_;
  std::optional<urnet::SidecarRunDeadlineSnapshot> deadline_;
  std::optional<urnet::SidecarRunQuestionsSnapshot> questions_;
  std::optional<urnet::SidecarRunRequestsSnapshot> requests_;
  std::optional<urnet::SidecarAgentApprovalsSnapshot> approvals_;
  std::optional<urnet::SidecarDeliveriesSnapshot> deliveries_;
  std::optional<urnet::SidecarLeftOpenSnapshot> leftOpen_;
  int64_t unfinishedCount_ = 0;  // enclaves whose making was cut off
  std::optional<urnet::SidecarStorageEnclaveSnapshot> enclaveNow_;
  ControllerHolder<storage::EnclaveController, urnet::SidecarStorageEnclaveSnapshot>*
      enclaveHolder_ = nullptr;
  bool runKnown_ = false;  // the run's controller has answered
  bool threadKnown_ = false;
  int64_t draftVersion_ = 0;
  std::string threadDigest_;
  std::string disclosed_;
  bool sample_ = false;  // drawn from a preview's values
  std::string menuId_ = "none yet";

  std::unique_ptr<RunHead> head_;
  Gtk::Box body_{Gtk::Orientation::VERTICAL, 0};
  SizeWatch watched_{body_};
  Gtk::Box overPlace_{Gtk::Orientation::VERTICAL, 0};  // where over_ stands but in a low window
  // the network's storage in the person's own cloud: nothing that was kept opens before their yes
  storage::EnclaveCard* enclave_ = nullptr;
  KeyedGroup unfinished_;  // they may cost money, so it stands here until they are gone
  FirstSuggestion* suggestion_ = nullptr;
  Gtk::Box over_{Gtk::Orientation::VERTICAL, 8};       // under the bar, over the transcript
  Gtk::Widget* overColumn_ = nullptr;
  WorkLine* work_ = nullptr;
  std::unique_ptr<DeadlineCard> due_;
  ThreadList* list_ = nullptr;
  NoModelView* noModel_ = nullptr;  // in the place of a transcript that isn’t begun
  std::unique_ptr<ThreadPage> page_;
  Gtk::Box waitingPlace_{Gtk::Orientation::VERTICAL, 0};
  Gtk::ScrolledWindow waitingRoom_;
  Gtk::Box waiting_{Gtk::Orientation::VERTICAL, 12};
  // what the run waits for before it goes on, then what it only tells, then what it asks
  RunCards* cards_ = nullptr;
  StopAskingRow* stopAsking_ = nullptr;
  AttachedCards* attached_ = nullptr;
  std::unique_ptr<RunSecrets> secrets_;
  RunCards* asks_ = nullptr;
  std::unique_ptr<RunFoot> foot_;
  DeadlineActions dueActions_;
  FeedScreen* feed_ = nullptr;  // the pane beside the run
#ifdef UR_DEVELOPER_SHELL
  std::optional<FeedScreen::Sample> feedSample_;
#endif
  bool partsShown_ = false;
  bool footShown_ = false;
  bool low_ = false;    // no room for the head, the deadline and what is typed
  bool under_ = false;  // what waits scrolls with the transcript
  bool short_ = false;  // none for a card and its actions over the transcript
  bool wide_ = true;

  // what the person opened, over the snapshots' own sheets
  bool detailsOpen_ = false;
  std::string noticeKey_;
  std::string tiersLeft_;  // the request whose page the person left
  std::optional<urnet::SidecarRunCard> changing_;
  std::string delivery_;  // the whole request of a held one
  std::unique_ptr<CompactSheet> compactSheet_;
  std::unique_ptr<ModelChangeSheet> modelSheet_;
  std::unique_ptr<NoticeSheet> noticeSheet_;
  std::unique_ptr<TiersTask> tiers_;
  std::unique_ptr<OutputSheet> outputSheet_;
  std::unique_ptr<DueSheet> dueSheet_;
  std::unique_ptr<LiveSheet> detailsSheet_;
  RunDetails* details_ = nullptr;
  std::unique_ptr<NextSessionSheet> nextSheet_;
  std::unique_ptr<LiveSheet> deliverySheet_;

  ControllerHolder<urnet::SidecarBotRunViewController, urnet::SidecarBotRunSnapshot>* runHolder_ =
      nullptr;
  ControllerHolder<urnet::SidecarRunDeadlineViewController, urnet::SidecarRunDeadlineSnapshot>*
      dueHolder_ = nullptr;
  ControllerHolder<urnet::SidecarRunQuestionsViewController, urnet::SidecarRunQuestionsSnapshot>*
      questionsHolder_ = nullptr;
  ControllerHolder<urnet::SidecarRunRequestsViewController, urnet::SidecarRunRequestsSnapshot>*
      requestsHolder_ = nullptr;
  ControllerHolder<urnet::SidecarAgentApprovalsViewController,
                   urnet::SidecarAgentApprovalsSnapshot>* approvalsHolder_ = nullptr;
  ControllerHolder<urnet::SidecarDeliveriesViewController, urnet::SidecarDeliveriesSnapshot>*
      deliveriesHolder_ = nullptr;
  // another session's is another controller
  std::unique_ptr<ThreadHolder> threadHolder_;
  std::unique_ptr<PlanHolder> planHolder_;
  std::vector<sigc::connection> connections_;
  std::unique_ptr<InSight> sight_;
};

}  // namespace urnw::sidecar::bot
