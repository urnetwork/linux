// The words for where the sidecar stands (sidecar/StateWords.hpp, the cases of
// Android's SidecarStatePresentationTest and the ids of plan/DESKTOP-DAEMON.md),
// and the holder of the sdk's view controllers (sidecar/ControllerHolder.hpp) over
// a fake one. Both loops are turned by hand, so no case waits on a thread.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/StateWords.hpp"

#ifndef UR_SRC_DIR
#define UR_SRC_DIR ""
#endif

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
           {"set_up", "", "set_up_title"},
           {"set_up", "asked", "sidecar_state_setting_up"},
           {"waiting", "device", "waiting_line_device"},
           {"waiting", "admin", "waiting_line_admin"},
           {"waiting", "code", "waiting_code_now"},
           {"waiting", "nobody", "waiting_nobody"},
           {"waiting", "removed", "waiting_code_removed"},
           {"waiting", "", "waiting_for_approval"},
           {"waiting", "a_newer_one", "waiting_for_approval"},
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

UR_TEST(EachReasonForNoDaemonHasItsLineAndWhatHelps) {
  struct Case {
    const char* reason;
    const char* action;
    const char* key;
    const char* buttonKey;  // "" where the line says what helps
  };
  for (const Case& c : std::vector<Case>{
           {"signed_out", "sign_in", "sidecar_state_not_signed_in", ""},
           {"no_device", "", "sidecar_state_setting_up", ""},
           {"unsupported", "", "ur_unsupported", ""},
           {"not_installed", "install", "ur_not_installed", ""},
           {"no_daemon", "retry", "ur_not_running", "retry"},
           {"start_failed", "retry", "ur_start_failed", "retry"},
           {"other_version", "restart", "ur_restart_needed", "ur_restart"},
           {"other_version", "update_ur", "ur_older_than_app", ""},
           {"other_version", "update_app", "ur_newer_than_app", ""},
           // a newer way out: what is wrong is not known to this app
           {"other_version", "replace", "sidecar_state_unavailable", ""},
           {"refused", "retry", "ur_refused", "retry"},
           {"no_sidecar", "retry", "ur_not_ready", "retry"},
           {"locked", "unlock", "ur_unlock_line", "ur_unlock"},
           // a ur that only a terminal opens
           {"locked", "", "ur_locked", ""},
           {"keystore_lost", "", "sidecar_state_keystore_lost", ""},
           {"not_paired", "pair", "ur_not_set_up", "ur_set_up_computer"},
           {"other_sign_in", "pair", "ur_other_sign_in", "ur_set_up_computer"},
           {"revoked", "", "sidecar_state_revoked", ""},
           {"failed", "retry", "ur_no_answer", "retry"},
           {"a_newer_reason", "retry", "sidecar_state_unavailable", "retry"},
       }) {
    UR_EXPECT_TRUE(WordsForState("unavailable", c.reason, c.action).key == std::string(c.key));
    const auto button = WordsForAction(c.action);
    UR_EXPECT_TRUE((button ? std::string(button->key) : "") == c.buttonKey);
  }
}

// The app runs the daemon itself: no line speaks of ur, but where a ur there is the
// one to update.
UR_TEST(AnAppThatRunsItItselfSpeaksOfNoUr) {
  struct Case {
    const char* reason;
    const char* action;
    const char* key;
  };
  for (const Case& c : std::vector<Case>{
           {"no_daemon", "retry", "sidecar_state_unavailable"},
           {"start_failed", "retry", "sidecar_state_open_failed"},
           {"no_sidecar", "retry", "sidecar_state_open_failed"},
           {"refused", "retry", "sidecar_state_unavailable"},
           {"failed", "retry", "sidecar_state_unavailable"},
           {"not_paired", "pair", "ur_not_set_up"},
           {"other_sign_in", "pair", "sidecar_state_other_sign_in"},
           {"locked", "unlock", "ur_unlock_line"},
           {"keystore_lost", "", "sidecar_state_keystore_lost"},
           {"other_version", "update_app", "ur_newer_than_app"},
           {"other_version", "update_ur", "ur_older_than_app"},
           {"a_newer_reason", "retry", "sidecar_state_unavailable"},
       }) {
    const Words words = WordsForState("unavailable", c.reason, c.action, /*inApp=*/true);
    UR_EXPECT_TRUE(words.key == std::string(c.key));
    const std::string line = std::string(" ") + words.english + " ";
    UR_EXPECT_TRUE(line.find(" ur ") == std::string::npos || c.reason == std::string("other_version"));
  }
  UR_EXPECT_TRUE(WordsForBusy("start", true)->key == std::string("sidecar_state_starting"));
  UR_EXPECT_TRUE(WordsForBusy("pair", true)->key == std::string("sidecar_state_setting_up"));
  UR_EXPECT_FALSE(WordsForBusy("a_newer_one", true).has_value());
  UR_EXPECT_TRUE(WordsForActionError("pair_unready", true)->key ==
                 std::string("sidecar_state_starting"));
  UR_EXPECT_TRUE(WordsForActionError("daemon_lost", true)->key ==
                 std::string("sidecar_state_unavailable"));
  UR_EXPECT_TRUE(WordsForActionError("pair_limit", true)->key == std::string("ur_set_up_limit"));
  UR_EXPECT_FALSE(WordsForActionError("", true).has_value());
}

