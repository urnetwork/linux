// The payment-method toggle and the crypto invoice's rules (CryptoPay.hpp,
// PaymentQr.hpp; mmm/ZCASH-CONTRACT.md §6, mmm/BTCPAY.md §17.6): the method
// row's selection over the SDK's coin selector, the coin chosen last in each
// tab that a tap hands the SDK, and its plan rules; what the invoice shows in
// each state and for each coin, with the SDK's answers for the coin as the
// host carries them (its lines, its payment link, its memo, its steps); the
// renewal notice's window, the QR's encoding and sizing, and the marks' svg
// reading. The rules the SDK owns (the tabs, the coin a tap chooses, the
// lines, the memo, the steps, the URI check, the event product) are the SDK's
// own tests', which replay the shared vectors. The screens that show them
// need GTK and the SDK; CryptoPayWiringTest.cpp reads those.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "CryptoInvoiceStorage.hpp"
#include "CryptoPay.hpp"
#include "PaymentQr.hpp"

#ifndef UR_ASSETS_DIR
#define UR_ASSETS_DIR ""
#endif

namespace {

namespace cp = urnw::crypto_pay;

using Tabs = std::vector<cp::PaymentTabView>;

// A coin of the selector as the SDK lays it out.
cp::PaymentCoinView MakeCoin(const char* asset, const char* label, const char* labelKey,
                             const char* iconKey, bool available) {
  cp::PaymentCoinView coin;
  coin.asset = asset;
  coin.label = label;
  coin.labelKey = labelKey;
  coin.iconKey = iconKey;
  coin.available = available;
  return coin;
}

// The SDK's selector (urnet::cryptoPaymentTabs) for a balance that sells
// `listed`, with no unavailable list: none at all without a coin; else the
// main three tabs always, and More coins while one of its coins is listed,
// each coin available while it is.
Tabs SelectorFor(const std::vector<std::string>& listed) {
  Tabs tabs;
  if (listed.empty()) return tabs;
  const auto has = [&listed](const char* asset) {
    return std::find(listed.begin(), listed.end(), asset) != listed.end();
  };
  const auto single = [&](const char* asset, const char* label, const char* labelKey,
                          const char* iconKey) {
    cp::PaymentTabView tab;
    tab.id = asset;
    tab.label = label;
    tab.labelKey = labelKey;
    tab.iconKeys = {iconKey};
    tab.coins = {MakeCoin(asset, label, labelKey, iconKey, has(asset))};
    tab.available = has(asset);
    tabs.push_back(tab);
  };
  single(cp::kAssetUsdcSolana, "USDC on Solana", "pay_method_usdc_solana", "coin_usdc");
  single(cp::kAssetZec, "Zcash", "pay_method_zcash", "coin_zec");
  single(cp::kAssetXmr, "Monero", "pay_method_monero", "coin_xmr");
  if (has(cp::kAssetTao) || has(cp::kAssetBtc) || has(cp::kAssetEth) || has(cp::kAssetSol)) {
    cp::PaymentTabView more;
    more.id = cp::kTabMoreCoins;
    more.label = "More coins";
    more.labelKey = "pay_method_more_coins";
    more.iconKeys = {"coin_tao", "coin_btc", "coin_eth", "coin_sol"};
    more.coins = {MakeCoin(cp::kAssetTao, "TAO", "pay_method_tao", "coin_tao", has(cp::kAssetTao)),
                  MakeCoin(cp::kAssetBtc, "Bitcoin", "pay_method_bitcoin", "coin_btc",
                           has(cp::kAssetBtc)),
                  MakeCoin(cp::kAssetEth, "ETH", "pay_method_eth", "coin_eth", has(cp::kAssetEth)),
                  MakeCoin(cp::kAssetSol, "SOL", "pay_method_sol", "coin_sol", has(cp::kAssetSol))};
    more.available = true;
    tabs.push_back(more);
  }
  return tabs;
}

// The whole file, or "" when it cannot be read.
std::string ReadAsset(const std::string& name) {
  std::ifstream in(std::string(UR_ASSETS_DIR) + "/" + name, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

// A status step as the SDK hands it over (urnet::CryptoPaymentStep).
cp::Step MakeStep(const char* status, const char* progress, int64_t confirmations = 0,
                  int64_t confirmationsRequired = 0) {
  cp::Step step;
  step.status = status;
  step.progress = progress;
  step.confirmations = confirmations;
  step.confirmationsRequired = confirmationsRequired;
  return step;
}

// An open, payable Monero invoice as the host hands it over: the SDK's
// answers for Monero beside the state (its network line, no warning and no
// note, a payment link, no memo, its four steps at pending, and no wallets:
// urnet::cryptoWalletSuggestions names TAO's alone).
cp::InvoiceView OpenXmr() {
  cp::InvoiceView v;
  v.phase = "open";
  v.intentId = "0b6f0000-0000-4000-8000-000000000001";
  v.asset = "xmr";
  v.plan = "yearly";
  v.address = "8" + std::string(94, 'A');
  v.amount = "0.072387";
  v.ticker = "XMR";
  v.uri = "monero:" + v.address + "?tx_amount=0.072387&tx_description=URnetwork%20Pro%20yearly";
  v.qrText = v.uri;  // urnet::cryptoPaymentQrText: the URI its check passed
  v.expiresAt = "2026-10-20T18:30:00Z";
  v.secondsLeft = 1799;
  v.status = "pending";
  v.remaining = "0.072387";
  v.confirmationsRequired = 1;
  v.steps = {MakeStep("pending", "current"), MakeStep("seen", "upcoming"),
             MakeStep("confirming", "upcoming", 0, 1), MakeStep("paid", "upcoming")};
  v.uriChecked = true;
  v.lines.networkLine = {"crypto_network_monero", "Monero"};
  return v;
}

// An open, payable Bitcoin invoice as the host hands it over: Monero's, with
// Bitcoin's answers beside the state (its network line and warning, a payment
// link, no memo, no wallets) and the two lines of its confirmation grace
// (mmm/BTCPAY.md §16.8), as the SDK's crypto_pay.go spells them.
cp::InvoiceView OpenBtc() {
  cp::InvoiceView v = OpenXmr();
  v.asset = "btc";
  v.ticker = "BTC";
  v.address = "bc1q" + std::string(38, 'q');
  v.amount = "0.00061234";
  v.uri = "bitcoin:" + v.address + "?amount=0.00061234&label=URnetwork&message=URnetwork%20Pro%20yearly";
  v.qrText = v.uri;
  v.remaining = "0.00061234";
  v.lines.networkLine = {"crypto_network_bitcoin", "Bitcoin network"};
  v.lines.networkWarning = {"crypto_invoice_bitcoin_network_only",
                            "Send only Bitcoin on the Bitcoin network to this address. Bitcoin sent on "
                            "any other network won't be credited."};
  v.lines.confirmationNote = {"crypto_invoice_bitcoin_confirmation_time",
                              "Bitcoin payments can take up to 3 hours to confirm. A payment sent before "
                              "the quote expires is credited at this price."};
  v.lines.awaitingConfirmationNote = {
      "crypto_invoice_bitcoin_awaiting_confirmation",
      "This quote expired. A payment you sent before it expired is credited at this price once it "
      "confirms, which can take up to 3 hours. If you didn't send one, pay another way."};
  return v;
}

// "pending=done seen=current confirming=upcoming 0/1 paid=upcoming": each
// step's status, how it is drawn, and the confirming step's counts.
std::string Kinds(const std::vector<cp::Step>& steps) {
  std::string out;
  for (const cp::Step& step : steps) {
    if (!out.empty()) out += " ";
    out += step.status + "=" + step.progress;
    if (step.status == "confirming") {
      out += " " + std::to_string(step.confirmations) + "/" + std::to_string(step.confirmationsRequired);
    }
  }
  return out;
}

// What the invoice shows, top to bottom ("qr open_wallet amount address
// countdown refresh steps(...) pay_another_way"): two presentations that read
// the same show the same.
std::string Shown(const cp::InvoicePresentation& p) {
  std::string out;
  const auto add = [&out](bool shown, const std::string& part) {
    if (!shown) return;
    if (!out.empty()) out += " ";
    out += part;
  };
  add(p.showByHandLine, "by_hand");
  add(p.showQr, "qr");
  add(p.showOpenWallet, "open_wallet");
  add(p.showAmount, "amount");
  add(p.showAddress, "address");
  add(p.showNetworkWarning, "warning");
  add(p.showMemo, "memo");
  add(p.showCountdown, "countdown");
  add(p.expired, "expired");
  add(p.awaitingConfirmation, "awaiting");
  add(p.showAwaitingConfirmationNote, "awaiting_note");
  add(p.showRefresh, p.refreshEnabled ? "refresh" : "refresh(disabled)");
  add(p.showConfirmationNote, "confirmation_note");
  add(!p.steps.empty(), "steps(" + Kinds(p.steps) + ")");
  add(p.showRemaining, "remaining");
  add(p.review, "review");
  add(p.showWallets, "wallets");
  add(p.zcashNote, "zcash_note");
  add(p.notice == cp::InvoiceNotice::Unavailable, "unavailable");
  add(p.notice == cp::InvoiceNotice::Failed, "failed");
  add(p.showPayAnotherWay, "pay_another_way");
  return out;
}

}  // namespace

// The SDK lays the selector out (urnet::cryptoPaymentTabs): USDC on Solana,
// Zcash, Monero, then More coins with TAO, Bitcoin, ETH and SOL, each its own
// mark; the row is Card and those tabs.
UR_TEST(CryptoPay_TheSelectorIsTheSdksTabs) {
  const Tabs all = SelectorFor({"usdc_solana", "zec", "xmr", "tao", "btc", "eth", "sol"});
  std::string ids;
  std::string assets;
  for (const cp::PaymentTabView& tab : all) {
    ids += (ids.empty() ? "" : ",") + tab.id;
    for (const cp::PaymentCoinView& coin : tab.coins) assets += (assets.empty() ? "" : ",") + coin.asset;
  }
  UR_EXPECT_TRUE_MSG(ids, ids == "usdc_solana,zec,xmr,more_coins");
  UR_EXPECT_TRUE_MSG(assets, assets == "usdc_solana,zec,xmr,tao,btc,eth,sol");
  UR_EXPECT_TRUE(all[3].iconKeys ==
                 std::vector<std::string>({"coin_tao", "coin_btc", "coin_eth", "coin_sol"}));
  UR_EXPECT_TRUE(cp::TabOpensCoins(all[3]) && !cp::TabOpensCoins(all[0]));
  const cp::PaymentCoinView* eth = cp::FindCoin(all, "eth");
  UR_EXPECT_TRUE(eth != nullptr && eth->labelKey == "pay_method_eth");
  UR_EXPECT_TRUE(cp::FindCoin(all, "doge") == nullptr);
  // the row rebuilds only for a selector that changed
  UR_EXPECT_TRUE(SelectorFor({"xmr"}) == SelectorFor({"xmr"}));
  UR_EXPECT_TRUE(SelectorFor({"xmr"}) != SelectorFor({"xmr", "tao"}));
}

// No coin listed: no tabs, no row, and the surface looks as it did before the
// toggle; the main three tabs while no More coins coin is listed.
UR_TEST(CryptoPay_TheRowShowsOnlyWithACoin) {
  UR_EXPECT_FALSE(cp::MethodRowShown(SelectorFor({})));
  UR_EXPECT_TRUE(cp::MethodRowShown(SelectorFor({"usdc_solana"})));
  UR_EXPECT_TRUE(cp::MethodRowShown(SelectorFor({"tao"})));
  UR_EXPECT_EQ(size_t{3}, SelectorFor({"xmr"}).size());
  UR_EXPECT_EQ(size_t{4}, SelectorFor({"sol"}).size());
}

// The remembered method while it can be paid with now, else Card: a coin the
// server stopped selling, or one that cannot be quoted (greyed in its place).
UR_TEST(CryptoPay_ARememberedCoinTheServerDroppedFallsBackToCard) {
  const Tabs tabs = SelectorFor({"usdc_solana", "xmr", "tao", "sol"});
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "xmr") == "xmr");
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "sol") == "sol");
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "card") == "card");
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "zec") == "card");
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "btc") == "card");
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "") == "card");
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "doge") == "card");
  UR_EXPECT_TRUE(cp::MethodSelection(tabs, "more_coins") == "card");
  UR_EXPECT_TRUE(cp::MethodSelection(SelectorFor({}), "usdc_solana") == "card");
  UR_EXPECT_TRUE(cp::MethodOffered(tabs, "card") && cp::MethodOffered(tabs, "tao"));
  UR_EXPECT_FALSE(cp::MethodOffered(tabs, "eth"));
}

