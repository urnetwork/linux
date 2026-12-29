// What may be lost for good with a person or a device is named, each case in words of its
// own, and where it would be certain, nothing is signed before a yes to it.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/account/InboxLossWords.hpp"

#include <set>
#include <string>

namespace {

namespace account = urnw::sidecar::account;
namespace wiring = urnw::testing::wiring;

}  // namespace

UR_TEST(SidecarInboxLoss_EachCaseHasWordsOfItsOwn) {
  std::set<std::string> said;
  for (const char* keys :
       {urnet::SidecarInboxKeysWaiting, urnet::SidecarInboxKeysNobody,
        urnet::SidecarInboxKeysOthers, urnet::SidecarInboxKeysUnhanded}) {
    const std::string words = account::InboxLossWords(urnet::SidecarInboxKindGroup, keys);
    UR_EXPECT_TRUE_MSG(keys, !words.empty() && said.insert(words).second);
  }
  for (const char* keys :
       {urnet::SidecarInboxKeysWaiting, urnet::SidecarInboxKeysNobody,
        urnet::SidecarInboxKeysOthers, urnet::SidecarInboxKeysUnread}) {
    const std::string words = account::InboxLossWords(urnet::SidecarInboxKindMoved, keys);
    UR_EXPECT_TRUE_MSG(keys, !words.empty() && said.insert(words).second);
  }
  // the record is read by people as an inbox is: what helps is the same
  UR_EXPECT_TRUE(
      account::InboxLossWords(urnet::SidecarInboxKindRecord, urnet::SidecarInboxKeysNobody) ==
      account::InboxLossWords(urnet::SidecarInboxKindGroup, urnet::SidecarInboxKeysNobody));
}

UR_TEST(SidecarInboxLoss_LinesNameWhatIsLost) {
  urnet::SidecarInboxKeysLoss record;
  record.kind_id = urnet::SidecarInboxKindRecord;
  record.keys_id = urnet::SidecarInboxKeysNobody;
  urnet::SidecarInboxKeysLoss moved;
  moved.kind_id = urnet::SidecarInboxKindMoved;
  moved.keys_id = urnet::SidecarInboxKeysUnread;
  moved.name = "site";
  const auto lines = account::InboxLossLines(urnet::SidecarInboxKeysLossList{record, moved});
  UR_EXPECT_TRUE(lines.size() == 2);
  UR_EXPECT_TRUE(lines[0].rfind(account::InboxLossName(record.kind_id) + "\n", 0) == 0);
  UR_EXPECT_TRUE(lines[1].rfind("site\n", 0) == 0);
  UR_EXPECT_TRUE(account::InboxLossLines(std::nullopt).empty());
}

// The sdk says when a removal can be signed. The page has no rule of its own for it.
UR_TEST(SidecarInboxLoss_WaitsForTheYes) {
  const std::string people = wiring::ReadCode("sidecar/account/TeamPeopleScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(people, "removal->can_confirm"));
  UR_EXPECT_TRUE(wiring::Contains(people, "c.setRemovalLosesKeys(id, loses)"));
  UR_EXPECT_TRUE(wiring::Contains(people, "c.setRoleChangeLosesKeys(id, loses)"));
}
