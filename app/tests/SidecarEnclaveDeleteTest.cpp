// Deleting an enclave: its own question with what is lost, the version that was on the
// screen, and nothing approved for the person. The page needs GTK and the SDK, so it is read
// as text here.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/account/BridgeScreen.cpp"); }
std::string Parts() { return wiring::ReadCode("sidecar/account/BridgeNetwork.cpp"); }

}  // namespace

UR_TEST(SidecarEnclaveDelete_AsksWithTheVersionOnTheScreen) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(
      page, "network_.onDelete = [this](const DeviceNetwork::Enclave& enclave) {"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.deleteEnclave(id, version)"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.confirmDeleteEnclave(id)"));
  // the row opens the question and nothing else
  const std::string row = wiring::FunctionBody(Parts(), "void DeviceNetwork::ShowDelete(");
  UR_EXPECT_TRUE(wiring::Contains(row, "onDelete(asked)"));
  UR_EXPECT_TRUE(wiring::Contains(row, "enclave->can_delete || deleting || failed"));
}

UR_TEST(SidecarEnclaveDelete_TheQuestionSaysWhatIsLost) {
  const std::string ask = wiring::FunctionBody(Page(), "void ShowStop(");
  const size_t at = ask.find("if (deletes) {");
  UR_EXPECT_TRUE(at != std::string::npos);
  const std::string deletes = ask.substr(at, ask.find("return;", at) - at);
  UR_EXPECT_TRUE(wiring::Before(deletes, "enclave->delete_loses_work\n", "_delete_body_work\""));
  UR_EXPECT_TRUE(wiring::Before(deletes, "_delete_body_work\"", "_delete_body\""));
  // left in any way, only its own question closes
  UR_EXPECT_TRUE(wiring::Contains(deletes, "c.cancelDeleteEnclave(id)"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(deletes, "StopEnclave"));
  UR_EXPECT_EQ(size_t{0}, wiring::CountOf(deletes, "pprove("));
}
