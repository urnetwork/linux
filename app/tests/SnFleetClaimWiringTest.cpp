// The one-tap Top 200 spot and Convert to TAO, read as source: the screens need
// GTK, libsecret and the SDK, so this reads them with the comments blanked and
// checks what the port must hold.
//
//  - The spot's key is in the Secret Service only: no file, no log; a missing one
//    is the SDK's absent answer; a locked keyring that shows nothing is asked
//    about, never taken for "no key".
//  - The key goes with the account and stays on a sign-out.
//  - The SDK's answers come on its own threads: they are read again on the main
//    loop, behind a guard, and what is closed is kept.
//  - A tap starts what was drawn, from the tile only where the SDK allows it; a
//    conversion is confirmed once, for the amount in the field.
//  - The field is written only when the SDK sets the amount.
//  - The disclaimer is the snapshot's, once on each screen.
//  - The notification works with the window closed and opens the Top 200 screen.
//
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;
using urnw::testing::wiring::ReadRaw;

UR_TEST(SnFleetClaimWiring_TheKeyIsInTheSecretServiceOnly) {
  const std::string store = ReadCode("SnFleetKeyStore.cpp") + ReadCode("SnFleetKeyRules.hpp") +
                            ReadCode("SnFleetKeyStore.hpp");
  UR_EXPECT_TRUE(Contains(store, "secret_password_store_sync("));
  UR_EXPECT_TRUE(Contains(store, "schema.name = \"network.ur.sn-fleet-hotkey\";"));
  UR_EXPECT_TRUE(Contains(store, "return urnet::BittensorLocalKeyStoreAbsent;"));
  for (const char* never :
       {"ofstream", "fopen", "ReplaceFile", "WriteNoteAt", "g_file_set_contents", "g_message",
        "g_warning", "g_debug", "g_print", "g_log", "printf", "std::cerr", "std::cout",
        "->message"}) {
    UR_EXPECT_TRUE_MSG(never, !Contains(store, never));
  }
  const std::string search = FunctionBody(store, "fleet_key::Search SearchSpot(");
  // the main loop never waits on a keyring prompt, and nothing asks for one but
  // while the Top 200 screen shows
  UR_EXPECT_TRUE(
      Contains(search, "mayAskToUnlock && !g_main_context_is_owner(g_main_context_default());"));
  UR_EXPECT_TRUE(Contains(search, "if (askToUnlock) flags |= SECRET_SEARCH_UNLOCK;"));
  UR_EXPECT_TRUE(Before(search, "if (items == nullptr) {", "ReadDefaultCollection(askToUnlock)"));
  UR_EXPECT_TRUE(Contains(search, "out.locked = true;"));
  const std::string host = ReadCode("SnFleetClaimHost.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(host, "void SnFleetClaimHost::SetScreenShown("),
                          "mayAskToUnlock_->store(shown);"));
  // the seed and the phrase never pass this host or the screens
  for (const char* source : {"SnFleetClaimHost.cpp", "SnFleetClaimScreen.cpp",
                             "SnFleetClaimWords.cpp", "BittensorConvertScreen.cpp"}) {
    const std::string code = ReadCode(source);
    UR_EXPECT_TRUE_MSG(source, !code.empty());
    for (const char* never : {"seed", "key_phrase", "phrase(", "wallet_message.c_str()"}) {
      UR_EXPECT_TRUE_MSG(std::string(source) + " has " + never, !Contains(code, never));
    }
  }
}

UR_TEST(SnFleetClaimWiring_TheKeyGoesWithTheAccount) {
  const std::string forget =
      FunctionBody(ReadCode("BittensorKeyHost.cpp"), "void BittensorKeyForgetNetwork(");
  UR_EXPECT_TRUE(Contains(forget, "app->withdraw_notification(fleet_claim::kReminderNoticeId);"));
  UR_EXPECT_TRUE(Contains(forget, "SnFleetKeyForgetNetwork(networkId)"));
  // and nowhere else: a sign-out and a deleted phrase leave it
  for (const char* source : {"EarningsPage.cpp", "SnFleetClaimHost.cpp", "SdkHost.cpp",
                             "AccountPage.cpp", "MainWindow.cpp"}) {
    UR_EXPECT_TRUE_MSG(source, !Contains(ReadCode(source), "SnFleetKeyForgetNetwork("));
  }
}