// A tap on a tab asks the SDK for its coin (urnet::cryptoPaymentTabCoin) with
// the coin chosen last in that tab: kept per tab, so a choice in another tab
// never replaces it. One "chosen last anywhere" sent USDC to More coins after
// SOL, and More coins fell back to TAO.
UR_TEST(CryptoPay_TheCoinChosenLastIsKeptPerTab) {
  const Tabs all = SelectorFor({"usdc_solana", "zec", "xmr", "tao", "btc", "eth", "sol"});
  cp::LastChosenCoins chosen;
  UR_EXPECT_TRUE(chosen.In("more_coins").empty());
  chosen.Choose(all, "sol");  // in the More coins list
  UR_EXPECT_TRUE(chosen.In("more_coins") == "sol");
  chosen.Choose(all, "usdc_solana");  // then USDC on Solana's tab
  UR_EXPECT_TRUE(chosen.In("usdc_solana") == "usdc_solana");
  UR_EXPECT_TRUE_MSG(chosen.In("more_coins"), chosen.In("more_coins") == "sol");
  // Card, nothing, a coin no tab holds, a tab and a ticker change nothing
  for (const char* none : {"card", "", "doge", "more_coins", "XMR"}) chosen.Choose(all, none);
  UR_EXPECT_EQ(size_t{2}, chosen.byTab.size());
  UR_EXPECT_TRUE(chosen.In("more_coins") == "sol");
  chosen.Choose(all, "btc");  // a later choice in More coins replaces SOL
  UR_EXPECT_TRUE(chosen.In("more_coins") == "btc");
  chosen.Choose(SelectorFor({"xmr"}), "eth");  // a selector without More coins
  UR_EXPECT_TRUE(chosen.In("more_coins") == "btc");
  chosen.Choose(SelectorFor({"xmr"}), "xmr");
  UR_EXPECT_TRUE(chosen.In("xmr") == "xmr");
  UR_EXPECT_TRUE(chosen.In("zec").empty());

  const Tabs taoAndSol = SelectorFor({"tao", "sol"});  // Bitcoin and ETH not quotable
  UR_EXPECT_FALSE(taoAndSol[0].available);  // USDC not listed: greyed
  UR_EXPECT_TRUE(taoAndSol[3].available);
  UR_EXPECT_TRUE(cp::JoinNames({"TAO", "", "Bitcoin", "ETH", "SOL"}) == "TAO, Bitcoin, ETH, SOL");
  // a coin's network line is part of the selector: the row rebuilds when it changes
  Tabs lined = all;
  lined[3].coins[0].networkLine = {"crypto_network_tao", "Bittensor network"};
  UR_EXPECT_TRUE(lined != all);
}

// Monthly is card only; a coin buys the yearly plan, or the welcome offer.
UR_TEST(CryptoPay_ACoinBuysYearlyOrTheOffer) {
  UR_EXPECT_TRUE(cp::MonthlyAllowed("card"));
  for (const char* coin : {"usdc_solana", "zec", "xmr", "tao", "btc", "eth", "sol"}) {
    UR_EXPECT_FALSE(cp::MonthlyAllowed(coin));
    UR_EXPECT_TRUE_MSG(coin, cp::IsCoin(coin));
  }
  UR_EXPECT_FALSE(cp::IsCoin("card"));
  UR_EXPECT_FALSE(cp::IsCoin(""));
  UR_EXPECT_FALSE(cp::IsCoin("XMR"));
  UR_EXPECT_FALSE(cp::IsCoin("doge"));
  UR_EXPECT_FALSE(cp::IsCoin("more_coins"));
  UR_EXPECT_TRUE(std::string(cp::CoinPlan(false)) == "yearly");
  UR_EXPECT_TRUE(std::string(cp::CoinPlan(true)) == "yearly_onboarding");
}

// No renewal or trial wording while a coin is selected (§6.1): under the
// yearly price, the offer's "then $40/year" goes for a coin; the monthly
// equivalent stays; Card keeps everything. Without the offer there is no
// secondary line: the card has no saving badge (owner 2026-12-19).
UR_TEST(CryptoPay_ACoinShowsNoRenewalLine) {
  using Lines = std::vector<std::string>;
  const std::string then = "then $40/year";
  const std::string equivalent = "\xE2\x89\x88 $3.34/month \xC2\xB7 billed once a year";
  // the welcome offer: the renewal price under the first-year price
  UR_EXPECT_TRUE(cp::YearlyCardLines(then, true, equivalent, false) == Lines({then, equivalent}));
  UR_EXPECT_TRUE(cp::YearlyCardLines(then, true, equivalent, true) == Lines({equivalent}));
  UR_EXPECT_TRUE(cp::YearlyCardLines(then, true, "", true).empty());
  // no offer: the billed price's equivalent alone, for a card and a coin
  UR_EXPECT_TRUE(cp::YearlyCardLines("", false, equivalent, false) == Lines({equivalent}));
  UR_EXPECT_TRUE(cp::YearlyCardLines("", false, equivalent, true) == Lines({equivalent}));
  // a secondary that does not renew is not renewal wording: a coin keeps it
  UR_EXPECT_TRUE(cp::YearlyCardLines("x", false, "", true) == Lines({"x"}));
  UR_EXPECT_TRUE(cp::YearlyCardLines("", false, "", true).empty());
}

// (The events' store and product are the SDK's, urnet::cryptoAssetMarket and
// urnet::cryptoPaymentEventProduct: CryptoPayWiringTest.cpp reads
// PaymentMethodEventStore and PaymentMethodEventProduct. Each coin's network
// line, its warning and TAO's QR note are the SDK's too, as the host carries
// them: CatalogLookupTest.cpp holds their keys and English to the catalog.)

