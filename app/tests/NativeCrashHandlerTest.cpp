// A crash of the app's own code, for real, in a child of the test: the record it
// leaves (NativeCrashHandler.cpp), and that the process still ends as it did
// without the handler.
// SPDX-License-Identifier: MPL-2.0
#include <dlfcn.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>

#include "NativeCrashHandler.hpp"
#include "NativeCrashRecord.hpp"
#include "TestHarness.hpp"

namespace {

namespace crash = urnw::native_crash;

class LogDir {
 public:
  LogDir() {
    char path[] = "/tmp/urnw-native-crash-XXXXXX";
    if (const char* made = mkdtemp(path)) path_ = made;
  }
  ~LogDir() {
    std::error_code ignored;
    if (!path_.empty()) std::filesystem::remove_all(path_, ignored);
  }
  const std::string& path() const { return path_; }
  // the pending record, "" when there is none
  std::string Record() const {
    std::ifstream in(path_ + "/" + crash::kPendingFileName, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  size_t FileCount() const {
    std::filesystem::directory_iterator files(path_);
    return static_cast<size_t>(std::distance(begin(files), end(files)));
  }

 private:
  std::string path_;
};

// Runs `body` in a child with the handler installed; how the child ended, as
// waitpid says it.
int EndOf(const LogDir& logDir, const std::function<void()>& before,
          const std::function<void()>& body) {
  const pid_t child = fork();
  if (child == 0) {
    alarm(20);
    if (before) before();
    crash::Install(logDir.path());
    body();
    _exit(0);
  }
  int status = -1;
  if (child < 0 || waitpid(child, &status, 0) != child) return -1;
  return status;
}

bool EndedBy(int status, int signum) { return WIFSIGNALED(status) && WTERMSIG(status) == signum; }

[[noreturn]] void OnIllExit(int) { _exit(42); }

// a fault in the C library, where the test's own code is not. Its memset is
// looked up behind the test's own binary, which has one too when the toolchain
// puts it there.
void FaultInTheLibrary() {
  void* const set = dlsym(RTLD_NEXT, "memset");
  if (set == nullptr) _exit(1);
  reinterpret_cast<void* (*)(void*, int, size_t)>(set)(nullptr, 1, 64);
}

// as the Go runtime has the faults: with the signal's information, on the
// alternate stack
void TakeSegv(void (*handler)(int, siginfo_t*, void*)) {
  struct sigaction action {};
  action.sa_sigaction = handler;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&action.sa_mask);
  sigaction(SIGSEGV, &action, nullptr);
}

[[noreturn]] void OnSegvExit(int, siginfo_t* info, void*) { _exit(info->si_code > 0 ? 43 : 44); }

}  // namespace

UR_TEST(NativeCrashHandler_AnAbortLeavesARecordAndEndsTheProcess) {
  LogDir logDir;
  const int status = EndOf(logDir, nullptr, [] { std::abort(); });
  UR_EXPECT_TRUE(EndedBy(status, SIGABRT));
  const std::string record = logDir.Record();
  UR_EXPECT_TRUE(record.rfind(std::string(crash::kRecordHeader) + "time_millis: ", 0) == 0);
  UR_EXPECT_TRUE(record.find("\nsignal: 6\n\npc 0x") != std::string::npos);
  // the maps after the frames, whole
  UR_EXPECT_TRUE(record.find(" r-xp ") != std::string::npos);
  UR_EXPECT_TRUE(!record.empty() && record.back() == '\n');
  // the temporary file became the record
  UR_EXPECT_EQ(1u, logDir.FileCount());
}

// Who had the signal before still gets it. SIGILL and not SIGTRAP: under an
// emulator, as an x86-64 build on an arm64 machine runs these tests, a raised
// SIGTRAP can end the process even where it is ignored.
UR_TEST(NativeCrashHandler_TheSignalGoesToWhoHadIt) {
  LogDir logDir;
  const int status = EndOf(
      logDir, [] { signal(SIGILL, OnIllExit); }, [] { raise(SIGILL); });
  UR_EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 42);
  UR_EXPECT_TRUE(logDir.Record().find("\nsignal: 4\n") != std::string::npos);