UR_TEST(ALostUrIsSaidOnceItIsNotBack) {
  // gone, and looked for or started again: a short gap says nothing
  UR_EXPECT_FALSE(IsUrLost("reconnecting", "", ""));
  UR_EXPECT_FALSE(IsUrLost("reconnecting", "no_daemon", "start"));
  UR_EXPECT_TRUE(IsUrLost("reconnecting", "not_installed", ""));
  UR_EXPECT_TRUE(IsUrLost("reconnecting", "start_failed", ""));
  // attached, the sidecar's own state is what there is to say
  UR_EXPECT_FALSE(IsUrLost("ready", "", ""));
}

// Each thing that keeps the key away says what the person can do about it, and each way
// that Unlock fails says so.
UR_TEST(LockedKeysSayWhatKeepsThemShut) {
  struct Case {
    const char* store;
    const char* wait;
    const char* key;  // "" for none
  };
  for (const Case& c : std::vector<Case>{
           {"secret_service", "", ""},
           {"secret_service", "unreached", "ur_keyring_unreached"},
           {"secret_service", "closed", "ur_keyring_closed"},
           {"secret_service", "failed", "ur_keyring_no_answer"},
           {"key_file", "failed", "ur_key_file_unread"},
           {"", "unknown", "ur_key_unknown"},
           {"secret_service", "a_newer_one", ""},
       }) {
    const auto words = WordsForKeyStoreWait(c.store, c.wait);
    UR_EXPECT_TRUE((words ? std::string(words->key) : "") == c.key);
  }
  for (const auto& [error, key] : std::vector<std::pair<const char*, const char*>>{
           {"wrong_pass", "ur_unlock_wrong_pass"},
           {"still_locked", "ur_unlock_still_locked"},
           {"unlock_refused", "ur_unlock_refused"}}) {
    UR_EXPECT_TRUE(WordsForActionError(error)->key == std::string(key));
    UR_EXPECT_TRUE(WordsForActionError(error, true)->key == std::string(key));
  }
  UR_EXPECT_TRUE(WordsForBusy("unlock_dialog", true)->key == std::string("ur_unlock_dialog"));
  UR_EXPECT_TRUE(IsKeysLocked("locked", "unlock"));
  // the sidecar's own word for a locked device, which no button here opens
  UR_EXPECT_FALSE(IsKeysLocked("locked", ""));
  UR_EXPECT_FALSE(IsKeysLocked("no_daemon", "retry"));
}

// The dialog comes once for each lock, and only to a person who is at work here.
UR_TEST(TheUnlockDialogComesOnceAndNeverUnasked) {
  UnlockOnce once;
  UR_EXPECT_FALSE(once.Asks(false, true));
  UR_EXPECT_TRUE(once.Asks(true, true));
  // put off, wrong, busy: the card is there, and no second dialog
  UR_EXPECT_FALSE(once.Asks(true, true));
  UR_EXPECT_FALSE(once.Asks(true, true));
  UR_EXPECT_FALSE(once.Asks(false, true));
  UR_EXPECT_TRUE(once.Asks(true, true));
  UR_EXPECT_FALSE(once.Asks(false, false));
  // locked while another app was in front: coming back doesn't bring it either
  UR_EXPECT_FALSE(once.Asks(true, false));
  UR_EXPECT_FALSE(once.Asks(true, true));
}

