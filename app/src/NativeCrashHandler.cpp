// SPDX-License-Identifier: MPL-2.0
#include "NativeCrashHandler.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>

#include "NativeCrashRecord.hpp"

namespace urnw::native_crash {
namespace {

constexpr int kSignals[] = {SIGABRT, SIGTRAP, SIGILL, SIGSEGV, SIGBUS, SIGFPE};
constexpr size_t kSignalCount = sizeof(kSignals) / sizeof(kSignals[0]);
constexpr size_t kMaxFrameCount = 64;

// Everything the handler uses is here before a crash: it can allocate nothing.
// The handler runs once in a process (g_writing), so it has these to itself.
char g_pendingPath[4096];
char g_temporaryPath[4096];
struct sigaction g_before[kSignalCount];
// the Go runtime's code: the binary its handler of the faults is in. Empty when
// nobody had the faults before.
Range g_goCode;
pid_t g_process = 0;
// memory is read through a pipe: the kernel refuses an address that has none,
// where a read of the handler's own would crash it
int g_probe[2] = {-1, -1};
std::atomic<bool> g_writing{false};
std::atomic<bool> g_written{false};
Range g_ranges[2048];
uint64_t g_frames[kMaxFrameCount];
char g_text[4096];
char g_piece[4096];
// for the main thread. The sdk's Go runtime adopts a thread's alternate stack
// for its own handlers, so it is larger than the 32 KiB Go gives itself.
alignas(16) char g_stack[128 * 1024];

static_assert(std::atomic<bool>::is_always_lock_free, "the handler can take no lock");

bool ReadMemory(uint64_t address, void* out, size_t size) {
  if (write(g_probe[1], reinterpret_cast<const void*>(address), size) != static_cast<ssize_t>(size)) {
    return false;
  }
  return read(g_probe[0], out, size) == static_cast<ssize_t>(size);
}

bool FollowsCall(uint64_t address) {
#if defined(__x86_64__)
  uint8_t before[kCallByteCount];
  return kCallByteCount <= address && ReadMemory(address - kCallByteCount, before, sizeof(before)) &&
         EndsInX64Call(before);
#elif defined(__aarch64__)
  uint32_t before;
  return address % 4 == 0 && 4 <= address && ReadMemory(address - 4, &before, sizeof(before)) &&
         IsArm64Call(before);
#else
  (void)address;
  return false;
#endif
}

Registers CrashedRegisters(const void* context) {
  Registers registers;
  const auto* crashed = static_cast<const ucontext_t*>(context);
#if defined(__x86_64__)
  registers.programCounter = static_cast<uint64_t>(crashed->uc_mcontext.gregs[REG_RIP]);
  registers.stackPointer = static_cast<uint64_t>(crashed->uc_mcontext.gregs[REG_RSP]);
  registers.framePointer = static_cast<uint64_t>(crashed->uc_mcontext.gregs[REG_RBP]);
#elif defined(__aarch64__)
  registers.programCounter = crashed->uc_mcontext.pc;
  registers.stackPointer = crashed->uc_mcontext.sp;
  registers.framePointer = crashed->uc_mcontext.regs[29];
  registers.linkRegister = crashed->uc_mcontext.regs[30];
#else
  (void)crashed;
#endif
  return registers;
}

bool WriteAll(int fd, const char* data, size_t size) {
  while (0 < size) {
    const ssize_t written = write(fd, data, size);
    if (written < 0 && errno == EINTR) continue;
    if (written <= 0) return false;
    data += written;
    size -= static_cast<size_t>(written);
  }
  return true;
}

// Hands /proc/self/maps to `take` in pieces, until it says false.
template <typename Take>
bool ReadMaps(Take take) {
  const int fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
  if (fd < 0) return false;
  bool taken = true;
  while (taken) {
    const ssize_t size = read(fd, g_piece, sizeof(g_piece));
    if (size < 0 && errno == EINTR) continue;
    if (size <= 0) break;
    taken = take(g_piece, static_cast<size_t>(size));
  }
  close(fd);
  return taken;
}

CodeRanges ReadCode() {
  CodeRanges code(g_ranges, sizeof(g_ranges) / sizeof(g_ranges[0]));
  ReadMaps([&code](const char* data, size_t size) {
    code.Feed(data, size);
    return true;
  });
  return code;
}

void WriteRecord(int signum, const void* context) {
  struct timespec now {};
  clock_gettime(CLOCK_REALTIME, &now);
  const CodeRanges code = ReadCode();
  const size_t frameCount = FindFrames(
      CrashedRegisters(context), ReadMemory,
      [&code](uint64_t address) { return code.Contains(address) && FollowsCall(address); }, g_frames,
      kMaxFrameCount);
  Text text(g_text, sizeof(g_text));
  const uint64_t timeMillis = static_cast<uint64_t>(now.tv_sec) * 1000 +
                              static_cast<uint64_t>(now.tv_nsec) / 1000000;
  AddRecord(text, timeMillis, signum, g_frames, frameCount);

  const int fd =
      open(g_temporaryPath, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, S_IRUSR | S_IWUSR);
  if (fd < 0) return;
  const bool whole = WriteAll(fd, text.data(), text.size()) &&
                     ReadMaps([fd](const char* data, size_t size) { return WriteAll(fd, data, size); });
  close(fd);
  // whole or not at all: the next start never reads half a record
  if (whole) {
    rename(g_temporaryPath, g_pendingPath);
  } else {
    unlink(g_temporaryPath);
  }
}

struct sigaction& Before(int signum) {
  size_t i = 0;
  while (i + 1 < kSignalCount && kSignals[i] != signum) ++i;
  return g_before[i];
}

// The record of the crash of this process, once.
void Keep(int signum, const void* context) {
  if (getpid() != g_process) return;
  if (!g_writing.exchange(true)) {
    WriteRecord(signum, context);
    g_written.store(true);
    return;
  }
  // another thread crashed first: the process ends with its record whole
  const struct timespec pause = {0, 10 * 1000 * 1000};
  for (int i = 0; i < 200 && !g_written.load(); ++i) nanosleep(&pause, nullptr);
}

// Then the signal goes to who had it before this handler. It is blocked while
// the handler runs, so it arrives as the handler returns, where the crash was.
void OnCrash(int signum, siginfo_t* info, void* context) {
  const int error = errno;
  // the kernel's own, or this process's (abort)
  if (0 < info->si_code || info->si_pid == getpid()) Keep(signum, context);
  sigaction(signum, &Before(signum), nullptr);
  raise(signum);
  errno = error;
}

// SIGSEGV, SIGBUS and SIGFPE. The kernel's own needs no raise: the instruction
// runs again as the handler returns, and faults for who had the signal before.
void OnFault(int signum, siginfo_t* info, void* context) {
  const struct sigaction& before = Before(signum);
  if ((before.sa_flags & SA_SIGINFO) != 0 &&
      g_goCode.Contains(CrashedRegisters(context).programCounter)) {
    // a Go panic, which can be recovered from: as if nothing had been here
    before.sa_sigaction(signum, info, context);
    return;
  }
  const int error = errno;
  const bool crashed = 0 < info->si_code;
  if (crashed) Keep(signum, context);
  sigaction(signum, &before, nullptr);
  if (!crashed) raise(signum);
  errno = error;
}

bool IsFault(int signum) { return signum == SIGSEGV || signum == SIGBUS || signum == SIGFPE; }

bool SetPath(char (&path)[4096], const std::string& dir, const char* suffix) {
  const int size = std::snprintf(path, sizeof(path), "%s/%s%s", dir.c_str(), kPendingFileName, suffix);
  return 0 < size && static_cast<size_t>(size) < sizeof(path);
}

}  // namespace

void Install(const std::string& logDir) {
  if (g_process != 0) return;
  if (!SetPath(g_pendingPath, logDir, "") || !SetPath(g_temporaryPath, logDir, ".tmp")) return;
  if (pipe2(g_probe, O_CLOEXEC | O_NONBLOCK) != 0) return;
  g_process = getpid();

  // a stack that is there already serves too, and is somebody's
  stack_t stack{};
  if (sigaltstack(nullptr, &stack) == 0 && (stack.ss_flags & SS_DISABLE) != 0) {
    stack = {};
    stack.ss_sp = g_stack;
    stack.ss_size = sizeof(g_stack);
    sigaltstack(&stack, nullptr);
  }

  // the sdk is linked, so its Go runtime took the faults before main
  struct sigaction go {};
  if (sigaction(SIGSEGV, nullptr, &go) == 0 && (go.sa_flags & SA_SIGINFO) != 0) {
    g_goCode = ReadCode().RangeOf(reinterpret_cast<uint64_t>(go.sa_sigaction));
  }

  struct sigaction crash {};
  crash.sa_sigaction = OnCrash;
  crash.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigemptyset(&crash.sa_mask);
  for (const int signum : kSignals) sigaddset(&crash.sa_mask, signum);
  // as Go sets its own, which runs within this one
  struct sigaction fault {};
  fault.sa_sigaction = OnFault;
  fault.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
  sigfillset(&fault.sa_mask);
  for (size_t i = 0; i < kSignalCount; ++i) {
    if (sigaction(kSignals[i], nullptr, &g_before[i]) != 0) continue;
    // one that is ignored stays so
    if ((g_before[i].sa_flags & SA_SIGINFO) == 0 && g_before[i].sa_handler == SIG_IGN) continue;
    sigaction(kSignals[i], IsFault(kSignals[i]) ? &fault : &crash, nullptr);
  }
}

}  // namespace urnw::native_crash