UR_TEST(SnFleetClaimWiring_AnswersAreReadOnTheMainLoop) {
  const std::string host = ReadCode("SnFleetClaimHost.cpp");
  const std::string adopt = FunctionBody(host, "void SnFleetClaimHost::Adopt(");
  UR_EXPECT_TRUE(Before(adopt, "PostToMain([this, alive, weakBox] {", "Refresh();"));
  UR_EXPECT_TRUE(
      Contains(adopt, "if (!live || !*live || !current || current != box_) return;"));
  const std::string retire = FunctionBody(host, "void SnFleetClaimHost::Retire()");
  UR_EXPECT_TRUE(Before(retire, "box_->sub->close();", "host_.CloseFleetClaim("));
  UR_EXPECT_TRUE(Before(retire, "host_.CloseFleetClaim(", "host_.KeepClosed("));
  const std::string convert = ReadCode("BittensorConvertScreen.cpp");
  const std::string takes = FunctionBody(convert, "void BittensorConvertScreen::Adopt(");
  UR_EXPECT_TRUE(Before(takes, "PostToMain([this, alive] {", "if (live && *live) Refresh();"));
  const std::string ends =
      FunctionBody(convert, "BittensorConvertScreen::~BittensorConvertScreen()");
  UR_EXPECT_TRUE(Before(ends, "*alive_ = false;", "box_->controller->close();"));
  UR_EXPECT_TRUE(Before(ends, "box_->controller->close();", "host_.KeepClosed("));
  // the claim is given the device as it comes, and told before it goes
  const std::string sdk = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(Contains(FunctionBody(sdk, "TunnelStartResult SdkHost::BindRemoteDeviceLocked("),
                          "if (const auto claim = FleetClaim()) claim->setDevice(*device_);"));
  UR_EXPECT_TRUE(Before(FunctionBody(sdk, "void SdkHost::TeardownDeviceLocked()"),
                        "claim->clearDevice();", "device_->close();"));
}

// The tile taps only where the SDK says so, for the texts it shows; every other
// claim's button only opens the screen.
UR_TEST(SnFleetClaimWiring_ATapStartsWhatWasDrawn) {
  const std::string page = ReadCode("EarningsPage.cpp");
  const std::string tile = FunctionBody(page, "EarningsPage::SpotTile EarningsPage::SpotTileNow()");
  UR_EXPECT_TRUE(Before(tile, "if (!claim.tile_taps) return tile;", "tile.tap = true;"));
  const std::string tap = FunctionBody(page, "void EarningsPage::OnTop200Claim()");
  UR_EXPECT_TRUE(Contains(tap, "SpotTileNow() == spotTile_"));
  UR_EXPECT_TRUE(Contains(tap, "if (OpenTop200Screen() && tap) spot_->Tap();"));
  UR_EXPECT_EQ(1u, CountOf(page, "spot_->Tap();"));
  const std::string drawn = FunctionBody(page, "void EarningsPage::RebuildTop200()");
  UR_EXPECT_TRUE(Before(drawn, "&spotTile_.warning}) {", "MakeGoldButton(spotTile_.tap"));
  const std::string host =
      FunctionBody(ReadCode("SnFleetClaimHost.cpp"), "void SnFleetClaimHost::Tap()");
  UR_EXPECT_TRUE(Before(host, "now->sold_text != snapshot_.sold_text) return;",
                        "box_->controller->tap();"));
  // leaving the spot is the dialog's own button only
  const std::string screen = ReadCode("SnFleetClaimScreen.cpp");
  UR_EXPECT_EQ(1u, CountOf(screen, "->Leave();"));
  UR_EXPECT_TRUE(Before(screen, "g_strcmp0(response, \"leave\") != 0) return;", "->Leave();"));
  UR_EXPECT_TRUE(Contains(screen, "set_default_response(ADW_MESSAGE_DIALOG(dialog), \"cancel\");"));
}