// A refused start: unavailable stays on the coin, a guest converts, the rest
// is the surface's own refusal line.
UR_TEST(CryptoPay_StartRefusals) {
  UR_EXPECT_TRUE(cp::StartRefusalFor("asset_unavailable", true) == cp::StartRefusal::Unavailable);
  UR_EXPECT_TRUE(cp::StartRefusalFor("guest_sign_in_required", true) ==
                 cp::StartRefusal::GuestSignIn);
  for (const char* code : {"rate_limited", "offer_unavailable", "start_failed", "plan_unavailable",
                           "invalid_request"}) {
    UR_EXPECT_TRUE_MSG(code, cp::StartRefusalFor(code, true) == cp::StartRefusal::Other);
  }
  // a transport failure carries no code
  UR_EXPECT_TRUE(cp::StartRefusalFor("", true) == cp::StartRefusal::Other);
  UR_EXPECT_TRUE(cp::StartRefusalFor("", false) == cp::StartRefusal::None);
}

UR_TEST(CryptoPay_Stages) {
  cp::InvoiceView v;
  UR_EXPECT_TRUE(cp::StageOf(v) == cp::InvoiceStage::None);
  v.phase = "none";
  UR_EXPECT_TRUE(cp::StageOf(v) == cp::InvoiceStage::None);
  v.phase = "starting";
  UR_EXPECT_TRUE(cp::StageOf(v) == cp::InvoiceStage::Starting);
  v.phase = "failed";
  UR_EXPECT_TRUE(cp::StageOf(v) == cp::InvoiceStage::Failed);
  v.phase = "open";
  UR_EXPECT_TRUE(cp::StageOf(v) == cp::InvoiceStage::Open);
  v.status = "paid";  // credited: paid whatever the phase reached
  UR_EXPECT_TRUE(cp::StageOf(v) == cp::InvoiceStage::Paid);
  v.status = "";
  v.phase = "paid";
  UR_EXPECT_TRUE(cp::StageOf(v) == cp::InvoiceStage::Paid);
}

// A payment in progress: an open invoice the server still knows.
UR_TEST(CryptoPay_InProgress) {
  cp::InvoiceView v = OpenXmr();
  UR_EXPECT_TRUE(cp::InvoiceInProgress(v));
  for (const char* status : {"seen", "confirming", "review", "expired"}) {
    v.status = status;
    UR_EXPECT_TRUE_MSG(status, cp::InvoiceInProgress(v));
  }
  v.status = "unknown";
  UR_EXPECT_FALSE(cp::InvoiceInProgress(v));
  v.status = "paid";
  UR_EXPECT_FALSE(cp::InvoiceInProgress(v));
  v = OpenXmr();
  v.phase = "starting";
  UR_EXPECT_FALSE(cp::InvoiceInProgress(v));
  v.phase = "none";
  UR_EXPECT_FALSE(cp::InvoiceInProgress(v));
}

UR_TEST(CryptoPay_Formats) {
  UR_EXPECT_TRUE(cp::FormatCountdown(1799) == "29:59");
  UR_EXPECT_TRUE(cp::FormatCountdown(5) == "0:05");
  UR_EXPECT_TRUE(cp::FormatCountdown(3600) == "60:00");
  UR_EXPECT_TRUE(cp::FormatCountdown(0) == "0:00");
  UR_EXPECT_TRUE(cp::FormatCountdown(-3) == "0:00");
  UR_EXPECT_TRUE(cp::AmountWithTicker("0.072387", "XMR") == "0.072387 XMR");
  UR_EXPECT_TRUE(cp::AmountWithTicker("40.012345", "") == "40.012345");
  UR_EXPECT_TRUE(cp::AmountAboveZero("0.000100"));
  UR_EXPECT_FALSE(cp::AmountAboveZero("0"));
  UR_EXPECT_FALSE(cp::AmountAboveZero("0.000000"));
  UR_EXPECT_FALSE(cp::AmountAboveZero(""));
  UR_EXPECT_TRUE(cp::JoinWallets({"btcli", "", "Talisman"}) == "btcli, Talisman");
  UR_EXPECT_TRUE(cp::JoinWallets({}).empty());
}

// The status steps are the SDK's (the state's steps: which there are, how
// each is drawn, the confirming one's counts); the invoice shows them as the
// SDK lists them while they show, and lists none of its own.
UR_TEST(CryptoPay_TheStepsAreTheSdks) {
  cp::InvoiceView v = OpenXmr();
  UR_EXPECT_TRUE(Kinds(cp::PresentInvoice(v).steps) ==
                 "pending=current seen=upcoming confirming=upcoming 0/1 paid=upcoming");
  // a whole payment never reports seen: the SDK draws it done all the same
  v.status = "confirming";
  v.steps = {MakeStep("pending", "done"), MakeStep("seen", "done"), MakeStep("confirming", "current", 3, 6),
             MakeStep("paid", "upcoming")};
  UR_EXPECT_TRUE(Kinds(cp::PresentInvoice(v).steps) ==
                 "pending=done seen=done confirming=current 3/6 paid=upcoming");
  // USDC's two
  v = OpenXmr();
  v.asset = "usdc_solana";
  v.steps = {MakeStep("pending", "current"), MakeStep("paid", "upcoming")};
  UR_EXPECT_TRUE(Kinds(cp::PresentInvoice(v).steps) == "pending=current paid=upcoming");
  // SOL straight to paid: every step done, the confirming one not listed
  v = OpenXmr();
  v.asset = "sol";
  v.status = "paid";
  v.phase = "paid";
  v.steps = {MakeStep("pending", "done"), MakeStep("seen", "done"), MakeStep("paid", "done")};
  UR_EXPECT_TRUE(Kinds(cp::PresentInvoice(v).steps) == "pending=done seen=done paid=done");
  // none from the SDK (an asset it does not know): none shown
  v = OpenXmr();
  v.steps.clear();
  UR_EXPECT_TRUE(cp::PresentInvoice(v).steps.empty());
}

// Pending with time left: everything to pay with, and Pay another way.
UR_TEST(CryptoPay_APendingInvoiceShowsEverythingToPayWith) {
  const cp::InvoicePresentation p = cp::PresentInvoice(OpenXmr());
  UR_EXPECT_TRUE(p.showQr);
  UR_EXPECT_TRUE(p.qrText == OpenXmr().uri);  // the SDK's qr text: the checked URI
  UR_EXPECT_TRUE(p.showOpenWallet);
  UR_EXPECT_FALSE(p.noPaymentLink || p.showByHandLine || !p.noPaymentLinkNote.key.empty());
  UR_EXPECT_TRUE(p.showAmount);
  UR_EXPECT_TRUE(p.amountText == "0.072387 XMR");
  UR_EXPECT_TRUE(p.showAddress);
  UR_EXPECT_FALSE(p.showMemo);  // the SDK shows none for Monero (no memo sent)
  UR_EXPECT_FALSE(p.showNetworkWarning);  // Monero has none
  UR_EXPECT_TRUE(p.showCountdown);
  UR_EXPECT_TRUE(p.countdownText == "29:59");
  UR_EXPECT_FALSE(p.expired);
  UR_EXPECT_TRUE(p.showRefresh && p.refreshEnabled);
  UR_EXPECT_TRUE(Kinds(p.steps) == "pending=current seen=upcoming confirming=upcoming 0/1 paid=upcoming");
  UR_EXPECT_FALSE(p.showRemaining);
  UR_EXPECT_FALSE(p.review);
  // Monero names no wallets (the SDK names TAO's alone): no such line
  UR_EXPECT_FALSE(p.showWallets);
  UR_EXPECT_FALSE(p.zcashNote);
  UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::None);
  UR_EXPECT_TRUE(p.showPayAnotherWay);
}

// A URI the SDK's check refused is never shown or opened; the amount and the
// address still are, so the invoice can be paid by hand.
UR_TEST(CryptoPay_AnUncheckedUriShowsNoQr) {
  cp::InvoiceView v = OpenXmr();
  v.uriChecked = false;
  cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr || p.showOpenWallet);
  UR_EXPECT_TRUE(p.showAmount && p.showAddress);
  // Requoted on another device (mmm/ZCASH-CONTRACT.md §4.4.1): the controller blanks the
  // URI, which asked for the old amount, and its qr text with it. No QR and no
  // Open in wallet; the new exact amount and the address to send it to by hand.
  v = OpenXmr();
  v.uri.clear();
  v.qrText.clear();
  v.uriChecked = false;
  v.amount = "0.071000";
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr || p.showOpenWallet);
  UR_EXPECT_TRUE(p.showAmount && p.amountText == "0.071000 XMR");
  UR_EXPECT_TRUE(p.showAddress && p.showCountdown && p.showRefresh);
  // A coin with a payment link draws its URI and nothing else: never its bare
  // address
  v = OpenXmr();
  v.qrText = v.address;
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr);
  UR_EXPECT_TRUE(p.qrText.empty());
}

// Expired, as the server says or as the countdown ran out: no stale amount
// to pay, the expired line, and Refresh quote (disabled while one runs).
UR_TEST(CryptoPay_AnExpiredQuoteOffersOnlyARefresh) {
  for (int variant = 0; variant < 2; ++variant) {
    cp::InvoiceView v = OpenXmr();
    if (variant == 0) {
      v.status = "expired";
      v.secondsLeft = 0;
    } else {
      v.secondsLeft = 0;  // still pending on the server
    }
    cp::InvoicePresentation p = cp::PresentInvoice(v);
    UR_EXPECT_TRUE(p.expired);
    UR_EXPECT_FALSE(p.showQr);
    UR_EXPECT_FALSE(p.showAmount);
    UR_EXPECT_FALSE(p.showAddress);
    UR_EXPECT_FALSE(p.showCountdown);
    UR_EXPECT_TRUE(p.showRefresh && p.refreshEnabled);
    UR_EXPECT_TRUE(p.steps.empty());
    UR_EXPECT_TRUE(p.showPayAnotherWay);
    UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::None);
    v.refreshing = true;
    p = cp::PresentInvoice(v);
    UR_EXPECT_TRUE(p.showRefresh);
    UR_EXPECT_FALSE(p.refreshEnabled);
  }
  // the status result's quote_expired code is the expired line, not a failure
  cp::InvoiceView v = OpenXmr();
  v.status = "expired";
  v.secondsLeft = 0;
  v.errorCode = "quote_expired";
  UR_EXPECT_TRUE(cp::PresentInvoice(v).notice == cp::InvoiceNotice::None);
}

