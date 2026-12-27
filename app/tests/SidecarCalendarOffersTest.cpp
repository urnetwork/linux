// The cards of the events that an agent proposed (sidecar/bot/CalendarOffers.cpp) need GTK and
// the sdk, so this reads their source: the event goes to the person's own calendar app once for
// each time they ask, and what the agent wrote is text.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {
namespace wiring = urnw::testing::wiring;

std::string Offers() { return wiring::ReadCode("sidecar/bot/CalendarOffers.cpp"); }
}  // namespace

UR_TEST(SidecarCalendarOffers_AFileIsHandedOverOnceAndAnswered) {
  const std::string draw =
      wiring::FunctionBody(Offers(), "void CalendarOffers::Draw(const Snapshot* snapshot)");
  UR_EXPECT_TRUE(wiring::Contains(
      draw, "if (snapshot->file && snapshot->file->number != opened_) Open(*snapshot->file);"));
  const std::string open = wiring::FunctionBody(
      Offers(), "void CalendarOffers::Open(const urnet::SidecarCalendarOfferFile& file)");
  UR_EXPECT_TRUE(wiring::Before(open, "opened_ = file.number;", "ext_launch::OpenFile(path)"));
  // the sdk hears what came of it either way, or no other event could be added
  UR_EXPECT_TRUE(
      wiring::Contains(open, "opened ? c.fileOpened(event) : c.fileNotOpened(event);"));
}

UR_TEST(SidecarCalendarOffers_WhatTheAgentWroteIsText) {
  const std::string offers = Offers();
  for (const char* leads : {"OpenUri", "set_markup", "set_use_markup", "LinkButton"})
    UR_EXPECT_FALSE(wiring::Contains(offers, leads));
  for (const char* words : {"Shown(event.title)", "Shown(event.place)", "Shown(event.notes)"})
    UR_EXPECT_TRUE(wiring::Contains(offers, words));
}