// The widgets need GTK, so this reads their source: the system's own window follows the
// person's press alone, and no page sends a person to a terminal who has a button.
UR_TEST(OnlyThePressUnlocks) {
  using urnw::testing::wiring::ReadCode;
  const std::string form = ReadCode("sidecar/Unlock.cpp");
  UR_EXPECT_TRUE(form.find("host_.Unlock(") != std::string::npos);
  UR_EXPECT_TRUE(form.find("host_.Unlock(") == form.rfind("host_.Unlock("));
  for (const char* other : {"sidecar/Screen.cpp", "sidecar/ShellFrame.cpp", "MainWindow.cpp"}) {
    UR_EXPECT_TRUE(ReadCode(other).find(".Unlock(") == std::string::npos);
  }
  const std::string host = ReadCode("sidecar/Host.cpp");
  UR_EXPECT_TRUE(host.find("daemon.unlock(") == host.rfind("daemon.unlock("));
  // the field is emptied before anything is sent
  UR_EXPECT_TRUE(urnw::testing::wiring::Contains(
      form, "gtk_editable_set_text(GTK_EDITABLE(pass_->gobj()), \"\");\n  host_.Unlock("));
}

// Online, and not in the person's network: Burner, Bot and Storage would show nothing, and
// not say why.
UR_TEST(AComputerOutsideTheNetworkSaysSo) {
  const auto at = [](const char* state, const char* start, bool waits, const char* by) {
    const Standing standing = StandingOf(state, "", start, waits, by);
    return standing.state + "/" + standing.reason;
  };
  UR_EXPECT_TRUE(at("online", "started", false, "") == "online/");
  // not read yet, as offline: nothing is claimed
  UR_EXPECT_TRUE(at("offline", "", false, "") == "offline/");
  UR_EXPECT_TRUE(at("online", "absent", false, "") == "set_up/");
  UR_EXPECT_TRUE(at("online", "asked", false, "") == "set_up/asked");
  UR_EXPECT_TRUE(at("online", "return", false, "") == "set_up/asked");
  UR_EXPECT_TRUE(at("online", "started", true, "admin") == "waiting/admin");
  UR_EXPECT_TRUE(at("offline", "started", true, "") == "waiting/");
  // with no network there is nobody who could let it in
  UR_EXPECT_TRUE(at("online", "absent", true, "device") == "set_up/");
  // but a restore brings one back, and takes the set-up's place
  UR_EXPECT_TRUE(at("online", "absent", true, "restore") == "waiting/restore");
  UR_EXPECT_TRUE(at("offline", "started", true, "restore_words") == "waiting/restore_words");
  UR_EXPECT_TRUE(std::string(WordsForState("waiting", "restore_words").key) ==
                 "storage_restore_needs_you");
  // what stands in the way of the sidecar itself comes first
  UR_EXPECT_TRUE(at("locked", "absent", true, "device") == "locked/");
  UR_EXPECT_TRUE(at("revoked", "started", true, "removed") == "revoked/");
  UR_EXPECT_TRUE(IsOutsideNetwork("set_up") && IsOutsideNetwork("waiting"));
  UR_EXPECT_FALSE(IsOutsideNetwork("online") || IsOutsideNetwork("unavailable"));
}

UR_TEST(WhatIsBeingDoneAndWhyItFailedAreSaid) {
  UR_EXPECT_FALSE(WordsForBusy("").has_value());
  UR_EXPECT_FALSE(WordsForBusy("a_newer_one").has_value());
  UR_EXPECT_TRUE(WordsForBusy("start")->key == std::string("ur_starting"));
  UR_EXPECT_TRUE(WordsForBusy("restart")->key == std::string("ur_restarting"));
  UR_EXPECT_TRUE(WordsForBusy("pair")->key == std::string("sidecar_state_setting_up"));
  // what another person pressed runs on: that, and no more
  UR_EXPECT_TRUE(WordsForBusy("other")->key == std::string("ur_busy_other"));
  UR_EXPECT_FALSE(WordsForActionError("").has_value());
  UR_EXPECT_TRUE(WordsForActionError("pair_limit")->key == std::string("ur_set_up_limit"));
  UR_EXPECT_TRUE(WordsForActionError("team_unpaid")->key ==
                 std::string("sidecar_state_team_unpaid"));
  UR_EXPECT_TRUE(WordsForActionError("team_unpaid", true)->key ==
                 std::string("sidecar_state_team_unpaid"));
  // a failure this app has no words for is still a failure
  UR_EXPECT_TRUE(WordsForActionError("a_newer_error")->key ==
                 std::string("sidecar_state_unavailable"));
}