// Something arrived but not enough: what is left, where to send it, no QR
// for the full amount, and no way to walk away from the money.
UR_TEST(CryptoPay_APartialPaymentAsksForTheRest) {
  cp::InvoiceView v = OpenXmr();
  v.status = "seen";
  v.received = "0.050000";
  v.remaining = "0.022387";
  v.steps = {MakeStep("pending", "done"), MakeStep("seen", "current"),
             MakeStep("confirming", "upcoming", 0, 1), MakeStep("paid", "upcoming")};
  const cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showRemaining);
  UR_EXPECT_TRUE(p.remainingText == "0.022387 XMR");
  UR_EXPECT_TRUE(p.showAddress);
  UR_EXPECT_FALSE(p.showQr);
  UR_EXPECT_FALSE(p.showAmount);
  UR_EXPECT_FALSE(p.showCountdown);
  UR_EXPECT_FALSE(p.showRefresh);
  UR_EXPECT_FALSE(p.expired);
  UR_EXPECT_TRUE(Kinds(p.steps) == "pending=done seen=current confirming=upcoming 0/1 paid=upcoming");
  UR_EXPECT_FALSE(p.showPayAnotherWay);
  // nothing left: no remaining line
  v.remaining = "0.000000";
  UR_EXPECT_FALSE(cp::PresentInvoice(v).showRemaining);
}

// Confirming: the count (the confirming step's own, the SDK's), and nothing
// left to do.
UR_TEST(CryptoPay_ConfirmingShowsTheCount) {
  cp::InvoiceView v = OpenXmr();
  v.status = "confirming";
  v.confirmations = 0;
  v.confirmationsRequired = 10;
  v.steps = {MakeStep("pending", "done"), MakeStep("seen", "done"), MakeStep("confirming", "current", 0, 10),
             MakeStep("paid", "upcoming")};
  const cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(Kinds(p.steps) == "pending=done seen=done confirming=current 0/10 paid=upcoming");
  UR_EXPECT_EQ(size_t{4}, p.steps.size());
  if (p.steps.size() == 4) {
    UR_EXPECT_EQ(int64_t{0}, p.steps[2].confirmations);
    UR_EXPECT_EQ(int64_t{10}, p.steps[2].confirmationsRequired);
  }
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showAddress || p.showRefresh || p.showWallets);
  UR_EXPECT_FALSE(p.showPayAnotherWay);
}

// Review: the review copy and nothing else to do.
UR_TEST(CryptoPay_ReviewShowsOnlyTheReviewCopy) {
  cp::InvoiceView v = OpenXmr();
  v.status = "review";
  v.reviewReason = "underpaid";
  v.errorCode = "underpaid";
  const cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.review);
  UR_EXPECT_TRUE(p.steps.empty());
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showAddress || p.showCountdown || p.showRefresh ||
                  p.showRemaining || p.showWallets || p.zcashNote || p.expired);
  UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::None);
  UR_EXPECT_FALSE(p.showPayAnotherWay);
}

// Paid: every step done, as the SDK draws it (the confirming one at its full
// count).
UR_TEST(CryptoPay_PaidIsEveryStepDone) {
  cp::InvoiceView v = OpenXmr();
  v.status = "paid";
  v.phase = "paid";
  v.steps = {MakeStep("pending", "done"), MakeStep("seen", "done"), MakeStep("confirming", "done", 1, 1),
             MakeStep("paid", "done")};
  const cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(Kinds(p.steps) == "pending=done seen=done confirming=done 1/1 paid=done");
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showRefresh || p.showPayAnotherWay);
}

// A coin that cannot be quoted now, an invoice the server no longer knows, a
// refused re-quote: the line under the invoice, and a way out.
UR_TEST(CryptoPay_FailuresUnderTheInvoice) {
  cp::InvoiceView v = OpenXmr();
  v.status = "expired";
  v.secondsLeft = 0;
  v.errorCode = "asset_unavailable";
  cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::Unavailable);
  UR_EXPECT_TRUE(p.showPayAnotherWay);

  v = OpenXmr();
  v.status = "unknown";
  p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::Failed);
  UR_EXPECT_TRUE(p.showPayAnotherWay);
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showRefresh);
  UR_EXPECT_TRUE(p.steps.empty());

  v = OpenXmr();
  v.errorCode = "rate_limited";
  p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::Failed);
  // the quote it had is still good
  UR_EXPECT_TRUE(p.showQr && p.showAmount);
}

// USDC: the memo with its own Copy, while the SDK says it shows (the server
// sent one), and the network-only warning.
UR_TEST(CryptoPay_UsdcShowsTheMemoAndTheNetworkWarning) {
  cp::InvoiceView v = OpenXmr();
  v.asset = "usdc_solana";
  v.ticker = "USDC";
  v.amount = "40.012345";
  v.memo = "9xQeWvG816bUx9EPjHmaT23yvVM2ZWbrrpZb9PusVFin";
  v.showsMemo = true;  // urnet::cryptoPaymentShowsMemo
  v.uri = "solana:" + v.address + "?amount=40.012345";
  v.qrText = v.uri;
  v.lines.networkLine = {"crypto_network_usdc", "USDC on Solana"};
  v.lines.networkWarning = {
      "usdc_solana_network_only",
      "Send USDC on the Solana network only. USDC sent on any other network will not arrive."};
  v.steps = {MakeStep("pending", "current"), MakeStep("paid", "upcoming")};
  cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showMemo);
  UR_EXPECT_TRUE(p.showNetworkWarning);
  UR_EXPECT_TRUE(p.networkWarning == v.lines.networkWarning);
  UR_EXPECT_TRUE(p.amountText == "40.012345 USDC");
  UR_EXPECT_TRUE(Kinds(p.steps) == "pending=current paid=upcoming");
  UR_EXPECT_FALSE(p.zcashNote);
  v.memo.clear();
  v.showsMemo = false;
  UR_EXPECT_FALSE(cp::PresentInvoice(v).showMemo);
  // a memo the SDK does not show stays hidden, whatever the state says
  v.memo = "Rsample";
  UR_EXPECT_FALSE(cp::PresentInvoice(v).showMemo);
  // and one it shows waits for a payable quote
  v.showsMemo = true;
  v.secondsLeft = 0;
  UR_EXPECT_FALSE(cp::PresentInvoice(v).showMemo);
}

// Zcash: the exchange note while there is something to send.
UR_TEST(CryptoPay_ZcashShowsTheExchangeNote) {
  cp::InvoiceView v = OpenXmr();
  v.asset = "zec";
  v.ticker = "ZEC";
  UR_EXPECT_TRUE(cp::PresentInvoice(v).zcashNote);
  v.status = "confirming";
  UR_EXPECT_FALSE(cp::PresentInvoice(v).zcashNote);
}

// TAO has no payment link (mmm/BTCPAY.md §17.6): the SDK keeps no URI and its
// qr text is the address alone. The QR holds the address, with the note saying
// so; nothing opens in a wallet; the invoice says to send exactly this amount
// to this address, Copy amount and Copy address, with the Bittensor network's
// warning.
UR_TEST(CryptoPay_TaoIsPaidByHand) {
  cp::InvoiceView v = OpenXmr();
  v.asset = "tao";
  v.ticker = "TAO";
  v.amount = "0.123456";
  v.address = "5" + std::string(47, 'T');
  v.uri.clear();
  v.uriChecked = false;
  v.qrText = v.address;
  v.noPaymentLink = true;  // urnet::cryptoPaymentUriScheme("tao") is ""
  v.wallets = {"btcli", "Talisman", "Nova", "SubWallet", "Polkadot.js", "Ledger", "Tangem"};
  v.lines.networkLine = {"crypto_network_tao", "Bittensor network"};
  v.lines.networkWarning = {"crypto_invoice_tao_network_only",
                            "Send only TAO on the Bittensor network to this address. TAO sent on any "
                            "other network won't be credited."};
  v.lines.noPaymentLinkNote = {"crypto_invoice_tao_no_payment_link",
                               "TAO has no payment link, so this QR code holds only the address. Enter "
                               "the exact amount in your wallet."};
  cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showQr && p.qrText == v.address);
  UR_EXPECT_TRUE(p.noPaymentLinkNote == v.lines.noPaymentLinkNote);
  UR_EXPECT_FALSE(p.showOpenWallet);
  UR_EXPECT_TRUE(p.noPaymentLink && p.showByHandLine);
  UR_EXPECT_TRUE(p.showAmount && p.amountText == "0.123456 TAO");
  UR_EXPECT_TRUE(p.showAddress && p.showNetworkWarning);
  UR_EXPECT_TRUE(p.networkWarning.key == "crypto_invoice_tao_network_only");
  UR_EXPECT_FALSE(p.showMemo || p.zcashNote);
  // the one coin the SDK names wallets for, its names joined untranslated
  UR_EXPECT_TRUE(p.showCountdown && p.showWallets);
  UR_EXPECT_TRUE(p.walletsText == "btcli, Talisman, Nova, SubWallet, Polkadot.js, Ledger, Tangem");
  // the QR holds the address or nothing
  v.qrText = "tao:" + v.address;
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr);
  UR_EXPECT_TRUE(p.noPaymentLinkNote.key.empty());
  UR_EXPECT_TRUE(p.showAmount && p.showAddress && p.showByHandLine);
  v.qrText.clear();
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr);
  UR_EXPECT_TRUE(p.showAmount && p.showAddress);
  // only a coin the SDK says has no payment link draws its bare address
  v.qrText = v.address;
  v.noPaymentLink = false;
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr || p.showByHandLine || !p.noPaymentLinkNote.key.empty());
  v.noPaymentLink = true;
  // a top-up: the address and its warning for the rest, never the QR or the
  // full amount
  v.status = "seen";
  v.received = "0.12";
  v.remaining = "0.003456";
  p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showAddress && p.showNetworkWarning);
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showByHandLine);
  UR_EXPECT_TRUE(p.remainingText == "0.003456 TAO");
  // expired: nothing to send
  v.status = "pending";
  v.secondsLeft = 0;
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showByHandLine || !p.noPaymentLinkNote.key.empty());
  // nor the wallets to send it with: the line shows only while there is
  // something to send (payable, or a top-up), so not once the quote expired,
  // while confirming, in review or before the first status, whatever the SDK
  // names
  UR_EXPECT_FALSE(p.showWallets);
  v.secondsLeft = 1799;
  for (const char* status : {"confirming", "review", ""}) {
    v.status = status;
    UR_EXPECT_TRUE_MSG(status, !cp::PresentInvoice(v).showWallets);
  }
}

