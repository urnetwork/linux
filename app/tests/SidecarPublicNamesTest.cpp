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
  UR_EXPECT_TRUE(wiring::Before(make, "words.append(*next_);", "form_.SetAct("));
  UR_EXPECT_TRUE(wiring::Contains(form, "\"publish_name_next\""));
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
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "OpenUri("));
  UR_EXPECT_TRUE(wiring::Contains(page, "[url = form->terms_url] { ext_launch::OpenUri(url); }"));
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

// A name on a domain of the network's own (decision 1532): the sdk says who is offered one, and
// what the records and the simpler way mean stands before Publish, behind no press.
UR_TEST(SidecarPublicNames_AnOwnDomainSaysWhatFollowsBeforePublish) {
  const std::string page = Page();
  const std::string form = wiring::FunctionBody(page, "void ShowForm(");
  UR_EXPECT_TRUE(wiring::Contains(form, "publish_name_own_shown"));
  UR_EXPECT_TRUE(wiring::Contains(form, "const bool agrees = own && !form->terms_url.empty();"));
  UR_EXPECT_TRUE(wiring::Contains(form, "Outside(form->terms_version)"));
  UR_EXPECT_TRUE(wiring::Before(form, "publish_name_own_next", "\"publish_name_next\""));
  const std::string make = wiring::FunctionBody(page, "void MakeForm(");
  for (const char* line : {"words.append(*wayCaution_);", "words.append(*shown_);",
                           "words.append(*terms_);", "words.append(*next_);"}) {
    UR_EXPECT_TRUE(wiring::Contains(make, line));
  }
  const std::string ways = wiring::FunctionBody(page, "void ShowWays(");
  UR_EXPECT_TRUE(wiring::Contains(ways, "SetLine(*wayCaution_, !form.domain.empty() && cautions("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(ways, "c.setRecordWay(way)"));
  // with none proved the way leads to Custom domain, and nothing else is offered
  const std::string domains = wiring::FunctionBody(page, "void ShowDomains(");
  UR_EXPECT_TRUE(wiring::Before(domains, "urnet::SidecarPublishNameDomainsNone", "OpenDomains()"));
  UR_EXPECT_TRUE(wiring::Contains(domains, "urnet::SidecarPublishNameDomainsRole"));
  // where this app holds no sign-in to the account, Retry would never help
  UR_EXPECT_TRUE(wiring::Contains(domains, "urnet::SidecarPublishNameDomainsSignIn"));
  const std::string signs = wiring::FunctionBody(page, "void SignInForDomains(");
  UR_EXPECT_TRUE(wiring::Contains(signs, "if (kept && alive.lock()) Act("));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "void OpenDomains("),
                                  "context().open(Route{kTeamDomains})"));
}

// The address goes into the network's zone by the person's press alone, and with a CNAME record
// what that lets URnetwork do stands right over the button, in one block with it.
UR_TEST(SidecarPublicNames_AnOwnAddressIsAddedByOnePress) {
  const std::string page = Page();
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.allowHost("));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.checkRecords("));
  UR_EXPECT_TRUE(wiring::Before(page, "allowBlock_.append(*caution_);", "c.allowHost(key)"));
  UR_EXPECT_TRUE(wiring::Before(page, "c.allowHost(key)", "allowBlock_.append(*allow_);"));
  const std::string allow = wiring::FunctionBody(page, "void ShowAllow(");
  UR_EXPECT_TRUE(wiring::Contains(allow, "name.record_way_id == urnet::SidecarPublishNameWayAlias"));
  UR_EXPECT_TRUE(wiring::Contains(allow, "const bool offers = name.own && name.can_allow;"));
  UR_EXPECT_FALSE(wiring::Contains(allow, "allowHost"));
}

// Each record stands whole with a Copy for its name and its value, unfolded while they are to be
// set. A name of ours has none, and its page is as it was.
UR_TEST(SidecarPublicNames_TheRecordsToSetAreInSight) {
  const std::string page = Page();
  const std::string record = wiring::FunctionBody(page, "void AddRecord(");
  UR_EXPECT_TRUE(wiring::Contains(record, "{record.name, record.value}"));
  UR_EXPECT_TRUE(wiring::Contains(record, "bot::MakeExact(value)"));
  UR_EXPECT_TRUE(wiring::Contains(record, "CopyText(column, value)"));
  const std::string shows = wiring::FunctionBody(page, "void ShowRecords(");
  UR_EXPECT_TRUE(wiring::Contains(shows, "name.own && (toSet || isOpen)"));
  UR_EXPECT_TRUE(wiring::Contains(shows, "recordsFold_.SetOpen(toSet || recordsShown_, !toSet);"));
  const std::string state = wiring::FunctionBody(page, "std::string OwnStateText(");
  UR_EXPECT_TRUE(
      wiring::Before(state, "if (WaitsForCaa(name))", "publish_name_own_records_first"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "bool WaitsForCaa("),
                                  "name.record_way_id != urnet::SidecarPublishNameWayAddress"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(page, "bool IsOwnOpening("),
                                  "return name.own &&"));
}

// A name that stays until the person ends it (decision 1553) is never said to have a time, nor
// a number of days: its choice is a value of the sdk's.
UR_TEST(SidecarPublicNames_ANameWithoutAnEndSaysSo) {
  const std::string page = Page();
  const std::string state = wiring::FunctionBody(page, "std::string StateText(");
  UR_EXPECT_TRUE(wiring::Before(state, "if (name.until_ended)", "\"bot_thr_until\""));
  UR_EXPECT_TRUE(wiring::Before(page, "lengths[at] == urnet::SidecarPublishNameUntilEndedMillis",
                                "bot::GoAppLengthWords(lengths[at])"));
}

// A name that waits after a restart may do so for days: it says what for, and has no time, no
// address to copy and no way to open it. An id that is new to the app is `failed`.
UR_TEST(SidecarPublicNames_AWaitingNameSaysWhatItWaitsFor) {
  const std::string page = Page();
  const std::string words = wiring::FunctionBody(page, "std::string WaitingText(");
  for (const char* key : {"network", "port_closed", "changed", "plan", "rules", "taken"}) {
    UR_EXPECT_TRUE(wiring::Contains(words, std::string("\"publish_name_waiting_") + key + "\""));
  }
  UR_EXPECT_TRUE(wiring::Contains(words, "return T_(\"publish_name_waiting_failed\","));
  UR_EXPECT_FALSE(wiring::Contains(words, "SidecarPublishNameWaitsFailed"));
  const std::string state = wiring::FunctionBody(page, "std::string StateText(");
  // a limit of the plan is said as such, as it is for a name that ended
  UR_EXPECT_TRUE(wiring::Before(state, "if (name.limit) return LimitText(name.limit);",
                                "WaitingText(name.waits_id)"));
  UR_EXPECT_TRUE(
      wiring::Before(state, "urnet::SidecarPublishNameStateWaiting", "WaitingText(name.waits_id)"));
}
