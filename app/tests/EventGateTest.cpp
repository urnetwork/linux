// One post waits on the main loop for each drawer event (EventGate.hpp): the
// handler re-reads the feed whole, so every one behind the first was the same
// work again, and a main loop held for a moment came back to all of them.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "EventGate.hpp"
#include "WiringSource.hpp"

namespace {

using urnw::EventGate;
using urnw::testing::wiring::Before;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

constexpr unsigned kContracts = 12;
constexpr unsigned kPeers = 16;

UR_TEST(EventGate_AHeldMainLoopComesBackToOneReadAnEvent) {
  EventGate gate;
  std::vector<std::function<void()>> posts;
  int changes = 0;
  int reads = 0;
  int read = -1;
  const auto raise = [&](unsigned event) {
    ++changes;
    if (!gate.Queue(event)) return;
    posts.push_back([&, event] {
      gate.Take(event);
      ++reads;
      read = changes;
    });
  };
  // 10 s of two feeds while the main loop is held
  for (int i = 0; i < 100; ++i) {
    raise(kContracts);
    raise(kPeers);
  }
  UR_EXPECT_EQ(2, int(posts.size()));
  for (const auto& post : posts) post();
  UR_EXPECT_EQ(2, reads);
  // the read had the last change
  UR_EXPECT_EQ(200, read);
}

// A change that lands between the handler's Take and its read is in that read
// and posts once more; one that lands after the read posts too: none is lost.
UR_TEST(EventGate_AChangeDuringTheHandlerPostsAgain) {
  EventGate gate;
  UR_EXPECT_TRUE(gate.Queue(kPeers));
  UR_EXPECT_FALSE(gate.Queue(kPeers));
  gate.Take(kPeers);
  UR_EXPECT_TRUE(gate.Queue(kPeers));
  UR_EXPECT_FALSE(gate.Queue(kPeers));
  // each event has its own place, the last one included
  UR_EXPECT_TRUE(gate.Queue(0));
  UR_EXPECT_TRUE(gate.Queue(EventGate::kMaxEvents - 1));
  gate.Take(kPeers);
  UR_EXPECT_FALSE(gate.Queue(0));
}

// A raiser on another thread, and a handler that runs whenever a post waits:
// the last read is the last value, whatever the two threads do.
UR_TEST(EventGate_TheLastChangeIsAlwaysRead) {
  constexpr int kChanges = 100000;
  EventGate gate;
  std::atomic<int> value{0};
  std::atomic<int> posts{0};
  std::atomic<bool> done{false};
  std::thread raiser([&] {
    for (int i = 1; i <= kChanges; ++i) {
      value.store(i);
      if (gate.Queue(kPeers)) posts.fetch_add(1);
    }
    done.store(true);
  });
  int read = 0;
  for (;;) {
    const bool last = done.load();
    while (0 < posts.load()) {
      posts.fetch_sub(1);
      gate.Take(kPeers);
      read = value.load();
    }
    if (last) break;
    std::this_thread::yield();
  }
  raiser.join();
  UR_EXPECT_EQ(kChanges, read);
}

UR_TEST(EventGateWiring_TheWindowPostsOnceAnEvent) {
  const std::string window = ReadCode("MainWindow.cpp");
  const std::string body = FunctionBody(window, "host_.SetDrawerEventHandler([this](DrawerEvent event)");
  UR_EXPECT_TRUE(Before(body, "if (!drawerEventGate_.Queue(static_cast<unsigned>(event))) return;",
                        "PostToMain([this, event]"));
  // taken before anything is read
  UR_EXPECT_TRUE(Before(body, "drawerEventGate_.Take(static_cast<unsigned>(event));",
                        "if (event == DrawerEvent::AdvancedSettings)"));
}

}  // namespace