// Bitcoin, ETH and native SOL: their links' QR and Open in wallet as Monero's,
// and each network's warning with the address. No wallets line: the SDK names
// TAO's wallets alone (the owner, 2026-11-11), so these name none. No memo:
// the server sends one for USDC alone, SOL included in the "".
UR_TEST(CryptoPay_TheNewCoinsLinksAndWarnings) {
  struct Linked {
    const char* asset;
    const char* ticker;
    std::string uri;
    const char* warning;
  };
  for (const Linked& c : {
           Linked{"btc", "BTC", "bitcoin:bc1qsample?amount=0.00061234", "crypto_invoice_bitcoin_network_only"},
           Linked{"eth", "ETH", "ethereum:0xsample@1?value=12000000000000000", "crypto_invoice_eth_network_only"},
           Linked{"sol", "SOL", "solana:Ssample?amount=0.251234", "crypto_invoice_sol_network_only"},
       }) {
    cp::InvoiceView v = OpenXmr();
    v.asset = c.asset;
    v.ticker = c.ticker;
    v.uri = c.uri;
    v.qrText = c.uri;
    v.wallets.clear();  // urnet::cryptoWalletSuggestions: none for this coin
    v.lines.networkWarning = {c.warning, "Send only this coin on its network."};
    const cp::InvoicePresentation p = cp::PresentInvoice(v);
    UR_EXPECT_TRUE_MSG(c.asset, p.showQr && p.qrText == c.uri && p.showOpenWallet);
    UR_EXPECT_TRUE_MSG(c.asset, !p.noPaymentLink && !p.showByHandLine && p.noPaymentLinkNote.key.empty());
    UR_EXPECT_TRUE_MSG(c.asset, p.showNetworkWarning && p.networkWarning.key == c.warning);
    UR_EXPECT_TRUE_MSG(c.asset, !p.showMemo && !p.zcashNote);
    // a coin the SDK lists no wallets for has no such line, never an empty one
    UR_EXPECT_TRUE_MSG(c.asset, !p.showWallets && p.walletsText.empty());
  }
}

// Bitcoin's confirmation grace (mmm/BTCPAY.md §16.8): the server credits a
// Bitcoin payment sent within the quote at its price while it is mined within
// 3 hours of the expiry. While the quote can be paid, the coin's line saying
// so shows under the countdown, and the rest is a payable quote's. Only with
// the countdown, and no other coin has the line.
UR_TEST(CryptoPay_BitcoinsConfirmationLineShowsWithTheCountdown) {
  cp::InvoiceView v = OpenBtc();
  cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showCountdown && p.countdownText == "29:59");
  UR_EXPECT_TRUE(p.showConfirmationNote);
  UR_EXPECT_TRUE(p.confirmationNote == v.lines.confirmationNote);
  UR_EXPECT_TRUE(p.showQr && p.qrText == v.uri && p.showOpenWallet);
  UR_EXPECT_TRUE(p.showAmount && p.amountText == "0.00061234 BTC");
  UR_EXPECT_TRUE(p.showAddress && p.showNetworkWarning);
  UR_EXPECT_TRUE(p.showRefresh && p.refreshEnabled);
  UR_EXPECT_FALSE(p.expired || p.awaitingConfirmation || p.showAwaitingConfirmationNote);
  UR_EXPECT_TRUE_MSG(Shown(p), Shown(p) == "qr open_wallet amount address warning countdown refresh "
                                           "confirmation_note steps(pending=current seen=upcoming "
                                           "confirming=upcoming 0/1 paid=upcoming) pay_another_way");
  // a re-quote in flight: the countdown, and its line, stay
  v.refreshing = true;
  p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showCountdown && p.showConfirmationNote && p.showRefresh && !p.refreshEnabled);
  // only with the countdown: not for a top-up, while confirming, in review,
  // once paid, before the first status or once the server says expired
  for (const char* status : {"seen", "confirming", "review", "paid", "", "expired"}) {
    cp::InvoiceView other = OpenBtc();
    other.status = status;
    const cp::InvoicePresentation q = cp::PresentInvoice(other);
    UR_EXPECT_TRUE_MSG(status, !q.showCountdown && !q.showConfirmationNote);
  }
  // nor once the countdown ran out with the grace over (the SDK no longer
  // awaits): the expired line and Refresh quote, as before the grace
  v = OpenBtc();
  v.secondsLeft = 0;
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showConfirmationNote || p.awaitingConfirmation || p.showAwaitingConfirmationNote);
  UR_EXPECT_TRUE_MSG(Shown(p), Shown(p) == "expired refresh pay_another_way");
  // every other coin has neither line (the SDK's lines for it): its payable
  // quote reads as it did
  UR_EXPECT_TRUE(Shown(cp::PresentInvoice(OpenXmr())) ==
                 "qr open_wallet amount address countdown refresh steps(pending=current "
                 "seen=upcoming confirming=upcoming 0/1 paid=upcoming) pay_another_way");
  UR_EXPECT_TRUE(cp::PresentInvoice(OpenXmr()).confirmationNote.key.empty());
}

// Through Bitcoin's confirmation grace (mmm/BTCPAY.md §16.8): the countdown ran
// out with nothing received, but the server sees a Bitcoin payment only once it
// is mined, so one sent in time may still be on its way, and it is credited at
// the quoted price. The SDK says so (AwaitingConfirmation; the invoice is still
// pending). Not the expired line and no Refresh quote, which the server refuses
// then: the coin's awaiting line in their place. Nothing to pay with, as once
// expired; the waiting steps and Pay another way, as while pending.
UR_TEST(CryptoPay_BitcoinsGraceAwaitsAPaymentSentInTime) {
  cp::InvoiceView v = OpenBtc();
  v.secondsLeft = 0;
  v.awaitingConfirmation = true;
  cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.awaitingConfirmation);
  UR_EXPECT_FALSE(p.expired);
  UR_EXPECT_FALSE(p.showRefresh || p.refreshEnabled);
  UR_EXPECT_TRUE(p.showAwaitingConfirmationNote);
  UR_EXPECT_TRUE(p.awaitingConfirmationNote == v.lines.awaitingConfirmationNote);
  UR_EXPECT_FALSE(p.showQr || p.showOpenWallet || p.showAmount || p.showAddress ||
                  p.showNetworkWarning || p.showMemo || p.showWallets);
  UR_EXPECT_TRUE(p.qrText.empty());
  UR_EXPECT_FALSE(p.showCountdown || p.showConfirmationNote);
  UR_EXPECT_TRUE(Kinds(p.steps) == "pending=current seen=upcoming confirming=upcoming 0/1 paid=upcoming");
  UR_EXPECT_TRUE(p.showPayAnotherWay);
  UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::None);
  UR_EXPECT_TRUE_MSG(Shown(p), Shown(p) == "awaiting awaiting_note steps(pending=current "
                                           "seen=upcoming confirming=upcoming 0/1 paid=upcoming) "
                                           "pay_another_way");
  // still a payment going on: Account's "Payment in progress" opens it again
  UR_EXPECT_TRUE(cp::InvoiceInProgress(v));
  // a re-quote already in flight when the quote ran out changes none of it
  v.refreshing = true;
  UR_EXPECT_TRUE(Shown(cp::PresentInvoice(v)) == Shown(p));
  v.refreshing = false;

  // the payment is mined in the grace: the invoice goes on as any does
  v.status = "confirming";
  v.awaitingConfirmation = false;  // the SDK's flag holds only while pending
  v.steps = {MakeStep("pending", "done"), MakeStep("seen", "done"), MakeStep("confirming", "current", 0, 1),
             MakeStep("paid", "upcoming")};
  p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE_MSG(Shown(p), Shown(p) == "steps(pending=done seen=done confirming=current 0/1 "
                                           "paid=upcoming)");

  // the grace ends with nothing mined: the SDK stops awaiting, and the server
  // then says expired. The expired line and Refresh quote, as before.
  v = OpenBtc();
  v.secondsLeft = 0;
  UR_EXPECT_TRUE(Shown(cp::PresentInvoice(v)) == "expired refresh pay_another_way");
  v.status = "expired";
  UR_EXPECT_TRUE(Shown(cp::PresentInvoice(v)) == "expired refresh pay_another_way");

  // The SDK's flag counts only for an open invoice still pending: any other
  // shows exactly what it shows without it.
  for (const char* status : {"expired", "seen", "confirming", "review", "paid", "unknown", ""}) {
    cp::InvoiceView flagged = OpenBtc();
    flagged.secondsLeft = 0;
    flagged.status = status;
    flagged.awaitingConfirmation = true;
    cp::InvoiceView plain = flagged;
    plain.awaitingConfirmation = false;
    UR_EXPECT_TRUE_MSG(status, Shown(cp::PresentInvoice(flagged)) == Shown(cp::PresentInvoice(plain)));
  }
  for (const char* phase : {"starting", "failed", "none"}) {
    cp::InvoiceView flagged = OpenBtc();
    flagged.phase = phase;
    flagged.secondsLeft = 0;
    flagged.awaitingConfirmation = true;
    cp::InvoiceView plain = flagged;
    plain.awaitingConfirmation = false;
    UR_EXPECT_TRUE_MSG(phase, Shown(cp::PresentInvoice(flagged)) == Shown(cp::PresentInvoice(plain)));
  }

  // awaiting with no line for the coin: still no expired line and no Refresh
  // quote, which the server would refuse; nothing stands in their place
  v = OpenBtc();
  v.secondsLeft = 0;
  v.awaitingConfirmation = true;
  v.lines.awaitingConfirmationNote = {};
  p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.awaitingConfirmation);
  UR_EXPECT_FALSE(p.expired || p.showRefresh || p.showAwaitingConfirmationNote);
  UR_EXPECT_TRUE(p.showPayAnotherWay);
}

