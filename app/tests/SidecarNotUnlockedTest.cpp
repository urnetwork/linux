// Letting in a device takes this computer's own unlock (owner decision 1489): why it didn't come
// is said in the approvals' words, a closed prompt is no error, and no page puts a time limit
// of its own around it. The pages need GTK and the SDK, so they are read as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarNotUnlocked_AWaitingDeviceSaysWhy) {
  const std::string page = wiring::ReadCode("sidecar/account/TeamWaitingScreen.cpp");
  const std::string wrong = wiring::FunctionBody(page, "std::string WentWrong(");
  // before the words of a refused change, which would name no reason
  UR_EXPECT_TRUE(wiring::Before(wrong, "settings::ApprovalUnlockWords(request->error_id)",
                                "RefusalText("));
  UR_EXPECT_TRUE(wiring::Contains(wrong, "kind != urnet::SidecarUnlockKindQuiet"));
  // both pages that let one in lead to the package that can ask
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(page, "PasswordRefused(request && request->error_id == "
                                                "urnet::SidecarUnlockNotInstalled);"));
  UR_EXPECT_FALSE(wiring::Contains(page, "connect_seconds"));
  UR_EXPECT_FALSE(wiring::Contains(page, "signal_timeout"));
}

UR_TEST(SidecarNotUnlocked_APairedDeviceSaysWhy) {
  const std::string page = wiring::ReadCode("sidecar/storage/StoragePairScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(
      page, "PasswordRefused(snapshot && snapshot->notice_id == urnet::SidecarStorageNoticeNoUnlock);"));
}

UR_TEST(SidecarNotUnlocked_DeletionsNameAnotherDevice) {
  const std::string refused = wiring::FunctionBody(
      wiring::ReadCode("sidecar/settings/RemovedDeletionsScreen.cpp"), "std::string RefusedText(");
  for (const char* id : {"SidecarUnlockNoAgent", "SidecarUnlockNotInstalled",
                         "SidecarUnlockUnsupported"})
    UR_EXPECT_TRUE_MSG(id, wiring::Before(refused, id, "\"approval_unlock_unsupported\""));
  UR_EXPECT_FALSE(wiring::Contains(refused, "\"unlock_unsupported\""));
}
