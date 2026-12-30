// The network's storage in a cloud computer that needs the person (sidecar/storage/
// EnclaveRules.hpp), and where the pages show it. Beside it what else the storage's pages have
// from the sdk by its name alone: the buttons of a move, and what is lost with this device. A
// name that isn't known here shows nothing.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/StateWords.hpp"
#include "sidecar/storage/EnclaveRules.hpp"

using namespace urnw::sidecar::storage;
namespace wiring = urnw::testing::wiring;

namespace {
constexpr const char* kStates[] = {"locked", "locked_elsewhere", "opening", "ready",
                                   "silent", "ending",           "move_out", "ended"};
int CountOfPlaces(const EnclaveSentence& sentence) {
  const std::string text = sentence.words.english;
  if (text.find("{0}") != std::string::npos) return text.find("{1}") != std::string::npos ? 2 : -1;
  return text.find("{}") != std::string::npos ? 1 : 0;
}
}  // namespace

UR_TEST(SidecarStorageEnclave_EachStateHasItsLineWithItsNames) {
  for (const char* state : kStates) {
    const EnclaveSentence sentence = EnclaveSentenceOf(state);
    UR_EXPECT_TRUE(sentence.words.key &&
                   std::string(sentence.words.key) == std::string("enclave_reopen_") + state);
    UR_EXPECT_TRUE(CountOfPlaces(sentence) == static_cast<int>(sentence.places));
  }
  UR_EXPECT_TRUE(!EnclaveSentenceOf("").words.key);
  UR_EXPECT_TRUE(!EnclaveSentenceOf("newer").words.key);
}

UR_TEST(SidecarStorageEnclave_ItsOneButtonIsTheSdks) {
  for (const char* state : {"locked", "ready", "silent"}) {
    UR_EXPECT_TRUE(EnclaveButtonOf(state, true, false, false) == EnclaveButton::Unlock);
    UR_EXPECT_TRUE(EnclaveButtonOf(state, false, false, false) == EnclaveButton::None);
    // pressed, it stays and shows that it works
    UR_EXPECT_TRUE(EnclaveButtonOf(state, false, true, false) == EnclaveButton::Unlock);
    // the sign-in comes first, in its place
    UR_EXPECT_TRUE(EnclaveButtonOf(state, false, false, true) == EnclaveButton::SignIn);
  }
  UR_EXPECT_TRUE(EnclaveButtonOf("ending", true, false, false) == EnclaveButton::Update);
  UR_EXPECT_TRUE(EnclaveButtonOf("opening", false, false, false) == EnclaveButton::None);
  // and so does the change of version
  UR_EXPECT_TRUE(EnclaveButtonOf("ending", false, true, false) == EnclaveButton::Update);
  // nothing opens it any more
  UR_EXPECT_TRUE(EnclaveButtonOf("ended", false, false, false) == EnclaveButton::None);
  UR_EXPECT_TRUE(EnclaveButtonOf("", true, false, true) == EnclaveButton::None);
}

// Whoever misses that day loses the storage, so the line is there with any other one.
UR_TEST(SidecarStorageEnclave_TheLastDayIsSaidUnderEveryState) {
  for (const char* state : kStates) UR_EXPECT_TRUE(EnclaveMovesOut(state, true));
  UR_EXPECT_TRUE(EnclaveMovesOut("move_out", false));
  UR_EXPECT_TRUE(!EnclaveMovesOut("ending", false) && !EnclaveMovesOut("", true));

  const std::string card = wiring::ReadCode("sidecar/storage/EnclaveCard.cpp");
  UR_EXPECT_TRUE(wiring::Contains(card, "if (moves) AddButton("));
  // nothing on it takes it away, and nothing here counts the days
  UR_EXPECT_FALSE(wiring::Contains(card, "\"dismiss\""));
  UR_EXPECT_FALSE(wiring::Contains(card, "g_get_real_time"));
  // nor is a sentence said without the cloud and the day that it names
  UR_EXPECT_TRUE(wiring::Contains(
      card, "if (sentence.places != EnclavePlaces::None && enclave.cloud_id.empty()) return {};"));
  UR_EXPECT_TRUE(wiring::Contains(
      card,
      "if (sentence.places == EnclavePlaces::CloudAndDay && enclave.ends_at_millis == 0) return {};"));
}

