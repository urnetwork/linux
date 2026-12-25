// How the app ends (QuitSequence.hpp): the queued connect commands first,
// bounded, then a Quit's teardown off the main loop, beside both the sidecar of
// this process, and an answer at the latest at the cap. The sequence is pure and
// driven by hand here; the caps are events the test fires, never waits. The call sites are read from the
// sources: before, a Quit ran Shutdown on the main loop and ended at once, and
// a SIGTERM (a logout or a shutdown) killed the app with a tapped disconnect
// still queued.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "QuitSequence.hpp"

namespace {

using urnw::QuitSequence;
namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(quitSequenceDrainsThenTearsDownThenAnswers) {
  QuitSequence quit;
  UR_EXPECT_TRUE(quit.Begin(/*teardown=*/true));
  // the queued disconnect reaches the daemon first
  const QuitSequence::Step drained = quit.OnDrained();
  UR_EXPECT_TRUE(drained.startTeardown);
  UR_EXPECT_FALSE(drained.answer);
  // the caps after that start nothing more
  UR_EXPECT_FALSE(quit.OnDrainCap().startTeardown);
  // and the app still waits for the sidecar's files
  UR_EXPECT_FALSE(quit.OnTeardownDone().answer);
  const QuitSequence::Step done = quit.OnSidecarEnded();
  UR_EXPECT_TRUE(done.answer);
  UR_EXPECT_FALSE(done.startTeardown);
  UR_EXPECT_FALSE(quit.OnAnswerCap().answer);
}

UR_TEST(quitSequenceWaitsForTheTeardownWhereTheSidecarEndsFirst) {
  QuitSequence quit;
  quit.Begin(/*teardown=*/true);
  // none runs, or it ended at once: that alone ends nothing
  UR_EXPECT_FALSE(quit.OnSidecarEnded().answer);
  UR_EXPECT_FALSE(quit.OnSidecarEnded().startTeardown);
  const QuitSequence::Step drained = quit.OnDrained();
  UR_EXPECT_TRUE(drained.startTeardown);
  UR_EXPECT_FALSE(drained.answer);
  UR_EXPECT_TRUE(quit.OnTeardownDone().answer);
}

UR_TEST(quitSequenceAnswersAtTheCapWithTheSidecarHeld) {
  QuitSequence quit;
  quit.Begin(/*teardown=*/true);
  quit.OnDrained();
  UR_EXPECT_FALSE(quit.OnTeardownDone().answer);
  UR_EXPECT_TRUE(quit.OnAnswerCap().answer);
  UR_EXPECT_FALSE(quit.OnSidecarEnded().answer);
}

UR_TEST(quitSequenceTearsDownAtTheDrainCapWithACommandHeld) {
  QuitSequence quit;
  quit.Begin(/*teardown=*/true);
  // a command the daemon does not answer: the teardown goes ahead anyway
  const QuitSequence::Step cap = quit.OnDrainCap();
  UR_EXPECT_TRUE(cap.startTeardown);
  UR_EXPECT_FALSE(cap.answer);
  // and the command returning later starts it no second time
  UR_EXPECT_FALSE(quit.OnDrained().startTeardown);
}

UR_TEST(quitSequenceAnswersAtTheCapWithTheTeardownHeld) {
  QuitSequence quit;
  quit.Begin(/*teardown=*/true);
  UR_EXPECT_TRUE(quit.OnDrained().startTeardown);
  // the teardown waits on a held command: the app ends at the cap, once
  UR_EXPECT_TRUE(quit.OnAnswerCap().answer);
  UR_EXPECT_FALSE(quit.OnTeardownDone().answer);
}

UR_TEST(quitSequenceSessionEndOnlyDrains) {
  QuitSequence quit;
  UR_EXPECT_TRUE(quit.Begin(/*teardown=*/false));
  const QuitSequence::Step drained = quit.OnDrained();
  // a logout leaves urnetworkd as the queued commands left it
  UR_EXPECT_FALSE(drained.startTeardown);
  // the sidecar ends in every ending
  UR_EXPECT_FALSE(drained.answer);
  UR_EXPECT_TRUE(quit.OnSidecarEnded().answer);
  UR_EXPECT_FALSE(quit.OnAnswerCap().answer);
}

UR_TEST(quitSequenceBeginsOnce) {
  QuitSequence quit;
  // nothing happens before an ending begins
  UR_EXPECT_FALSE(quit.OnDrained().answer);
  UR_EXPECT_TRUE(quit.Begin(/*teardown=*/false));
  // a Quit during a session ending, or a second signal, is the same ending
  UR_EXPECT_FALSE(quit.Begin(/*teardown=*/true));
  UR_EXPECT_FALSE(quit.OnDrained().startTeardown);
}

// Only "Quit anyway" quits: Enter, Escape and a closed question keep the app open.
UR_TEST(quitQuestionKeepsTheAppOpenUnlessThePersonSaysSo) {
  const std::string ask = wiring::FunctionBody(
      wiring::ReadCode("QuitQuestion.cpp"),
      "void QuitQuestion::Ask(Gtk::Window& window, const Stops& stops, "
      "std::function<void()> quit) {");
  UR_EXPECT_TRUE(wiring::Before(ask, "window.present();", "adw_message_dialog_new("));
  UR_EXPECT_TRUE(wiring::Contains(ask, "adw_message_dialog_set_default_response(message, \"stay\");"));
  UR_EXPECT_TRUE(wiring::Contains(ask, "adw_message_dialog_set_close_response(message, \"stay\");"));
  UR_EXPECT_TRUE(wiring::Contains(ask, "if (g_strcmp0(response, \"quit\") == 0 && run) run();"));
  // both at once: the enclave names the question, and its line stands before the mail's (1319)
  UR_EXPECT_TRUE(wiring::Before(ask, "? T_(\"quit_enclave_title\"", ": T_(\"quit_mail_title\""));
  UR_EXPECT_TRUE(wiring::Before(ask, "if (stops.enclave) {", "if (stops.mail) {"));
  UR_EXPECT_TRUE(wiring::Before(ask, "body = T_(\"quit_enclave_line\"",
                                "body += T_(\"quit_mail_line\""));
}

UR_TEST(quitSequenceIsWhatEveryEndingRuns) {
  const std::string app = wiring::ReadCode("main.cpp");
  // the tray's Quit, a page's and the session's signals all end through the sequence
  UR_EXPECT_TRUE(wiring::Contains(app, "tray->on_quit = personQuits;"));
  UR_EXPECT_TRUE(wiring::Contains(app, "window->on_quit = personQuits;"));
  const std::string person = wiring::FunctionBody(app, "const auto personQuits = [&] {");
  // the one question first (owner decisions 1260 and 1319), and none once the end has begun
  UR_EXPECT_TRUE(wiring::Before(
      person,
      "if (!quit.Begun() && window) stops = {host->QuitLosesEnclave(), host->QuitStopsMail()};",
      "if (stops.enclave || stops.mail) {"));
  UR_EXPECT_TRUE(wiring::Before(person, "if (stops.enclave || stops.mail) {",
                                "quitQuestion.Ask(*window, stops, [&] { endApp("));
  UR_EXPECT_EQ(2, wiring::CountOf(person, "endApp("));
  UR_EXPECT_EQ(1, wiring::CountOf(person, "return;"));
  UR_EXPECT_FALSE(wiring::Contains(person, "false"));
  // the end of the person's session waits for no answer
  const std::string session =
      wiring::FunctionBody(app, "std::function<void()> onSessionEnd = [&] {");
  UR_EXPECT_TRUE(wiring::Before(session, "quitQuestion.Close();", "endApp("));
  UR_EXPECT_TRUE(wiring::Contains(session, "false);"));
  UR_EXPECT_FALSE(wiring::Contains(session, "QuitLosesEnclave"));
  UR_EXPECT_FALSE(wiring::Contains(session, "QuitStopsMail"));
  UR_EXPECT_TRUE(wiring::Contains(app, "for (const int signum : {SIGTERM, SIGINT, SIGHUP}) {"));
  UR_EXPECT_TRUE(wiring::Contains(app, "&onSessionEnd);"));
  // which refuses connects first (a tray Connect during the ending would start
  // a tunnel behind the teardown), then waits for the queued commands,
  // bounded, and answers at the cap
  UR_EXPECT_TRUE(wiring::Before(app, "host->RefuseConnects();", "host->WhenCommandsDrained("));
  UR_EXPECT_TRUE(wiring::Contains(app, "host->WhenCommandsDrained([&] { applyQuitStep(quit.OnDrained()); });"));
  UR_EXPECT_TRUE(wiring::Contains(app, "urnw::QuitSequence::kDrainMillis);"));
  UR_EXPECT_TRUE(wiring::Contains(app, "urnw::QuitSequence::kAnswerMillis);"));
  // the sidecar ends beside it, from the first moment, and in an end that came
  // another way once the loop is over
  UR_EXPECT_TRUE(wiring::Before(app, "host->EndSidecar([&] { applyQuitStep(quit.OnSidecarEnded()); });",
                                "host->RefuseConnects();"));
  UR_EXPECT_TRUE(wiring::Before(app, "const int status = app->run(argc, argv);",
                                "if (!quit.Begun()) host->EndSidecar({});"));
  // and tears down off the main loop: no Shutdown on it
  UR_EXPECT_TRUE(wiring::Contains(app, "host->ShutdownOffMainLoop("));
  UR_EXPECT_FALSE(wiring::Contains(app, "host->Shutdown()"));
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  const std::string off =
      wiring::FunctionBody(host, "void SdkHost::ShutdownOffMainLoop(std::function<void()> done) {");
  UR_EXPECT_TRUE(wiring::Before(off, "shutdownWorker_ = std::thread(", "Shutdown();"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(host, "SdkHost::~SdkHost() {"),
                                "shutdownWorker_.join();", "commands_.Stop();"));
  // the sidecar's end blocks for up to the sdk's bound, so never the main loop
  const std::string ender =
      wiring::FunctionBody(host, "void SdkHost::EndSidecar(std::function<void()> done) {");
  UR_EXPECT_TRUE(wiring::Before(ender, "sidecarEnder_ = std::thread(",
                                "urnet::closeSidecarInApp(urnet::SidecarInAppCloseMillis)"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(host, "SdkHost::~SdkHost() {"),
                                  "sidecarEnder_.join();"));
}
