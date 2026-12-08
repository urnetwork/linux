// The sign-up form's network name check is the sdk's: its
// NetworkNameValidationViewController debounces, checks, times out and re-runs
// a failed check, and decides whether the name allows create (sdk
// network_name_check.go; owner 2026-12-08: "Fix now, through the SDK"). Linux
// ran its own copy (NetworkNameCheck.hpp) with re-runs 2, 4 and 6 s apart and
// no timeout, and drew a failed check in the error red as "There was an error
// checking the network name" while Continue stayed enabled, where Android and
// Apple say the store's network_name_check_failed ("Couldn't check
// availability. You can still continue.").
//
// The form and the host need GTK and the SDK, so this reads their sources with
// the comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <fstream>
#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(NetworkNameCheckWiring_TheFormDrawsTheSdks) {
  const std::string page = ReadCode("AuthViews.cpp");
  UR_EXPECT_TRUE(!page.empty());

  const std::string changed = FunctionBody(page, "void CreateNetworkPage::OnNetworkNameChanged(");
  UR_EXPECT_TRUE_MSG("an edit reaches the sdk's name check",
                     Contains(changed, "host_.SetCreateNetworkName("));

  const std::string show = FunctionBody(page, "void CreateNetworkPage::ShowNameCheck(");
  UR_EXPECT_TRUE(Contains(show, "host_.CreateNetworkNameCheck()"));
  UR_EXPECT_TRUE(Contains(show, "urnet::NetworkNameCheckStateFailed"));
  UR_EXPECT_TRUE_MSG("a failed check reads with the store key",
                     Contains(show, "T_(\"network_name_check_failed\""));
  UR_EXPECT_TRUE_MSG("a failed check no longer reads as an error",
                     !Contains(page, "there_was_an_error_checking_the_network_name"));
  // the failed line is in the plain caption style, not the error red
  const size_t failed = show.find("T_(\"network_name_check_failed\"");
  const size_t failedEnd = show.find(';', failed);
  UR_EXPECT_TRUE(failed != std::string::npos && failedEnd != std::string::npos);
  if (failed != std::string::npos && failedEnd != std::string::npos) {
    UR_EXPECT_TRUE_MSG("the failed line is not red",
                       !Contains(show.substr(failed, failedEnd - failed), "ur-error-text"));
  }

  const std::string valid = FunctionBody(page, "void CreateNetworkPage::UpdateFormValid(");
  UR_EXPECT_TRUE_MSG("Continue follows the sdk's allows_create",
                     Contains(valid, "host_.CreateNetworkNameCheck().allows_create"));

  const std::string constructor =
      FunctionBody(page, "CreateNetworkPage::CreateNetworkPage(SdkHost& host)");
  UR_EXPECT_TRUE_MSG("the form redraws on the sdk's changes",
                     Contains(constructor, "host_.SetCreateNetworkNameListener("));
}

UR_TEST(NetworkNameCheckWiring_NoAppCopy) {
  std::ifstream header(std::string(UR_SRC_DIR) + "/NetworkNameCheck.hpp");
  UR_EXPECT_TRUE_MSG("NetworkNameCheck.hpp, the app's own copy, is gone", !header.good());
  for (const char* file : {"AuthViews.cpp", "AuthViews.hpp", "SdkHost.cpp", "SdkHost.hpp"}) {
    const std::string code = ReadCode(file);
    UR_EXPECT_TRUE_MSG(file, !code.empty());
    for (const char* gone : {"NetworkNameChecker", "NetworkNameState", "NetworkNameCheck.hpp",
                             "nameDebounce_", "kNameDebounceMs", "CheckNetworkName("}) {
      UR_EXPECT_TRUE_MSG(std::string(file) + " still has " + gone, !Contains(code, gone));
    }
  }
}

UR_TEST(NetworkNameCheckWiring_TheHostForwards) {
  const std::string host = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(!host.empty());

  const std::string set = FunctionBody(host, "void SdkHost::SetCreateNetworkName(");
  UR_EXPECT_TRUE(Contains(set, "networkNameVc_->setNetworkName("));
  const std::string get =
      FunctionBody(host, "urnet::NetworkNameCheckSnapshot SdkHost::CreateNetworkNameCheck(");
  UR_EXPECT_TRUE(Contains(get, "networkNameVc_->getNetworkNameCheck()"));
  // the main loop calls both, and should not wait on mutex_
  UR_EXPECT_TRUE(!Contains(set, "(mutex_)"));
  UR_EXPECT_TRUE(!Contains(get, "(mutex_)"));

  const std::string open = FunctionBody(host, "void SdkHost::OpenNetworkNameVcLocked(");
  UR_EXPECT_TRUE(Contains(open, "addNetworkNameCheckListener("));
  UR_EXPECT_TRUE(Contains(open, "networkNameChanged_"));
  // every controller the host opens carries the listener: at start and at a
  // network space switch
  UR_EXPECT_TRUE(CountOf(host, "urnet::newNetworkNameValidationViewController(") == 1);
  UR_EXPECT_TRUE(CountOf(host, "OpenNetworkNameVcLocked();") == 2);
}
