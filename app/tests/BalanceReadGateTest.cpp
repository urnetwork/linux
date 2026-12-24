// The subscription balance read in flight and its deadline
// (BalanceReadGate.hpp). Monitor alert 213, support inbox 8769: a read whose
// answer never came back left the store's in-flight flag set, every later read
// returned at once, and the Account page's figures read "Loading..." for the
// whole session. Now a read still out at its 20 s deadline is given up as
// failed, the next read may start, and its late answer is applied only when it
// is a balance newer than any applied. The store needs GTK and the sdk, so its
// wiring is read as text with the comments blanked.
//
// SPDX-License-Identifier: MPL-2.0
#include "BalanceReadGate.hpp"
#include "TestHarness.hpp"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

namespace {

using urnw::BalanceReadGate;
using urnw::kBalanceReadDeadlineMillis;

// A C++ source with every // comment blanked; string literals are kept.
std::string ReadReadGateSource(const std::string& relative) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/" + relative, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  std::string text = buffer.str();
  bool inString = false;
  for (size_t at = 0; at < text.size(); ++at) {
    const char c = text[at];
    if (inString) {
      if (c == '\\') {
        ++at;
      } else if (c == '"' || c == '\n') {
        inString = false;
      }
      continue;
    }
    if (c == '"') {
      inString = true;
    } else if (c == '/' && at + 1 < text.size() && text[at + 1] == '/') {
      while (at < text.size() && text[at] != '\n') text[at++] = ' ';
    }
  }
  return text;
}

std::string ReadGateBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) return std::string();
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// Each needle occurs after the one before it.
bool ReadGateInOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

// The report: the balance read's answer never came back. Before, the store's
// flag was set by the read and cleared only by its answer, so every later read
// (the 30 s poll, Try again, a window show) returned at once, for good.
UR_TEST(BalanceReadGate_AReadWithNoAnswerIsGivenUpAtItsDeadline) {
  // control: the rule before this change
  bool isLoadingBefore = false;
  const auto fetchBefore = [&isLoadingBefore]() -> bool {
    if (isLoadingBefore) return false;  // returned at once
    isLoadingBefore = true;             // cleared only by the answer
    return true;
  };
  UR_EXPECT_TRUE(fetchBefore());
  // no answer; every read after it, forever
  for (int poll = 0; poll < 100; ++poll) UR_EXPECT_FALSE(fetchBefore());

  BalanceReadGate gate;
  const uint64_t first = gate.Begin();
  UR_EXPECT_TRUE(first != 0);
  UR_EXPECT_TRUE(gate.InFlight());
  // a caller meanwhile shares the read in flight
  UR_EXPECT_EQ(static_cast<uint64_t>(0), gate.Begin());
  // no answer by the deadline: given up as failed, once
  UR_EXPECT_TRUE(gate.Expire(first));
  UR_EXPECT_FALSE(gate.InFlight());
  UR_EXPECT_FALSE(gate.Expire(first));
  // and the next poll or Try again reads again
  const uint64_t second = gate.Begin();
  UR_EXPECT_TRUE(second != 0 && second != first);
  // its answer lands as ever
  UR_EXPECT_TRUE(gate.Answered(second, /*ok=*/true) == BalanceReadGate::Answer::Apply);
  UR_EXPECT_FALSE(gate.InFlight());
  // the deadline is CONTRACT rule 3's: 20 s and then a verdict
  UR_EXPECT_EQ(static_cast<int64_t>(20 * 1000), kBalanceReadDeadlineMillis);
}

// An answer that comes back is the read's as before: a failure is applied
// (the plan and the figures turn failed), a balance is applied, and the
// deadline after it changes nothing.
UR_TEST(BalanceReadGate_TheAnswerInFlightIsApplied) {
  BalanceReadGate gate;
  const uint64_t failed = gate.Begin();
  UR_EXPECT_TRUE(gate.Answered(failed, /*ok=*/false) == BalanceReadGate::Answer::Apply);
  UR_EXPECT_FALSE(gate.InFlight());
  UR_EXPECT_FALSE(gate.Expire(failed));

  const uint64_t loaded = gate.Begin();
  UR_EXPECT_TRUE(gate.Answered(loaded, /*ok=*/true) == BalanceReadGate::Answer::Apply);
  UR_EXPECT_FALSE(gate.Expire(loaded));
}