// The marks' files (BrandIcons.cpp CoinMark): an icon key names an installed
// file and nothing else, and SvgPathData reads one plain path out of it.
UR_TEST(CryptoPay_AMarkIsOnePlainPath) {
  for (const char* key : {"coin_tao", "coin_btc", "coin_eth", "coin_sol"}) {
    UR_EXPECT_TRUE_MSG(key, cp::IsMarkKey(key));
  }
  for (const char* key : {"", "../coin_tao", "coin_tao.svg", "Coin_Tao", "coin tao", "coins/tao"}) {
    UR_EXPECT_FALSE(cp::IsMarkKey(key));
  }
  const std::string svg =
      "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\">\n"
      "<!-- a comment that names <path d=\"M9 9Z\"/> -->\n"
      "<path fill=\"currentColor\" d=\"M14.38 18.415V8.577C14.38 6.119 12.351 4.116 9.893 4.116Z\"/>\n"
      "</svg>\n";
  UR_EXPECT_TRUE(cp::SvgPathData(svg) == "M14.38 18.415V8.577C14.38 6.119 12.351 4.116 9.893 4.116Z");
  UR_EXPECT_TRUE(cp::SvgPathData("<svg><path d=\"M0 0Z\"/><path d=\"M1 1Z\"/></svg>").empty());
  UR_EXPECT_TRUE(cp::SvgPathData("<svg></svg>").empty());
  UR_EXPECT_TRUE(cp::SvgPathData("<svg><path fill=\"x\"/></svg>").empty());
  UR_EXPECT_TRUE(cp::SvgPathData("<svg><path d=\"M0 0'/><text/>\"/></svg>").empty());
  UR_EXPECT_TRUE(cp::SvgPathData("<svg><path d=\"M0 0&amp;Z\"/></svg>").empty());
  UR_EXPECT_TRUE(cp::SvgPathData("<svg><path d=\"M0 0Z").empty());
  UR_EXPECT_TRUE(cp::SvgPathData("<!-- <path d=\"M0 0Z\"/>").empty());
  UR_EXPECT_TRUE(cp::SvgPathData("<svg><pathway/><path\nd=\"M0 0Z\"/></svg>") == "M0 0Z");
  UR_EXPECT_EQ(24.0, cp::kMarkViewBox);
}

// The four marks meson installs are each one plain path on the 24 x 24 box,
// filled nonzero, that SvgPathData reads.
UR_TEST(CryptoPay_TheInstalledMarksReadAsOnePath) {
  for (const char* key : {"coin_tao", "coin_btc", "coin_eth", "coin_sol"}) {
    const std::string svg = ReadAsset(std::string(key) + ".svg");
    UR_EXPECT_TRUE_MSG(key, !svg.empty());
    UR_EXPECT_TRUE_MSG(key, !cp::SvgPathData(svg).empty());
    UR_EXPECT_TRUE_MSG(key, svg.find("viewBox=\"0 0 24 24\"") != std::string::npos);
    UR_EXPECT_TRUE_MSG(key, svg.find("evenodd") == std::string::npos);
  }
}

// A resumed invoice before its first status poll: money may already be on its
// way, so nothing offers to pay, re-quote or walk away from it until the
// server answers (CONTRACT §6.2.1). The SDK lists no steps before the first
// status, so none stand in meanwhile.
UR_TEST(CryptoPay_AResumedInvoiceWaitsForItsStatus) {
  cp::InvoiceView v = OpenXmr();
  v.status = "";
  v.steps.clear();  // the SDK's steps for an unpolled invoice: none
  const cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showAddress || p.showMemo || p.showCountdown ||
                  p.showWallets || p.expired);
  UR_EXPECT_FALSE(p.showRefresh);
  UR_EXPECT_FALSE(p.showPayAnotherWay);
  UR_EXPECT_TRUE(p.steps.empty());
  // its quote ran out while the app was closed: still nothing until the
  // server says whether anything arrived
  v.secondsLeft = 0;
  const cp::InvoicePresentation stale = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(stale.expired || stale.showQr || stale.showAmount || stale.showRefresh ||
                  stale.showPayAnotherWay);
  // the first answer: nothing arrived and the quote is gone
  v.status = "expired";
  const cp::InvoicePresentation answered = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(answered.expired && answered.showRefresh && answered.showPayAnotherWay);
  UR_EXPECT_FALSE(answered.showQr || answered.showAmount);
}

// No invoice, or one still starting: nothing to show yet.
UR_TEST(CryptoPay_NothingToShowBeforeTheQuote) {
  cp::InvoiceView v;
  v.phase = "starting";
  v.asset = "xmr";
  const cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showQr || p.showAmount || p.showAddress || p.showCountdown || p.showRefresh ||
                  p.expired || p.review || p.showWallets || p.showPayAnotherWay);
  UR_EXPECT_TRUE(p.steps.empty());
  UR_EXPECT_TRUE(p.notice == cp::InvoiceNotice::None);
}

// The same text; on a mismatch both are printed, as UR_EXPECT_EQ prints numbers.
static bool SameText(const std::string& expected, const std::string& actual) {
  if (expected == actual) return true;
  std::fprintf(stderr, "expected [%s]\n     got [%s]\n", expected.c_str(), actual.c_str());
  return false;
}

// The refund code (ur.io's RefundCode.jsx): shown from the moment the invoice
// exists, in every state while it is open, and once paid while the state
// carries it; never while starting or failed, for an invoice the server no
// longer knows, or for one made without a code.
UR_TEST(CryptoPay_TheRefundCodeShowsWhileOpenAndOncePaid) {
  const std::string code = "REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G";
  cp::InvoiceView v = OpenXmr();
  v.refundCode = code;
  cp::InvoicePresentation p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showRefundCode);
  UR_EXPECT_TRUE(SameText(code, p.refundCode));
  UR_EXPECT_TRUE(cp::RefundCodeShown(v));
  // in every state while open: expired, seen, confirming, in review, and
  // through Bitcoin's grace
  for (const char* status : {"expired", "seen", "confirming", "review", ""}) {
    v = OpenXmr();
    v.refundCode = code;
    v.status = status;
    if (std::string(status) == "expired") v.secondsLeft = 0;
    UR_EXPECT_TRUE_MSG(status, cp::PresentInvoice(v).showRefundCode);
  }
  v = OpenBtc();
  v.refundCode = code;
  v.secondsLeft = 0;
  v.awaitingConfirmation = true;
  UR_EXPECT_TRUE(cp::PresentInvoice(v).showRefundCode);
  // once paid, while the state still carries it
  v = OpenXmr();
  v.refundCode = code;
  v.phase = "paid";
  v.status = "paid";
  p = cp::PresentInvoice(v);
  UR_EXPECT_TRUE(p.showRefundCode);
  UR_EXPECT_TRUE(SameText(code, p.refundCode));
  // trimmed, as it is shown and copied
  v = OpenXmr();
  v.refundCode = "  " + code + "\n";
  UR_EXPECT_TRUE(SameText(code, cp::PresentInvoice(v).refundCode));

  // never for an invoice the server no longer knows
  v = OpenXmr();
  v.refundCode = code;
  v.status = "unknown";
  p = cp::PresentInvoice(v);
  UR_EXPECT_FALSE(p.showRefundCode);
  UR_EXPECT_TRUE(p.refundCode.empty());
  // nor while starting or failed, nor with no invoice
  for (const char* phase : {"starting", "failed", "none", ""}) {
    v = OpenXmr();
    v.refundCode = code;
    v.phase = phase;
    v.status = "";
    UR_EXPECT_TRUE_MSG(phase, !cp::PresentInvoice(v).showRefundCode);
  }
  // nor for an invoice made without one (an older start, or an open invoice
  // the server handed out again), open or paid
  v = OpenXmr();
  UR_EXPECT_FALSE(cp::PresentInvoice(v).showRefundCode);
  v.refundCode = "   ";
  UR_EXPECT_FALSE(cp::PresentInvoice(v).showRefundCode);
  v.phase = "paid";
  v.status = "paid";
  v.refundCode = "";
  UR_EXPECT_FALSE(cp::PresentInvoice(v).showRefundCode);
}

