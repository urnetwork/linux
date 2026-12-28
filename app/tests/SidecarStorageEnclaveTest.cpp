// The network's storage in a cloud computer that needs the person (sidecar/storage/
// EnclaveRules.hpp), and where the pages show it.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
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
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/storage/StorageScreen.cpp"),
                                  "enclaveCard_.Show(enclaveShown_ ? &*enclaveShown_ : nullptr, "
                                  "Route{\"ST7\", kMoveToDevice});"));
  for (const char* page : {"sidecar/bot/compute/CloudSetupScreen.cpp",
                           "sidecar/bot/compute/CloudMachinesScreen.cpp"}) {
    const std::string source = wiring::ReadCode(page);
    UR_EXPECT_TRUE(wiring::Contains(source, "Route{\"ST7\", storage::kMoveToDevice}"));
    UR_EXPECT_FALSE(wiring::Contains(source, "Route{\"ST7\"}"));
  }
}