// A read given up at its deadline can still answer. A balance newer than any
// applied lands (a slow link still shows one), its failure is dropped (the
// deadline said so already), and a balance older than one applied is dropped:
// the figures never go back.
UR_TEST(BalanceReadGate_AnAnswerAfterItsDeadline) {
  BalanceReadGate gate;
  // a late failure
  const uint64_t a = gate.Begin();
  UR_EXPECT_TRUE(gate.Expire(a));
  UR_EXPECT_TRUE(gate.Answered(a, /*ok=*/false) == BalanceReadGate::Answer::Drop);

  // a late balance while nothing newer landed, with a newer read in flight:
  // applied, and the newer read stays in flight
  const uint64_t b = gate.Begin();
  UR_EXPECT_TRUE(gate.Expire(b));
  const uint64_t c = gate.Begin();
  UR_EXPECT_TRUE(gate.Answered(b, /*ok=*/true) == BalanceReadGate::Answer::Apply);
  UR_EXPECT_TRUE(gate.InFlight());
  UR_EXPECT_EQ(static_cast<uint64_t>(0), gate.Begin());
  // the newer one lands after it
  UR_EXPECT_TRUE(gate.Answered(c, /*ok=*/true) == BalanceReadGate::Answer::Apply);
  UR_EXPECT_FALSE(gate.InFlight());

  // a read given up, a newer one lands, then the older one answers: dropped
  const uint64_t d = gate.Begin();
  UR_EXPECT_TRUE(gate.Expire(d));
  const uint64_t e = gate.Begin();
  UR_EXPECT_TRUE(gate.Answered(e, /*ok=*/true) == BalanceReadGate::Answer::Apply);
  UR_EXPECT_TRUE(gate.Answered(d, /*ok=*/true) == BalanceReadGate::Answer::Drop);
}

// A sign-in or sign-out starts over: nothing is in flight, and no read of the
// session before is applied or expires, even one that was still out.
UR_TEST(BalanceReadGate_ANewSessionForgetsTheReadsBefore) {
  BalanceReadGate gate;
  const uint64_t before = gate.Begin();
  gate.Reset();
  UR_EXPECT_FALSE(gate.InFlight());
  UR_EXPECT_FALSE(gate.Expire(before));
  UR_EXPECT_TRUE(gate.Answered(before, /*ok=*/true) == BalanceReadGate::Answer::Drop);
  UR_EXPECT_TRUE(gate.Answered(before, /*ok=*/false) == BalanceReadGate::Answer::Drop);
  // this session's first read
  const uint64_t now = gate.Begin();
  UR_EXPECT_TRUE(now != 0 && now != before);
  UR_EXPECT_TRUE(gate.Answered(now, /*ok=*/true) == BalanceReadGate::Answer::Apply);
}

// The store reads through the gate: one read at a time, a deadline armed with
// each read that fails it as an error answer does, the answer judged by the
// gate, and a new session resetting it. The flag the answer alone cleared is
// gone.
UR_TEST(BalanceReadGateWiring_TheStoreReadsThroughTheGateWithADeadline) {
  const std::string store = ReadReadGateSource("SubscriptionBalance.cpp");
  UR_EXPECT_TRUE(store.find("isLoading_") == std::string::npos);
  const std::string fetch =
      ReadGateBody(store, "void SubscriptionBalanceStore::FetchSubscriptionBalance() {");
  UR_EXPECT_TRUE(ReadGateInOrder(
      fetch, {"const uint64_t read = readGate_.Begin();", "if (read == 0) return;",
              "readDeadline_ = Glib::signal_timeout().connect(",
              "if (*epoch == issued) ExpireRead(read);",
              "static_cast<unsigned int>(kBalanceReadDeadlineMillis)",
              "subscriptionBalanceForStorefront(", "if (*epoch != issued) return;",
              "const bool ok = !err && result;",
              "const BalanceReadGate::Answer answer = readGate_.Answered(read, ok);",
              "if (!readGate_.InFlight()) readDeadline_.disconnect();",
              "if (answer == BalanceReadGate::Answer::Drop) return;", "if (!ok) {",
              "NoteReadFailed();", "} else {", "hasFetched_ = true;", "FinishRead(ok);"}));
  const std::string expire =
      ReadGateBody(store, "void SubscriptionBalanceStore::ExpireRead(uint64_t read) {");
  UR_EXPECT_TRUE(ReadGateInOrder(expire, {"if (!readGate_.Expire(read)) return;",
                                          "[balance] fetch failed: no answer after",
                                          "NoteReadFailed();", "FinishRead(false);"}));
  const std::string failed =
      ReadGateBody(store, "void SubscriptionBalanceStore::NoteReadFailed() {");
  UR_EXPECT_TRUE(
      ReadGateInOrder(failed, {"errorFetching_ = true;", "proTracker_.balanceFailed();"}));
  const std::string finish =
      ReadGateBody(store, "void SubscriptionBalanceStore::FinishRead(bool ok) {");
  UR_EXPECT_TRUE(ReadGateInOrder(
      finish, {"gate_.ExpiredAt(NowMillis())", "GiveUpConfirmationPolling();", "Emit();",
               "waiters.swap(fetchWaiters_);", "waiter(ok);"}));
  for (const char* signature :
       {"void SubscriptionBalanceStore::Start() {", "void SubscriptionBalanceStore::Stop() {"}) {
    UR_EXPECT_TRUE_MSG(signature, ReadGateInOrder(ReadGateBody(store, signature),
                                                  {"readGate_.Reset();",
                                                   "readDeadline_.disconnect();"}));
  }
  UR_EXPECT_TRUE(ReadGateInOrder(
      ReadGateBody(store, "SubscriptionBalanceStore::~SubscriptionBalanceStore() {"),
      {"readDeadline_.disconnect();"}));
}