// What the success after a paid invoice keeps: the paid invoice's code, read
// as it turns paid; nothing before it is paid, for one the server no longer
// knows, or for a paid invoice without a code, whose success looks as before.
UR_TEST(CryptoPay_ThePaidSuccessKeepsTheRefundCode) {
  const std::string code = "REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G";
  cp::InvoiceView v = OpenXmr();
  v.refundCode = code;
  // open: not paid yet
  UR_EXPECT_TRUE(cp::PaidRefundCode(v).empty());
  v.status = "paid";  // credited, whatever phase the state reached
  UR_EXPECT_TRUE(SameText(code, cp::PaidRefundCode(v)));
  v.phase = "paid";
  UR_EXPECT_TRUE(SameText(code, cp::PaidRefundCode(v)));
  v.refundCode = " " + code + " ";
  UR_EXPECT_TRUE(SameText(code, cp::PaidRefundCode(v)));
  v.refundCode = "";
  UR_EXPECT_TRUE(cp::PaidRefundCode(v).empty());
  v = OpenXmr();
  v.refundCode = code;
  v.phase = "paid";
  v.status = "unknown";
  UR_EXPECT_TRUE(cp::PaidRefundCode(v).empty());
  v.phase = "failed";
  v.status = "";
  UR_EXPECT_TRUE(cp::PaidRefundCode(v).empty());
}

// A paid invoice is delivered once: the first surface that claims it reports
// it; an invoice with no id is never remembered.
UR_TEST(CryptoPay_APaidInvoiceIsDeliveredOnce) {
  cp::PaidDeliveries deliveries;
  const std::string id = "0b6f0000-0000-4000-8000-000000000001";
  UR_EXPECT_FALSE(deliveries.Claimed(id));
  UR_EXPECT_TRUE(deliveries.Claim(id));
  UR_EXPECT_TRUE(deliveries.Claimed(id));
  UR_EXPECT_FALSE(deliveries.Claim(id));
  UR_EXPECT_FALSE(deliveries.Claim(id));
  // another invoice is its own
  UR_EXPECT_TRUE(deliveries.Claim("0b6f0000-0000-4000-8000-000000000002"));
  UR_EXPECT_TRUE(deliveries.Claimed(id));
  // no id: every claim is a first one, as before
  UR_EXPECT_TRUE(deliveries.Claim(""));
  UR_EXPECT_TRUE(deliveries.Claim(""));
  UR_EXPECT_FALSE(deliveries.Claimed(""));
}

// A paid invoice no sheet delivered opens the main window's sheet on its
// success with the code; one a sheet delivered, one without a code, one not
// paid, or one the server no longer knows opens nothing.
UR_TEST(CryptoPay_APaidInvoiceNoSheetTookOpensItsSuccess) {
  const std::string code = "REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G";
  cp::InvoiceView v = OpenXmr();
  v.refundCode = code;
  v.phase = "paid";
  v.status = "paid";
  UR_EXPECT_TRUE(cp::PaidFollowUpDue(v, false));
  // a sheet delivered it already
  UR_EXPECT_FALSE(cp::PaidFollowUpDue(v, true));
  // credited, whatever phase the state reached
  v.phase = "open";
  UR_EXPECT_TRUE(cp::PaidFollowUpDue(v, false));
  // a paid invoice without a code behaves as before: nothing opens
  v.refundCode = "";
  UR_EXPECT_FALSE(cp::PaidFollowUpDue(v, false));
  // not paid yet
  v = OpenXmr();
  v.refundCode = code;
  for (const char* status : {"pending", "seen", "confirming", "review", "expired", ""}) {
    v.status = status;
    UR_EXPECT_TRUE_MSG(status, !cp::PaidFollowUpDue(v, false));
  }
  // the server no longer knows it, or it has no id to deliver once
  v.phase = "paid";
  v.status = "unknown";
  UR_EXPECT_FALSE(cp::PaidFollowUpDue(v, false));
  v.status = "paid";
  v.intentId = "";
  UR_EXPECT_FALSE(cp::PaidFollowUpDue(v, false));

  // exactly once, either way round: the sheet showing the invoice claims it
  // first and the follow-up finds it delivered; or the follow-up delivers it
  // and a later claim of the same invoice reports nothing
  v = OpenXmr();
  v.refundCode = code;
  v.phase = "paid";
  v.status = "paid";
  cp::PaidDeliveries shownInTheSheet;
  UR_EXPECT_TRUE(shownInTheSheet.Claim(v.intentId));
  UR_EXPECT_FALSE(cp::PaidFollowUpDue(v, shownInTheSheet.Claimed(v.intentId)));
  cp::PaidDeliveries noSheet;
  UR_EXPECT_TRUE(cp::PaidFollowUpDue(v, noSheet.Claimed(v.intentId)));
  UR_EXPECT_TRUE(noSheet.Claim(v.intentId));
  UR_EXPECT_FALSE(noSheet.Claim(v.intentId));
  UR_EXPECT_FALSE(cp::PaidFollowUpDue(v, noSheet.Claimed(v.intentId)));
}

// The Pro celebration waits while the buyer has a paid coin invoice's refund
// code in front of them: a success view showing one; a credited invoice with
// one that no success has shown yet; one confirming, whose credit may reach
// the balance first. Nothing holds it without a code, or for an invoice
// nothing was sent to.
UR_TEST(CryptoPay_TheCelebrationWaitsForTheRefundCode) {
  const std::string code = "REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G";
  cp::InvoiceView none;
  none.phase = "none";
  // a success view shows a code, whatever the invoice is now
  UR_EXPECT_TRUE(cp::CelebrationHeld(1, none, false));
  UR_EXPECT_TRUE(cp::CelebrationHeld(2, none, true));
  UR_EXPECT_FALSE(cp::CelebrationHeld(0, none, false));

  cp::InvoiceView v = OpenXmr();
  v.refundCode = code;
  v.phase = "paid";
  v.status = "paid";
  // credited, and its success is about to show
  UR_EXPECT_TRUE(cp::CelebrationHeld(0, v, false));
  // delivered, and its success closed
  UR_EXPECT_FALSE(cp::CelebrationHeld(0, v, true));
  // confirming: its credit may reach the balance before its status says paid
  v = OpenXmr();
  v.refundCode = code;
  v.status = "confirming";
  UR_EXPECT_TRUE(cp::CelebrationHeld(0, v, false));
  // nothing sent, part sent, in review or the server no longer knows it
  for (const char* status : {"pending", "expired", "seen", "review", "unknown", ""}) {
    v.status = status;
    UR_EXPECT_TRUE_MSG(status, !cp::CelebrationHeld(0, v, false));
  }
  // starting or failed
  v.status = "";
  v.phase = "starting";
  UR_EXPECT_FALSE(cp::CelebrationHeld(0, v, false));
  v.phase = "failed";
  UR_EXPECT_FALSE(cp::CelebrationHeld(0, v, false));
  // without a code nothing changes: credited or confirming, it plays at once
  v = OpenXmr();
  v.phase = "paid";
  v.status = "paid";
  UR_EXPECT_FALSE(cp::CelebrationHeld(0, v, false));
  v.phase = "open";
  v.status = "confirming";
  UR_EXPECT_FALSE(cp::CelebrationHeld(0, v, false));
  // no id to deliver once
  v.refundCode = code;
  v.intentId = "";
  UR_EXPECT_FALSE(cp::CelebrationHeld(0, v, false));
}

