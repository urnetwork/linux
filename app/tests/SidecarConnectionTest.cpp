// The app's native hold on the sidecar: the words for its states
// (sidecar/StateWords.hpp, the cases of Android's SidecarStatePresentationTest),
// the one session per sign-in (sidecar/Connection.hpp, the cases of Android's
// SidecarLifecycleTest a desktop shares), over an open the test answers by hand,
// and the holder of the sdk's view controllers (sidecar/ControllerHolder.hpp)
// over a fake one. Both loops are turned by hand, so no case waits on a thread.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/Connection.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/StateWords.hpp"

namespace {

using namespace urnw::sidecar;

struct Loop {
  std::deque<std::function<void()>> blocks;
  std::function<void(std::function<void()>)> post() {
    return [this](std::function<void()> block) { blocks.push_back(std::move(block)); };
  }
  void Turn() {
    while (!blocks.empty()) {
      auto block = std::move(blocks.front());
      blocks.pop_front();
      block();
    }
  }
};

struct FakeSession : Session {
  std::vector<std::function<void()>> closes;
  void Close(std::function<void()> closed) override { closes.push_back(std::move(closed)); }
};

struct Attachment {
  struct OpenCall {
    uint64_t signIn;
    std::function<void(std::shared_ptr<Session>)> answer;
  };
  Loop main;
  std::vector<OpenCall> opens;
  int changeCount = 0;
  std::unique_ptr<Connection> connection =
      std::make_unique<Connection>(Connection::Callbacks{
          [this](uint64_t signIn, std::function<void(std::shared_ptr<Session>)> answer) {
            opens.push_back({signIn, std::move(answer)});
          },
          main.post(), [this] { ++changeCount; }});

  std::shared_ptr<FakeSession> Answer(size_t open) {
    auto session = std::make_shared<FakeSession>();
    opens[open].answer(session);
    main.Turn();
    return session;
  }
  void AnswerNone(size_t open) {
    opens[open].answer(nullptr);
    main.Turn();
  }
};

struct Snapshot {
  int64_t version = 0;
  std::string text;
};

// the sdk's controller as the binding shapes it: a movable handle, its calls const
struct FakeController {
  struct State {
    std::function<void()> changed;
    Snapshot snapshot{1, "first"};
    std::vector<std::string> calls;
    int readCount = 0;
    std::vector<int64_t> sinces;
  };
  struct Sub {
    std::shared_ptr<State> state;
    Sub(std::shared_ptr<State> s) : state(std::move(s)) {}
    Sub(Sub&&) = default;
    ~Sub() {
      if (state) state->calls.push_back("unlisten");
    }
  };
  std::shared_ptr<State> state;

  explicit operator bool() const { return state != nullptr; }
  Sub addListener(std::function<void()> changed) const {
    state->changed = std::move(changed);
    return Sub(state);
  }
  std::optional<Snapshot> getSnapshotSince(int64_t version) const {
    ++state->readCount;
    state->sinces.push_back(version);
    return state->snapshot;
  }
  void start() const { state->calls.push_back("start"); }
  void stop() const { state->calls.push_back("stop"); }
  void close() const { state->calls.push_back("close"); }
};

struct Page {
  Loop main;
  Loop worker;
  std::shared_ptr<FakeController::State> sdk = std::make_shared<FakeController::State>();
  std::vector<std::string> drawn;
  using Holder = ControllerHolder<FakeController, Snapshot>;
  std::unique_ptr<Holder> holder = std::make_unique<Holder>(
      Loops{worker.post(), main.post()},
      [this](const auto& snapshot) { drawn.push_back(snapshot ? snapshot->text : "none"); });

  void Open() {
    holder->Open([sdk = sdk] { return FakeController{sdk}; });
  }
  void Turn() {
    worker.Turn();
    main.Turn();
  }
  void Change(int64_t version, const char* text) {
    sdk->snapshot = {version, text};
    sdk->changed();
  }
};

using Calls = std::vector<std::string>;

}  // namespace

