// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/BotPreviews.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <functional>
#include <memory>
#include <utility>

#include "sidecar/Page.hpp"
#include "sidecar/bot/AgentScreen.hpp"
#include "sidecar/bot/AttachedScreen.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/ExitsScreen.hpp"
#include "sidecar/bot/FeedScreen.hpp"
#include "sidecar/bot/HarnessesScreen.hpp"
#include "sidecar/bot/InstructionsScreen.hpp"
#include "sidecar/bot/LeftOpenScreen.hpp"
#include "sidecar/bot/RemoteScreen.hpp"
#include "sidecar/bot/RunScreen.hpp"
#include "sidecar/bot/SessionsScreen.hpp"
#include "sidecar/bot/compute/ComputePreviews.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

using ThreadRowValue = urnet::SidecarThreadRow;
using Sample = RunScreen::Sample;

constexpr char kSearchTool[] = "web_search";

// ---- a transcript ------------------------------------------------------------------

// Rows and their texts, as the thread's controller hands them over the first time.
class ThreadSample {
 public:
  ThreadRowValue& Add(const char* kind, const std::string& text = {}) {
    ThreadRowValue row;
    row.key = "row" + std::to_string(rows_.size());
    row.version = 1;
    row.kind = kind;
    row.run_id = kRun;
    row.time_millis = Now();
    if (!text.empty()) texts_.push_back({row.key, false, false, text});
    rows_.push_back(std::move(row));
    return rows_.back();
  }
  void Person(const std::string& text) { Add(urnet::SidecarThreadUser, text).person = true; }
  void Answer(const std::string& text) { Add(urnet::SidecarThreadAnswer, text); }
  void Status(int64_t answer, int64_t run) {
    urnet::SidecarThreadStatusView status;
    status.model = "Claude Opus 5.5";
    status.label = "A1";
    status.tier_id = urnet::SidecarModelTierLight;
    status.provider_name = "NEAR AI";
    status.holder_text = "On a machine of Hippius";
    status.nano_usd = answer;
    status.run_nano_usd = run;
    Add(urnet::SidecarThreadStatus).status = status;
  }
  urnet::SidecarThreadToolView& Tool(const std::string& name, const std::string& summary,
                                     const char* state, const std::string& output = {}) {
    ThreadRowValue& row = Add(urnet::SidecarThreadTool, output);
    row.tool.emplace();
    row.tool->name = name;
    row.tool->summary = summary;
    row.tool->state = state;
    row.tool->output_byte_count = static_cast<int64_t>(output.size());
    return *row.tool;
  }

  urnet::SidecarThreadSnapshot Take() {
    urnet::SidecarThreadSnapshot thread;
    thread.version = 1;
    thread.agent_id = kAgent;
    thread.run_id = kRun;
    thread.read = SampleRead<urnet::SidecarReadState>("content");
    thread.follow = urnet::SidecarThreadLive;
    thread.running = true;
    thread.at_newest = true;
    SampleRows(thread.list, thread.rows, std::move(rows_));
    thread.texts = std::move(texts_);
    return thread;
  }

 private:
  urnet::SidecarThreadRowList rows_;
  urnet::SidecarTextEditList texts_;
};

// Two teammates: one who only looks, and one the session works for now.
std::vector<urnet::SidecarTeamAgentAccess> GuestsOf() {
  urnet::SidecarTeamAgentAccess looks;
  looks.key = "g1";
  looks.device_name = "ben-laptop";
  looks.level_id = urnet::SidecarAgentLevelLook;
  looks.until_millis = 1'798'300'000'000;
  urnet::SidecarTeamAgentAccess tasks = looks;
  tasks.key = "g2";
  tasks.person_name = "ana@example.com";
  tasks.level_id = urnet::SidecarAgentLevelPrompt;
  tasks.spent_text = "$1.20";
  tasks.limit_text = "$10.00";
  tasks.is_working = true;
  return {looks, tasks};
}

urnet::SidecarThreadSnapshot ShortThread() {
  ThreadSample thread;
  thread.Person("The limiter lets a burst through right after a restart. Find out why and fix it.");
  thread.Add(urnet::SidecarThreadThinking,
             "The window starts empty after a restart, so the first second counts nothing.\n"
             "The stored count is read later, by the first flush.\nThat leaves about a second.\n"
             "I should look at how the window is made, and at who calls the flush first.");
  thread.Answer(
      "The counter starts at zero after a restart and the stored window is read a second "
      "later. I'll read it before the first request is counted.");
  thread.Tool("read", "services/limiter/internal/window/window.go", urnet::SidecarThreadToolDone,
              "package window\n\nimport (\n\t\"time\"\n)\n\n// A window of requests.\n");
  auto& edit = thread.Tool("edit", "services/limiter/internal/window/window.go",
                           urnet::SidecarThreadToolDone);
  edit.duration_millis = 1300;
  edit.diff.emplace();
  edit.diff->added_count = 3;
  edit.diff->removed_count = 1;
  edit.diff->lines =
      urnet::SidecarThreadDiffLineList{{false, false, "func NewWindow(store Store) *Window {"},
                                       {false, true, "\treturn &Window{store: store}"},
                                       {true, false, "\twindow := &Window{store: store}"},
                                       {true, false, "\twindow.restore()"},
                                       {true, false, "\treturn window"},
                                       {false, false, "}"}};
  thread.Tool("bash", "go test ./internal/window/ -run TestRestart -count 200",
              urnet::SidecarThreadToolRunning,
              "=== RUN   TestRestart\n--- PASS: TestRestart (0.02s)\n=== RUN   TestRestartBurst\n"
              "--- PASS: TestRestartBurst (0.11s)\n=== RUN   TestRestartTwice\n");
  thread.Status(3 * kCent, 41 * kCent);
  return thread.Take();
}

// An email that the agent read, and one that is still being read.
urnet::SidecarThreadSnapshot MailThread() {
  ThreadSample thread;
  thread.Person("Has Marta sent the lease yet? Tell me when it starts.");
  const std::string tool = "mail_read";
  auto& read = thread.Tool(tool, "m-1", urnet::SidecarThreadToolDone,
                           "Hi Sam,\nHere is the lease, signed by both of us.\nIt starts on "
                           "1 February.\nThe keys are with the neighbor.\nCall me when you are "
                           "there.\nMarta\n");
  read.mail.emplace();
  read.mail->address = "sam@mail.example.com";
  read.mail->sender = "Marta";
  read.mail->subject = "Your lease";
  thread.Tool(tool, "m-2", urnet::SidecarThreadToolRunning);
  return thread.Take();
}

// Events that an agent proposed, and no linked calendar took.
urnet::SidecarThreadSnapshot CalendarThread() {
  ThreadSample thread;
  thread.Person("Put the four dentist visits in my calendar.");
  const std::string adds = "calendar_add";
  auto& tool = thread.Tool(adds, "c-1", urnet::SidecarThreadToolDone, "");
  tool.calendar_not_added.emplace();
  tool.calendar_not_added->count = 5;
  tool.calendar_not_added->titles = {"Dentist, first visit", "Dentist, second visit",
                                     "Dentist, third visit", "Dentist, last visit"};
  return thread.Take();
}

// Every kind of row, more of them than a page holds.
urnet::SidecarThreadSnapshot LongThread() {
  ThreadSample thread;
  for (int turn = 1; turn <= 40; ++turn) {
    thread.Person("Turn " + std::to_string(turn) +
                  ": look at the next package and say what it does.");
    thread.Answer(
        "It holds the requests of one client. Two parts of it can be simpler: the lock is "
        "taken twice on the way in, and the clock is read for each request.");
    thread.Tool("grep", "\"Lock()\" services/limiter", urnet::SidecarThreadToolDone,
                "window.go:41\nwindow.go:77\nstore.go:12\n");
    thread.Status(2 * kCent, turn * 2 * kCent);
  }
  ThreadRowValue& plan = thread.Add(urnet::SidecarThreadPlan);
  plan.plan.emplace();
  plan.plan->goal = "The limiter counts right after a restart";
  plan.plan->new_goal = true;
  plan.plan->total_step_count = 5;
  plan.plan->done_count = 2;
  plan.plan->added_count = 1;
  plan.plan->steps = urnet::SidecarThreadPlanStepList{
      {"1", "Read the stored window before the first request", "", "done", true},
      {"2", "Test a restart in the middle of a burst, with two clients and a clock that jumps",
       "The clock of the test goes back once.", "doing", true}};
  auto& search = thread.Tool(kSearchTool, "sliding window restart", urnet::SidecarThreadToolDone);
  search.search.emplace();
  search.search->disclosure_id = kSearchTool;
  search.search->provider_name = "Parallel";
  search.search->passed_over = urnet::SidecarThreadSearchPassedList{
      {"brave", "Brave", urnet::SidecarThreadSearchPassedRateLimited}};
  search.search->tier_id = urnet::SidecarModelTierNotPrivate;
  search.search->nano_usd = 4 * kCent / 10;
  search.search->results = urnet::SidecarThreadSearchResultList{
      {"Sliding windows that survive a restart", "https://example.com/windows", "example.com", "",
       "Keep the counts of the last full window beside the store, and read both before the first "
       "request is let in."}};
  ThreadRowValue& cut = thread.Add(urnet::SidecarThreadLine);
  cut.line.emplace();
  cut.line->what = urnet::SidecarThreadLinePlanCut;
  cut.line->text = "Rename the package";
  cut.line->detail = "It changes nothing about the restart, and three services import it.";
  ThreadRowValue& review = thread.Add(urnet::SidecarThreadReview);
  review.review.emplace();
  review.review->model = "Gemma 4 E4B";
  review.review->nano_usd = kCent;
  review.review->severity = "major";
  review.review->reasons = urnet::SidecarThreadReviewReasonList{
      {"Every request after a restart is counted",
       "Two requests that come before the window is read are let through without being counted.",
       "TestRestartBurst sends 200 and counts 198."}};
  thread.Answer(
      "I found the two that slipped through: they came in while the window was read. They "
      "wait for it now.");
  thread.Status(4 * kCent, 96 * kCent);
  ThreadRowValue& result = thread.Add(urnet::SidecarThreadResult);
  result.result.emplace();
  result.result->check = "passed";
  result.result->check_detail = "go test ./... passed, 214 tests";
  result.result->attempts =
      urnet::SidecarThreadAttemptList{{1, "failed", 40 * kCent}, {2, "passed", 56 * kCent}};
  result.result->left_open = urnet::SidecarThreadOpenList{
      {"open1", "work", "A branch with the old counter, not merged",
       "It has one commit that nothing else holds.", "", false, false, true}};
  urnet::SidecarThreadSnapshot snapshot = thread.Take();
  snapshot.running = false;
  return snapshot;
}

