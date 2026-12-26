// A port's public name (BR6): what is asked for was seen to its end, on the digest that was
// shown, only the person's presses ask and stop, and an address is given on while it is open.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace {

namespace wiring = urnw::testing::wiring;

std::string Page() { return wiring::ReadCode("sidecar/account/PublicNamesScreen.cpp"); }

}  // namespace

UR_TEST(SidecarPublicNames_PublishIsOnePressOnWhatWasRead) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.publish("));
  UR_EXPECT_TRUE(wiring::Contains(page, "c.publish(digest)"));
  const std::string form = wiring::FunctionBody(page, "void ShowForm(");
  UR_EXPECT_TRUE(wiring::Before(form, "form_.ShowAct(form->can_publish,", "c.publish(digest)"));
  // the digest is also what the sheet waits for, whose act asks again whether it was read
  UR_EXPECT_TRUE(wiring::Before(form, "c.publish(digest)", "form->digest);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/account/StepSheet.hpp"),
                                  "run && sheet_->isRead()"));
}

// Who can reach it, and what stays in public for good, stand before Publish, behind no press.
UR_TEST(SidecarPublicNames_WhatFollowsStandsInTheForm) {
  const std::string page = Page();
  const std::string form = wiring::FunctionBody(page, "void ShowForm(");
  UR_EXPECT_TRUE(wiring::Contains(form, "warned_->set_visible(form->strangers);"));
  UR_EXPECT_TRUE(wiring::Contains(form, "form->shows_network"));
  const std::string make = wiring::FunctionBody(page, "void MakeForm(");
  UR_EXPECT_TRUE(wiring::Before(make, "words.append(*warned_);", "form_.SetAct("));
  UR_EXPECT_TRUE(wiring::Before(make, "words.append(*network_);", "form_.SetAct("));
  UR_EXPECT_TRUE(wiring::Before(make, "publish_name_next", "form_.SetAct("));
}

UR_TEST(SidecarPublicNames_StoppingIsAskedFirst) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.stopName("));
  const std::string ask = wiring::FunctionBody(page, "void AskStop(");
  UR_EXPECT_TRUE(wiring::Before(ask, "Confirm(*this, question,", "c.stopName(key)"));
}

// An address that nobody can reach is neither copied nor opened.
UR_TEST(SidecarPublicNames_AnAddressIsGivenOnWhileItIsOpen) {
  const std::string page = Page();
  // it may be a secret link: no text has it, and no log
  UR_EXPECT_TRUE(!wiring::Contains(page, "OpenUri("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "ext_launch::OpenSignInPage(url)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "name->url, name->host,\n                             true);"));
  UR_EXPECT_TRUE(wiring::Contains(
      page, "copy_.Show(isOpen && !name->url.empty() ? std::vector<std::string>{name->key}"));
  UR_EXPECT_TRUE(wiring::Before(wiring::FunctionBody(page, "std::vector<FootButton> NameFoot("),
                                "name.state_id == urnet::SidecarPublishNameStateOpen &&",
                                "ext_launch::OpenSignInPage(url)"));
}

// The link to another computer may ask for an unlock there, so a row of Bridge opens nothing:
// the page does, once the person goes in. The approval is opened, and never answered.
UR_TEST(SidecarPublicNames_TheWayInAndTheWayOn) {
  const std::string bridge = wiring::ReadCode("sidecar/account/BridgeScreen.cpp");
  UR_EXPECT_TRUE(!wiring::Contains(bridge, "openPublishNameViewController"));
  UR_EXPECT_EQ(size_t{2}, wiring::CountOf(bridge, "Route{kPublicNames,"));
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "!std::exchange(started_, true) && 0 < place_.port"));
  UR_EXPECT_TRUE(wiring::Contains(page, "Route{\"pending_approvals\", id}"));
  UR_EXPECT_TRUE(!wiring::Contains(page, ".decide("));
}

// The link for whoever has it is a secret: no words have it, and it is copied as one. Another
// one ends the one before for everyone, so that is asked first.
UR_TEST(SidecarPublicNames_TheLinkIsASecretAndANewOneIsAsked) {
  const std::string page = Page();
  UR_EXPECT_TRUE(wiring::Contains(page, "CopyText(row, url, true)"));
  UR_EXPECT_TRUE(!wiring::Contains(page, "CopyText(row, url)"));
  const std::string shows = wiring::FunctionBody(page, "void ShowLink(");
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(shows, "url"));
  UR_EXPECT_TRUE(wiring::Contains(shows, "name->url.empty()"));
  UR_EXPECT_TRUE(wiring::Contains(shows, "name->can_new_link"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.newLink("));
  const std::string ask = wiring::FunctionBody(page, "void AskNewLink(");
  UR_EXPECT_TRUE(wiring::Before(ask, "Confirm(*this, question,", "c.newLink(key)"));
}