UR_TEST(SidecarStorageEnclave_ItsErrorsHaveWords) {
  for (const char* error : {"enclave_store_older", "enclave_store_other", "enclave_store_signer",
                            "enclave_store_moved", "enclave_store_done", "enclave_store_late",
                            "CLOUD_EVIDENCE"})
    UR_EXPECT_TRUE(EnclaveErrorWords(error).key != nullptr);
  UR_EXPECT_TRUE(!EnclaveErrorWords("CLOUD_DENIED").key);
  // the core's text is for a log
  UR_EXPECT_FALSE(wiring::Contains(wiring::ReadCode("sidecar/storage/EnclaveCard.cpp"),
                                   "error_text"));
}

UR_TEST(SidecarStorageEnclave_AMoveWaitsForItsUnlock) {
  const std::string page = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "SidecarStorageActionUnlockEnclave) {", "c.unlock();"));
  UR_EXPECT_TRUE(
      wiring::Contains(page, "action.enabled = enclaveShown_ && enclaveShown_->can_unlock;"));
  UR_EXPECT_TRUE(wiring::Contains(page, "if (enclave_ && CanAskPassword())"));
  const std::string lines = wiring::ReadCode("sidecar/storage/StorageLines.cpp");
  for (const char* word :
       {"storage_device_offer_enclave_ends", "storage_device_offer_enclave_ends_title",
        "storage_device_offer_enclave_two_devices", "storage_device_offer_enclave_locks",
        "storage_move_wait_enclave", "storage_move_enclave_unconfirmed",
        "storage_move_enclave_gone", "storage_move_enclave_back", "storage_move_place_lost",
        "storage_move_then_servers", "storage_device_offer_servers", "enclave_reopen_unlock"})
    UR_EXPECT_TRUE(wiring::CountOf(lines, std::string("{\"") + word + "\"") == 1);
  UR_EXPECT_TRUE(
      wiring::Contains(lines, "SidecarStorageActionOpenCopies) return Route{kStorageCopies};"));
}

UR_TEST(SidecarStorageEnclave_ALockedHolderIsNotGone) {
  const std::string page = wiring::ReadCode("sidecar/storage/StorageCopiesScreen.cpp");
  UR_EXPECT_TRUE(wiring::Before(page, "if (now.holder_locked)", "\"storage_copy_holder_locked\""));
  UR_EXPECT_TRUE(wiring::Contains(page, "\"storage_copy_left\""));
}

// Without a look for a device the page of the move says that there is nothing to move, and
// this is where the person hears that the storage is lost otherwise.
UR_TEST(SidecarStorageEnclave_ItsMoveLooksForADevice) {
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(storage,
                                  "enclaveCard_.Show(enclaveShown_ ? &*enclaveShown_ : nullptr, "
                                  "Route{\"ST7\", kMoveToDevice});"));
  UR_EXPECT_FALSE(wiring::Contains(storage, "{\"ST7\"}"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"),
                                  "if (of == kMoveToDevice) c.lookForDevice();"));
  for (const char* page : {"sidecar/bot/compute/CloudSetupScreen.cpp",
                           "sidecar/bot/compute/CloudMachinesScreen.cpp"}) {
    const std::string source = wiring::ReadCode(page);
    UR_EXPECT_TRUE(wiring::Contains(source, "Route{\"ST7\", storage::kMoveToDevice}"));
    UR_EXPECT_FALSE(wiring::Contains(source, "Route{\"ST7\"}"));
  }
}

