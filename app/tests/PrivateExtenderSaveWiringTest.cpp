// The private extender saves through the sdk's one rule (owner, 2026-12-08:
// "Fix now, through the SDK"): the space's setPrivateExtender trims both
// fields, clears the whole value for a blank address, applies in place and
// writes nothing when nothing changed, answering whether it changed. The host
// wrote the whole value set itself (updateNetworkSpaceValues over the space's
// json) after its own comparison and its own clearing rule (an empty address
// with a secret stored {ip: "", secret}), then re-derived everything from the
// space handle the manager handed back. Read from SdkHost.cpp with its
// comments blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(PrivateExtenderSave_TheSpaceSavesItInPlace) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string save = FunctionBody(host, "bool SdkHost::SetPrivateExtenderLocked(");
  UR_EXPECT_TRUE(!save.empty());
  UR_EXPECT_TRUE(Contains(save, "const bool changed = networkSpace_->setPrivateExtender(ip, secret);"));
  // the host's own write of the whole value set, its comparison and its
  // clearing rule
  for (const std::string& copy :
       {std::string("updateNetworkSpaceValues"), std::string("toJson()"),
        std::string("net_extender"), std::string("before->ip"), std::string("setActiveNetworkSpace"),
        std::string("api_ = networkSpace_->getApi();")}) {
    UR_EXPECT_TRUE_MSG(copy, !Contains(save, copy));
  }
}

UR_TEST(PrivateExtenderSave_OnlyAChangeReachesTheProvider) {
  const std::string save =
      FunctionBody(ReadCode("SdkHost.cpp"), "bool SdkHost::SetPrivateExtenderLocked(");
  UR_EXPECT_TRUE(Before(save, "networkSpace_->setPrivateExtender(ip, secret)",
                        "if (changed) ReconcileProviderAfterSpaceChange(\"private extender saved\");"));
}

UR_TEST(PrivateExtenderSave_TheFormReadsTheSdksValue) {
  const std::string host = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "std::optional<urnet::NetExtender> SdkHost::GetPrivateExtender() {"),
                          "networkSpace_->getPrivateExtender()"));
  // what the main loop keeps after a save is the sdk's value too
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SdkHost::SetPrivateExtender("),
                          "*stored = networkSpace_->getPrivateExtender();"));
  UR_EXPECT_FALSE(Contains(host, "getNetExtender()"));
}
