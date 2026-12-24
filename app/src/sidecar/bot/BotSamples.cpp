// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/BotSamples.hpp"

#ifdef UR_DEVELOPER_SHELL

#include <vector>

#include "sidecar/Page.hpp"

namespace urnw::sidecar::bot {

// ---- what waits on the person ------------------------------------------------------

urnet::SidecarAgentApprovalsSnapshot ApprovalOf(const std::string& text) {
  urnet::SidecarAgentApprovalsSnapshot snapshot;
  snapshot.version = 1;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.agent_id = kAgent;
  urnet::SidecarAgentApproval approval;
  approval.key = "approval1";
  approval.version = 1;
  approval.agent_id = kAgent;
  approval.run_id = kRun;
  approval.tainted = true;
  approval.detail.emplace();
  approval.detail->text = text;
  approval.detail->offers_approve = approval.detail->can_approve = approval.detail->can_deny = true;
  snapshot.approvals = urnet::SidecarAgentApprovalList{approval};
  return snapshot;
}

urnet::SidecarDeliveriesSnapshot DeliveryOf() {
  urnet::SidecarDeliveriesSnapshot snapshot;
  snapshot.version = 1;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  urnet::SidecarDelivery delivery;
  delivery.key = "delivery1";
  delivery.revision = 2;
  delivery.run_id = kRun;
  delivery.text =
      "POST /repos/example/limiter/pulls\ntitle: Count right after a restart\n\nReads the "
      "stored window before the first request is counted.";
  delivery.expires_at_millis = Now() + 600 * kMinuteMillis;
  delivery.can_send = delivery.can_refuse = true;
  delivery.review.emplace();
  auto& review = *delivery.review;
  review.severity = urnet::SidecarReviewSeverityMajor;
  review.model = "Gemma 4 E4B";
  review.reasons = urnet::SidecarDeliveryReasonList{
      {"Every request after a restart is counted, whichever client sends it and however many of "
       "them "
       "come in at once",
       "Two requests that come in while the window is read are let through without being counted.",
       "TestRestartBurst sends 200 and counts 198."}};
  urnet::SidecarDeliveryAction act;
  act.kind = "Pull request";
  act.subject = "Count right after a restart";
  act.fields =
      urnet::SidecarDeliveryFieldList{{"Repository", "example/limiter"}, {"Branch", "limiter-fix"}};
  review.actions = urnet::SidecarDeliveryActionList{act};
  snapshot.deliveries = urnet::SidecarDeliveryList{delivery};
  return snapshot;
}

// ---- the agents' feed --------------------------------------------------------------

urnet::SidecarAgentsFeedSnapshot FeedOf() {
  urnet::SidecarAgentsFeedSnapshot feed;
  feed.version = 1;
  feed.agents_read = SampleRead<urnet::SidecarReadState>("content");
  feed.read = SampleRead<urnet::SidecarReadState>("content");
  feed.active_count = 3;
  feed.unlisted_count = 2;
  urnet::SidecarFeedAgentList agents;
  const auto agent = [&agents](const char* name, const char* state, const char* activity) {
    urnet::SidecarFeedAgent made;
    made.key = name;
    made.version = 1;
    made.host_name = name;
    made.harness = "workstation";
    made.model = "Claude Opus 5.5";
    made.state = state;
    made.activity = activity;
    made.active = made.trusted = true;
    made.updated_at_millis = Now() - 2 * kMinuteMillis;
    agents.push_back(made);
  };
  agent("limiter-fix", "waiting", "Waits for your answer");
  agent("release-notes", "working", "Reads the last 40 changes");
  agent("a-very-long-name-of-an-agent-that-does-not-fit", "working", "Runs the tests");
  agent("docs", "idle", "");
  SampleRows(feed.agent_list, feed.agents, agents);

  urnet::SidecarFeedRowList rows;
  const auto row = [&rows](const char* kind, const char* from, const std::string& text,
                           int64_t minutes) -> urnet::SidecarFeedRow& {
    urnet::SidecarFeedRow made;
    made.key = "row" + std::to_string(rows.size());
    made.version = 1;
    made.kind = kind;
    made.agent_name = from;
    made.host_name = "workstation";
    made.text = text;
    made.verified = true;
    made.at_millis = Now() - minutes * kMinuteMillis;
    rows.push_back(made);
    return rows.back();
  };
  auto& thread =
      row(urnet::SidecarFeedKindThread, "limiter-fix",
          "The restart test passes 200 times. Does the release need a note about it, or is "
          "the changelog enough?",
          3);
  thread.to_names = urnet::StringList{"release-notes"};
  urnet::SidecarFeedReply reply;
  reply.key = "reply1";
  reply.agent_name = "release-notes";
  reply.verified = true;
  reply.text = "The changelog is enough. I took your line as it is.";
  reply.at_millis = Now() - kMinuteMillis;
  thread.replies = urnet::SidecarFeedReplyList{reply};
  thread.reply_count = 4;
  row(urnet::SidecarFeedKindStatus, "release-notes", "Reads the last 40 changes", 6).state =
      "working";
  row(urnet::SidecarFeedKindSummary, "docs",
      "The page about limits says what happens at a restart now. Two links in it were old and "
      "point to "
      "the right section.",
      48);
  row(urnet::SidecarFeedKindLaunch, "counter-test",
      "Find out why the limiter lets a burst through right after a restart", 92);
  rows.back().parent_name = "limiter-fix";
  feed.item_count = static_cast<int64_t>(rows.size());
  SampleRows(feed.list, feed.rows, rows);
  feed.recipients.emplace();
  feed.recipients->kind = urnet::SidecarFeedToAll;
  return feed;
}

// ---- secrets that were found -------------------------------------------------------

urnet::SidecarPrivacySnapshot SecretsOf(const std::string& run) {
  urnet::SidecarPrivacySnapshot secrets;
  secrets.Version = 1;
  secrets.Run = run;
  secrets.Questions = 2;
  secrets.DeviceOnly = true;
  urnet::SidecarPrivacyRow key;
  key.Key = "secret1";
  key.Kind = "Example Cloud access key";
  key.KindClass = "vendor";
  key.Tail = "k7Qz";
  key.MaskedContext =
      "EXAMPLE_CLOUD_KEY=\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022k7Qz go run ./cmd/deploy "
      "--stage staging";
  key.Run = run;
  key.Place = "The output of a command";
  key.FirstSeenMs = Now() - 4 * kMinuteMillis;
  key.CanRedact = key.CanKeep = key.CanRedactAll = key.Recommended = true;
  urnet::SidecarPrivacyCaveat sent;
  sent.Provider = "Example Models";
  sent.Model = "Claude Opus 5.5";
  sent.Label = "AP";
  sent.AtMs = Now() - 3 * kMinuteMillis;
  sent.Rotate = true;
  key.Caveats = urnet::SidecarPrivacyCaveatList{sent};
  urnet::SidecarPrivacyRow other;
  other.Key = "secret2";
  other.KindClass = "entropy";
  other.Tail = "9f2c";
  other.MaskedContext = "token: \u2022\u2022\u2022\u20229f2c";
  other.Run = run;
  other.CanRedact = other.CanKeep = true;
  secrets.Entries = urnet::SidecarPrivacyRowList{key, other};
  return secrets;
}

// ---- what is left open -------------------------------------------------------------

urnet::SidecarLeftOpenSnapshot LeftOpenListOf() {
  urnet::SidecarLeftOpenSnapshot open;
  open.version = 1;
  open.read = SampleRead<urnet::SidecarReadState>("content");
  open.can_search = true;
  open.finish_count = 3;
  urnet::SidecarLeftOpenGroupList groups;
  const auto group = [&groups](const char* key, const char* kind, const char* repository,
                               int64_t rows, int64_t finish) {
    urnet::SidecarLeftOpenGroup made;
    made.key = key;
    made.kind = kind;
    made.repository = repository;
    made.row_count = made.match_count = rows;
    made.finish_count = finish;
    groups.push_back(made);
  };
  group("waiting", urnet::SidecarLeftOpenWaiting, "", 1, 0);
  group("limiter", urnet::SidecarLeftOpenRepository, "example/limiter", 3, 2);
  group("closed", urnet::SidecarLeftOpenClosed, "", 1, 0);
  open.groups = groups;
  urnet::SidecarLeftOpenRowList rows;
  const auto row = [&rows](const char* key, const char* in, const char* kind, const char* title,
                           int64_t hours) -> urnet::SidecarLeftOpenRow& {
    urnet::SidecarLeftOpenRow made;
    made.key = key;
    made.version = 1;
    made.group_key = in;
    made.kind = kind;
    made.title = title;
    made.state = urnet::SidecarLeftOpenStateOpen;
    made.since_millis = Now() - hours * 60 * kMinuteMillis;
    made.repository = "example/limiter";
    made.device_name = "workstation";
    made.can_finish = made.can_drop = true;
    rows.push_back(made);
    return rows.back();
  };
  auto& question =
      row("open1", "waiting", urnet::SidecarLeftOpenQuestion,
          "Should a request that comes in while the stored window is read wait for it?", 26);
  question.amber = question.can_recommend = true;
  question.can_drop = false;
  row("open2", "limiter", urnet::SidecarLeftOpenWork,
      "A branch with the old counter, not merged, and the test for a clock that jumps", 50)
      .branch = "limiter-old-counter";
  row("open3", "limiter", urnet::SidecarLeftOpenWork, "Three commits that nothing else holds", 71)
      .branch = "limiter-clock";
  auto& problem = row("open4", "limiter", urnet::SidecarLeftOpenProblem,
                      "The nightly check could not read the store", 74);
  problem.untrusted = true;
  problem.run_count = 4;
  auto& closed = row("open5", "closed", urnet::SidecarLeftOpenWork, "Rename the package", 120);
  closed.state = urnet::SidecarLeftOpenStateDropped;
  closed.closed_millis = Now() - 90 * 60 * kMinuteMillis;
  closed.can_finish = closed.can_drop = false;
  closed.can_restore = true;
  closed.restore_until_millis = Now() + 20LL * 24 * 60 * kMinuteMillis;
  auto& dropped = row("open6", "closed", urnet::SidecarLeftOpenQuestion,
                      "Send the release notes to the mailing list", 45);
  dropped.state = urnet::SidecarLeftOpenStateDropped;
  dropped.closed_millis = Now() - 20 * kMinuteMillis;
  dropped.closed_by = "started";
  dropped.can_finish = dropped.can_drop = dropped.can_restore = false;
  SampleRows(open.list, open.rows, rows);
  open.open_count = 4;
  return open;
}

urnet::SidecarLeftOpenSnapshot LeftOpenItemSampleOf() {
  urnet::SidecarLeftOpenSnapshot open = LeftOpenListOf();
  open.item.emplace();
  open.item->row = ValuesOf(open.rows)[1];
  open.item->why =
      "The run ended before the branch was merged. It holds one commit that nothing else holds.";
  open.item->next = "Merge it into main, or drop it.";
  open.item->worktree = "/home/sam/work/api/.worktrees/limiter-old-counter";
  open.item->paths = urnet::StringList{"services/limiter/internal/window/window.go",
                                       "services/limiter/internal/window/window_test.go"};
  return open;
}

urnet::SidecarLeftOpenSnapshot LeftOpenReviewOf(const std::string& verb) {
  urnet::SidecarLeftOpenSnapshot open = LeftOpenListOf();
  open.review.emplace();
  auto& review = *open.review;
  review.version = 1;
  review.read = SampleRead<urnet::SidecarReadState>("content");
  review.verb = verb;
  review.kind = urnet::SidecarLeftOpenWork;
  review.item_key = "open2";
  review.title = ValuesOf(open.rows)[1].title;
  urnet::SidecarLeftOpenEffectList effects;
  const auto effect = [&effects](const char* kind,
                                 const char* text) -> urnet::SidecarLeftOpenEffect& {
    urnet::SidecarLeftOpenEffect made;
    made.key = "effect" + std::to_string(effects.size());
    made.version = 1;
    made.kind = kind;
    made.text = text;
    effects.push_back(made);
    return effects.back();
  };
  if (verb == urnet::SidecarLeftOpenDrop) {
    review.notes = urnet::SidecarLeftOpenNoteList{
        {"archived", "/home/sam/.local/share/urnetwork/archive", 2}, {"archive_bytes", "", 48'200}};
    review.commit_count = 2;
    review.ignored_count = 1;
    review.ignored_bytes = 1'240'000;
    effect(urnet::SidecarLeftOpenEffectCommit,
           "3f2c9a1 Read the stored window before the first request");
    auto& change =
        effect(urnet::SidecarLeftOpenEffectFile, "services/limiter/internal/window/clock.go");
    change.change = "untracked";
    change.byte_count = 2'410;
    change.preview =
        "package window\n\n// A clock that a test can set.\ntype Clock func() time.Time";
    effect(urnet::SidecarLeftOpenEffectIgnoredFile, "services/limiter/coverage.out").byte_count =
        1'240'000;
  } else {
    review.commit_file_count = 2;
    review.commit_count = 1;
    review.can_set_practice = review.can_set_always = true;
    review.practice = urnet::SidecarLeftOpenPracticeMerge;
    auto& step = effect(urnet::SidecarLeftOpenEffectStep, "");
    step.step.emplace();
    step.step->repository = "example/limiter";
    step.step->branch = "limiter-old-counter";
    step.step->target = "main";
    step.step->remote = "origin";
    step.step->destination = "git.example.com/example/limiter";
    step.step->practice = urnet::SidecarLeftOpenPracticeMerge;
    effect(urnet::SidecarLeftOpenEffectCheck, "go test ./services/limiter/...");
    effect(urnet::SidecarLeftOpenEffectCommand,
           "rm -rf /srv/web/releases/2.9.4 /srv/web/releases/3.0.0");
    effect(urnet::SidecarLeftOpenEffectCommitFile,
           "services/limiter/internal/window/a-folder-with-a-long-name/and-another-one-in-it/"
           "window_after_restart_test.go")
        .change = "untracked";
    effect(urnet::SidecarLeftOpenEffectCommitFile, "services/limiter/internal/window/window.go")
        .change = "staged";
  }
  review.row_count = static_cast<int64_t>(effects.size());
  review.can_confirm = true;
  SampleRows(review.list, review.rows, effects);
  return open;
}

// ---- a run in a session of another harness ----------------------------------------------

urnet::SidecarAttachedRunsSnapshot AttachedOf(size_t open) {
  urnet::SidecarAttachedRunsSnapshot runs;
  runs.version = 1;
  runs.read = SampleRead<urnet::SidecarReadState>("content");
  urnet::SidecarAttachedRunList list;
  const auto run = [&list](const char* key, const char* state,
                           const char* task) -> urnet::SidecarAttachedRun& {
    urnet::SidecarAttachedRun made;
    made.key = key;
    made.version = 1;
    made.device = "dana-laptop";
    made.session = "api";
    made.project = "example/limiter";
    made.harness = "Codex";
    made.model = "gpt-5.5";
    made.model_name = "GPT-5.5";
    made.effort = "high";
    made.task = task;
    made.state = state;
    made.can_stop = true;
    made.sent_millis = Now() - 12 * kMinuteMillis;
    list.push_back(made);
    return list.back();
  };
  auto& asks = run("attached1", "waiting", "Run the release checks and say which fail");
  asks.prompt.emplace();
  asks.prompt->id = "prompt1";
  asks.prompt->device = "dana-laptop";
  asks.prompt->state = "answer";
  asks.prompt->can_answer = true;
  asks.prompt->text =
      "Allow this command?\n\nrsync --archive --delete ./build/ "
      "deploy@staging.example.com:/srv/limiter/"
      "releases/2026-12-23/with/a/very/long/folder/name/\n\nReason: the release checks need the "
      "build on "
      "the staging machine. It deletes what is there and not in ./build/.";
  auto& works = run("attached2", "working",
                    "Read the open changes of the last week and list what "
                    "each of them needs before it can be merged");
  works.tool = "Reads services/limiter";
  works.last_words =
      "Two of the nine changes wait for a test. See https://example.com/changes for the rest.";
  works.steer = "after_turn";
  auto& waits = run("attached3", "queued", "Update the page about limits");
  waits.position = 2;
  waits.after_turn = true;
  waits.switch_to = "new_session";
  run("attached4", "failed", "Bisect the slow start").reason_text = "The session was closed.";
  run("attached5", "working", "Look for dead links in the docs").away = true;
  runs.open = list;
  runs.run_count = static_cast<int64_t>(list.size());
  runs.needs_you_count = runs.queued_count = 1;
  runs.working_count = 2;
  runs.can_search = true;
  SampleRows(runs.list, runs.rows, list);
  if (open > 0) runs.run = list[open - 1];
  return runs;
}

urnet::SidecarAttachedSend SendOf(const std::string& step) {
  urnet::SidecarAttachedSend send;
  send.version = 1;
  send.step = step;
  send.task = "Run the release checks and say which fail";
  if (step == "choose") {
    const auto session = [](const char* key, const char* project, const char* permission,
                            bool busy) {
      urnet::SidecarAttachedSession made;
      made.key = key;
      made.device = "dana-laptop";
      made.project = project;
      made.harness = "Codex";
      made.model = "gpt-5.5";
      made.model_name = "GPT-5.5";
      made.effort = "high";
      made.permission = permission;
      made.busy = busy;
      return made;
    };
    send.sessions = urnet::SidecarAttachedSessionList{
        session("s1", "example/limiter", "asks before each command that writes or uses the network",
                false),
        session("s2", "example/docs", "runs every command without asking, outside the sandbox too",
                true)};
    send.session_count = 24;
    send.has_more = send.can_search = true;
  } else if (step == "disclosure") {
    send.session.emplace();
    send.session->harness = "Codex";
    send.disclosure.emplace();
    auto& text = *send.disclosure;
    text.id = "codex";
    text.text_version = 1;
    text.summary =
        "The task goes to a session of another program, under that program's own account.";
    text.exposed = urnet::StringList{
        "The whole task, and each file that the session reads for it, go to the company behind the "
        "program",
        "The company keeps them as its own terms say, which may include training its models",
        "Everyone who can read the session on dana-laptop reads the task too"};
    text.private_ = urnet::StringList{"Your other sessions and your vault are not read"};
    text.asks = true;
    text.asks_text = "Send tasks of this network to sessions of this program?";
  } else if (step == "failed") {
    send.failed_reason = "unsure";
    send.can_resend = true;
  } else {
    send.harnesses = urnet::StringList{"Codex", "Claude Code"};
  }
  return send;
}

// ---- the instructions, and where calls leave from ---------------------------------------

urnet::SidecarAgentInstructionsSnapshot InstructionsOf() {
  urnet::SidecarAgentInstructionsSnapshot snapshot;
  snapshot.version = 1;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.instructions.emplace();
  auto& now = *snapshot.instructions;
  now.text = "Write in plain English.\nAsk before you add a dependency.";
  now.draft =
      "Write in plain English, in short sentences.\nRun the tests of a package before you say it "
      "works.";
  now.has_draft = now.has_newer = now.can_edit = now.can_save = true;
  now.revision = "2";
  now.changed_millis = Now() - 3 * 60 * kMinuteMillis;
  now.byte_count = static_cast<int64_t>(now.draft.size());
  now.max_byte_count = 32'768;
  return snapshot;
}

urnet::SidecarModelSettingsSnapshot ExitsOf() {
  urnet::SidecarModelSettingsSnapshot snapshot;
  snapshot.version = 1;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.can_change = true;
  const auto exit = [](const char* provider, const char* name, const char* kind, bool own) {
    urnet::SidecarModelExit made;
    made.provider = provider;
    made.provider_name = name;
    made.key = made.kind = kind;
    made.own = own;
    return made;
  };
  snapshot.exits = urnet::SidecarModelExitList{
      exit("", "", urnet::SidecarModelExitAuto, false),
      exit("anthropic", "Anthropic", urnet::SidecarModelExitDevice, true)};
  snapshot.exits_page.emplace();
  auto& page = *snapshot.exits_page;
  page.read = SampleRead<urnet::SidecarReadState>("content");
  page.now = ValuesOf(snapshot.exits)[0];
  urnet::SidecarModelExitRowList rows;
  const auto row = [&rows](const char* key, const char* kind,
                           const char* target) -> urnet::SidecarModelExitRow& {
    urnet::SidecarModelExitRow made;
    made.key = key;
    made.kind = kind;
    made.target = target;
    made.can_choose = true;
    rows.push_back(made);
    return rows.back();
  };
  row("device", urnet::SidecarModelExitDevice, "");
  row("auto", urnet::SidecarModelExitAuto, "").chosen = true;
  row("auto:de", urnet::SidecarModelExitAuto, "de");
  auto& away = row("exit:office", urnet::SidecarModelExitNamed, "office");
  away.away = true;
  away.can_choose = false;
  auto& refused = row("enclave:lab", urnet::SidecarModelExitEnclave, "lab");
  refused.can_choose = false;
  refused.refused_by = "policy";
  page.rows = rows;
  return snapshot;
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
