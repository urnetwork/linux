// A crash of the app's own C++ code, kept for the next start's question
// (NativeCrashRecord.hpp, CrashReportPrompt.hpp).
//
// SIGABRT (an abort, a failed assertion, an uncaught exception), SIGTRAP (GLib's
// fatal error) and SIGILL (a compiler's trap) are nobody else's. SIGSEGV, SIGBUS
// and SIGFPE, the faults, are the Go runtime's inside the sdk: a fault in Go
// code is a Go panic, which Go can recover from and else writes itself. One in
// any other code it gives back to the system and writes nowhere. So a fault in
// Go's code goes straight to Go's handler and any other leaves a record first,
// as Go asks of a program that takes these signals (os/signal, "Non-Go programs
// that call Go code"), the alternate signal stack included. Go aborts the
// process after a crash of its own: the record of that abort is dropped by the
// sdk, which has the crash from Go. A fault in C++ code that Go called leaves
// both, for one question.
//
// The crash goes on as if nothing had been here: the signal is handed to who had
// it before, so the process still ends by it, with the core dump and the exit
// status the system knows. A signal another program sent is somebody ending the
// app, not a crash, and leaves no record; neither does a child of this process
// that has not become another program yet.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::native_crash {

// Keeps the crashes of this process in logDir from here on. Once, on the main
// thread, as soon as the directory is there. The app runs without it when
// something it needs cannot be had.
void Install(const std::string& logDir);

}  // namespace urnw::native_crash
