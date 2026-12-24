// What a click on one of the sidecar's notifications opens (sidecar/NoticeTarget.hpp).
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/NoticeTarget.hpp"

#include "TestHarness.hpp"

using namespace urnw::sidecar;

namespace {

// The place a target is read as; the target is freed.
std::optional<NoticePlace> Read(GVariant* target) {
  g_variant_ref_sink(target);
  const auto place = PlaceOf(target);
  g_variant_unref(target);
  return place;
}

}  // namespace

UR_TEST(ANoticeOpensThePageItIsAbout) {
  const Route program{"T14", "0192-ab"};
  const auto place = Read(TargetOf(Section::Bot, program));
  UR_EXPECT_TRUE(place && place->section == Section::Bot && place->route == program);
  const auto list = Read(TargetOf(Section::Burner, {"B2"}));
  UR_EXPECT_TRUE(list && list->section == Section::Burner && list->route == Route{"B2"});
}

UR_TEST(ATargetThatIsNoPlaceOpensNothing) {
  UR_EXPECT_FALSE(PlaceOf(nullptr).has_value());
  UR_EXPECT_FALSE(Read(g_variant_new_string("bot")).has_value());
  UR_EXPECT_FALSE(Read(g_variant_new("(ss)", "bot", "T14")).has_value());
  UR_EXPECT_FALSE(Read(g_variant_new("(sss)", "elsewhere", "T14", "")).has_value());
}
