// Every state, step, button and failure of the service's setup has words of its own
// (owner decision 1233): what is missing, what to do about it, and which window comes.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <set>
#include <string>

#include "ServiceWords.hpp"

namespace {

namespace words = urnw::service_words;

urnet::LinuxServiceSnapshot Of(const char* state, const char* action, const char* reason = "") {
  urnet::LinuxServiceSnapshot snapshot;
  snapshot.state = state;
  snapshot.action = action;
  snapshot.reason = reason;
  return snapshot;
}

std::string Body(const urnet::LinuxServiceSnapshot& snapshot, const char* need) {
  const words::Words banner = words::Banner(snapshot, need);
  UR_EXPECT_TRUE_MSG(snapshot.state + " " + snapshot.reason, banner.title && banner.body);
  return banner.body.key ? banner.body.key : "";
}

// The owner's four, and the ones around them: each its own words, and its own button.
UR_TEST(ServiceWords_EachStateSaysWhatIsMissingAndWhatToDo) {
  const urnet::LinuxServiceSnapshot cases[] = {
      Of(urnet::LinuxServiceStateMissing, urnet::LinuxServiceActionInstall),
      Of(urnet::LinuxServiceStateStopped, urnet::LinuxServiceActionStart),
      Of(urnet::LinuxServiceStateRefused, urnet::LinuxServiceActionUpdate),
      Of(urnet::LinuxServiceStateOlder, urnet::LinuxServiceActionUpdate),
      Of(urnet::LinuxServiceStateNewer, urnet::LinuxServiceActionUpdateApp),
      Of(urnet::LinuxServiceStateReopen, urnet::LinuxServiceActionReopen),
  };
  std::set<std::string> bodies;
  for (const auto& snapshot : cases) {
    bodies.insert(Body(snapshot, urnet::LinuxServiceNeedConnect));
    UR_EXPECT_TRUE_MSG(snapshot.state,
                       static_cast<bool>(words::Banner(snapshot, urnet::LinuxServiceNeedConnect).action));
  }
  UR_EXPECT_EQ(std::size(cases), bodies.size());
  // the password window's own two: nothing there, and a service that is too old for it
  bodies.insert(Body(cases[0], urnet::LinuxServiceNeedUnlock));
  bodies.insert(Body(Of(urnet::LinuxServiceStateNoPrompt, urnet::LinuxServiceActionUpdate),
                     urnet::LinuxServiceNeedUnlock));
  UR_EXPECT_EQ(std::size(cases) + 2, bodies.size());
}

// Where the service can't be installed there is no button that must fail.
UR_TEST(ServiceWords_NoButtonWhereItCannotBeInstalled) {
  std::set<std::string> bodies;
  for (const char* reason : {urnet::LinuxServiceReasonNoSystemd, urnet::LinuxServiceReasonSystem,
                             urnet::LinuxServiceReasonBuild, urnet::LinuxServiceReasonGroup}) {
    const auto snapshot =
        Of(urnet::LinuxServiceStateMissing, urnet::LinuxServiceActionNone, reason);
    bodies.insert(Body(snapshot, urnet::LinuxServiceNeedConnect));
    UR_EXPECT_FALSE(static_cast<bool>(words::Banner(snapshot, urnet::LinuxServiceNeedConnect).action));
    UR_EXPECT_FALSE(static_cast<bool>(words::AboutMore(snapshot)));
  }
  UR_EXPECT_EQ(4u, bodies.size());
}

// Before the system's password window comes, a step says so, and that it comes once: the
// window names no app. A sandbox, which brings none, says how the person finishes.
UR_TEST(ServiceWords_TheStepBeforeThePasswordWindowSaysSo) {
  auto snapshot = Of(urnet::LinuxServiceStateMissing, urnet::LinuxServiceActionInstall);
  snapshot.step = urnet::LinuxServiceStepPassword;
  const words::Words password = words::Step(snapshot);
  UR_EXPECT_TRUE(std::string("linux_service_password_body") == password.body.key);
  UR_EXPECT_TRUE(std::string(password.body.english).find("once") != std::string::npos);
  UR_EXPECT_TRUE(std::string("upd_install") == password.action.key);
  snapshot.action = urnet::LinuxServiceActionUpdate;
  UR_EXPECT_TRUE(std::string("update") == words::Step(snapshot).action.key);

  const auto start = Of(urnet::LinuxServiceStateStopped, urnet::LinuxServiceActionStart);
  UR_EXPECT_TRUE(std::string("linux_service_start_note") == words::AboutMore(start).key);
  snapshot.by_hand = true;
  UR_EXPECT_TRUE(std::string("linux_service_about_by_hand") == words::AboutMore(snapshot).key);
}

UR_TEST(ServiceWords_EveryStepAndFailureHasWords) {
  auto snapshot = Of(urnet::LinuxServiceStateMissing, urnet::LinuxServiceActionInstall);
  std::set<std::string> titles;
  for (const char* step : {urnet::LinuxServiceStepAbout, urnet::LinuxServiceStepDownloading,
                           urnet::LinuxServiceStepPassword, urnet::LinuxServiceStepInstalling,
                           urnet::LinuxServiceStepPackage, urnet::LinuxServiceStepCommand,
                           urnet::LinuxServiceStepDone}) {
    snapshot.step = step;
    const words::Words shown = words::Step(snapshot);
    UR_EXPECT_TRUE_MSG(step, static_cast<bool>(shown.title));
    titles.insert(shown.title.key);
    // what runs by itself has no button beside its end
    const bool runs = snapshot.step == urnet::LinuxServiceStepDownloading ||
                      snapshot.step == urnet::LinuxServiceStepInstalling;
    UR_EXPECT_EQ(!runs, static_cast<bool>(shown.action));
  }
  UR_EXPECT_EQ(7u, titles.size());

  UR_EXPECT_FALSE(static_cast<bool>(words::Error(urnet::LinuxServiceErrorNone)));
  std::set<std::string> errors;
  for (const char* id : {urnet::LinuxServiceErrorDownload, urnet::LinuxServiceErrorNotReleased,
                         urnet::LinuxServiceErrorCheck, urnet::LinuxServiceErrorNoWindow,
                         urnet::LinuxServiceErrorInstall, urnet::LinuxServiceErrorNoAnswer}) {
    errors.insert(words::Error(id).key);
  }
  UR_EXPECT_EQ(6u, errors.size());
}

}  // namespace