UR_TEST(TheEnclaveKnowsEachNameOfTheSdk) {
  const std::string controller = wiring::ReadSdk("sidecar_storage_enclave_view_controller.go");
  if (controller.empty()) UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  const std::vector<std::string> ids =
      wiring::NamesIn(controller, R"re(SidecarStorageEnclave\w+\s*=\s*"(\w+)")re");
  UR_EXPECT_TRUE(!ids.empty());
  for (const std::string& id : ids) {
    // said with the question about a device that was never heard of
    if (id == "CLOUD_OTHER_HOLDER") continue;
    UR_EXPECT_TRUE_MSG("the enclave's " + id,
                       EnclaveSentenceOf(id).words.key || EnclaveErrorWords(id).key);
  }
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/storage/EnclaveCard.cpp"),
                                  "urnet::SidecarStorageEnclaveErrorOtherHolder"));
}

// Where the storage is missed: over the read of Storage, which fails while the enclave is locked,
// on the page of a move whatever that waits for (one out of a locked enclave waits for a device,
// and nothing else there unlocks it), and over every other page.
UR_TEST(TheEnclavesLineStandsOnEachOfItsPages) {
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  UR_EXPECT_TRUE(
      wiring::Before(storage, "column().AddCard(enclaveCard_);", "column().AddBlock(read_);"));
  const std::string move = wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      move, "enclaveCard_.Show(AsksForYes() ? nullptr : now, std::nullopt, !unlocks);"));
  UR_EXPECT_TRUE(wiring::Contains(
      move, "offerEnclave_.Show(AsksForYes() ? now : nullptr, std::nullopt, !unlocks);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/ShellFrame.cpp"),
                                  "enclave_->SetSaid(SaysEnclaveOver(inSight_));"));
}

// The enclave is read once a minute, so its last reading can be from before it started again, and
// Unlock stood off for up to a minute after it came (DESIGN-UI ST13). The move's page has it read
// when the button comes, and only then.
UR_TEST(TheMoveReadsItsEnclaveWhenUnlockComes) {
  const std::string shows = wiring::FunctionBody(
      wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"), "void ShowEnclave() {");
  UR_EXPECT_TRUE(wiring::Contains(
      shows, "if (!std::exchange(unlocks_, unlocks) && unlocks && enclave_)\n"
             "      enclave_->Act([](const EnclaveCard::Controller& c) { c.refresh(); });"));
}

// The banner that sets this computer's password window up stands as long as Unlock does. The
// storage's next snapshot took it away, and the enclave's doesn't come again without a change.
UR_TEST(TheBannerStaysWhileTheEnclaveUnlocks) {
  const std::string storage = wiring::ReadCode("sidecar/storage/StorageScreen.cpp");
  const std::string shows = wiring::FunctionBody(storage, "void ShowPassword() {");
  UR_EXPECT_TRUE(wiring::Before(shows, "PasswordRefused(shown_ && ",
                                "if (enclaveShown_ && enclaveShown_->can_unlock) AsksPassword(true);"));
  UR_EXPECT_TRUE(wiring::Contains(
      storage, "ShowEnclave();\n          ShowPassword();"));
  // nothing else on the page decides on it
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(storage, "PasswordRefused("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(storage, "AsksPassword("));
  // the move's page has Unlock as a button of the move or in the enclave's card
  const std::string buttons = wiring::FunctionBody(
      wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"), "void ShowButtons() {");
  UR_EXPECT_TRUE(wiring::Contains(
      buttons, "bool presence = move && enclaveShown_ && enclaveShown_->can_unlock;"));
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
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(wiring::ReadCode("sidecar/storage/StorageMoveScreen.cpp"),
                           "void Press(const StorageButton& button) {"),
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

// What is lost with this device alone, over Storage and over Burner (ShellState.hpp WarnsOver).
UR_TEST(TheShellsWarningsHaveTheirWords) {
  UR_EXPECT_TRUE(!urnw::sidecar::WordsForWarning(""));
  const std::string frame = wiring::ReadCode("sidecar/ShellFrame.cpp");
  UR_EXPECT_TRUE(wiring::Contains(frame, "words = WordsForWarning(warning);"));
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