UR_TEST(EachSidecarStateHasItsLine) {
  struct Case {
    const char* state;
    const char* reason;
    const char* key;
  };
  for (const Case& c : std::vector<Case>{
           {"off", "", "sidecar_state_off"},
           {"not_signed_in", "", "sidecar_state_not_signed_in"},
           {"paused", "", "sidecar_state_paused"},
           {"starting", "", "sidecar_state_starting"},
           {"locked", "", "sidecar_state_locked"},
           {"setting_up", "", "sidecar_state_setting_up"},
           {"unenrolled", "", "sidecar_state_unenrolled"},
           {"unenrolled", "expired", "sidecar_state_signing_in_again"},
           {"unenrolled", "refused", "sidecar_state_signing_in_again"},
           {"unenrolled", "parent_lost", "sidecar_state_signing_in_again"},
           {"unenrolled", "session_ended", "sidecar_state_session_ended"},
           {"unenrolled", "keystore_lost", "sidecar_state_keystore_lost"},
           {"unenrolled", "a_newer_reason", "sidecar_state_unenrolled"},
           {"offline", "", "sidecar_state_offline"},
           {"offline", "subprotocol_store_failed", "sidecar_state_store_failed"},
           {"online", "", "sidecar_state_online"},
           {"revoked", "signed", "sidecar_state_revoked"},
           {"unavailable", "not_preview", "sidecar_state_not_preview"},
           {"unavailable", "enroll_refused", "sidecar_state_enroll_refused"},
           {"unavailable", "keystore_failed", "sidecar_state_keystore_failed"},
           {"unavailable", "open_failed", "sidecar_state_open_failed"},
           {"unavailable", "unknown_state", "sidecar_state_unavailable"},
           // never read as working
           {"a_newer_state", "", "sidecar_state_unavailable"},
           {"", "", "sidecar_state_unavailable"},
       }) {
    UR_EXPECT_TRUE(WordsForState(c.state, c.reason).key == std::string(c.key));
  }
}

UR_TEST(ASignInOpensOneSession) {
  Attachment a;
  UR_EXPECT_TRUE(a.opens.empty());
  a.connection->SetSignIn(1);
  a.connection->SetSignIn(1);
  UR_EXPECT_EQ(a.opens.size(), 1u);
  UR_EXPECT_TRUE(a.connection->opening());
  auto session = a.Answer(0);
  UR_EXPECT_TRUE(a.connection->session() == session);
  UR_EXPECT_FALSE(a.connection->opening());
  UR_EXPECT_EQ(a.changeCount, 2);
}

UR_TEST(AnotherSignInWaitsForTheFirstToClose) {
  Attachment a;
  a.connection->SetSignIn(1);
  auto first = a.Answer(0);
  const uint64_t generation = a.connection->generation();
  a.connection->SetSignIn(2);
  UR_EXPECT_TRUE(a.connection->session() == nullptr);
  UR_EXPECT_TRUE(a.connection->generation() != generation);
  UR_EXPECT_EQ(a.opens.size(), 1u);
  UR_EXPECT_EQ(first->closes.size(), 1u);
  first->closes[0]();
  a.main.Turn();
  UR_EXPECT_EQ(a.opens.size(), 2u);
  UR_EXPECT_EQ(a.opens[1].signIn, 2u);
}

UR_TEST(ASessionThatOpensAfterItsSignInLeftIsClosedUnseen) {
  Attachment a;
  a.connection->SetSignIn(1);
  a.connection->SetSignIn(std::nullopt);
  a.connection->SetSignIn(2);
  // the first look has not answered: nothing opens beside it
  UR_EXPECT_EQ(a.opens.size(), 1u);
  auto late = a.Answer(0);
  UR_EXPECT_TRUE(a.connection->session() == nullptr);
  UR_EXPECT_EQ(late->closes.size(), 1u);
  UR_EXPECT_EQ(a.opens.size(), 1u);
  late->closes[0]();
  a.main.Turn();
  UR_EXPECT_EQ(a.opens.size(), 2u);
}

UR_TEST(ADaemonThatIsNotThereIsLookedForOnlyWhenAsked) {
  Attachment a;
  a.connection->SetSignIn(1);
  a.AnswerNone(0);
  UR_EXPECT_FALSE(a.connection->opening());
  UR_EXPECT_EQ(a.changeCount, 2);
  UR_EXPECT_EQ(a.opens.size(), 1u);
  a.connection->LookAgain();
  a.connection->LookAgain();
  UR_EXPECT_EQ(a.opens.size(), 2u);
  // what shows stands while it looks, and an answer that changes nothing says nothing
  UR_EXPECT_FALSE(a.connection->opening());
  a.AnswerNone(1);
  UR_EXPECT_EQ(a.changeCount, 2);
  a.connection->LookAgain();
  auto session = a.Answer(2);
  UR_EXPECT_TRUE(a.connection->session() == session);
  a.connection->LookAgain();
  UR_EXPECT_EQ(a.opens.size(), 3u);
}

UR_TEST(ASessionThatOpensAfterTheAppLeftIsClosed) {
  Attachment a;
  a.connection->SetSignIn(1);
  a.connection.reset();
  auto late = a.Answer(0);
  UR_EXPECT_EQ(late->closes.size(), 1u);
}

UR_TEST(AHeldControllerDrawsItsFirstSnapshotAndEachNewerOne) {
  Page p;
  p.Open();
  // nothing of the sdk's ran on the main loop
  UR_EXPECT_TRUE(p.sdk->calls.empty());
  p.Turn();
  UR_EXPECT_TRUE(p.drawn == Calls{"first"});
  p.Change(2, "second");
  p.Turn();
  // a call that changed nothing draws nothing
  p.sdk->changed();
  p.Turn();
  UR_EXPECT_TRUE(p.drawn == (Calls{"first", "second"}));
  UR_EXPECT_TRUE(p.holder->snapshot()->text == "second");
  // each read from the version the last one gave, so a list crosses as its edits
  UR_EXPECT_TRUE(p.sdk->sinces == (std::vector<int64_t>{0, 1, 2}));
  // another controller is read whole
  p.Open();
  p.Turn();
  UR_EXPECT_EQ(p.sdk->sinces.back(), 0);
}