UR_TEST(SnFleetClaimWiring_AConversionIsConfirmedOnce) {
  const std::string convert = ReadCode("BittensorConvertScreen.cpp");
  UR_EXPECT_EQ(1u, CountOf(convert, "controller->confirm();"));
  const std::string action = FunctionBody(convert, "void BittensorConvertScreen::OnAction()");
  UR_EXPECT_TRUE(Contains(action, "if (!ActionReady() || snapshot_.busy) return;"));
  UR_EXPECT_TRUE(Before(action, "confirmed_ = true;", "controller->confirm();"));
  const std::string ready =
      FunctionBody(convert, "bool BittensorConvertScreen::ActionReady() const");
  UR_EXPECT_TRUE(Contains(ready, "if (!snapshot_.action_enabled || confirmed_) return false;"));
  UR_EXPECT_TRUE(Contains(ready, "amount_->get_text().raw() == snapshot_.amount_text;"));
  // only a newer snapshot turns it on again
  UR_EXPECT_EQ(1u, CountOf(convert, "confirmed_ = false;"));
  UR_EXPECT_TRUE(
      Contains(convert, "if (snapshot->version != snapshot_.version) confirmed_ = false;"));
  // the user's text is theirs, but where the SDK sets the amount
  UR_EXPECT_EQ(1u, CountOf(convert, "amount_->set_text("));
  UR_EXPECT_TRUE(Before(convert, "if (drawnGeneration_ != convert.amount_generation) {",
                        "amount_->set_text(convert.amount_text);"));
  UR_EXPECT_TRUE(Contains(convert, "if (settingAmount_ || !box_) return;"));
  UR_EXPECT_TRUE(Contains(ReadCode("EarningsPage.cpp"), "if (card.offers_convert) {"));
}

UR_TEST(SnFleetClaimWiring_TheDisclaimerIsTheSnapshotsOnce) {
  const std::string claim = ReadCode("SnFleetClaimScreen.cpp");
  UR_EXPECT_EQ(1u, CountOf(claim, "MakeBittensorFundsDisclaimer("));
  UR_EXPECT_EQ(1u, CountOf(claim, "SetBittensorFundsDisclaimer(*disclaimer_, claim.funds_disclaimer);"));
  const std::string convert = ReadCode("BittensorConvertScreen.cpp");
  UR_EXPECT_EQ(1u, CountOf(convert, "MakeBittensorFundsDisclaimer("));
  UR_EXPECT_EQ(
      1u, CountOf(convert, "SetBittensorFundsDisclaimer(*disclaimer_, convert.funds_disclaimer);"));
}

UR_TEST(SnFleetClaimWiring_TheNotificationOpensTheScreen) {
  const std::string host = ReadCode("SnFleetClaimHost.cpp");
  const std::string post = FunctionBody(host, "void SnFleetClaimHost::PostReminder()");
  UR_EXPECT_TRUE(Contains(post, "set_default_action(std::string(\"app.\") + kReminderAction);"));
  UR_EXPECT_TRUE(Contains(post, "app->send_notification(fleet_claim::kReminderNoticeId,"));
  UR_EXPECT_TRUE(
      Before(ReadCode("main.cpp"), "app->add_action(urnw::SnFleetClaimHost::kReminderAction, [&] {",
             "if (window) window->OpenTop200Claim();"));
  const std::string open =
      FunctionBody(ReadCode("MainWindow.cpp"), "void MainWindow::OpenTop200Claim()");
  UR_EXPECT_TRUE(Before(open, "if (!host_.IsLoggedIn()", "earningsPage_->OpenTop200Screen();"));
  UR_EXPECT_TRUE(Before(open, "present();", "earningsPage_->OpenTop200Screen();"));
  // the claim runs from the sign-in, not from the first visit of Earnings
  UR_EXPECT_TRUE(Contains(FunctionBody(ReadCode("MainWindow.cpp"), "void MainWindow::ApplyAuthState("),
                          "if (earningsPage_) earningsPage_->SignedIn();"));
}

UR_TEST(SnFleetClaimWiring_TheSourcesAreBuiltAndListed) {
  const std::string meson = ReadRaw("../meson.build");
  for (const char* source : {"SnFleetKeyStore.cpp", "SnFleetClaimWords.cpp", "SnFleetClaimHost.cpp",
                             "SnFleetClaimScreen.cpp", "BittensorConvertScreen.cpp"}) {
    UR_EXPECT_TRUE_MSG(source, Contains(meson, std::string("'src/") + source + "',"));
  }
  const std::string potfiles = ReadRaw("../po/POTFILES.in");
  for (const char* source :
       {"SnFleetClaimWords.cpp", "SnFleetClaimScreen.cpp", "BittensorConvertScreen.cpp"}) {
    UR_EXPECT_TRUE_MSG(source, Contains(potfiles, std::string("src/") + source + "\n"));
  }
}
