// The Pro features notice's words (ProFeaturesNotice.hpp). The decisions are
// the sdk's (the prompt, and when the Connect page's notice shows, tested in
// sdk pro_features_status_test.go and pro_features_view_controller_test.go);
// what is pinned here is what the GUI adds to them: the store's words for each
// prompt, nothing for none, where the device list offers Get Pro, and what the
// Settings row says of hosted proxies.
//
// SPDX-License-Identifier: MPL-2.0
#include <cstring>
#include <string>

#include "ProFeaturesNotice.hpp"
#include "TestHarness.hpp"

namespace pf = urnw::pro_features;

namespace {

bool SameText(const pf::Text& a, const pf::Text& b) {
  return std::strcmp(a.key, b.key) == 0 && std::strcmp(a.english, b.english) == 0;
}

}  // namespace

// Before enforcement: "Pro features in use", and an upgrade keeps SOCKS and
// WireGuard working.
UR_TEST(ProFeaturesNotice_TheUpgradePromptSaysTheyArePartOfPro) {
  const pf::Notice notice = pf::NoticeFor(pf::Prompt::Upgrade);
  UR_EXPECT_TRUE(notice.shows);
  UR_EXPECT_TRUE(SameText(notice.title, pf::kInUseTitle));
  UR_EXPECT_TRUE(SameText(notice.body, pf::kUpgradeBody));
}

// After enforcement: what stopped, that HTTP and HTTPS still work, and that an
// upgrade turns SOCKS and WireGuard back on.
UR_TEST(ProFeaturesNotice_TheStoppedPromptSaysWhatStopped) {
  const pf::Notice notice = pf::NoticeFor(pf::Prompt::Stopped);
  UR_EXPECT_TRUE(notice.shows);
  UR_EXPECT_TRUE(SameText(notice.title, pf::kStoppedTitle));
  UR_EXPECT_TRUE(SameText(notice.body, pf::kStoppedBody));
}

// No prompt (a Pro network, no SOCKS or WireGuard proxy, a closed notice):
// nothing shows.
UR_TEST(ProFeaturesNotice_NoPromptShowsNothing) {
  UR_EXPECT_FALSE(pf::NoticeFor(pf::Prompt::None).shows);
  static_assert(!pf::NoticeFor(pf::Prompt::None).shows);
  static_assert(pf::NoticeFor(pf::Prompt::Stopped).shows);
}

// The two prompts never share a line: the stopped notice never reads as the
// upgrade one, nor the other way round.
UR_TEST(ProFeaturesNotice_ThePromptsShareNoLine) {
  const pf::Notice upgrade = pf::NoticeFor(pf::Prompt::Upgrade);
  const pf::Notice stopped = pf::NoticeFor(pf::Prompt::Stopped);
  UR_EXPECT_FALSE(SameText(upgrade.title, stopped.title));
  UR_EXPECT_FALSE(SameText(upgrade.body, stopped.body));
}

// Hosted proxies as a whole need Pro: until when the network's work, in both
// cases of it, and afterwards that they are part of Pro. Each has the line for
// special proxy needs below; the prompts from before have neither a date nor it.
UR_TEST(ProFeaturesNotice_HostedProxiesArePartOfPro) {
  const pf::Notice stoppedGrace = pf::NoticeFor(pf::Prompt::StoppedGrace);
  UR_EXPECT_TRUE(stoppedGrace.shows && stoppedGrace.dated && stoppedGrace.asksProxyNeeds);
  UR_EXPECT_TRUE(SameText(stoppedGrace.title, pf::kStoppedTitle));
  UR_EXPECT_TRUE(SameText(stoppedGrace.body, pf::kStoppedGraceBody));

  const pf::Notice grace = pf::NoticeFor(pf::Prompt::HostedGrace);
  UR_EXPECT_TRUE(grace.shows && grace.dated && grace.asksProxyNeeds);
  UR_EXPECT_TRUE(SameText(grace.title, pf::kHostedTitle));
  UR_EXPECT_TRUE(SameText(grace.body, pf::kHostedGraceBody));

  const pf::Notice required = pf::NoticeFor(pf::Prompt::HostedProRequired);
  UR_EXPECT_TRUE(required.shows && !required.dated && required.asksProxyNeeds);
  UR_EXPECT_TRUE(SameText(required.title, pf::kHostedTitle));
  UR_EXPECT_TRUE(SameText(required.body, pf::kHostedProRequiredBody));

  for (const pf::Prompt before : {pf::Prompt::None, pf::Prompt::Upgrade, pf::Prompt::Stopped}) {
    UR_EXPECT_FALSE(pf::NoticeFor(before).dated);
    UR_EXPECT_FALSE(pf::NoticeFor(before).asksProxyNeeds);
  }
}

