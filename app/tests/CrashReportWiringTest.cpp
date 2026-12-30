// The question after a crash, read from the sources, as the window and the sdk
// need GTK and the sdk's library: the crash files are taken before the sdk's log
// opens, the handler calls only what a signal handler may, and only Send sends.
// The record and the handler run for real in NativeCrashRecordTest and
// NativeCrashHandlerTest.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

bool InOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// The log's own start clears old files away, and a handler that comes later
// misses the crashes of the start.
UR_TEST(CrashReportWiring_TheFilesAreTakenBeforeTheLogOpens) {
  const std::string main = ReadCode("main.cpp");
  UR_EXPECT_TRUE(InOrder(main, {"LaunchOnSessionBus(launch)", "const std::string logDir = ",
                                "native_crash::Install(logDir);",
                                "host->Initialize(storageDir, logDir)"}));
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string initialize = FunctionBody(host, "bool SdkHost::Initialize(");
  UR_EXPECT_TRUE(Before(initialize, "TakeCrashReports(storageDir, logDir);",
                        "urnet::setLogDir(logDir);"));
  // a failure is no reason not to start
  const std::string take = FunctionBody(host, "void SdkHost::TakeCrashReports(");
  UR_EXPECT_TRUE(InOrder(take, {"try {", "urnet::newCrashReportStore(", "urnet::EventPlatformLinux",
                                "takeCrashFiles(logDir, facts)", "catch (const std::exception& e)"}));
  // the app's own process; the service has no window to ask in
  UR_EXPECT_FALSE(Contains(ReadCode("daemon/main.cpp"), "native_crash"));
}

UR_TEST(CrashReportWiring_TheHandlerCallsOnlyWhatASignalHandlerMay) {
  const std::string code = ReadCode("NativeCrashHandler.cpp");
  UR_EXPECT_TRUE(
      Contains(code, "kSignals[] = {SIGABRT, SIGTRAP, SIGILL, SIGSEGV, SIGBUS, SIGFPE};"));
  UR_EXPECT_FALSE(Contains(code, "SIGPIPE"));
  // on the thread's alternate stack, which Go asks of every handler
  const std::string install = FunctionBody(code, "void Install(");
  UR_EXPECT_TRUE(Contains(install, "crash.sa_flags = SA_SIGINFO | SA_ONSTACK;"));
  UR_EXPECT_TRUE(Contains(install, "fault.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;"));
  // Go's code is known before the first fault can come
  UR_EXPECT_TRUE(InOrder(install, {"g_goCode = ReadCode().RangeOf(",
                                   "sigaction(kSignals[i], nullptr, &g_before[i])",
                                   "IsFault(kSignals[i]) ? &fault : &crash"}));

  const size_t from = code.find("bool ReadMemory(");
  const size_t to = code.find("bool SetPath(");
  UR_EXPECT_TRUE(from != std::string::npos && to != std::string::npos && from < to);
  if (from == std::string::npos || to == std::string::npos || to <= from) return;
  const std::string handler = code.substr(from, to - from) + ReadCode("NativeCrashRecord.hpp");
  for (const char* unsafe :
       {"malloc", "new ", "std::string", "std::vector", "printf", "fopen", "fwrite", "backtrace",
        "dladdr", "g_message", "g_warning", "std::mutex", "pthread_", "syslog", "throw", "exit(",
        "urnet::"}) {
    UR_EXPECT_TRUE_MSG(std::string("the handler uses ") + unsafe, !Contains(handler, unsafe));
  }
  // whole or not at all, once in this process
  UR_EXPECT_TRUE(InOrder(FunctionBody(code, "void WriteRecord("),
                         {"open(g_temporaryPath", "if (whole) {",
                          "rename(g_temporaryPath, g_pendingPath);", "unlink(g_temporaryPath);"}));
  UR_EXPECT_TRUE(InOrder(FunctionBody(code, "void Keep("),
                         {"if (getpid() != g_process) return;", "if (!g_writing.exchange(true)) {",
                          "WriteRecord(signum, context);", "g_written.store(true);"}));
  // the record first, then the signal goes on to who had it
  UR_EXPECT_TRUE(InOrder(FunctionBody(code, "void OnCrash("),
                         {"Keep(signum, context);", "sigaction(signum, &Before(signum), nullptr);",
                          "raise(signum);"}));
  // a fault in Go's code is Go's, which can recover from it: no record
  const std::string fault = FunctionBody(code, "void OnFault(");
  UR_EXPECT_TRUE(InOrder(fault, {"g_goCode.Contains(CrashedRegisters(context).programCounter)",
                                 "before.sa_sigaction(signum, info, context);", "return;",
                                 "if (crashed) Keep(signum, context);",
                                 "sigaction(signum, &before, nullptr);",
                                 "if (!crashed) raise(signum);"}));
  UR_EXPECT_EQ(1u, CountOf(fault, "Keep("));
}