// The Team's page needs what this computer doesn't have yet, and would say the same again.
UR_TEST(ATeamThatIsNotPaidForLeadsToItsPlan) {
  const std::string code = urnw::testing::wiring::ReadCode("sidecar/Screen.cpp");
  const size_t unpaid = code.find("state.actionError == \"team_unpaid\"");
  UR_EXPECT_TRUE(unpaid != std::string::npos);
  UR_EXPECT_TRUE(code.find("context_.open({account::kTeamPlan})", unpaid) != std::string::npos);
  UR_EXPECT_TRUE(urnw::testing::wiring::Contains(
      urnw::testing::wiring::ReadCode("sidecar/account/TeamPlanScreen.cpp"), "OpenByApi("));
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

// "Copied!" only of a text that is on the clipboard: one that is refused leaves it unsaid.
UR_TEST(ACopyThatTheClipboardRefusesNeverSaysCopied) {
  for (const bool takes : {true, false}) {
    std::vector<std::string> told;
    int puts = 0;
    const bool copied = CopyAndSay(
        [&] {
          UR_EXPECT_TRUE(told.empty());
          ++puts;
          return takes;
        },
        [&](const Words& words) { told.push_back(words.key); });
    UR_EXPECT_EQ(1, puts);
    UR_EXPECT_TRUE(copied == takes);
    UR_EXPECT_TRUE(told == (takes ? std::vector<std::string>{"copied"} : std::vector<std::string>{}));
  }
}

// Every copy of the sidecar's screens goes that way: no other file reaches for the
// clipboard or has the word. A key that a person pastes is read from it, and never put there.
UR_TEST(OnlyTheKitCopiesAndSaysSo) {
  int read = 0;
  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(std::string(UR_SRC_DIR) + "/sidecar")) {
    const std::string name = entry.path().filename().string();
    if (!entry.is_regular_file() || name == "KitControls.cpp" || name == "StateWords.hpp") continue;
    std::ifstream in(entry.path(), std::ios::binary);
    const std::string source{std::istreambuf_iterator<char>(in), {}};
    ++read;
    const std::vector<const char*> owns =
        name == "KeyForm.cpp"
            ? std::vector<const char*>{"clipboard->set_text", "set_content", "\"copied\", \"Copied!\""}
            : std::vector<const char*>{"get_clipboard", "gdk_clipboard",
                                       "\"copied\", \"Copied!\""};
    for (const char* own : owns) {
      if (source.find(own) != std::string::npos) UR_FAIL(name + " has " + own + " of its own");
    }
  }
  UR_EXPECT_TRUE(read > 20);
}

// ---- the sign-in a launch starts with ----------------------------------------------

// The window needs GTK, so this reads its source. The auth-state handler hears the
// changes alone: an app started signed in says so itself, or its shell stays closed
// until the person signs in again.
UR_TEST(sidecarHearsTheSignInTheAppStartsWith) {
  std::ifstream in(std::string(UR_SRC_DIR) + "/MainWindow.cpp", std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  const std::string source = buffer.str();
  const size_t launch = source.find("StartTunnelUi(\"connect on launch\")");
  UR_EXPECT_TRUE(launch != std::string::npos);
  const size_t shown = source.find("ApplyAuthState(true);", launch);
  const size_t said = source.find("TellSidecarSignIn(host_.AuthEpoch());", launch);
  UR_EXPECT_TRUE(said != std::string::npos && said < shown);
  UR_EXPECT_TRUE(source.find("void MainWindow::TellSidecarSignIn(std::optional<uint64_t> signIn) {\n"
                             "  sidecar_->SetSignIn(signIn);") != std::string::npos);
}