// A dated body has the one placeholder its date fills, and no other body has
// one: the date is never written into the words.
UR_TEST(ProFeaturesNotice_OnlyTheDatedWordsTakeADate) {
  for (const pf::Prompt prompt : {pf::Prompt::Upgrade, pf::Prompt::Stopped, pf::Prompt::StoppedGrace,
                                  pf::Prompt::HostedGrace, pf::Prompt::HostedProRequired}) {
    const pf::Notice notice = pf::NoticeFor(prompt);
    const std::string body = notice.body.english;
    const size_t first = body.find("{}");
    UR_EXPECT_EQ(notice.dated, first != std::string::npos);
    UR_EXPECT_TRUE(!notice.dated || body.find("{}", first + 2) == std::string::npos);
  }
}

// The Settings row: as before until the server reports hosted proxies; then a
// note that names no plan beside the link, or that they need Pro. After it
// nothing says that the free plan has a hosted proxy.
UR_TEST(ProFeaturesNotice_TheSettingsRowFollowsTheServer) {
  UR_EXPECT_TRUE(pf::HostedProxies{}.entry == pf::Entry::Unchanged);
  UR_EXPECT_FALSE(pf::HostedProxies{}.partOfPro);
  UR_EXPECT_TRUE(std::string(pf::EntryNote(pf::Entry::Unchanged).key) == "use_on_tv_console_router_note");
  UR_EXPECT_TRUE(std::string(pf::EntryNote(pf::Entry::Site).key) == "opens_ur_io_in_browser");
  UR_EXPECT_TRUE(SameText(pf::EntryNote(pf::Entry::Upgrade), pf::kHostedProRequiredNote));
  for (const pf::Text& text : {pf::EntryNote(pf::Entry::Site), pf::EntryNote(pf::Entry::Upgrade),
                               pf::kHostedGraceBody, pf::kStoppedGraceBody, pf::kHostedProRequiredBody}) {
    const std::string english = text.english;
    UR_EXPECT_TRUE(english.find("doesn't") == std::string::npos);
    UR_EXPECT_TRUE(english.find("still work") == std::string::npos);
    UR_EXPECT_TRUE(english.find("free") == std::string::npos);
  }
}

// The device list offers Get Pro beside its prompt, except in the list of a
// sign-in the client limit refused, where no account is signed in to buy for.
UR_TEST(ProFeaturesNotice_TheDeviceListOffersGetProWhenSignedIn) {
  UR_EXPECT_TRUE(pf::ListOffersUpgrade(/*forSignIn=*/false));
  UR_EXPECT_FALSE(pf::ListOffersUpgrade(/*forSignIn=*/true));
}

// The words are the store's keys (CatalogLookupTest holds the English to
// po/urnetwork.pot byte for byte, and each key's linux tag).
UR_TEST(ProFeaturesNotice_TheWordsAreTheStoresKeys) {
  UR_EXPECT_TRUE(std::string(pf::kInUseTitle.key) == "pro_features_in_use");
  UR_EXPECT_TRUE(std::string(pf::kUpgradeBody.key) == "pro_features_upgrade_message");
  UR_EXPECT_TRUE(std::string(pf::kStoppedTitle.key) == "pro_features_stopped");
  UR_EXPECT_TRUE(std::string(pf::kStoppedBody.key) == "pro_features_stopped_message");
  UR_EXPECT_TRUE(std::string(pf::kStoppedGraceBody.key) == "pro_features_stopped_grace_message");
  UR_EXPECT_TRUE(std::string(pf::kHostedTitle.key) == "hosted_proxies");
  UR_EXPECT_TRUE(std::string(pf::kHostedGraceBody.key) == "hosted_proxies_grace");
  UR_EXPECT_TRUE(std::string(pf::kHostedProRequiredBody.key) == "hosted_proxies_pro_required_message");
  UR_EXPECT_TRUE(std::string(pf::kHostedProRequiredNote.key) == "hosted_proxies_pro_required");
  UR_EXPECT_TRUE(std::string(pf::kProxyNeeds.key) == "special_proxy_needs");
}
