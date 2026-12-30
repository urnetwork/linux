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

// The enclave is read once a minute, so its last reading can be from before it started again, and
// Unlock stood off for up to a minute after it came (DESIGN-UI ST13). The move's page has it read
// when the button comes, and only then.
UR_TEST(TheMoveReadsItsEnclaveWhenUnlockComes) {
  const std::string shows = wiring::FunctionBody(
      wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"), "void ShowEnclave() {");
  UR_EXPECT_TRUE(wiring::Contains(
      shows, "if (!std::exchange(unlocks_, unlocks) && unlocks && enclaveHolder_)\n"
             "      enclaveHolder_->Act([](const EnclaveController& c) { c.refresh(); });"));
}

// Move storage where the storage has to leave a computer, the enclave's or a cloud machine that is
// to be deleted, and at the end of the setup of a machine that is to hold it: no move has begun
// there, so the move's page has to look for a device that can take it. Opened as it is, it said
// "Nothing to move".
UR_TEST(MoveStorageOffersTheDevicesThatCanTakeIt) {
  for (const char* file : {"sidecar/storage/StorageScreen.cpp", "sidecar/bot/RunScreen.cpp",
                           "sidecar/bot/compute/CloudMachinesScreen.cpp",
                           "sidecar/bot/compute/CloudSetupScreen.cpp"}) {
    const std::string page = wiring::ReadCode(file);
    UR_EXPECT_TRUE_MSG(file, !wiring::Contains(page, "{\"ST7\"}"));
    UR_EXPECT_TRUE_MSG(file, wiring::Contains(page, "kMoveToDevice}"));
  }
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"),
                                  "if (of == kMoveToDevice) c.lookForDevice();"));
}

// The banner that sets this computer's password window up stands as long as Unlock does. The
// storage's next snapshot took it away, and the enclave's doesn't come again without a change.
UR_TEST(TheBannerStaysWhileTheEnclaveUnlocks) {
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  const std::string shows = wiring::FunctionBody(storage, "void ShowPassword() {");
  UR_EXPECT_TRUE(wiring::Before(shows, "PasswordRefused(shown_ && ",
                                "if (enclaveUnlocks_) AsksPassword(true);"));
  UR_EXPECT_TRUE(wiring::Contains(
      storage, "enclaveUnlocks_ = now && now->can_unlock;\n          ShowPassword();"));
  // nothing else on the page decides on it
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(storage, "PasswordRefused("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(storage, "AsksPassword("));
  // the move's page has Unlock as a button of the move or in the enclave's card
  const std::string buttons = wiring::FunctionBody(
      wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"), "void ShowButtons() {");
  UR_EXPECT_TRUE(wiring::Contains(buttons, "bool presence = move && opens;"));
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

// The states of the storage's pages (ST3), why a published name's paths aren't this person's to
// change (BR5) and why an act on a cloud failed: one that isn't known shows nothing, or another's
// sentence. A state that is said by the last sentence, for want of a better one, is named in
// `other`.
UR_TEST(ThePagesKnowEachStateOfTheSdk) {
  struct Page {
    const char* file;
    const char* words;
    const char* sdk;
    const char* names;
    const char* other;
  };
  const std::string copies = wiring::ReadCode("sidecar/storage/StorageCopiesScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(copies, "Set(*locked_, now.holder_locked"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/BridgeSignInScreen.cpp"),
                                  "RulesWords(now.rules_reason_id)"));
  if (wiring::ReadSdk("sidecar_storage_rules.go").empty())
    UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  for (const Page& page : {
           Page{"sidecar/storage/StorageScreen.cpp",
                "std::string MovingText(const urnet::SidecarStorageMoving& moving) {",
                "sidecar_storage_rules.go", R"re((SidecarStorageMoving\w+)\s*=\s*"\w+")re",
                "SidecarStorageMovingNow"},
           Page{"sidecar/storage/StorageCopiesScreen.cpp",
                "std::string StateText(const Copy& copy) {",
                "sidecar_storage_copies_view_controller.go",
                R"re((SidecarStorageCopy(?!Action|Group)\w+)\s*=\s*"\w+")re", ""},
           Page{"sidecar/account/BridgeSignInScreen.cpp",
                "std::string RulesWords(const std::string& id) {",
                "sidecar_bridge_sign_in_view_controller.go",
                R"re((SidecarBridgeRules\w+)\s*=\s*"\w+")re", "SidecarBridgeRulesDevice"},
           // "refused" and "unavailable" are what the last sentence says
           Page{"sidecar/bot/compute/CloudWords.cpp",
                "std::string CloudErrorWords(const std::string& error, const std::string& cloud) {",
                "sidecar_cloud_view_rules.go",
                R"re((SidecarCloudError(?!Refused|Unavailable)\w+)\s*=\s*"\w+")re", ""},
           Page{"ManageDevicesSheet.cpp", "", "manage_devices_view_controller.go",
                R"re((ManageDevicesErrorRemove\w+)\s*=\s*"\w+")re", ""},
       }) {
    const std::string code = wiring::ReadCode(page.file);
    const std::string known = *page.words ? wiring::FunctionBody(code, page.words) : code;
    const std::vector<std::string> names = wiring::NamesIn(wiring::ReadSdk(page.sdk), page.names);
    UR_EXPECT_TRUE_MSG(page.sdk, !names.empty());
    for (const std::string& name : names) {
      if (name == page.other) continue;
      UR_EXPECT_TRUE_MSG(std::string(page.file) + " knows " + name,
                         !wiring::NamesIn(known, "urnet::(" + name + ")\\b").empty());
    }
  }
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