UR_TEST(ABurstOfChangesIsOneReadAndOneDraw) {
  Page p;
  p.Open();
  p.Turn();
  const int before = p.sdk->readCount;
  for (int64_t version = 2; version <= 1001; ++version) p.Change(version, "burst");
  p.Turn();
  UR_EXPECT_EQ(p.sdk->readCount, before + 1);
  UR_EXPECT_EQ(p.drawn.size(), 2u);
  // while the main loop is behind, what changes meanwhile is read once, after it
  p.Change(1002, "waiting");
  p.worker.Turn();
  for (int64_t version = 1003; version <= 1100; ++version) {
    p.Change(version, "newest");
    p.worker.Turn();
  }
  UR_EXPECT_EQ(p.sdk->readCount, before + 2);
  p.Turn();
  p.Turn();
  UR_EXPECT_EQ(p.sdk->readCount, before + 3);
  UR_EXPECT_EQ(p.drawn.size(), 4u);
  UR_EXPECT_TRUE(p.drawn.back() == "newest");
}

UR_TEST(APageWithNoControllerIsToldOnce) {
  for (const bool throws : {false, true}) {
    Page p;
    p.holder->Open([throws]() -> FakeController {
      if (throws) throw 1;
      return FakeController{};
    });
    p.Turn();
    UR_EXPECT_TRUE(p.drawn == Calls{"none"});
    p.holder->Act([](const FakeController& c) { c.state->calls.push_back("act"); });
    p.holder->Close();
    p.Turn();
    UR_EXPECT_TRUE(p.drawn == Calls{"none"});
  }
}

UR_TEST(AClosedPageDrawsNothingAndItsListenerGoesFirst) {
  Page p;
  p.Open();
  p.Turn();
  p.Change(2, "late");
  p.worker.Turn();
  auto changed = p.sdk->changed;
  p.holder->Act([](const FakeController& c) { c.state->calls.push_back("act"); });
  p.holder.reset();
  changed();
  p.Turn();
  UR_EXPECT_TRUE(p.drawn == Calls{"first"});
  UR_EXPECT_TRUE(p.sdk->calls == (Calls{"start", "unlisten", "stop", "close"}));
}

UR_TEST(APageOutOfSightStopsItsControllerAndReadsItOnTheWayBack) {
  Page p;
  p.Open();
  p.Turn();
  // stopping clears what is secret, and the page draws what is left
  p.sdk->snapshot = {2, "cleared"};
  p.holder->SetShown(false);
  p.Turn();
  UR_EXPECT_TRUE(p.holder->snapshot()->text == "cleared");
  p.sdk->snapshot = {3, "while away"};
  p.holder->SetShown(true);
  p.Turn();
  UR_EXPECT_TRUE(p.sdk->calls == (Calls{"start", "stop", "start"}));
  UR_EXPECT_TRUE(p.drawn == (Calls{"first", "cleared", "while away"}));
}

UR_TEST(AControllerIsToldTheZoneAheadOfEachStart) {
  Page p;
  p.holder = std::make_unique<Page::Holder>(
      Loops{p.worker.post(), p.main.post()}, [](const auto&) {},
      [](const FakeController& controller) { controller.state->calls.push_back("zone"); });
  p.Open();
  p.Turn();
  p.holder->SetShown(false);
  p.holder->SetShown(true);
  p.Turn();
  UR_EXPECT_TRUE(p.sdk->calls == (Calls{"zone", "start", "stop", "zone", "start"}));
}

UR_TEST(ActionsRunInOrderOffTheMainLoop) {
  Page p;
  p.Open();
  for (const char* name : {"one", "two"}) {
    p.holder->Act([name](const FakeController& c) { c.state->calls.push_back(name); });
  }
  p.main.Turn();
  UR_EXPECT_TRUE(p.sdk->calls.empty());
  p.Turn();
  UR_EXPECT_TRUE(p.sdk->calls == (Calls{"start", "one", "two"}));
}

UR_TEST(DrawingMayCloseThePage) {
  Page p;
  p.holder = std::make_unique<Page::Holder>(Loops{p.worker.post(), p.main.post()},
                                            [&p](const auto&) {
                                              p.drawn.push_back("closing");
                                              p.holder.reset();
                                            });
  p.Open();
  p.Turn();
  p.Turn();
  UR_EXPECT_TRUE(p.drawn == Calls{"closing"});
  UR_EXPECT_TRUE(p.sdk->calls.back() == "close");
}