// ---- the run around it ----------------------------------------------------------------

urnet::SidecarBotRunSnapshot RunOf(const std::string& name = "limiter-fix") {
  urnet::SidecarBotRunSnapshot run;
  run.version = 1;
  run.read = SampleRead<urnet::SidecarReadState>("content");
  run.session.emplace();
  run.session->agent_id = kAgent;
  run.session->run_id = kRun;
  run.session->name = name;
  run.session->running = true;
  run.session->context_tokens = 54'000;
  run.session->context_window = 131'072;
  run.session->context_percent = 41;
  run.model.emplace();
  run.model->name = "Claude Opus 5.5";
  run.model->short_name = "Opus 5.5";
  run.model->seen = urnet::SidecarBotModelSeenTee;
  run.has_agent_count = true;
  run.agent_count = 3;
  run.has_balance = true;
  run.balance_nano_usd = 12 * kDollar + 40 * kCent;
  run.can_queue = true;
  run.can_stop = true;
  return run;
}

urnet::SidecarPlanSnapshot PlanOf() {
  urnet::SidecarPlanSnapshot plan;
  plan.version = 1;
  plan.read = SampleRead<urnet::SidecarReadState>("content");
  plan.has_plan = true;
  plan.status.emplace();
  auto& status = *plan.status;
  status.state = urnet::SidecarWorkRun;
  status.kind = urnet::SidecarWorkKindSteps;
  status.finished = 2;
  status.total = 5;
  status.failed = 1;
  status.time_left_seconds = 600;
  status.bar = urnet::SidecarWorkBarSegments;
  status.segments = urnet::SidecarWorkSegmentList{{urnet::SidecarWorkStepDone, 1},
                                                  {urnet::SidecarWorkStepFailed, 1},
                                                  {urnet::SidecarWorkStepDoing, 0.4},
                                                  {urnet::SidecarWorkStepTodo, 0},
                                                  {urnet::SidecarWorkStepTodo, 0}};
  status.activity = urnet::SidecarWorkActivityWorking;
  status.activity_text = "running go test";
  return plan;
}

urnet::SidecarLeftOpenSnapshot LeftOpenOf(int64_t questions, int64_t work, bool amber) {
  urnet::SidecarLeftOpenSnapshot open;
  open.version = 1;
  open.read = SampleRead<urnet::SidecarReadState>("content");
  open.question_count = questions;
  open.work_count = work;
  open.open_count = questions + work;
  open.amber = amber;
  open.kept_id = urnet::SidecarLeftOpenKeptNone;
  open.nothing_left = open.open_count == 0;
  return open;
}

