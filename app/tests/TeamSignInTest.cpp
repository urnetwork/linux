// The app's one sign-in through a Team: what opens the browser, what comes back from it, and
// which sign-in may be linked. The sdk's side is a stand-in here.
// SPDX-License-Identifier: MPL-2.0
#include "TeamSignIn.hpp"

#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

// The harness's own prints numbers.
#define EXPECT_SAME(expected, actual)                                                      \
  do {                                                                                     \
    const std::string e_ = (expected);                                                     \
    const std::string a_ = (actual);                                                       \
    if (e_ != a_) UR_FAIL(std::string(#actual) + ": expected " + e_ + ", got " + a_);      \
  } while (0)

namespace {

using namespace urnw::team_sign_in;
namespace wiring = urnw::testing::wiring;

// What the stand-in was told, and what it answers.
struct Sdk {
  Shown now;
  std::string encoded;
  std::string byJwt = "the-team-s";
  std::vector<std::string> told;
  std::function<void()> changed;
  int open = 0;
  int closed = 0;
};

class FakeCalls : public Calls {
 public:
  explicit FakeCalls(Sdk& sdk) : sdk_(sdk) { ++sdk_.open; }
  ~FakeCalls() override { ++sdk_.closed; }
  Shown Read() const override { return sdk_.now; }
  void Listen(std::function<void()> changed) override { sdk_.changed = std::move(changed); }
  void Look(const std::string& email) override { sdk_.told.push_back("look " + email); }
  void Open() override { sdk_.told.push_back("open"); }
  void Return(const std::string& url) override { sdk_.told.push_back("return " + url); }
  void Cancel() override { sdk_.told.push_back("cancel"); }
  void Link(const std::string& byJwt) override { sdk_.told.push_back("link " + byJwt); }
  std::string TakeByJwt() override { return std::exchange(sdk_.byJwt, {}); }
  std::string Encode() const override { return sdk_.encoded; }
  void Restore(const std::string& encoded) override { sdk_.told.push_back("restore " + encoded); }

 private:
  Sdk& sdk_;
};

class FakeStore : public Store {
 public:
  explicit FakeStore(std::optional<Kept>& kept) : kept_(kept) {}
  std::optional<Kept> Load() const override { return kept_; }
  void Save(const Kept& kept) override { kept_ = kept; }
  void Clear() override { kept_.reset(); }

 private:
  std::optional<Kept>& kept_;
};

struct World {
  Sdk sdk;
  std::optional<Kept> kept;
  uint64_t server = 1;
  int64_t now = 1'000'000;
  std::vector<std::function<void()>> posted;
  std::unique_ptr<TeamSignIn> team = Start();

  std::unique_ptr<TeamSignIn> Start() {
    return std::make_unique<TeamSignIn>(
        [this] {
          return std::optional<Server>(Server{server, "https://api" + std::to_string(server),
                                              [this] { return std::make_unique<FakeCalls>(sdk); }});
        },
        std::make_unique<FakeStore>(kept),
        [this](std::function<void()> run) { posted.push_back(std::move(run)); },
        [this] { return now; });
  }
  void Run() {
    for (auto& run : std::exchange(posted, {})) run();
  }
  void Goes(std::string_view state, const std::string& url = {}, int64_t openId = 0,
            const std::string& error = {}) {
    sdk.now = {std::string(state), url, openId, "northwind", error};
    sdk.changed();
    Run();
  }
  size_t Told(const std::string& act) const {
    size_t count = 0;
    for (const std::string& told : sdk.told) count += told == act;
    return count;
  }
};

}  // namespace

UR_TEST(TeamSignIn_APhoneNumberOpensNothing) {
  World world;
  world.team->Look("+15551234567");
  world.team->Resume();
  UR_EXPECT_EQ(0, world.sdk.open);
  UR_EXPECT_TRUE(!world.team->shown());
  world.team->Look("maria@northwind.example");
  UR_EXPECT_EQ(1, world.sdk.open);
  UR_EXPECT_EQ(size_t{1}, world.Told("look maria@northwind.example"));
}

UR_TEST(TeamSignIn_TheBrowserOpensOnceForEachTime) {
  World world;
  world.team->Look("maria@northwind.example");
  world.Goes(kOffered);
  EXPECT_SAME("", world.team->TakeUrl());
  world.Goes(kBrowser, "https://login.example/a", 1);
  EXPECT_SAME("https://login.example/a", world.team->TakeUrl());
  EXPECT_SAME("", world.team->TakeUrl());
  // the person asks for it again: the same page may open again
  world.Goes(kOffered);
  world.Goes(kBrowser, "https://login.example/a", 2);
  EXPECT_SAME("https://login.example/a", world.team->TakeUrl());
}

UR_TEST(TeamSignIn_AReturnAfterANewStartGoesOn) {
  World world;
  world.team->Look("maria@northwind.example");
  world.sdk.encoded = "kept";
  world.Goes(kBrowser, "https://login.example/a", 1);
  UR_EXPECT_TRUE(world.kept && world.kept->encoded == "kept");
  // the app ends, which keeps it, and starts anew
  world.team.reset();
  UR_EXPECT_TRUE(world.kept.has_value());
  world.now += 60'000;
  world.team = world.Start();
  world.team->Returned("urnetwork://oauth/sso?code=1");
  UR_EXPECT_EQ(size_t{1}, world.Told("restore kept"));
  EXPECT_SAME("return urnetwork://oauth/sso?code=1", world.sdk.told.back());
  // it is as old as it was, however often it is seen
  world.Goes(kBrowser, "", 0);
  UR_EXPECT_EQ(int64_t{1'000'000}, world.kept->savedAtMillis);
  // and gone once nothing waits
  world.sdk.encoded.clear();
  world.Goes(kFinishing);
  UR_EXPECT_TRUE(!world.kept);
}

UR_TEST(TeamSignIn_WhatIsKeptIsForOneServerAndNotForLong) {
  World world;
  world.kept = Kept{"https://api1", "kept", world.now - kKeptMillis - 1};
  world.team->Resume();
  UR_EXPECT_EQ(size_t{0}, world.Told("restore kept"));
  UR_EXPECT_TRUE(!world.kept);
  world.team = world.Start();
  world.kept = Kept{"https://api2", "kept", world.now};
  world.team->Resume();
  UR_EXPECT_EQ(size_t{0}, world.Told("restore kept"));
  UR_EXPECT_TRUE(!world.kept);
  // a clock that went back keeps nothing either
  world.team = world.Start();
  world.kept = Kept{"https://api1", "kept", world.now + 5'000};
  world.team->Resume();
  UR_EXPECT_EQ(size_t{0}, world.Told("restore kept"));
}

UR_TEST(TeamSignIn_AReturnThatNobodyWaitsForOpensNothing) {
  World world;
  world.team->Returned("urnetwork://oauth/sso?code=1");
  UR_EXPECT_EQ(0, world.sdk.open);
}

UR_TEST(TeamSignIn_AnotherServerStartsOver) {
  World world;
  world.team->Look("maria@northwind.example");
  world.sdk.encoded = "kept";
  world.Goes(kLink);
  world.server = 2;
  world.team->Look("maria@northwind.example");
  UR_EXPECT_EQ(2, world.sdk.open);
  UR_EXPECT_EQ(1, world.sdk.closed);
  UR_EXPECT_EQ(size_t{0}, world.Told("restore kept"));
  // a change of the one before is nobody's
  UR_EXPECT_TRUE(!world.team->shown());
}

UR_TEST(TeamSignIn_TheOwnSignInIsLinkedOnlyWhereTheProviderWaits) {
  World world;
  std::vector<std::string> then;
  const auto went = [&then](const std::string& byJwt) { then.push_back(byJwt); };
  // nothing was looked for
  world.team->LinkFirst(1, "own", went);
  world.team->Look("maria@northwind.example");
  world.Goes(kOffered);
  world.team->LinkFirst(1, "own", went);
  world.Goes(kLink);
  // another server's sign-in, and none
  world.team->LinkFirst(2, "own", went);
  world.team->LinkFirst(1, "", went);
  UR_EXPECT_EQ(size_t{4}, then.size());
  for (const std::string& byJwt : then) EXPECT_SAME("", byJwt);
  UR_EXPECT_EQ(size_t{0}, world.Told("link own"));

  world.team->LinkFirst(1, "own", went);
  UR_EXPECT_EQ(size_t{1}, world.Told("link own"));
  UR_EXPECT_EQ(size_t{4}, then.size());  // it waits
  world.Goes(kLinking);
  UR_EXPECT_EQ(size_t{4}, then.size());
  world.Goes(kDone);
  UR_EXPECT_EQ(size_t{5}, then.size());
  EXPECT_SAME("the-team-s", then.back());
  // it was given for that, and to nobody else
  EXPECT_SAME("", world.team->TakeByJwt());
}

UR_TEST(TeamSignIn_TheOwnSignInGoesOnWhereTheLinkWaitsOrFails) {
  for (const std::string_view state : {kPending, kFailed}) {
    World world;
    std::vector<std::string> then;
    world.team->Look("maria@northwind.example");
    world.Goes(kLink);
    world.team->LinkFirst(1, "own", [&then](const std::string& byJwt) { then.push_back(byJwt); });
    world.Goes(state, "", 0, state == kFailed ? "other_account" : "");
    // told first
    UR_EXPECT_TRUE(world.team->HasNotice());
    UR_EXPECT_TRUE(then.empty());
    world.team->CloseNotice();
    UR_EXPECT_EQ(size_t{1}, then.size());
    EXPECT_SAME("", then.front());
    UR_EXPECT_EQ(size_t{1}, world.Told("cancel"));
  }
}

UR_TEST(TeamSignIn_AFailedTryIsThePagesOwnToTell) {
  World world;
  world.team->Look("maria@northwind.example");
  world.Goes(kFailed, "", 0, "expired");
  UR_EXPECT_TRUE(!world.team->HasNotice());
  UR_EXPECT_TRUE(!ErrorText(""));
  UR_EXPECT_TRUE(!ErrorText("cancelled"));
  EXPECT_SAME("team_sso_error_expired", ErrorText("expired")->key);
  EXPECT_SAME("there_was_an_error_logging_in",
               ErrorText("one-of-a-later-server")->key);
}

UR_TEST(TeamSignIn_TheTeamsCredentialIsTakenOnceAndThenNothingIsLeft) {
  World world;
  world.team->Look("maria@northwind.example");
  world.sdk.encoded = "kept";
  world.Goes(kBrowser, "https://login.example/a", 1);
  world.sdk.encoded.clear();
  world.Goes(kDone);
  EXPECT_SAME("the-team-s", world.team->TakeByJwt());
  EXPECT_SAME("", world.team->TakeByJwt());
  world.team->Close();
  UR_EXPECT_TRUE(!world.team->shown());
  UR_EXPECT_TRUE(!world.kept);
  UR_EXPECT_EQ(1, world.sdk.closed);
}

// Which sign-ins may be linked is decided where they come in.
UR_TEST(TeamSignIn_NothingFromOutsideIsEverLinked) {
  const std::string host = wiring::ReadCode("SdkHost.cpp");
  for (const char* outside :
       {"void SdkHost::LoginWithCode(", "void SdkHost::SignInWith(", "void SdkHost::RetryClientStep(",
        "void SdkHost::FinishSigningIn("}) {
    const std::string body = wiring::FunctionBody(host, outside);
    UR_EXPECT_TRUE(wiring::Contains(body, "RegisterNetworkClient(") ||
                   wiring::Contains(body, "RetryClientStep("));
    UR_EXPECT_EQ(size_t{0}, wiring::CountOf(body, "RegisterOwnSignIn("));
    UR_EXPECT_EQ(size_t{0}, wiring::CountOf(body, "LinkFirst("));
  }
  for (const char* own :
       {"void SdkHost::StartLogin(", "void SdkHost::LoginWithPassword(",
        "void SdkHost::LoginWithSeedphrase(", "void SdkHost::VerifyCode(",
        "void SdkHost::AuthLoginWithSso(", "void SdkHost::AuthLoginWithWallet("}) {
    const std::string body = wiring::FunctionBody(host, own);
    UR_EXPECT_EQ(size_t{0}, wiring::CountOf(body, "RegisterNetworkClient("));
    UR_EXPECT_EQ(size_t{1}, wiring::CountOf(body, "RegisterOwnSignIn("));
    // a Team that takes its provider alone is told before any other refusal
    UR_EXPECT_TRUE(wiring::Before(body, "team_sign_in::Required(", "session_limit::Refused("));
  }
  // one place links, and never for the account's pages
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(host, "LinkFirst("));
  const std::string gate = wiring::FunctionBody(host, "void SdkHost::RegisterOwnSignIn(");
  UR_EXPECT_TRUE(wiring::Before(gate, "AttemptOf(authEpoch) != 0", "LinkFirst("));
}

UR_TEST(TeamSignIn_TheProvidersPageOpensInTheBrowserAlone) {
  const std::string window = wiring::ReadCode("MainWindow.cpp");
  const std::string shows = wiring::FunctionBody(window, "void MainWindow::ShowTeamSignIn(");
  UR_EXPECT_TRUE(wiring::Before(shows, "team.TakeUrl()", "ext_launch::OpenSignInPage(url)"));
  // the sdk's word for a return comes before any other reader of urls
  const std::string link =
      wiring::FunctionBody(wiring::ReadCode("SdkHost.cpp"), "void SdkHost::HandleDeepLink(");
  UR_EXPECT_TRUE(wiring::Before(link, "isTeamSignInReturnUrl(url)", "wallet_.HandleDeepLink(url)"));
}

UR_TEST(TeamSignIn_TheRepairLeadsNowhereIntoTheTeam) {
  const std::string repair = wiring::ReadCode("sidecar/account/TeamRepair.cpp");
  for (const char* way : {"open(", "follow(", "ForwardTo", "kTeam", "switchNetwork"})
    UR_EXPECT_EQ(size_t{0}, wiring::CountOf(repair, way));
  // and the list of people never says that everybody is back
  const std::string page = wiring::ReadCode("sidecar/account/TeamSignInScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "has_more_late"));
  UR_EXPECT_TRUE(wiring::Contains(page, "snapshot->tells_days && snapshot->access_days > 0"));
}
