// The network's storage in an enclave in the person's own cloud
// (sidecar/storage/StorageEnclaveRules.hpp): what is said of it, the one button that it has,
// and where both stand. Beside it what else the storage's pages have from the sdk by its name
// alone: the buttons of a move, and what is lost with this device. A name that isn't known here
// shows nothing.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>
#include <vector>

#include "sidecar/StateWords.hpp"
#include "sidecar/storage/StorageEnclaveRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::storage;

constexpr const char* kController = "sidecar_storage_enclave_view_controller.go";

UR_TEST(ALockedStorageHasOneButton) {
  EnclaveStanding now;
  now.canUnlock = true;
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::None);  // nothing is said
  now.state = "locked";
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::Unlock);
  // what opens it goes before what moves it, and a sign-in before both
  now.alsoMoveOut = true;
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::Unlock);
  now.needsSignIn = true;
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::SignIn);
  now.isSigningIn = true;
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::CancelSignIn);
}

UR_TEST(ThePressStaysWhileItGoesOn) {
  EnclaveStanding now;
  now.state = "opening";
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::None);
  now.isUnlocking = true;
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::Unlock);
  now.state = "ending";
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::Update);
}

UR_TEST(AStorageThatHasToMoveLeadsToItsMove) {
  EnclaveStanding now;
  now.state = "move_out";
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::Move);
  now.state = "silent";
  now.alsoMoveOut = true;
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::Move);
  // nothing opens it any more
  now.state = "ended";
  now.alsoMoveOut = false;
  UR_EXPECT_TRUE(EnclaveActOf(now) == EnclaveAct::None);
}

UR_TEST(EachStateNamesWhatItsWordsHave) {
  for (const EnclaveLine& line : kEnclaveLines) {
    const std::string words = line.words.english;
    const bool one = wiring::Contains(words, "{}");
    const bool two = wiring::Contains(words, "{0}") && wiring::Contains(words, "{1}");
    UR_EXPECT_TRUE_MSG(std::string(line.id), one == (line.names == EnclaveNames::Cloud));
    UR_EXPECT_TRUE_MSG(std::string(line.id), two == (line.names == EnclaveNames::CloudAndDay));
  }
  UR_EXPECT_TRUE(!EnclaveLineOf("") && !EnclaveLineOf("later"));
  UR_EXPECT_TRUE(!EnclaveErrorWords("CLOUD_DENIED").key);
}

UR_TEST(TheEnclaveKnowsEachNameOfTheSdk) {
  const std::string controller = wiring::ReadSdk(kController);
  if (controller.empty()) UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  const std::vector<std::string> ids =
      wiring::NamesIn(controller, R"re(SidecarStorageEnclave\w+\s*=\s*"(\w+)")re");
  UR_EXPECT_TRUE(!ids.empty());
  for (const std::string& id : ids) {
    UR_EXPECT_TRUE_MSG("the enclave's " + id, EnclaveLineOf(id) || EnclaveErrorWords(id).key);
  }
}

// Where the storage is missed.
UR_TEST(TheEnclavesLineStandsOnEachOfItsPages) {
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(storage, "column().AddCard(enclave_);", "column().AddBlock(read_);"));
  UR_EXPECT_TRUE(wiring::Contains(storage, "enclave_.Show(now);"));
  const std::string move = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(move, "enclave_.Show(AsksForYes() ? nullptr : now, !unlocks);"));
  UR_EXPECT_TRUE(wiring::Contains(move, "offerEnclave_.Show(AsksForYes() ? now : nullptr, !unlocks);"));
  const std::string bot = wiring::ReadCode("sidecar/bot/RunScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(bot, "over_.append(*enclave_);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(bot, "void RunScreen::DrawEnclave() {"),
                                  "enclave_->Show("));
}

// The way out of a restarted enclave, to a second device and to the full copies.
UR_TEST(TheMovesPageHasEachButtonOfTheSdk) {
  const std::string home = wiring::ReadSdk("sidecar_storage_home.go");
  if (home.empty()) UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  const std::string lines = wiring::ReadCode("sidecar/storage/StorageLines.cpp");
  const std::string known =
      wiring::FunctionBody(lines, "std::optional<Route> RouteOfAction(") +
      wiring::FunctionBody(lines, "bool IsKnownAction(");
  const std::vector<std::string> actions =
      wiring::NamesIn(home, R"re((SidecarStorageAction\w+)\s*=\s*"\w+")re");
  UR_EXPECT_TRUE(!actions.empty());
  for (const std::string& action : actions) {
    UR_EXPECT_TRUE_MSG("the button " + action,
                       !wiring::NamesIn(known, "urnet::(" + action + ")\\b").empty());
  }
  for (const std::string& word : wiring::NamesIn(wiring::ReadSdk("sidecar_storage_move_words.go"),
                                                 R"re(\.button\(\w+, "(\w+)")re")) {
    // a phone's
    if (word == "storage_move_use_mobile_data") continue;
    UR_EXPECT_TRUE_MSG("the button's words " + word, wiring::Contains(lines, "{\"" + word + "\","));
  }
  // only the enclave knows when it can be unlocked
  const std::string page = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "action.enabled = action.enabled && opens;"));
  UR_EXPECT_TRUE(
      wiring::Contains(wiring::FunctionBody(page, "void Press(const StorageButton& button) {"),
                       "c.unlock();"));
}

// What is lost with this device alone, on top of Storage and of Burner.
UR_TEST(TheShellsWarningsHaveTheirWords) {
  UR_EXPECT_TRUE(!urnw::sidecar::WordsForWarning(""));
  for (const char* page : {"sidecar/storage/StorageScreen.cpp", "sidecar/burner/HomeScreen.cpp"}) {
    UR_EXPECT_TRUE_MSG(page, wiring::Contains(wiring::ReadCode(page), "make_managed<OnlyDeviceCard>("));
  }
  const std::string rules = wiring::ReadSdk("sidecar_shell_rules.go");
  if (rules.empty()) UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  const std::vector<std::string> warnings =
      wiring::NamesIn(rules, R"re(SidecarShellWarning\w+\s*=\s*"(\w*)")re");
  UR_EXPECT_TRUE(!warnings.empty());
  for (const std::string& warning : warnings) {
    UR_EXPECT_TRUE_MSG("the shell's warning " + warning,
                       urnw::sidecar::WordsForWarning(warning).has_value());
  }
}

}  // namespace