urnet::SidecarRunDeadlineSnapshot DeadlineOf() {
  urnet::SidecarRunDeadlineSnapshot snapshot;
  snapshot.version = 1;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.agent_id = kAgent;
  snapshot.card.emplace();
  auto& card = *snapshot.card;
  card.run_id = kRun;
  card.revision = 4;
  card.due_millis = Now() + 85 * kMinuteMillis;
  card.due_from = urnet::SidecarRunDuePerson;
  card.remaining_minutes = 35;
  card.first_count = 4;
  card.first_checked_count = 2;
  card.can_change_due = card.can_extend = card.can_stop = true;
  card.intent.emplace();
  auto& intent = *card.intent;
  intent.goal =
      "The limiter counts every request right after a restart, for every client, and "
      "nothing about its interface changes.";
  intent.ask = "The limiter lets a burst through right after a restart. Find out why and fix it.";
  intent.done = "A restart in the middle of a burst lets no more through than the limit.";
  intent.first_pass = urnet::StringList{"Read the stored window before the first request",
                                        "A test that restarts in the middle of a burst"};
  intent.first_pass_minutes = 40;
  intent.later = urnet::SidecarRunFurtherList{
      {"Take the lock once on the way in", "It is slower than it has to be.", "later"}};
  intent.unclear =
      urnet::SidecarRunUnclearList{{"Whether the store may be slow at a start",
                                    "It may take a second at most, and requests wait for it.", ""}};
  card.movable = urnet::SidecarRunStepList{{"s1", "Take the lock once on the way in", 15},
                                           {"s2", "Write down how a restart works", 10}};
  card.cuts = urnet::SidecarRunCutList{
      {"s3", "Rename the package, with every place in the three services that import it",
       "It changes nothing about the restart.", true}};
  card.results =
      urnet::SidecarRunResultList{{urnet::SidecarRunResultFirstPass, Now() - 12 * kMinuteMillis,
                                   "214 tests passed", "No request slips through", ""}};
  card.cpu_percent = 62;
  card.hosts = urnet::SidecarRunHostList{
      {"d1", "workstation", 62, 9'000'000'000, 34'000'000'000, 410'000'000'000, 1'000'000'000'000}};
  return snapshot;
}

Sample Running(urnet::SidecarThreadSnapshot thread) {
  Sample sample;
  sample.run = RunOf();
  sample.thread = std::move(thread);
  sample.plan = PlanOf();
  sample.leftOpen = LeftOpenOf(2, 3, false);
  return sample;
}

// ---- what waits on the person --------------------------------------------------------------

urnet::SidecarRunRequestsSnapshot RequestsOf(std::vector<urnet::SidecarRunRequest> requests) {
  urnet::SidecarRunRequestsSnapshot snapshot;
  snapshot.version = 1;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.agent_id = kAgent;
  snapshot.requests = std::move(requests);
  urnet::SidecarDisclosureText line;
  line.id = "web_search";
  line.summary = "The search provider reads what is searched for";
  snapshot.disclosures = urnet::SidecarRunDisclosureList{line};
  return snapshot;
}

urnet::SidecarRunRequest LimitRequest() {
  urnet::SidecarRunRequest request;
  request.key = "limit";
  request.version = 1;
  request.kind = urnet::SidecarRunRequestSelect;
  request.purpose = urnet::SidecarRunPurposePlanLimit;
  request.plan = "Claude Max";
  request.reset_millis = Now() + 140 * kMinuteMillis;
  request.can_always_wait = true;
  request.can_answer = request.can_cancel = true;
  urnet::SidecarRunRequestOption paid;
  paid.option = "paid";
  paid.choice = urnet::SidecarRunChoicePaidModel;
  paid.has_price = true;
  paid.model = "Qwen 3.5 Coder 480B Instruct in a trusted execution environment";
  paid.input_nano_usd_per_million = 1 * kDollar + 25 * kCent;
  paid.output_nano_usd_per_million = 6 * kDollar + 75 * kCent;
  paid.tier_id = urnet::SidecarModelTierEnterprise;
  urnet::SidecarRunRequestOption wait;
  wait.option = "wait";
  wait.choice = urnet::SidecarRunChoiceWaitForReset;
  urnet::SidecarRunRequestOption stop;
  stop.option = "stop";
  stop.choice = urnet::SidecarRunChoiceStop;
  request.options = urnet::SidecarRunRequestOptionList{paid, wait, stop};
  return request;
}

// An agent that asks for a service, after it read text from outside.
urnet::SidecarRunRequest ServiceRequest() {
  urnet::SidecarRunRequest request;
  request.key = "service";
  request.version = 1;
  request.kind = urnet::SidecarRunRequestConnect;
  request.can_cancel = true;
  urnet::SidecarRunRequestService& asked = request.connect.emplace();
  asked.service_id = "google";
  asked.service_name = "Google";
  asked.feature_ids = "calendar_read calendar_write";
  urnet::SidecarConnectionFeature reads;
  reads.id = "calendar_read";
  reads.words = "Read your calendar";
  reads.on = true;
  urnet::SidecarConnectionFeature writes = reads;
  writes.id = "calendar_write";
  writes.words = "Change your calendar";
  asked.features = urnet::SidecarConnectionFeatureList{reads, writes};
  asked.agent_reason = "To find an hour for the review with the others.";
  asked.tainted = true;
  return request;
}

// A run that stopped at one of the person's own provider keys.
urnet::SidecarRunRequest KeyRequest() {
  urnet::SidecarRunRequest request = LimitRequest();
  request.key = "key";
  request.purpose = urnet::SidecarRunPurposeProviderKey;
  request.plan.clear();
  request.reset_millis = 0;
  request.can_always_wait = false;
  request.provider_key = "anthropic";
  request.provider_key_name = "Anthropic";
  request.provider_key_stop = urnet::SidecarRunKeyStopProviderLimit;
  request.provider_text = "Your credit balance is too low to access this model.";
  urnet::SidecarRunRequestOption retry;
  retry.option = "retry";
  retry.choice = urnet::SidecarRunChoiceRetry;
  urnet::SidecarRunRequestOption local;
  local.option = "local";
  local.choice = urnet::SidecarRunChoiceLocalModel;
  urnet::SidecarRunRequestOption paid;
  paid.option = "paid";
  paid.choice = urnet::SidecarRunChoicePaidModel;
  request.options = urnet::SidecarRunRequestOptionList{retry, local, paid};
  return request;
}

// A call to the model whose answer was lost: it may have been paid for already.
urnet::SidecarRunRequest ChargedRequest() {
  urnet::SidecarRunRequest request;
  request.key = "charged";
  request.version = 1;
  request.kind = urnet::SidecarRunRequestSelect;
  request.purpose = urnet::SidecarRunPurposeModelFailure;
  request.title = "The model call failed";
  request.message = "The connection to the provider broke off.";
  request.model_name = "Claude Opus 5.5";
  request.code = urnet::SidecarThreadFailedEngineFailed;
  request.buyer = "Dana";
  request.maybe_charged = true;
  request.can_answer = request.can_cancel = true;
  urnet::SidecarRunRequestOption retry;
  retry.option = "retry";
  retry.choice = urnet::SidecarRunChoiceRetry;
  urnet::SidecarRunRequestOption other;
  other.option = "model";
  other.label = "Pick another model";
  other.choice = urnet::SidecarRunChoiceAnotherModel;
  urnet::SidecarRunRequestOption budget;
  budget.option = "budget";
  budget.label = "Raise it";
  budget.choice = urnet::SidecarRunChoiceRaiseBudget;
  urnet::SidecarRunRequestOption stop;
  stop.option = "stop";
  stop.choice = urnet::SidecarRunChoiceStop;
  request.options = urnet::SidecarRunRequestOptionList{retry, other, budget, stop};
  return request;
}

urnet::SidecarRunRequest NoticeRequest() {
  urnet::SidecarRunRequest request;
  request.key = "notice";
  request.version = 1;
  request.kind = urnet::SidecarRunRequestDisclosure;
  request.title = "Web search";
  request.can_answer = request.can_cancel = true;
  request.disclosure.emplace();
  auto& notice = *request.disclosure;
  notice.id = "search:tinfoil";
  notice.text_version = 3;
  notice.summary = "The search provider reads what is searched for";
  notice.label_text = "Provider trusted";
  notice.exposed = urnet::StringList{
      "The words of each search, and the pages that are opened from its results",
      "The country the search comes from, since the provider chooses its results by it",
      "When each search was made, which together with the words may say what is worked on"};
  notice.private_ = urnet::StringList{"Your name, your account and this device's address",
                                      "The files of the folder and the rest of the run"};
  notice.asks = true;
  notice.asks_text = "Let runs of this network search the web through this provider?";
  return request;
}

urnet::SidecarRunQuestionsSnapshot QuestionOf() {
  urnet::SidecarRunQuestionsSnapshot snapshot;
  snapshot.version = 1;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.agent_id = kAgent;
  snapshot.run_id = kRun;
  snapshot.waiting_count = 1;
  urnet::SidecarRunQuestion question;
  question.key = "question1";
  question.version = 1;
  question.state = urnet::SidecarRunQuestionWaiting;
  question.working = true;
  question.can_send = false;
  question.can_send_recommended = true;
  urnet::SidecarRunQuestionPart part;
  part.header = "Requests at a restart";
  part.question = "What should happen to a request that comes in while the stored window is read?";
  part.options = urnet::SidecarRunQuestionOptionList{
      {0, "It waits until the window is read, for a second at most, and is then counted as usual",
       "Nothing is let through that isn't counted.", "", true, true},
      {1, "It is let through and counted afterwards", "Faster, and the limit may be passed once.",
       "limit 100, burst after a restart: up to 112", false, false},
      {2, "It is refused", "The client tries again by itself.", "", false, false}};
  question.parts = urnet::SidecarRunQuestionPartList{part};
  snapshot.questions = urnet::SidecarRunQuestionList{question};
  return snapshot;
}

// What a mail that waits holds, by id: of the approval itself and of its place in a run.
template <typename Approval>
void WordedMail(Approval& approval) {
  const auto field = [](const char* label, const std::string& text, bool outside = false) {
    urnet::SidecarApprovalNoteValue value;
    value.kind_id = urnet::SidecarApprovalValueContent;
    value.text = text;
    urnet::SidecarApprovalField made;
    made.label_id = label;
    made.values = urnet::SidecarApprovalNoteValueList{value};
    made.outside = outside;
    return made;
  };
  const auto note = [](const char* id) {
    urnet::SidecarApprovalNote made;
    made.id = id;
    return made;
  };
  approval.worded = true;
  approval.use_count = 1;
  approval.meanings = urnet::SidecarApprovalNoteList{note(urnet::SidecarApprovalNoteDoesSendMail)};
  approval.warnings =
      urnet::SidecarApprovalNoteList{note(urnet::SidecarApprovalNoteRequestHighRisk)};
  approval.fields = urnet::SidecarApprovalFieldList{
      field(urnet::SidecarApprovalFieldFrom, "sam@example.ur.network"),
      field(urnet::SidecarApprovalFieldTo, "billing@example.com"),
      field(urnet::SidecarApprovalFieldSubject, "Invoice 4417"),
      field(urnet::SidecarApprovalFieldPreview,
            "Hello,\n\nplease find the invoice for November attached. It is due in 30 days.",
            true)};
}

// ---- the sessions ---------------------------------------------------------------------------

urnet::SidecarSessionsSnapshot SessionsOf() {
  urnet::SidecarSessionsSnapshot sessions;
  sessions.version = 1;
  sessions.read = SampleRead<urnet::SidecarReadState>("content");
  sessions.session_count = 214;
  sessions.can_filter = true;
  sessions.search = "none";
  sessions.groups = urnet::SidecarSessionGroupList{
      {"today", 3}, {"yesterday", 2}, {"past_week", 9}, {"earlier", 200}};
  sessions.devices = urnet::SidecarSessionDeviceList{
      {"d1", "", true, 120}, {"d2", "workstation", false, 60}, {"d3", "home-server", false, 34}};
  urnet::SidecarSessionRowList rows;
  const auto add = [&rows](const char* label, const char* period, int64_t minutes,
                           const char* action) -> urnet::SidecarSessionRow& {
    urnet::SidecarSessionRow row;
    row.key = "session" + std::to_string(rows.size());
    row.version = 1;
    row.label = label;
    row.period = period;
    row.last_millis = Now() - minutes * kMinuteMillis;
    row.here = true;
    row.action = action;
    rows.push_back(row);
    return rows.back();
  };
  auto& current = add("limiter-fix", "today", 1, "compact");
  current.current = current.in_use_here = current.context_near_full = true;
  current.context_percent = 90;
  auto& held = add("Move the build to the new runners and keep the old ones until Friday", "today",
                   14, "join");
  held.here = false;
  held.holder_device_id = "d2";
  held.holder_name = "workstation";
  add("docs-pass", "today", 95, "working").in_use_here = true;
  auto& far = add("release-notes", "yesterday", 1500, "switch");
  far.here = false;
  far.device_name = "home-server";
  add("", "yesterday", 1720, "open");
  for (int i = 0; i < 9; ++i) add("weekly-report", "past_week", 4000 + i * 700, "open");
  for (int i = 0; i < 12; ++i) add("dependency-update", "earlier", 20000 + i * 3000, "open");
  SampleRows(sessions.list, sessions.rows, std::move(rows));
  return sessions;
}

urnet::SidecarSessionsSnapshot JoinedOf() {
  urnet::SidecarSessionsSnapshot sessions = SessionsOf();
  sessions.join.emplace();
  sessions.join->key = "session1";
  sessions.join->label = "Move the build to the new runners and keep the old ones until Friday";
  sessions.join->device_id = "d2";
  sessions.join->device_name = "workstation";
  sessions.join->state = urnet::SidecarSessionJoinLive;
  sessions.join->files_elsewhere = true;
  urnet::SidecarSessionJoinRowList rows;
  urnet::SidecarTextEditList texts;
  const auto add = [&](bool person, const std::string& text) {
    rows.push_back({"join" + std::to_string(rows.size()), 1, person});
    texts.push_back({rows.back().key, false, false, text});
  };
  add(true, "Move the nightly build first, and tell me how long it takes there.");
  add(false,
      "The nightly build runs on the new runners now. It took 11 minutes, 4 less than before.");
  add(true, "Good. Now the release build.");
  add(false,
      "The release build signs its files, and the new runners don't have the tool for it. I "
      "can install it, or leave this one build on the old runners until Friday.");
  SampleRows(sessions.join_list, sessions.join_rows, std::move(rows));
  sessions.join_texts = std::move(texts);
  return sessions;
}

urnet::SidecarSessionsSnapshot SwitchOf() {
  urnet::SidecarSessionsSnapshot sessions = SessionsOf();
  sessions.switching.emplace();
  auto& switching = *sessions.switching;
  switching.key = "session3";
  switching.label = "release-notes";
  switching.state = urnet::SidecarSessionSwitchPlanned;
  switching.plan = 1;
  switching.can_switch = true;
  switching.device_name = "home-server";
  switching.model = "Claude Opus 5.5";
  switching.old_model = "Qwen 3.5 Coder 480B Instruct";
  switching.tainted = switching.cut = true;
  return sessions;
}

// ---- the harnesses, and a new one ---------------------------------------------------

HarnessesScreen::Sample HarnessesOf(int others) {
  HarnessesScreen::Sample sample;
  auto& page = sample.page.emplace();
  page.version = 1;
  page.read = SampleRead<urnet::SidecarReadState>("content");
  page.here = urnet::SidecarHarnessHere{urnet::SidecarHarnessWorking, 3};
  page.key.emplace();
  page.key->state = urnet::SidecarHarnessKeyNone;
  using Agents = urnet::SidecarHarnessAgentRowList;
  urnet::SidecarHarnessRowList rows;
  const auto add = [&rows](const std::string& key, const char* kind, const std::string& name,
                           const char* status, const Agents& agents) {
    auto& row = rows.emplace_back();
    row.key = key;
    row.version = 1;
    row.kind = kind;
    row.name = name;
    row.status = status;
    if (!agents.empty()) row.agents = agents;
  };
  add("device:d2", urnet::SidecarHarnessDevice, "workstation", urnet::SidecarHarnessWorking,
      {{"a1", "release-notes", "Claude Opus 5.5", urnet::SidecarHarnessAgentWorking},
       {"a2", "Move the build to the new runners and keep the old ones until Friday",
        "qwen3.5-coder-480b-a35b-instruct-fp8-tee", urnet::SidecarHarnessAgentWaiting}});
  add("device:d3", urnet::SidecarHarnessDevice, "", urnet::SidecarHarnessNotAnswering, {});
  add("enclave:e1", urnet::SidecarHarnessEnclave, "night-builds", urnet::SidecarHarnessReady,
      {{"a3", "nightly", "Gemma 4 E4B", urnet::SidecarHarnessAgentIdle}});
  add("enclave:e2", urnet::SidecarHarnessEnclave, "experiments", urnet::SidecarHarnessStopped, {});
  for (int i = 4; i < others; ++i) {
    add("device:more" + std::to_string(i), urnet::SidecarHarnessDevice,
        "runner-" + std::to_string(i), urnet::SidecarHarnessReady, {});
  }
  page.device_count = static_cast<int64_t>(rows.size()) - 2;
  page.enclave_count = 2;
  page.working_count = 1;
  page.away_count = 2;
  page.ready_count = static_cast<int64_t>(rows.size()) - 3;
  SampleRows(page.list, page.rows, std::move(rows));
  return sample;
}

urnet::SidecarComputePlansSnapshot LaunchOf() {
  urnet::SidecarComputePlansSnapshot plans;
  plans.version = 1;
  plans.sheet = urnet::SidecarComputeSheetTask;
  auto& launch = plans.launch.emplace();
  launch.read = SampleRead<urnet::SidecarReadState>("content");
  launch.role = "agents";
  launch.name = "night-builds";
  launch.shape = "cpu-4";
  launch.provider = "northwind";
  launch.reserve_nano_usd = 86 * kDollar + 40 * kCent;
  launch.shape_more_nano_usd = 21 * kDollar;
  launch.seller_count = 7;
  launch.layout = urnet::SidecarComputeLayoutSmall;
  plans.shapes = urnet::StringList{"cpu-1", "cpu-4", "gpu-1"};
  const auto seller = [](const char* provider, const char* name, const char* region, int64_t hour,
                         int64_t more) {
    urnet::SidecarComputeSellerRow row;
    row.key = row.provider = provider;
    row.provider_name = name;
    row.region_claim = region;
    row.hour_nano_usd = hour;
    row.more_nano_usd = more;
    return row;
  };
  plans.sellers = urnet::SidecarComputeSellerRowList{
      seller("northwind", "Northwind", "Oregon", 12 * kCent, 0),
      seller("cathedral", "Cathedral", "", 12 * kCent + kCent / 2, 3 * kDollar + 60 * kCent)};
  plans.sellers->front().chosen = true;
  auto& button = plans.button.emplace();
  button.act = urnet::SidecarComputeActReview;
  button.state = urnet::SidecarComputeButtonReady;
  button.offer_id = "offer1";
  return plans;
}

urnet::SidecarComputePlansSnapshot TermsOf() {
  urnet::SidecarComputePlansSnapshot plans = LaunchOf();
  auto& launch = *plans.launch;
  launch.state = urnet::SidecarComputeLaunchReview;
  auto& terms = launch.terms.emplace();
  terms.name = "night-builds";
  terms.shape = "cpu-4";
  terms.provider = "northwind";
  terms.region_claim = "Oregon";
  terms.hour_nano_usd = 12 * kCent;
  terms.reserve = true;
  terms.reserve_nano_usd = 86 * kDollar + 40 * kCent;
  terms.tier_id = urnet::SidecarModelTierEnterprise;
  plans.button->act = urnet::SidecarComputeActStart;
  plans.button->nano_usd = terms.reserve_nano_usd;
  return plans;
}

// A computer that receives the network's mail: who could read it stands over its button.
urnet::SidecarComputePlansSnapshot MailTermsOf() {
  urnet::SidecarComputePlansSnapshot plans = TermsOf();
  plans.sheet = urnet::SidecarComputeSheetIndexer;
  auto& launch = *plans.launch;
  launch.role = launch.terms->role = "indexer";
  launch.name = launch.terms->name = "mail-indexer";
  launch.terms->shape = "cpu-1";
  launch.terms->provider = "cathedral";
  launch.terms->provider_name = "Cathedral";
  launch.terms->region_claim.clear();
  launch.terms->mail_readers = urnet::SidecarMailReadersCathedral;
  return plans;
}

// Refused before anything was made or paid for.
urnet::SidecarComputePlansSnapshot RefusedOf(const char* error) {
  urnet::SidecarComputePlansSnapshot plans = LaunchOf();
  plans.launch->error_id = error;
  plans.launch->device_limit = 12;
  return plans;
}

// ---- an agent -------------------------------------------------------------------------

urnet::SidecarAgentSnapshot AgentOf() {
  urnet::SidecarAgentSnapshot agent;
  agent.version = 1;
  agent.read = SampleRead<urnet::SidecarReadState>("content");
  agent.name = "release-notes";
  auto& facts = agent.facts.emplace();
  facts.name = agent.name;
  facts.host_name = "workstation";
  facts.harness = "UR";
  facts.model = "Qwen 3.5 Coder 480B Instruct";
  facts.strength = "strong";
  facts.open_agent_id = kAgent;
  facts.state = urnet::SidecarAgentStateWaiting;
  facts.task = "Write the release notes from the merged pull requests of the last two weeks";
  facts.activity = "Waiting for an answer";
  auto& counts = facts.counts.emplace();
  counts.has_files = true;
  counts.files_read = 12;
  counts.files_written = 3;
  counts.tool_calls = 41;
  facts.parent_name = "lead";
  facts.trusted = true;
  facts.started_at_millis = Now() - 200 * kMinuteMillis;
  agent.summaries = urnet::SidecarAgentSummaryList{
      {"Read 41 pull requests and sorted them by what a person notices. Six of them change a "
       "price or a limit, and each of those needs a sentence from you.",
       Now() - 12 * kMinuteMillis, true, false},
      {"", Now() - 90 * kMinuteMillis, false, true}};
  agent.summary_count = 2;
  agent.threads = urnet::SidecarAgentThreadList{
      {"thread1", urnet::StringList{"release-notes", "lead"}, true, 7, false,
       Now() - 12 * kMinuteMillis},
      {"thread2", urnet::StringList{"translations"}, false, 2, true, Now() - 3000 * kMinuteMillis}};
  agent.thread_count = 14;
  urnet::SidecarFeedAgent child;
  child.key = "translations";
  child.host_name = "workstation";
  child.state = urnet::SidecarAgentStateWorking;
  child.task = "Put the release notes into 32 languages";
  child.active = child.trusted = true;
  agent.children = urnet::SidecarFeedAgentList{child};
  agent.child_count = 1;
  agent.runs_read = SampleRead<urnet::SidecarReadState>("content");
  agent.runs = urnet::SidecarAgentRunList{
      {"run1", "qwen3.5-coder-480b-instruct", "Qwen 3.5 Coder 480B Instruct",
       Now() - 200 * kMinuteMillis, Now() - 2 * kMinuteMillis, 118, true},
      {"run2", "claude-opus-5-5", "Claude Opus 5.5", Now() - 4000 * kMinuteMillis,
       Now() - 3900 * kMinuteMillis, 1, false}};
  agent.run_count = 2;
  agent.can_message = agent.can_end = true;
  return agent;
}

urnet::SidecarFeedRow ThreadOf() {
  urnet::SidecarFeedRow row;
  row.key = "thread1";
  row.kind = urnet::SidecarFeedKindThread;
  row.at_millis = Now() - 40 * kMinuteMillis;
  row.person = row.verified = true;
  row.to_names = urnet::StringList{"release-notes"};
  row.text =
      "Say what changes for a person, not what changed in the code. Leave out whatever nobody "
      "would notice.";
  row.replies = urnet::SidecarFeedReplyList{
      {"r1", "release-notes", false, "device", true,
       "Six of the 41 change a price or a limit. Do you want them first?", false, false,
       Now() - 30 * kMinuteMillis},
      {"r2", "", true, "", true, "Yes, first, each with its amount.", false, false,
       Now() - 28 * kMinuteMillis},
      {"r3", "helper", false, "", false, "", false, true, Now() - 12 * kMinuteMillis}};
  row.reply_count = 6;
  return row;
}

}  // namespace

void AddBotPreviews(Areas& areas) {
  const auto run = [&areas](const char* name, std::function<Sample()> make) {
    areas.AddPreview(name, {Section::Bot,
                            [make = std::move(make)](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<RunScreen>(
                                  context, std::make_shared<BotLink>());
                              screen->ShowSample(make());
                              return screen;
                            },
                            {}});
  };
  const auto sessions = [&areas](const char* name,
                                 std::function<urnet::SidecarSessionsSnapshot()> make) {
    areas.AddPreview(
        name, {Section::Bot, {}, [make = std::move(make)](const ScreenContext& context) -> Screen* {
                 // its argument is what is searched for
                 ScreenContext all = context;
                 all.route.argument.clear();
                 auto* screen =
                     Gtk::make_managed<SessionsScreen>(all, std::make_shared<BotLink>());
                 screen->ShowSample(make());
                 return screen;
               }});
  };

  const auto harnesses = [&areas](const char* name, std::function<HarnessesScreen::Sample()> make) {
    areas.AddPreview(
        name, {Section::Bot, {}, [make = std::move(make)](const ScreenContext& context) -> Screen* {
                 auto* screen =
                     Gtk::make_managed<HarnessesScreen>(context, std::make_shared<BotLink>());
                 screen->ShowSample(make());
                 return screen;
               }});
  };
  const auto agent = [&areas](const char* name, const char* part,
                              std::function<urnet::SidecarAgentSnapshot()> make) {
    areas.AddPreview(
        name, {Section::Bot, {}, [part, make = std::move(make)](ScreenContext context) -> Screen* {
                 const urnet::SidecarAgentSnapshot sample = make();
                 context.route = AgentRoute(sample.name);
                 auto* screen =
                     Gtk::make_managed<AgentScreen>(context, std::make_shared<BotLink>());
                 screen->ShowSample(sample, part);
                 return screen;
               }});
  };
  const auto shared = [&areas](const char* name,
                               std::function<void(urnet::SidecarTeamAgentPage&)> set,
                               bool gone = false) {
    areas.AddPreview(
        name, {Section::Bot, {}, [set = std::move(set), gone](ScreenContext context) -> Screen* {
                 urnet::SidecarAgentSnapshot sample = AgentOf();
                 context.route = AgentRoute(sample.name);
                 if (gone) {
                   sample.facts.reset();
                   sample.read = SampleRead<urnet::SidecarReadState>("empty");
                 }
                 auto* screen =
                     Gtk::make_managed<AgentScreen>(context, std::make_shared<BotLink>());
                 urnet::SidecarTeamAgentsSnapshot access;
                 auto& page = access.page.emplace();
                 page.name = sample.name;
                 page.read_id = urnet::SidecarReadContent;
                 page.can_manage = page.can_show = true;
                 set(page);
                 screen->ShowSample(sample, "", &access);
                 return screen;
               }});
  };

  // its email address: none, its own, and why it can't have one
  const auto addressed = [&areas](const char* name, const char* state, const char* address) {
    areas.AddPreview(name, {Section::Bot, {}, [state, address](ScreenContext context) -> Screen* {
                              const urnet::SidecarAgentSnapshot sample = AgentOf();
                              context.route = AgentRoute(sample.name);
                              auto* screen = Gtk::make_managed<AgentScreen>(
                                  context, std::make_shared<BotLink>());
                              urnet::SidecarAgentMailAddressSnapshot shown;
                              shown.read = SampleRead<urnet::SidecarReadState>("content");
                              shown.state_id = state;
                              shown.address = address;
                              shown.can_create =
                                  shown.state_id == urnet::SidecarAgentMailAddressNone;
                              shown.can_delete =
                                  shown.state_id == urnet::SidecarAgentMailAddressOwn;
                              screen->ShowSample(sample, "", nullptr, &shown);
                              return screen;
                            }});
  };
  addressed("bot-agent-address", urnet::SidecarAgentMailAddressNone, "writer@lee.ur.xyz");
  addressed("bot-agent-address-own", urnet::SidecarAgentMailAddressOwn, "writer@lee.ur.xyz");
  addressed("bot-agent-address-taken", urnet::SidecarAgentMailAddressTaken, "writer@lee.ur.xyz");
  addressed("bot-agent-address-refused", urnet::SidecarAgentMailAddressRefused, "");

  run("bot-run", [] { return Running(ShortThread()); });
  run("bot-run-no-plan", [] {
    Sample sample = Running(ShortThread());
    auto& status = *sample.plan->status;
    status = {};
    status.state = urnet::SidecarWorkRun;
    status.kind = urnet::SidecarWorkKindNoGoal;
    status.bar = urnet::SidecarWorkBarStriped;
    status.activity = urnet::SidecarWorkActivityWorking;
    status.activity_text = "running go test";
    auto& counts = status.counts.emplace();
    counts.has_files = true;
    counts.files_read = 12;
    counts.files_written = 3;
    counts.files_open = 1;
    counts.tool_calls = 41;
    counts.approvals_waiting = 1;
    sample.plan->has_plan = false;
    return sample;
  });
  run("bot-run-mail", [] { return Running(MailThread()); });
  run("bot-run-calendar", [] { return Running(CalendarThread()); });
  run("bot-new", [] {
    Sample sample;
    sample.run = RunOf();
    sample.run->session.reset();
    sample.run->can_queue = sample.run->can_stop = false;
    sample.run->next.emplace();
    sample.leftOpen = LeftOpenOf(0, 0, false);
    return sample;
  });
  // folders with unsaved work beside the counts, and alone; and where nobody knows of any
  const auto kept = [&run](const char* name, int64_t questions, const char* id) {
    run(name, [questions, id] {
      Sample sample = Running(ShortThread());
      sample.leftOpen = LeftOpenOf(questions, 0, false);
      sample.leftOpen->kept_id = id;
      sample.leftOpen->kept_count = 2;
      sample.leftOpen->nothing_left = false;
      return sample;
    });
  };
  kept("bot-kept", 2, urnet::SidecarLeftOpenKeptWork);
  kept("bot-kept-unread", 0, urnet::SidecarLeftOpenKeptUnread);
  kept("bot-kept-unknown", 0, urnet::SidecarLeftOpenKeptUnknown);
  // the app closed while the agent was at work, and while an enclave was being made
  run("bot-cut-off", [] {
    Sample sample = Running(ShortThread());
    sample.thread->running = false;
    sample.run->session->cut_off = sample.run->can_go_on = true;
    sample.run->can_queue = sample.run->can_stop = false;
    sample.unfinished.emplace().unfinished_count = 1;
    return sample;
  });
  run("bot-long", [] { return Running(LongThread()); });
  run("bot-approval", [] {
    Sample sample = Running(ShortThread());
    sample.run->agents_wait = true;
    sample.approvals = ApprovalOf(
        "git push --force-with-lease origin limiter-fix:refs/heads/limiter-fix\n"
        "in /home/sam/work/api/services/limiter/internal/window/with/a/very/long/folder\n"
        "to https://git.example.com/example/limiter.git");
    return sample;
  });
  // no line of it may end after the slash that begins a path
  run("bot-approval-path", [] {
    Sample sample = Running(ShortThread());
    sample.run->agents_wait = true;
    sample.approvals = ApprovalOf("rm -rf /srv/web/releases/2.9.4 /srv/web/releases/3.0.0");
    return sample;
  });
  run("bot-approval-long", [] {
    Sample sample = Running(ShortThread());
    std::string text = "deploy the following 40 files to https://staging.example.com:\n";
    for (int i = 1; i <= 40; ++i) {
      text += "services/limiter/internal/window/generated/file_" + std::to_string(i) + ".go\n";
    }
    sample.approvals = ApprovalOf(text + "and restart limiter-staging");
    return sample;
  });
  // in the app's words (decision 1161), with what somebody outside wrote in it
  run("bot-approval-parts", [] {
    Sample sample = Running(ShortThread());
    sample.run->agents_wait = true;
    sample.approvals = ApprovalOf("the core's own text, which isn't drawn beside the parts");
    auto& detail = *sample.approvals->approvals->front().detail;
    detail.kind_id = "request";
    detail.action_id = "mail_send";
    WordedMail(detail);
    return sample;
  });
  // a device that was offline when the person went on here may have done it already
  run("bot-approval-away", [] {
    Sample sample = Running(ShortThread());
    sample.run->agents_wait = true;
    sample.approvals = ApprovalOf("the core's own text, which isn't drawn beside the parts");
    auto& detail = *sample.approvals->approvals->front().detail;
    detail.kind_id = "request";
    detail.action_id = "mail_send";
    WordedMail(detail);
    urnet::SidecarApprovalNoteValue device;
    device.id = "device";
    device.kind_id = urnet::SidecarApprovalValueDevice;
    device.text = "workstation in the back office";
    urnet::SidecarApprovalNote away;
    away.id = urnet::SidecarApprovalNoteActOffline;
    away.values = urnet::SidecarApprovalNoteValueList{device};
    detail.warnings->push_back(away);
    sample.thread->stop_asking_id = urnet::SidecarThreadStopAskingFailed;
    return sample;
  });
  // this device may not decide it: where it can be, and never that one of them is on
  run("bot-approval-elsewhere", [] {
    Sample sample = Running(ShortThread());
    urnet::SidecarThreadRow row;
    row.key = "waits1";
    row.version = 1;
    row.kind = urnet::SidecarThreadApproval;
    row.run_id = kRun;
    row.approval.emplace();
    WordedMail(*row.approval);
    row.approval->approval_id = "approval2";
    row.approval->approval_kind = "mail_send";
    row.approval->text = "the core's own text, which isn't drawn beside the parts";
    row.approval->parked = true;
    row.approval->answer_devices =
        urnet::StringList{"Sam's phone", "workstation in the back office", "home-server"};
    sample.thread->waiting = urnet::SidecarThreadRowList{row};
    return sample;
  });
  run("bot-charged", [] {
    Sample sample = Running(ShortThread());
    sample.requests = RequestsOf({ChargedRequest()});
    return sample;
  });
  run("bot-limit", [] {
    Sample sample = Running(ShortThread());
    sample.requests = RequestsOf({LimitRequest()});
    return sample;
  });
  run("bot-key-stop", [] {
    Sample sample = Running(ShortThread());
    sample.requests = RequestsOf({KeyRequest()});
    return sample;
  });
  run("bot-asks-service", [] {
    Sample sample = Running(ShortThread());
    sample.requests = RequestsOf({ServiceRequest()});
    return sample;
  });
  run("bot-question", [] {
    Sample sample = Running(ShortThread());
    sample.questions = QuestionOf();
    return sample;
  });
  run("bot-delivery", [] {
    Sample sample = Running(ShortThread());
    sample.deliveries = DeliveryOf();
    return sample;
  });
  // what a review held in a run that the person attends (T70), and its three ways on
  run("bot-review", [] {
    Sample sample = Running(ShortThread());
    urnet::SidecarRunRequest request;
    request.key = "review";
    request.version = 1;
    request.kind = urnet::SidecarRunRequestSelect;
    request.purpose = urnet::SidecarRunPurposeDeliveryReview;
    request.can_answer = true;
    const auto held = ValuesOf(DeliveryOf().deliveries);
    if (!held.empty()) {
      request.review = held.front().review;
      request.message = held.front().text;
    }
    urnet::SidecarRunRequestOption retry;
    retry.option = "retry";
    retry.choice = urnet::SidecarRunChoiceRetry;
    urnet::SidecarRunRequestOption send;
    send.option = "send anyway";
    send.choice = urnet::SidecarRunChoiceSendAnyway;
    urnet::SidecarRunRequestOption stop;
    stop.option = "stop";
    stop.choice = urnet::SidecarRunChoiceStop;
    request.options = urnet::SidecarRunRequestOptionList{retry, send, stop};
    sample.requests = RequestsOf({request});
    return sample;
  });
  run("bot-notice", [] {
    Sample sample = Running(ShortThread());
    sample.requests = RequestsOf({NoticeRequest()});
    sample.sheet = "notice";
    return sample;
  });
  run("bot-offline", [] {
    Sample sample = Running(ShortThread());
    sample.thread->follow = urnet::SidecarThreadReconnecting;
    sample.thread->steering = urnet::StringList{"Also say what the store costs at a start."};
    sample.run->notice.emplace();
    sample.run->notice->id = urnet::SidecarBotNoticeSendFailed;
    // the core's own words, which the page never shows
    sample.run->notice->text = "the harness config cannot be read now: no config follower";
    sample.run->draft = "And run the whole suite once more.";
    sample.run->can_send = true;
    return sample;
  });
  run("bot-failed", [] {
    Sample sample;
    sample.run.emplace();
    sample.run->version = 1;
    sample.run->read = SampleRead<urnet::SidecarReadState>("failed", "none", true);
    return sample;
  });
  run("bot-failed-kept", [] {
    Sample sample;
    sample.run.emplace();
    sample.run->version = 1;
    sample.run->read = SampleRead<urnet::SidecarReadState>("failed", "none", true);
    sample.run->draft = "And run the whole suite once more.";
    return sample;
  });
  run("bot-pick-model", [] {
    Sample sample;
    sample.run = RunOf();
    sample.run->session.reset();
    sample.run->model.reset();
    sample.run->can_queue = false;
    sample.run->can_stop = false;
    sample.run->notice.emplace();
    sample.run->notice->id = urnet::SidecarBotNoticeSendFailed;
    sample.run->notice->failed_id = urnet::SidecarBotFailedPickModel;
    sample.run->draft = "Fix the test that fails now and then.";
    sample.run->can_send = true;
    return sample;
  });
  run("bot-no-model", [] {
    Sample sample;
    sample.run = RunOf();
    sample.run->session.reset();
    sample.run->model.reset();
    sample.run->can_queue = sample.run->can_stop = false;
    sample.run->draft = "Fix the test that fails now and then.";
    sample.run->no_model = NoModelOf();
    return sample;
  });
  run("bot-stop-charged", [] {
    Sample sample = Running(ShortThread());
    sample.run->model->stop_charged = true;
    return sample;
  });
  run("bot-hold", [] {
    Sample sample = Running(ShortThread());
    sample.run->model->hold_reason = urnet::SidecarBotHoldTierOff;
    sample.run->model->local_model = "Gemma 4 E4B";
    sample.run->draft = "/";
    sample.run->commands = urnet::StringList{"new", "compact", "model"};
    return sample;
  });
  run("bot-deadline", [] {
    Sample sample = Running(ShortThread());
    sample.deadline = DeadlineOf();
    return sample;
  });
  run("bot-details", [] {
    Sample sample = Running(ShortThread());
    sample.deadline = DeadlineOf();
    sample.sheet = "details";
    return sample;
  });
  run("bot-due", [] {
    Sample sample = Running(ShortThread());
    sample.deadline = DeadlineOf();
    sample.sheet = "due";
    return sample;
  });
  run("bot-next", [] {
    Sample sample;
    sample.run = RunOf();
    sample.run->session.reset();
    sample.run->next.emplace();
    sample.run->next->fallback = "Gemma 4 E4B";
    sample.sheet = "next";
    return sample;
  });
  run("bot-compact", [] {
    Sample sample = Running(ShortThread());
    sample.run->compact.emplace();
    sample.run->compact->state = urnet::SidecarBotCompactReady;
    sample.run->compact->context_tokens = 119'000;
    sample.run->compact->context_window = 131'072;
    return sample;
  });
  run("bot-model", [] {
    Sample sample = Running(ShortThread());
    sample.run->model_change.emplace();
    auto& change = *sample.run->model_change;
    change.version = 1;
    change.state = urnet::SidecarBotModelChangeReady;
    change.from_model = "Claude Opus 5.5";
    change.to_model = "Qwen 3.5 Coder 480B Instruct in a trusted execution environment";
    change.context_tokens = 54'000;
    change.write_nano_usd = 67'500'000;
    change.read_nano_usd = 2'812'500;
    change.cached_percent = 88;
    return sample;
  });

  sessions("bot-sessions", SessionsOf);
  sessions("bot-sessions-joined", JoinedOf);
  sessions("bot-sessions-cut-off", [] {
    urnet::SidecarSessionsSnapshot cut = SessionsOf();
    cut.rows->front().cut_off = true;
    return cut;
  });
  sessions("bot-sessions-switch", SwitchOf);
  // the team's policy: the sessions stand, and none of another device can be joined
  sessions("bot-sessions-denied", [] {
    urnet::SidecarSessionsSnapshot denied = SessionsOf();
    denied.join_denied_by = urnet::SidecarHarnessDeniedByPolicy;
    for (auto& row : *denied.rows) {
      if (!row.holder_device_id.empty()) row.action = urnet::SidecarSessionActionUnavailable;
    }
    return denied;
  });
  sessions("bot-sessions-join-denied", [] {
    urnet::SidecarSessionsSnapshot denied = JoinedOf();
    denied.join->state = urnet::SidecarSessionJoinEnded;
    denied.join->error_id = urnet::SidecarUnlockNotInstalled;
    denied.join_list.reset();
    denied.join_rows.reset();
    denied.join_texts.reset();
    return denied;
  });
  sessions("bot-sessions-empty", [] {
    urnet::SidecarSessionsSnapshot none;
    none.version = 1;
    none.read = SampleRead<urnet::SidecarReadState>("empty");
    return none;
  });
  sessions("bot-sessions-unavailable", [] {
    urnet::SidecarSessionsSnapshot none;
    none.version = 1;
    none.read = SampleRead<urnet::SidecarReadState>("unavailable");
    none.read->error_id = urnet::SidecarSessionErrorNoHarness;
    return none;
  });

  harnesses("bot-harnesses", [] { return HarnessesOf(4); });
  harnesses("bot-harnesses-many", [] { return HarnessesOf(30); });
  harnesses("bot-harnesses-agents", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    sample.open = "device:d2";
    return sample;
  });
  harnesses("bot-harnesses-key", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    auto& key = *sample.page->key;
    key.state = urnet::SidecarHarnessKeyReview;
    key.review = 1;
    key.network_id = "0191c7a0-4f8e-7b11-9b3a-2f6d1c0e5a77";
    key.device_id = "0191c7a0-9a02-7c45-8d10-7e4b9f3c2d18";
    key.fingerprint = "SHA256:Zk0rG3v8uQe1mXb7cT5yLw9sHd2fJn4pRa6oViKxEtU";
    return sample;
  });
  // the network's setting: no device is in the rows then
  harnesses("bot-harnesses-denied", [] {
    HarnessesScreen::Sample sample;
    auto& page = sample.page.emplace();
    page.version = 1;
    page.read = SampleRead<urnet::SidecarReadState>("empty");
    page.devices_denied_by = urnet::SidecarHarnessDeniedByFeature;
    page.here = urnet::SidecarHarnessHere{urnet::SidecarHarnessReady, 1};
    return sample;
  });
  // as an app attached to `ur` reads the member's other devices
  harnesses("bot-harnesses-refused", [] {
    HarnessesScreen::Sample sample;
    auto& page = sample.page.emplace();
    page.version = 1;
    page.read = SampleRead<urnet::SidecarReadState>("empty");
    page.read->error_id = urnet::SidecarHarnessErrorRefused;
    page.here = urnet::SidecarHarnessHere{urnet::SidecarHarnessReady, 1};
    return sample;
  });
  harnesses("bot-create", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    sample.plans = LaunchOf();
    return sample;
  });
  // a network whose storage is on its own devices
  harnesses("bot-create-no-room", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    sample.plans = LaunchOf();
    auto& launch = *sample.plans->launch;
    launch.provider.clear();
    launch.reserve_nano_usd = launch.shape_more_nano_usd = launch.seller_count = 0;
    launch.sellers_reason = urnet::SidecarComputeReasonNoRoom;
    sample.plans->sellers.reset();
    sample.plans->shapes = urnet::StringList{launch.shape};
    sample.plans->button->state = urnet::SidecarComputeButtonOff;
    sample.plans->button->reason = urnet::SidecarComputeReasonNoRoom;
    return sample;
  });
  harnesses("bot-create-terms", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    sample.plans = TermsOf();
    return sample;
  });
  harnesses("bot-create-mail-terms", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    sample.plans = MailTermsOf();
    return sample;
  });
  harnesses("bot-create-credit-first", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    sample.plans = RefusedOf(urnet::SidecarComputeErrorCreditFirst);
    return sample;
  });
  harnesses("bot-create-device-limit", [] {
    HarnessesScreen::Sample sample = HarnessesOf(4);
    sample.plans = RefusedOf(urnet::SidecarComputeErrorDeviceLimit);
    return sample;
  });
  agent("bot-agent", "", AgentOf);
  agent("bot-agent-runs", "runs", AgentOf);
  agent("bot-agent-summaries", "summaries", AgentOf);
  agent("bot-agent-thread", "threads", [] {
    urnet::SidecarAgentSnapshot sample = AgentOf();
    sample.open_thread_key = "thread1";
    sample.thread = ThreadOf();
    return sample;
  });
  // what the team may do with it, and the answers that wait for the person's word
  shared("bot-agent-team-off", [](urnet::SidecarTeamAgentPage&) {});
  shared("bot-agent-team-shown", [](urnet::SidecarTeamAgentPage& page) { page.shown = true; });
  shared("bot-agent-team-people", [](urnet::SidecarTeamAgentPage& page) {
    page.shown = true;
    page.access = GuestsOf();
  });
  shared("bot-agent-team-elsewhere", [](urnet::SidecarTeamAgentPage& page) {
    page.can_manage = page.can_show = false;
    page.answered_on_name = "studio";
  });
  // a session of another maker's harness: before it is shown, without a folder, while the copy
  // is made, and once it is there
  const auto copied = [&shared](const char* name,
                                std::function<void(urnet::SidecarTeamAgentPage&)> set) {
    shared(name, [set](urnet::SidecarTeamAgentPage& page) {
      page.is_copied = true;
      page.harness_name = "Claude Code";
      page.folder =
          "/home/ana/projects/customers/northwind/warehouse-planning-and-forecasting/service";
      set(page);
    });
  };
  copied("bot-agent-team-copy", [](urnet::SidecarTeamAgentPage&) {});
  copied("bot-agent-team-copy-no-folder", [](urnet::SidecarTeamAgentPage& page) {
    page.folder.clear();
    page.harness_name.clear();
  });
  copied("bot-agent-team-copy-making",
         [](urnet::SidecarTeamAgentPage& page) { page.is_changing = true; });
  copied("bot-agent-team-copy-shown", [](urnet::SidecarTeamAgentPage& page) {
    page.shown = true;
    page.copied_file_count = 1284;
  });
  copied("bot-agent-team-copy-left-out", [](urnet::SidecarTeamAgentPage& page) {
    page.shown = true;
    page.copied_file_count = 1284;
    page.left_out_file_count = 3;
    page.access = GuestsOf();
  });
  const auto answered = [&shared](const char* name, const std::string& text,
                                  std::function<void(urnet::SidecarTeamAgentWaitingAnswer&)> set) {
    shared(name, [text, set](urnet::SidecarTeamAgentPage& page) {
      page.shown = true;
      page.access = GuestsOf();
      urnet::SidecarTeamAgentWaitingAnswer answer;
      answer.id = "a1";
      answer.agent_name = page.name;
      answer.person_name = "ana@example.com";
      answer.task_text = "Why does the front page load twice?";
      answer.text = text;
      answer.until_millis = 1'798'300'000'000;
      answer.can_send = true;
      set(answer);
      page.answers = std::vector<urnet::SidecarTeamAgentWaitingAnswer>{answer};
    });
  };
  const std::string said = "The script is named in two places. I removed the second one.";
  std::string longer;
  for (int line = 1; line <= 80; ++line)
    longer += std::to_string(line) + ". A line of a long answer, as it was written.\n";
  answered("bot-agent-answer", said, [](urnet::SidecarTeamAgentWaitingAnswer&) {});
  answered("bot-agent-answer-whole", longer, [](urnet::SidecarTeamAgentWaitingAnswer&) {});
  answered("bot-agent-answer-long", longer, [](urnet::SidecarTeamAgentWaitingAnswer& answer) {
    answer.can_send = false;
    answer.blocked_id = urnet::SidecarAgentBlockedLong;
  });
  // the session itself is gone, and its answer and the access are still decided on
  shared(
      "bot-agent-team-gone",
      [said](urnet::SidecarTeamAgentPage& page) {
        page.can_show = false;
        page.access = GuestsOf();
        urnet::SidecarTeamAgentWaitingAnswer answer;
        answer.id = "a1";
        answer.agent_name = page.name;
        answer.person_name = "ana@example.com";
        answer.task_text = "Why does the front page load twice?";
        answer.text = said;
        answer.until_millis = 1'798'300'000'000;
        answer.can_send = true;
        page.answers = std::vector<urnet::SidecarTeamAgentWaitingAnswer>{answer};
      },
      true);
  answered("bot-agent-answer-ended", said, [](urnet::SidecarTeamAgentWaitingAnswer& answer) {
    answer.can_send = false;
    answer.blocked_id = urnet::SidecarAgentBlockedEnded;
  });
  answered("bot-agent-answer-sending", said, [](urnet::SidecarTeamAgentWaitingAnswer& answer) {
    answer.is_sending = true;
  });
  run("bot-run-teammate", [] {
    ThreadSample thread;
    thread.Person("Read the notes, then wait.");
    thread.Answer("Done. I wait for the next task.");
    auto& guest = thread.Add(urnet::SidecarThreadUser,
                             "Why does the front page load twice?\nSee https://example.com/ too.");
    guest.untrusted = guest.is_guest = true;
    guest.guest_name = "ana@example.com";
    return Running(thread.Take());
  });
  // the person started it, so its session has a switch of its own
  agent("bot-agent-skills", "", [] {
    urnet::SidecarAgentSnapshot sample = AgentOf();
    sample.facts->parent_name.clear();
    sample.can_set_skill_library = sample.skill_library_on = true;
    return sample;
  });
  agent("bot-agent-skills-unsaved", "", [] {
    urnet::SidecarAgentSnapshot sample = AgentOf();
    sample.facts->parent_name.clear();
    sample.can_set_skill_library = true;
    sample.skill_library_error_id = urnet::SidecarSkillLibraryErrorGone;
    return sample;
  });
  // it was stopped, its end was asked for, and it has ended
  agent("bot-agent-stopped", "", [] {
    urnet::SidecarAgentSnapshot sample = AgentOf();
    sample.facts->state = urnet::SidecarAgentStateIdle;
    sample.facts->stopped = true;
    sample.end_outcome = urnet::SidecarAgentEndUnsure;
    return sample;
  });
  agent("bot-agent-ending", "", [] {
    urnet::SidecarAgentSnapshot sample = AgentOf();
    sample.can_end = false;
    sample.ending = true;
    return sample;
  });
  agent("bot-agent-ended", "", [] {
    urnet::SidecarAgentSnapshot sample = AgentOf();
    sample.can_end = sample.can_message = false;
    sample.end_outcome = urnet::SidecarAgentEndDone;
    return sample;
  });
  agent("bot-agent-gone", "", [] {
    urnet::SidecarAgentSnapshot gone;
    gone.version = 1;
    gone.name = "release-notes";
    gone.read = SampleRead<urnet::SidecarReadState>("empty");
    return gone;
  });
  // what a call waits for, each in its own words
  run("bot-needs", [] {
    ThreadSample thread;
    thread.Person("Finish the release.");
    for (const char* needs :
         {urnet::SidecarThreadNeedsApproval, urnet::SidecarThreadNeedsFile,
          urnet::SidecarThreadNeedsDisclosure, urnet::SidecarThreadNeedsConnection,
          urnet::SidecarThreadNeedsConfirmation, "of a later release"}) {
      auto& waits = thread.Tool("bash", "make release", urnet::SidecarThreadToolParked);
      waits.needs = needs;
      waits.needs_of = "services/limiter/internal/window/generated/window_test.go";
      waits.parked_on = "the core's own words, which aren't shown";
    }
    for (const char* cause : {"person", "approval", "job", "provider", "key", "later"}) {
      urnet::SidecarThreadLineView line;
      line.what = urnet::SidecarThreadLineWaited;
      line.text = "the core's own words, which aren't shown";
      line.first = 4 * kMinuteMillis;
      line.wait_cause = cause;
      thread.Add(urnet::SidecarThreadLine).line = line;
    }
    return Running(thread.Take());
  });
  // a call that waits for something private, and one that `ur` refused since it has no
  // field for that
  run("bot-private", [] {
    ThreadSample thread;
    thread.Person("Push the image to the registry.");
    auto& waits = thread.Tool("bash", "docker login --username example registry.example.com",
                              urnet::SidecarThreadToolParked);
    waits.needs = urnet::SidecarThreadNeedsPrivateInput;
    thread.Tool("bash", "docker login --username example registry.example.com",
                urnet::SidecarThreadToolFailed,
                "human input: use a device with a secure dialog and registered presence key\n");
    thread.Answer(
        "I can't sign in to the registry from here: it needs a password that only you may "
        "type. The image is built and tagged.");
    return Running(thread.Take());
  });
  run("bot-run-secrets", [] {
    Sample sample = Running(ShortThread());
    sample.secrets = SecretsOf(kRun);
    return sample;
  });
  run("bot-run-attached", [] {
    Sample sample = Running(ShortThread());
    sample.attached = AttachedOf();
    return sample;
  });
  run("bot-run-feed", [] {
    Sample sample = Running(ShortThread());
    sample.feed = FeedScreen::Sample{FeedOf(), std::nullopt, std::nullopt};
    return sample;
  });
  const auto feed = [&areas](const char* name, std::function<FeedScreen::Sample()> make) {
    areas.AddPreview(
        name, {Section::Bot, {}, [make = std::move(make)](const ScreenContext& context) -> Screen* {
                 auto* screen = Gtk::make_managed<FeedScreen>(context, std::make_shared<BotLink>());
                 screen->ShowSample(make());
                 return screen;
               }});
  };
  feed("bot-feed", [] {
    return FeedScreen::Sample{FeedOf(),
                              ApprovalOf("git push origin main\nto https://git.example.com/"
                                         "example/limiter.git"),
                              std::nullopt};
  });
  feed("bot-feed-writing", [] {
    FeedScreen::Sample sample{FeedOf(), std::nullopt, std::nullopt};
    sample.feed.draft = "@lim";
    sample.feed.draft_version = 1;
    sample.feed.draft_cursor = 4;
    sample.feed.mentioning = true;
    sample.feed.mentions = sample.feed.agents;
    sample.feed.mention_count = static_cast<int64_t>(ValuesOf(sample.feed.agents).size());
    sample.feed.mention_all = true;
    return sample;
  });
  feed("bot-feed-failed", [] {
    FeedScreen::Sample sample;
    sample.feed.version = 1;
    sample.feed.agents_read = sample.feed.read =
        SampleRead<urnet::SidecarReadState>("failed", "none", true);
    return sample;
  });
  feed("bot-feed-empty", [] {
    FeedScreen::Sample sample;
    sample.feed.version = 1;
    sample.feed.agents_read = sample.feed.read = SampleRead<urnet::SidecarReadState>("empty");
    return sample;
  });
  const auto leftOpen = [&areas](const char* name,
                                 std::function<urnet::SidecarLeftOpenSnapshot()> make) {
    areas.AddPreview(
        name, {Section::Bot, {}, [make = std::move(make)](const ScreenContext& context) -> Screen* {
                 auto* screen =
                     Gtk::make_managed<LeftOpenScreen>(context, std::make_shared<BotLink>());
                 screen->ShowSample(make());
                 return screen;
               }});
  };
  leftOpen("bot-left-open", LeftOpenListOf);
  leftOpen("bot-left-open-item", LeftOpenItemSampleOf);
  leftOpen("bot-left-open-finish", [] { return LeftOpenReviewOf(urnet::SidecarLeftOpenFinish); });
  leftOpen("bot-left-open-drop", [] { return LeftOpenReviewOf(urnet::SidecarLeftOpenDrop); });
  leftOpen("bot-left-open-empty", [] {
    urnet::SidecarLeftOpenSnapshot none;
    none.version = 1;
    none.read = SampleRead<urnet::SidecarReadState>("empty");
    none.kept_id = urnet::SidecarLeftOpenKeptNone;
    none.nothing_left = true;
    return none;
  });
  leftOpen("bot-left-open-kept", [] {
    urnet::SidecarLeftOpenSnapshot kept;
    kept.version = 1;
    kept.read = SampleRead<urnet::SidecarReadState>("empty");
    kept.kept_id = urnet::SidecarLeftOpenKeptWork;
    kept.kept_count = 2;
    return kept;
  });
  const auto attached = [&areas](const char* name,
                                 std::function<urnet::SidecarAttachedRunsSnapshot()> make) {
    areas.AddPreview(
        name, {Section::Bot, {}, [make = std::move(make)](const ScreenContext& context) -> Screen* {
                 auto* screen =
                     Gtk::make_managed<AttachedScreen>(context, std::make_shared<BotLink>());
                 screen->ShowSample(make());
                 return screen;
               }});
  };
  attached("bot-attached", [] { return AttachedOf(); });
  attached("bot-attached-ask", [] { return AttachedOf(1); });
  attached("bot-attached-run", [] { return AttachedOf(2); });
  attached("bot-attached-queued", [] { return AttachedOf(3); });
  // what a task for an open session needs first (T20, T86)
  for (const auto& [name, step] :
       {std::pair("bot-attached-choose", "choose"), std::pair("bot-attached-tiers", "tiers"),
        std::pair("bot-attached-failed", "failed"), std::pair("bot-attached-none", "no_session")}) {
    areas.AddPreview(
        name,
        {Section::Bot, {}, [step = std::string(step)](const ScreenContext& context) -> Screen* {
           auto* screen = Gtk::make_managed<AttachedScreen>(context, std::make_shared<BotLink>());
           screen->ShowSample(AttachedOf());
           const auto sheet = std::make_shared<std::unique_ptr<AttachedTask>>();
           screen->signal_map().connect([screen, sheet, context, step] {
             if (*sheet) return;
             *sheet = std::make_unique<AttachedTask>(*screen, context, "offer", [] {});
             (*sheet)->ShowSample(SendOf(step));
           });
           return screen;
         }});
  }
  areas.AddPreview("bot-instructions",
                   {Section::Bot, {}, [](const ScreenContext& context) -> Screen* {
                      auto* screen = Gtk::make_managed<InstructionsScreen>(
                          context, std::make_shared<BotLink>());
                      screen->ShowSample(InstructionsOf());
                      return screen;
                    }});
  const auto remote = [&areas](const char* name,
                               std::function<urnet::SidecarThreadSnapshot()> make) {
    areas.AddPreview(
        name, {Section::Bot, {}, [make = std::move(make)](const ScreenContext& context) -> Screen* {
                 ScreenContext at = context;
                 at.route =
                     RemoteRoute({"device:d2", "a4", "run-release-notes",
                                  "Dana's laptop in the back office", "Write the release notes"});
                 auto* screen = Gtk::make_managed<RemoteScreen>(at, std::make_shared<BotLink>());
                 screen->ShowSample(make());
                 return screen;
               }});
  };
  // a session of a remote harness, whose agent works and asks: `method` is what
  const auto asking = [](const std::string& method) {
    urnet::SidecarThreadSnapshot thread = ShortThread();
    thread.running = true;
    thread.can = urnet::SidecarThreadCan{true, true, true, true};
    thread.told.emplace();
    thread.files_elsewhere = true;
    urnet::SidecarThreadRow row;
    row.key = "asks1";
    row.version = 1;
    row.kind = urnet::SidecarThreadRequest;
    row.request.emplace();
    row.request->request_id = "asks1";
    row.request->method = method;
    row.request->message = "Which of the two versions do the notes start from?";
    row.request->options = urnet::StringList{"2.9.4, the last one that was announced",
                                             "3.0.0, which only the testers have"};
    thread.waiting = urnet::SidecarThreadRowList{row};
    return thread;
  };
  remote("bot-session-asks", [asking] { return asking(urnet::SidecarRunRequestSelect); });
  remote("bot-session-charged", [asking] {
    urnet::SidecarThreadSnapshot thread = asking(urnet::SidecarRunRequestSelect);
    auto& request = *thread.waiting->front().request;
    request.message = "The connection to the provider broke off.";
    request.options = urnet::StringList{"Retry", "Stop"};
    request.maybe_charged = true;
    return thread;
  });
  // the answer didn't go out, and neither did a message, for all that is known
  remote("bot-session-unsure", [asking] {
    urnet::SidecarThreadSnapshot thread = asking(urnet::SidecarRunRequestInput);
    thread.told->failed = urnet::SidecarThreadToldSay;
    thread.told->failed_id = urnet::SidecarThreadTellUnsure;
    return thread;
  });
  remote("bot-session-answer-lost", [asking] {
    urnet::SidecarThreadSnapshot thread = asking(urnet::SidecarRunRequestConfirm);
    thread.told->failed = urnet::SidecarThreadToldAnswer;
    thread.told->failed_id = urnet::SidecarThreadTellUnsure;
    thread.told->request_id = "asks1";
    return thread;
  });
  // one that ran on an error, on an agent that takes nothing from here
  remote("bot-session", [asking] {
    urnet::SidecarThreadSnapshot thread = asking("connect");
    thread.running = false;
    thread.can.reset();
    urnet::SidecarThreadRow ended;
    ended.key = "ended";
    ended.version = 1;
    ended.kind = urnet::SidecarThreadLine;
    ended.line.emplace();
    ended.line->what = urnet::SidecarThreadLineFailed;
    ended.line->text = "engine: 502 from upstream";
    ended.line->failed_id = urnet::SidecarThreadFailedEngineFailed;
    thread.rows->push_back(ended);
    thread.follow_up = urnet::StringList{"And name who fixed each of them."};
    thread.incomplete = true;
    return thread;
  });
  remote("bot-session-stopped", [] {
    urnet::SidecarThreadSnapshot thread = LongThread();
    thread.follow = urnet::SidecarThreadEnded;
    thread.link_error_id = urnet::SidecarThreadLinkStoppedCredit;
    return thread;
  });
  remote("bot-session-held", [] {
    urnet::SidecarThreadSnapshot thread = LongThread();
    thread.follow = urnet::SidecarThreadEnded;
    thread.link_error_id = urnet::SidecarThreadLinkStoppedHold;
    return thread;
  });
  remote("bot-session-older", [] {
    urnet::SidecarThreadSnapshot thread;
    thread.version = 1;
    thread.read = SampleRead<urnet::SidecarReadState>("unavailable");
    thread.read->error_id = thread.link_error_id = urnet::SidecarThreadLinkOlder;
    thread.follow = urnet::SidecarThreadEnded;
    return thread;
  });
  areas.AddPreview("bot-exits", {Section::Bot, {}, [](const ScreenContext& context) -> Screen* {
                                   auto* screen = Gtk::make_managed<ExitsScreen>(
                                       context, std::make_shared<BotLink>());
                                   screen->ShowSample(ExitsOf());
                                   return screen;
                                 }});
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