  LogDir ignoring;
  const int ignored = EndOf(
      ignoring, [] { signal(SIGILL, SIG_IGN); }, [] { raise(SIGILL); });
  UR_EXPECT_TRUE(WIFEXITED(ignored) && WEXITSTATUS(ignored) == 0);
  UR_EXPECT_EQ(0u, ignoring.FileCount());
}

// Somebody ending the app is not a crash, and neither is a child that aborts
// before it becomes another program.
UR_TEST(NativeCrashHandler_OnlyACrashOfThisProcessLeavesARecord) {
  LogDir logDir;
  const int sent = EndOf(logDir, nullptr, [] {
    const pid_t app = getpid();
    if (fork() == 0) {
      kill(app, SIGABRT);
      _exit(0);
    }
    for (;;) pause();
  });
  UR_EXPECT_TRUE(EndedBy(sent, SIGABRT));
  UR_EXPECT_EQ(0u, logDir.FileCount());

  const int forked = EndOf(logDir, nullptr, [] {
    const pid_t child = fork();
    if (child == 0) std::abort();
    int status = 0;
    waitpid(child, &status, 0);
    _exit(WIFSIGNALED(status) ? 7 : 1);
  });
  UR_EXPECT_TRUE(WIFEXITED(forked) && WEXITSTATUS(forked) == 7);
  UR_EXPECT_EQ(0u, logDir.FileCount());
}

// A memory fault, the crash of most programs in C++, ends the process as it did
// and leaves a record.
UR_TEST(NativeCrashHandler_AFaultLeavesARecordAndEndsTheProcess) {
  LogDir logDir;
  const int status = EndOf(logDir, nullptr, FaultInTheLibrary);
  UR_EXPECT_TRUE(EndedBy(status, SIGSEGV));
  UR_EXPECT_TRUE(logDir.Record().find("\nsignal: 11\n\npc 0x") != std::string::npos);

  // a call to nowhere, where no code is
  LogDir calling;
  const int called = EndOf(calling, nullptr, [] {
    void (*volatile nowhere)() = nullptr;
    nowhere();
  });
  UR_EXPECT_TRUE(EndedBy(called, SIGSEGV));
  UR_EXPECT_TRUE(calling.Record().find("\nsignal: 11\n") != std::string::npos);
}

// The binary that had the faults keeps the ones in its own code, at once and
// with no record: in the app that is Go, which recovers from them. One in other
// code leaves a record, and then goes to it as it happened.
UR_TEST(NativeCrashHandler_AFaultInTheCodeOfWhoHadThemIsTheirs) {
  LogDir own;
  const int theirs = EndOf(
      own, [] { TakeSegv(OnSegvExit); },
      [] {
        volatile int* volatile nowhere = nullptr;
        *nowhere = 1;
      });
  UR_EXPECT_TRUE(WIFEXITED(theirs) && WEXITSTATUS(theirs) == 43);
  UR_EXPECT_EQ(0u, own.FileCount());

  LogDir other;
  const int status = EndOf(other, [] { TakeSegv(OnSegvExit); }, FaultInTheLibrary);
  UR_EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 43);
  UR_EXPECT_TRUE(other.Record().find("\nsignal: 11\n") != std::string::npos);
}

// The handler has a stack to run on where the crashed one is no use.
UR_TEST(NativeCrashHandler_RunsOnAStackOfItsOwn) {
  LogDir logDir;
  const int status = EndOf(logDir, nullptr, [] {
    stack_t stack{};
    if (sigaltstack(nullptr, &stack) != 0 || (stack.ss_flags & SS_DISABLE) != 0) _exit(1);
    struct sigaction action {};
    for (const int signum : {SIGABRT, SIGTRAP, SIGILL, SIGSEGV, SIGBUS, SIGFPE}) {
      sigaction(signum, nullptr, &action);
      if ((action.sa_flags & SA_ONSTACK) == 0) _exit(2);
    }
    _exit(0);
  });
  UR_EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}