// Asked over the network space in use, and never through the lock a command
// can hold for long.
UR_TEST(CrashReportWiring_TheControllerFollowsTheNetworkSpace) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string open = FunctionBody(host, "void SdkHost::OpenCrashReportVcLocked()");
  UR_EXPECT_TRUE(InOrder(open, {"if (!crashReportsChanged_) return;", "CloseCrashReportVc();",
                                "api_->openCrashReportViewController(*crashReports_)",
                                "vc.addCrashReportListener(", "vc.start();",
                                "crashReportVc_ = std::move(vc);", "CrashReportsChanged();"}));
  UR_EXPECT_TRUE(InOrder(FunctionBody(host, "bool SdkHost::ApplyNetworkServer("),
                         {"api_ = networkSpace_->getApi();",
                          "networkSpace_->restoreApiAuthorization();",
                          "OpenCrashReportVcLocked();"}));
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::CloseCrashReportVc()"),
                          "crashReportVc_->close();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::Shutdown()"), "CloseCrashReportVc();"));
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::StartCrashReports("),
                          "RunCommand(ConnectCommandQueue::Kind::Device"));
  for (const char* onMain : {"bool SdkHost::CrashReportPromptShows()",
                             "void SdkHost::AnswerCrashReportPrompt("}) {
    const std::string body = FunctionBody(host, onMain);
    UR_EXPECT_TRUE(Contains(body, "vcLock(crashReportVcMutex_);"));
    UR_EXPECT_FALSE(Contains(body, "lock(mutex_)"));
  }
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::CrashReportsChanged()"),
                          "PostToMain(std::move(changed));"));
}

UR_TEST(CrashReportWiring_OnlySendSends) {
  const std::string prompt = ReadCode("CrashReportPrompt.cpp");
  const std::string open = FunctionBody(prompt, "void CrashReportPrompt::Open()");
  UR_EXPECT_TRUE(InOrder(open, {"T_(\"crash_report_prompt\",", "CloseOnDismiss(dialog);",
                                "\"dont_send\",", "T_(\"dont_send\", \"Don't send\")", "\"send\"",
                                "T_(\"send\", \"Send\")"}));
  UR_EXPECT_TRUE(Contains(
      open, "adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), \"dont_send\");"));
  UR_EXPECT_TRUE(Contains(
      open, "adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), \"dont_send\");"));
  UR_EXPECT_TRUE(Contains(FunctionBody(prompt, "void CrashReportPrompt::OnResponse("),
                          "host_.AnswerCrashReportPrompt(response == \"send\");"));
  const std::string answer =
      FunctionBody(ReadCode("SdkHost.cpp"), "void SdkHost::AnswerCrashReportPrompt(");
  UR_EXPECT_TRUE(InOrder(answer, {"if (send) {", "crashReportVc_->send();", "} else {",
                                  "crashReportVc_->dontSend();"}));
  // a quit, a sign-out or another network space takes the dialog down unanswered
  const std::string close = FunctionBody(prompt, "void CrashReportPrompt::Close()");
  UR_EXPECT_TRUE(Before(close, "g_signal_handlers_disconnect_by_data(dialog, this);",
                        "gtk_window_destroy(GTK_WINDOW(dialog));"));
  UR_EXPECT_FALSE(Contains(close, "AnswerCrashReportPrompt"));
  UR_EXPECT_EQ(1u, CountOf(prompt, "AnswerCrashReportPrompt("));
}

// From the first showing on, one question at a time.
UR_TEST(CrashReportWiring_AskedOverTheFirstScreen) {
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(Contains(window, "crashReportPrompt_.SetPresenting(windowVisible_);"));
  UR_EXPECT_TRUE(InOrder(window, {"reengage_.sheet_showing = [this, sheetShowing] {",
                                  "crashReportPrompt_.IsOpen();",
                                  "crashReportPrompt_.sheet_showing = [this, sheetShowing] {",
                                  "reengage_.SheetOpen();"}));
  UR_EXPECT_TRUE(Contains(FunctionBody(window, "void MainWindow::NoteAppEnding()"),
                          "crashReportPrompt_.Ending();"));
  const std::string follow =
      FunctionBody(ReadCode("CrashReportPrompt.cpp"), "void CrashReportPrompt::Follow()");
  UR_EXPECT_TRUE(InOrder(follow, {"if (!host_.CrashReportPromptShows()) {", "Close();",
                                  "if (dialog_ || !presenting_ || ending_) return;",
                                  "if (sheet_showing && sheet_showing()) {", "Open();"}));
}