// The window's held celebration: it plays at once when nothing holds it;
// held, it plays at the first change after which nothing does, once; a
// session that ended since it was held (a sign-out) drops it unplayed, and so
// does the window's signed-out state.
UR_TEST(CryptoPay_AHeldCelebrationPlaysWhenTheCodeIsClosed) {
  cp::HeldCelebration hold;
  UR_EXPECT_TRUE(hold.Celebrate(false, 1));
  UR_EXPECT_FALSE(hold.held);
  UR_EXPECT_FALSE(hold.Play(false, 1));

  UR_EXPECT_FALSE(hold.Celebrate(true, 1));
  UR_EXPECT_TRUE(hold.held);
  // still held: the success with the code is up
  UR_EXPECT_FALSE(hold.Play(true, 1));
  UR_EXPECT_TRUE(hold.held);
  // closed: it plays, once
  UR_EXPECT_TRUE(hold.Play(false, 1));
  UR_EXPECT_FALSE(hold.held);
  UR_EXPECT_FALSE(hold.Play(false, 1));

  // a sign-out ends the session before the window hears of it: dropped
  UR_EXPECT_FALSE(hold.Celebrate(true, 4));
  UR_EXPECT_FALSE(hold.Play(false, 5));
  UR_EXPECT_FALSE(hold.held);
  UR_EXPECT_FALSE(hold.Play(false, 4));
  // the window's signed-out state drops it too
  UR_EXPECT_FALSE(hold.Celebrate(true, 6));
  hold.Drop();
  UR_EXPECT_FALSE(hold.Play(false, 6));

  // the whole way: a coin invoice with a code is credited in the sheet, which
  // claims it and holds the celebration; the balance flips Pro; the buyer
  // closes the success; it plays then, and only then
  const std::string code = "REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G";
  cp::InvoiceView v = OpenXmr();
  v.refundCode = code;
  v.phase = "paid";
  v.status = "paid";
  cp::PaidDeliveries deliveries;
  int successes = 0;
  UR_EXPECT_TRUE(deliveries.Claim(v.intentId));
  ++successes;
  cp::HeldCelebration window;
  UR_EXPECT_FALSE(window.Celebrate(cp::CelebrationHeld(successes, v, deliveries.Claimed(v.intentId)), 1));
  UR_EXPECT_FALSE(window.Play(cp::CelebrationHeld(successes, v, deliveries.Claimed(v.intentId)), 1));
  --successes;
  UR_EXPECT_TRUE(window.Play(cp::CelebrationHeld(successes, v, deliveries.Claimed(v.intentId)), 1));
  // without a code the same payment celebrates at once
  v.refundCode = "";
  cp::HeldCelebration plain;
  UR_EXPECT_TRUE(plain.Celebrate(cp::CelebrationHeld(0, v, true), 1));
}

// Save as a text file: ur.io's file name, and its text byte for byte: the
// code after its label, a blank line, then why to keep it, in the app's
// language.
UR_TEST(CryptoPay_TheRefundCodeFile) {
  UR_EXPECT_TRUE(SameText("URnetwork-refund-code.txt", cp::kRefundCodeFileName));
  const std::string why =
      "Keep it. It's the only way to get a refund: once your payment is final, it isn't linked "
      "to your account.";
  UR_EXPECT_TRUE(SameText(
      "Your refund code: REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G\n\n" + why + "\n",
      cp::RefundCodeFileText("Your refund code", "REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G",
                             why)));
  UR_EXPECT_TRUE(SameText(
      "Your refund code: REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G\n\n"
      "Keep it. It's the only way to get a refund: once your payment is final, it isn't linked "
      "to your account.\n",
      cp::RefundCodeFileText("Your refund code", "REFUND-K7Q4-M2XD-3PLF-Z6WN-5RTB-2HJV-YC4A-QE5G",
                             why)));
  // a translation's label and line, as given
  UR_EXPECT_TRUE(SameText(
      "Dein Rückerstattungscode: REFUND-AAAA\n\nBewahre ihn auf.\n",
      cp::RefundCodeFileText("Dein Rückerstattungscode", "REFUND-AAAA", "Bewahre ihn auf.")));
}

// The controller's directory: one per network server, under the SDK's root.
UR_TEST(CryptoPay_StorageDirIsPerServer) {
  UR_EXPECT_TRUE(cp::StorageDirName("api.bringyour.com") == "api.bringyour.com");
  UR_EXPECT_TRUE(cp::StorageDirName("my.host:8443/x") == "my.host_8443_x");
  UR_EXPECT_TRUE(cp::StorageDirName("") == "default");
  UR_EXPECT_TRUE(cp::StorageDirName("..") == "default");
  UR_EXPECT_TRUE(cp::StorageDirName("../etc") == ".._etc");
  UR_EXPECT_TRUE(cp::StorageDir("/data/urnetwork", "ur.io") == "/data/urnetwork/crypto_invoice/ur.io");
  UR_EXPECT_TRUE(cp::StorageDir("", "ur.io").empty());
}

// The sign-out clears every file the controller wrote, whatever their names,
// and leaves the directory itself (owner-only) for the next sign-in.
UR_TEST(CryptoPay_SignOutWipesTheStorage) {
  namespace fs = std::filesystem;
  const fs::path root = fs::temp_directory_path() / ("urnw-crypto-pay-test-" + std::to_string(::getpid()));
  std::error_code ignored;
  fs::remove_all(root, ignored);
  const std::string dir = cp::StorageDir(root.string(), "ur.io");
  UR_EXPECT_TRUE(cp::EnsureStorageDir(dir));
  const fs::perms perms = fs::status(dir).permissions();
  UR_EXPECT_TRUE((perms & fs::perms::all) == fs::perms::owner_all);
  for (const char* name : {".crypto_invoice", ".payment_method", ".crypto_invoice.tmp-123"}) {
    std::ofstream(fs::path(dir) / name) << "{}";
  }
  fs::create_directories(fs::path(dir) / "kept");
  UR_EXPECT_EQ(size_t{3}, cp::WipeStorage(dir));
  UR_EXPECT_FALSE(fs::exists(fs::path(dir) / ".crypto_invoice"));
  UR_EXPECT_FALSE(fs::exists(fs::path(dir) / ".payment_method"));
  UR_EXPECT_TRUE(fs::is_directory(dir));
  UR_EXPECT_TRUE(fs::is_directory(fs::path(dir) / "kept"));
  UR_EXPECT_EQ(size_t{0}, cp::WipeStorage(dir));
  UR_EXPECT_EQ(size_t{0}, cp::WipeStorage((root / "missing").string()));
  UR_EXPECT_EQ(size_t{0}, cp::WipeStorage(""));
  UR_EXPECT_FALSE(cp::EnsureStorageDir(""));
  fs::remove_all(root, ignored);
}

// A one-time crypto year does not renew, and the Stripe portal never manages it.
// A gift code's year of Pro has its own line (ShowsGiftDoesNotRenew), never the
// crypto one, which asks to pay again.
UR_TEST(CryptoPay_ACryptoStoreDoesNotRenew) {
  UR_EXPECT_TRUE(cp::StoreDoesNotRenew("crypto"));
  for (const char* family : {"stripe", "apple", "google", "gift", "other", ""}) {
    UR_EXPECT_FALSE(cp::StoreDoesNotRenew(family));
  }
}

// The server's URIs encode at level M into a code the canvas draws at whole
// pixels per module, at least 3 of them.
UR_TEST(CryptoPay_PaymentUrisEncodeAtAScannableSize) {
  const std::string xmr = "monero:8" + std::string(94, 'B') +
                          "?tx_amount=0.072387&tx_description=URnetwork%20Pro%20yearly%20(welcome%20offer)";
  const std::string zec = "zcash:u1" + std::string(212, 'q') +
                          "?amount=0.123456&message=URnetwork%20Pro%20yearly%20(welcome%20offer)";
  const std::string usdc =
      "solana:" + std::string(44, 'C') +
      "?amount=40.012345&spl-token=EPjFWdd5AufqSSqeM2qN1xzybapC8G4wEGGkZwyTDt1v&reference=" +
      std::string(44, 'D') + "&label=URnetwork&message=URnetwork%20Pro%20yearly";
  // mmm/BTCPAY.md §17.7: BIP 21, EIP-681, Solana Pay without spl-token, and
  // TAO's address alone (an ss58 address)
  const std::string btc = "bitcoin:bc1q" + std::string(38, 'q') +
                          "?amount=0.00061234&label=URnetwork&message=URnetwork%20Pro%20yearly";
  const std::string eth = "ethereum:0x" + std::string(40, 'a') + "@1?value=12000000000000000";
  const std::string sol = "solana:" + std::string(44, 'S') + "?amount=0.251234&reference=" +
                          std::string(44, 'R') + "&label=URnetwork&message=URnetwork%20Pro%20yearly";
  const std::string tao = "5" + std::string(47, 'T');
  for (const std::string& uri : {xmr, zec, usdc, btc, eth, sol, tao}) {
    const cp::QrModules code = cp::EncodePaymentQr(uri);
    UR_EXPECT_TRUE_MSG(uri, 21 <= code.count && code.count <= 97);  // versions 1..20
    UR_EXPECT_TRUE_MSG(uri, code.dark.size() ==
                                static_cast<size_t>(code.count) * static_cast<size_t>(code.count));
    const int side = cp::QrCanvasSide(code.count);
    UR_EXPECT_TRUE_MSG(uri, cp::kQrMinSide <= side && side <= cp::kQrMaxSide);
    UR_EXPECT_TRUE_MSG(uri, 3 <= cp::QrModulePixels(side, code.count));
    // the finder pattern's corner is dark: a real code, not an empty grid
    UR_EXPECT_TRUE_MSG(uri, code.Dark(0, 0) && code.Dark(code.count - 1, 0));
  }
  UR_EXPECT_EQ(0, cp::EncodePaymentQr("").count);
}

UR_TEST(CryptoPay_QrSizing) {
  UR_EXPECT_EQ(cp::kQrMinSide, cp::QrCanvasSide(0));
  UR_EXPECT_EQ(cp::kQrMinSide, cp::QrCanvasSide(21));  // 29 modules * 4 = 116 -> floor 200
  UR_EXPECT_EQ(260, cp::QrCanvasSide(57));             // 65 * 4
  UR_EXPECT_EQ(cp::kQrMaxSide, cp::QrCanvasSide(97));  // 105 * 4 = 420 -> cap 320
  UR_EXPECT_EQ(4, cp::QrModulePixels(260, 57));
  UR_EXPECT_EQ(3, cp::QrModulePixels(320, 97));
  UR_EXPECT_EQ(0, cp::QrModulePixels(20, 57));
  UR_EXPECT_EQ(0, cp::QrModulePixels(260, 0));
}
