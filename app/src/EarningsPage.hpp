// The Earnings destination — points first.
//
// Points are URnetwork's own system and are always the headline: the points
// earned with their breakdown, and a per-epoch history. The UR protocol is an
// OPT-IN layer on top: once a Bittensor coldkey is attached (signed through the
// ur.io wallet bridge, purpose "connect", verified by POST /sn/wallet) the same
// history rows gain an SN25α column, an Unclaimed tile appears and a claim
// dialog lets the user settle the alpha. Claiming is DIRECT between the SDK on
// this device and the settlement vault contract: the SDK builds, signs (with
// its own gas key) and sends the transaction; no URnetwork API is in the path.
// Nothing is retroactive — alpha accrues from the first epoch after the wallet
// is attached; earlier epochs earned points only. Settlement v2 shows apart
// from those v1 claims: a tile with the coldkey's v2 ledger accounts and its
// own claim dialog, claimed the same direct way from the v2 vault
// (SnLedgerPresentation.hpp). From capture the flag the coldkey holds an
// account in the provider pool and one in the capture the flag pool: each is a
// row of its own, and one claim claims both.
//
// USDC provider payouts ended on 2026-11-12, so there is no Solana payout
// wallet, USDC figure or payout history on this surface (support@ur.io holds
// the old ledger).
//
// Three panes, folded by the window's ApplyBreakpoint:
//   >= 1500  earnings(360) | history(*) | network(380)
//   >=  900  earnings(360) | history(*)
//   <   900  one column: pane A, then the history, on one scroller.
//
// Pane A (earnings): the points headline with its Providing / Referral /
// Reliability breakdown (and the Seeker multiplier, points-only), the protocol
// note with the ur.xyz link, the Unclaimed SN25α tile
// (wallet only) and the Settlement v2 tile under it, then the payout consent
// (signed in: the network's coldkey consent, signed with the Bittensor wallet,
// NetworkConsent.hpp), the Bittensor wallet
// block (connect through the bridge, or
// enter an address manually — validated locally and then against
// /sn/wallet/validate before anything is sent — and still sign it; Disconnect
// wallet, confirmed by an emailed code, while no signed consent holds the
// wallet; a plain line when the network has no payout wallet at all), and the
// Top 200 tile: the projected place from GET /sn/top/me (the Protocol board's
// own place) for a network projected inside the top 200 or claimed, with
// "Claiming opens soon" while binding is closed (ProtocolBoardPresentation.hpp
// TileFor).
//
// Pane B (history): a two-item tab switch over the per-epoch history and the
// leaderboard. The leaderboard is fetched the FIRST time its tab is looked at.
// It has three boards: Protocol (the first and the default, ProtocolBoard.hpp),
// Points and Data.
//
// Pane C (network): the board's own block (the Protocol board's banner,
// own-status card and explainer, which sit on top of its list when pane C is
// folded away; the Points board's block; or the Data board's own ranking and
// the public-leaderboard switch, echo-guarded),
// the reliability window, and under it the extender statistics and the
// provider statistics with the provide mode row and the read-only extender row
// (EXTENDER.md N7, O5, O8). Under the provide mode row, one line says why an
// enabled provider is idle; after the provider plots, under their gate, the
// Demand histogram and "Why?" show the network's provider status for this
// device (support part P008, ProviderStatusPresentation.hpp). Between the two,
// what SN25 counted in its newest settled epoch: this device's data and the
// network's unpaid data provided (feature 14).
//
// Every panel settles on exactly one of Loading / Ready-empty / Failed, and
// every server write AND every server question is gated by CanCallApi(); the
// one affordance allowed to decline silently is address validation while
// typing (the user did not ask for anything).
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include <urnetwork_sdk.hpp>

#include "BittensorKeyHost.hpp"
#include "ClaimRelay.hpp"
#include "DemandChart.hpp"
#include "ExtenderProvidePresentation.hpp"
#include "KeyedFlow.hpp"
#include "LeaderboardIndicator.hpp"
#include "MainLoopSchedule.hpp"
#include "NetworkConsent.hpp"
#include "WalletDisconnectFlow.hpp"
#include "PaneKit.hpp"
#include "ProtocolBoard.hpp"
#include "ProviderStatusPresentation.hpp"
#include "SdkHost.hpp"
#include "SnFleetClaimHost.hpp"
#include "SnLedgerPresentation.hpp"
#include "SnPayoutPresentation.hpp"
#include "TransferChart.hpp"
#include "TransportBar.hpp"
#include "TransportSheet.hpp"
#include "Ui.hpp"

namespace urnw {

// ---- the earnings model -----------------------------------------------------
// Plain mirrors of the SDK earnings surface (EARNINGS_SDK_SPEC.md), so the
// page renders the same rows whether they come from the SDK bindings or from
// the preview sample.

struct SnWalletInfo {
  std::string coldkeySs58;
  std::string clientId;  // the provider client the wallet is attached to ("" = network)
  int64_t setAtMillis = 0;
};

// What the network's wallets allow, read from the same GET /sn/wallet answer
// as the wallet (sdk SnGetWalletResult.Disconnectable and HasWallet).
struct SnWalletPayout {
  // a wallet connected without a consent, while no signed consent pays the
  // network: Disconnect wallet shows
  bool disconnectable = false;
  // any wallet is attached; without one the earnings can't be paid out
  bool hasWallet = false;
};

struct AccountEpochRow {
  int64_t epoch = 0;
  int64_t startMillis = 0;
  int64_t endMillis = 0;
  double points = 0;
  // rounded down to whole basis points: a share under 0.01% is 0 beside amountRao
  int64_t shareBps = 0;
  // a settlement v2 epoch's amount (1 α = 1e9 rao); 0 for a v1 epoch
  int64_t amountRao = 0;
};

struct SnClaimRow {
  int64_t epoch = 0;
  int64_t shareBps = 0;
  int64_t amountRao = 0;   // 1 α = 1e9 rao
  std::string status;      // open | claimable | claimed | expired | not-finalized
  int64_t claimOpenBlock = 0;
  int64_t expiryBlock = 0;
  std::string txHash;
  std::string message;  // why the epoch is not claimable, when the status alone does not say
};

struct SnGasInfo {
  std::string address;     // 0x… (pays gas only; the secret never leaves the SDK)
  std::string mirrorSs58;  // fund it by sending TAO here
  bool balanceKnown = false;
  double tao = 0;
};

struct SnWalletCheck {
  bool validSyntax = false;
  bool existsOnChain = true;
  bool banned = false;
  std::string message;
};

class BittensorConvertScreen;
class BittensorKeyScreen;
class ClaimAlphaSheet;
class EmojiTagSheet;
class LedgerClaimSheet;
class SnFleetClaimScreen;
class Top200SignSheet;
class WalletDisconnectSheet;

class EarningsPage : public Gtk::Box {
 public:
  explicit EarningsPage(SdkHost& host);
  ~EarningsPage() override;

  // nav-select + auth-change: the independent earnings-pane fetches. Bumps the
  // stale-async epoch first, so every completion armed for the previous
  // load is dropped before it touches a widget. A claim in flight, v1's or
  // v2's, is the session's, not a load's: its answers still land (claim_,
  // ledgerClaim_).
  void Load();

  // The command queue settled: what was held back while it was busy runs.
  void OnCommandsSettled();

  // Sign-out: forgets the own-account facts of the network that left, ends
  // its claims in flight, v1's and v2's (no answer of either counts any more,
  // their watchdogs go and their sheets close), then Loads, whose no-session
  // path empties the boards, the history and the points board. Those facts
  // survive a Load, and the points header and both public switches read them
  // until the next account's answers land.
  void ResetForSignOut();

  // The provide-mode row (the connect page's indicator + label with the
  // current mode) and the providing gate: with providing off the reliability
  // chart hides and the group says so, the same gate and message as the stats
  // widget. Fed from the same live stats the connect page paints.
  // The provider statistics share the gate (EXTENDER.md O8).
  void ApplyProvideState(const LiveStats& stats);
  // the provide mode is changed on the connect page; the row opens it there
  // (and so does the read-only extender row, whose switch lives there too)
  std::function<void()> on_open_provide_settings;

  // The drawer's change feed (SdkHost::DrawerEvent), relayed by MainWindow
  // under the same visibility gate as the connect page's: the throughput tick
  // feeds the provider and extender charts and the provider transport bar, and
  // the extender status repaints the read-only extender row and the running
  // state behind the extender statistics (EXTENDER.md N7, O5, O8).
  void OnHostEvent(DrawerEvent event);
  // The window presenting or hiding to the tray (MainWindow's
  // reconcilePresentation), by ConnectPage::SetPresentationActive's rule that a
  // sheet may not outlive the surface that feeds it: hiding closes the provider
  // transport sheet, and showing re-reads the statistics and the extender row,
  // since every drawer event was dropped while hidden.
  void SetPresentationActive(bool active);

  // The points board's row and stat tile (public: a free helper in the .cpp builds rows).
  struct PointsRowUi {
    int64_t position = 0;  // the row's 1-based place in the whole ranking (no ties)
    std::string networkId;
    std::string displayName;  // empty when anonymous: the row shows "Anonymous"
    std::string emojiTag;     // shows either way
    bool anonymous = false;
    std::string totalPointsText;
    std::string blocksText;
    std::string streakText;
    std::string longestStreakText;
    std::string rankPointsText;
    std::string rankBlocksText;
    std::string rankStreakText;
    bool operator==(const PointsRowUi& o) const {
      return position == o.position && networkId == o.networkId && displayName == o.displayName &&
             emojiTag == o.emojiTag && anonymous == o.anonymous &&
             totalPointsText == o.totalPointsText && blocksText == o.blocksText &&
             streakText == o.streakText && longestStreakText == o.longestStreakText &&
             rankPointsText == o.rankPointsText && rankBlocksText == o.rankBlocksText &&
             rankStreakText == o.rankStreakText;
    }
    bool operator!=(const PointsRowUi& o) const { return !(*this == o); }
  };
  struct PointsStatTile {
    Gtk::Label* value = nullptr;
    Gtk::Label* rank = nullptr;
  };

  // The spec's pane-fold table (window width in dip).
  void ApplyBreakpoint(int widthDip);

  // The window's balance relay (kept for the window's wiring; the page has no
  // upgrade affordance any more — the Account destination owns plans).
  void SetBalanceState(bool isPro, bool guest);

  // The ledger's Leaderboard tab, or History (the sidecar shell's Account list
  // has a row for each).
  void ShowLedgerTab(bool leaderboard);

  // ---- preview harness (--preview-ui) ---------------------------------------
  // Preview mode makes CanCallApi() false everywhere and swaps the loads for
  // ShowPreviewState(), which settles EVERY panel on its real empty state.
  void SetPreviewMode(bool on);
  void ShowPreviewState();
  // --preview-ui=wallet: raise the earnings snackbar at Error severity.
  void ShowPreviewSnackbar();
  // URNETWORK_PREVIEW_SAMPLE=1 (a SECOND gate): obviously-synthetic rows pushed
  // through the SAME Apply* functions. URNETWORK_PREVIEW_WALLET=1 adds the
  // attached-wallet layer (claims, gas key, alpha column, the v2 tile);
  // URNETWORK_PREVIEW_PROTOCOL=<state> opens the Leaderboard on its Protocol
  // board with a sample board in that state (ProtocolBoard::ApplyPreviewSample;
  // "claimed" is the Top 200 tile's claimed state);
  // URNETWORK_PREVIEW_MANUAL=1 opens the manual entry on a "new wallet" verdict;
  // URNETWORK_PREVIEW_GAS=low puts the claim dialog in its needs-gas state;
  // URNETWORK_PREVIEW_CTF=1 adds a capture the flag account beside the v2
  // tile's pool account and the line of a won slot, and
  // URNETWORK_PREVIEW_CTF=unavailable that pool as one that could not be read.
  void ApplyPreviewSample();
  // URNETWORK_PREVIEW_CLAIM=1: open the claim dialog over the sample.
  void ShowPreviewClaimDialog();

  // Earnings › Top 200 › Sign fleet binding (Top200SignSheet). The Top 200
  // block's button opens it with an empty field; the app link
  // urnetwork://top200/sign opens it whatever the block shows, pre-filled with
  // `prefill` (nullopt with `fromLink`: the link's binding did not decode). A
  // link that lands while the sheet is open pre-fills that sheet. Never signs.
  void OpenTop200SignSheet(const std::optional<std::string>& prefill, bool fromLink);

  // Back up first (sign out, account deletion) and the reminder's notification:
  // the Key screen of the signed-in network's key, once Earnings has its flow.
  void OpenBittensorKeyScreen();

  // Signed in, whatever page shows: the network's Top 200 claim starts
  // (SnFleetClaimHost), and runs until the sign-out.
  void SignedIn();
  // The app is in front again: the claim, and an open conversion, look again.
  void AppInFront();
  // The Top 200 screen: the tile, its link and the claim's notification. False
  // when it can't show (signed out, or another sheet is up). It taps nothing.
  bool OpenTop200Screen();

  // ---- window-level routing --------------------------------------------------
  // The window's one-ContentDialog-at-a-time gate.
  std::function<bool()> sheet_open;
  std::function<void(bool open)> on_sheet_open_changed;
  // Fallback snackbar surface for the folds where both pane bars are hidden.
  std::function<void(const Glib::ustring& message, bool error)> on_snackbar;
  // "Report this name" on another network's row of the leaderboard.
  std::function<void(const std::string& networkName)> on_report_name;

 private:
  // Per-panel fetch state. NoSession is LEADERBOARD-ONLY ("we never asked" is
  // not the answer "the board is empty").
  enum class Fetch { Loading, Ready, Failed, NoSession };

  // One non-repeating watchdog + a generation. BeginFlow bumps the generation
  // and arms the timer; on timeout the handler bumps AGAIN (making the give-up
  // final) and runs the timeout action. SettleFlow returns false — the caller
  // must do NOTHING — when its generation was superseded or already timed out.
  struct Flow {
    uint32_t generation = 0;
    sigc::connection timer;
  };
  uint32_t BeginFlow(Flow& flow, int timeoutMs, std::function<void()> onTimeout);
  bool SettleFlow(Flow& flow, uint32_t generation, const char* what);

  // ---- construction ----------------------------------------------------------
  void BuildEarningsPane();
  void BuildLedgerPane();
  void BuildNetworkPane();

  // ---- the Protocol board (apple/LEADERTOP.md) ------------------------------
  // "Claim on Earnings": pane A's Top 200 tile, scrolled to and focused; with
  // the tile hidden, the Top 200 screen.
  void OnProtocolClaim();
  // The Top 200 tile's "See the Protocol leaderboard": the Leaderboard tab on
  // its Protocol board, at the top.
  void ShowProtocolBoard();

  // ---- the points board (android/POINTSLEADERBOARD.md) ----------------------
  // The leaderboard is three boards behind one switch: Protocol (the SN25 top
  // board, first and the default), Points (the all-time points board) and Data
  // (the last-4-payments board, frozen). The Points board is the
  // SDK's PointsLeaderboardViewController rendered as it is: rows, ranks, sort
  // and pages all come from the controller; nothing here sorts, ranks or
  // pages. It is also the one source of the "Show my network name" switch and
  // the emoji tag, on the Points block and the Protocol card, and changes them
  // (owner 2026-12-08: "Fix now, through the SDK"). The controller is opened
  // on the Api the first time a board with the switch shows (Points or
  // Protocol), one per sign-in, and closed at sign-out and with the page.
  void BuildPointsBoard();         // pane B: the switch, the sort chips, the rows
  void BuildPointsNetworkBlock();  // pane C: this network's block
  void OnBoardTabChanged();
  // Opens the controller on the host's Api (or shows why it cannot); safe to
  // call on every look: a controller of the same Api and network is kept.
  void EnsurePointsBoard();
  void ClosePointsBoard();
  // ClosePointsBoard without the redraw: closes the controller and resets the
  // board's state, touching no widget (the destructor's half)
  void ReleasePointsBoard();
  // Mirrors the controller into the page: rows (value-compared, so a no-op
  // event does not re-render the table), sort, loading, end, error, `me`.
  void ReadPointsBoard();
  void RebuildPointsRows(size_t fromIndex = 0);
  std::string OwnPointsName();
  void RenderPointsHeader();
  void RenderPointsFooter();
  void OnPointsSortChanged(const std::string& sort);
  void OnPointsScrolled();
  // ---- the position indicator and the tab reset (mmm/DESIGNSTYLE.md "Long
  // ranked lists"; the math in LeaderboardIndicator.hpp)
  void BuildPointsIndicator();  // the overlay over pane B: track, thumb, the drag label
  void DrawPointsIndicator(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height);
  // the thumb for the current window and scroll position; the track's
  // extent inside the indicator comes back through the out-params
  urnw::leaderboard::Thumb PointsThumb(double& trackTop, double& trackHeight) const;
  void RefreshPointsPosition();  // the first row in view, from the scroller
  void UpdatePointsIndicator();  // visibility, the slider value, a redraw
  // the pane's scrollbar, aside while either board's indicator shows
  void ApplyPaneBScrollPolicy();
  void OnPointsDragBegin(double x, double y, const Glib::RefPtr<Gtk::GestureDrag>& drag);
  void OnPointsDragUpdate(double dy);
  void OnPointsDragEnd(double dy);
  bool OnPointsIndicatorKey(guint keyval);
  void SeekPoints(int64_t rank);  // a rank in the window scrolls there; any other asks the controller
  void ShowPointsDragLabel(int64_t rank);
  void HidePointsDragLabel(bool fade);
  void ScrollPointsToFirstRow();
  void AnchorPointsScroll(double prependedHeight);
  double PointsRowsTop() const;  // where the first row starts in the scrolled content
  void PrependPointsRows(size_t count);
  Gtk::Widget* MakePointsRow(const PointsRowUi& row, const std::string& ownId);
  void ResetBoardList(bool pointsBoard);  // a board tab activated (the active one included)
  void ApplyPointsBoardSample();          // preview rows for the indicator (URNETWORK_PREVIEW_SAMPLE)
  void OnPointsRetry();
  void OnPointsPublicToggled();
  // The "Show my network name" switch flipped, on the Points block or on the
  // Protocol card: one setting (points_leaderboard_public, Q12), changed
  // through the points controller.
  void RequestPointsPublic(bool requested);
  bool PointsSwitchSensitive() const;
  void SetPointsToggle(bool on);
  void OnEditEmoji();
  void SaveEmojiTag(std::string tag, std::function<void(std::string)> done);
  void SettlePointsBoardPreview();

  // ---- loads -----------------------------------------------------------------
  void LoadEarnings();
  // the Bittensor wallet card's read (GET /sn/wallet): the wallet, what it
  // allows, then the subnet layer behind it; a visit and a disconnect read it
  void LoadSnWallet();
  void LoadWalletLayer();  // claims, v2 accounts + gas key: only with an attached wallet
  void LoadGas();          // the gas key and its balance
  void LoadLeaderboard();

  // ---- appliers (one writer per surface) -------------------------------------
  // the sdk's AccountPointsViewController, one per session on the Api:
  // opened by the first load, closed at sign-out
  void OpenAccountPoints();
  void CloseAccountPoints();
  void ApplyPoints(const urnet::AccountPointsSnapshot& snapshot);
  void ApplyEpochs(std::optional<std::vector<AccountEpochRow>> epochs, Fetch state);
  // `payout` is what the same read says the wallets allow; a state other than
  // Ready, or no read (the preview, no session), knows nothing of it
  void ApplySnWallet(std::optional<SnWalletInfo> wallet, Fetch state,
                     std::optional<SnWalletPayout> payout = std::nullopt);
  // `schedule` is the current epoch's, read with the claims (absent when the
  // SDK could not read the coordinator's policy). Absent `claims` keep those
  // the last read listed: a read under way, or one that failed with no answer.
  void ApplyClaims(std::optional<std::vector<SnClaimRow>> claims, int64_t totalClaimableRao,
                   Fetch state, const Glib::ustring& failure = {},
                   std::optional<snpayout::EpochSchedule> schedule = std::nullopt);
  void ApplyGas(std::optional<SnGasInfo> gas);
  // the v2 accounts, and the pools the server could not read just now;
  // `claimConfigured` is whether the chain settings name the v2 vault, read
  // with them
  void ApplyLedger(snledger::Load load, std::vector<snledger::Account> accounts,
                   std::vector<snledger::UnavailablePool> unavailable, bool claimConfigured);
  void ApplyReliability(std::optional<urnet::ReliabilityWindow> window, Fetch state);
  void ApplyRanking(std::optional<urnet::NetworkRanking> ranking, bool ok);
  void ApplyLeaderboard(std::optional<urnet::LeaderboardEarnersList> earners, Fetch state);

  // ---- rebuilders ------------------------------------------------------------
  void RebuildPointsCard();
  // how and when SN payouts happen, under the points (snpayout::PayoutLineFor)
  void RebuildPayoutLine();
  void RebuildUnclaimedTile();
  void RebuildLedgerTile();  // the Settlement v2 tile (snledger::SectionFor)
  void RebuildWalletBlock();
  void RebuildTop200();
  void RebuildHistory();
  void RebuildLeaderboard();
  void RebuildReliabilityCard();

  // ---- the extender and provider statistics (pane C; EXTENDER.md O5, O8) ----
  // One pull per throughput tick, the shape of ConnectPage::PullThroughput: the
  // two point lists, the window, the provider distribution and the provider
  // stats flag. `forced` marks a re-read right after SdkHost opened a new
  // contract view controller, which asks the device for the provider stats
  // flag rather than the controller, which has not sampled yet.
  void PullProviderThroughput(bool forced);
  // Draws the extender status: the read-only row (N7) and the running state
  // of the role, re-applying the sections when it flips.
  void ApplyExtenderProvideState(const std::optional<urnet::ExtenderProvideStatus>& status);
  void DrawExtenderRow(const extender::ProvideRow& row);
  // The O8 rule over its three inputs, applied to the two groups' rows.
  void ApplyStatsSections();
  void OpenProviderTransportSheet();

  // ---- the provider status (support part P008) -------------------------------
  // The line under the provide mode row: the local idle reason merged with the
  // server's reason (providerstatus::StatusLineFor), shown while providing is
  // not never. Every input re-applies it: the live stats, the throughput
  // tick's provider bytes and the controller.
  void ApplyStatusLine();
  // Re-reads the SDK's ProviderStatusViewController (SdkHost::ProviderStatusNow)
  // into the demand chart, "Why?", the line and what SN25 counted.
  void ApplyProviderStatus();
  // What SN25 counted in its newest settled epoch (feature 14) under the demand
  // chart: this device's data and, when SN25 paid nothing for want of a payout
  // wallet, the line that says so; and the network's unpaid data provided
  // (providerstatus::ProvidedViewFor), redrawn only when they change.
  void ApplyProvidedLines();
  // The rows under "Why?", rebuilt only when they change.
  void RebuildWhyRows();
  // "Why?" shows with the plots and a status; its rows while it is expanded.
  void ApplyWhyVisibility();
  void OnWhyToggled();
  void ApplyLedgerMeta();
  void OnLedgerTabChanged();

  // ---- attach a Bittensor wallet ---------------------------------------------
  void OnConnectWithBridge();
  void OnToggleManualEntry();
  void OnChangeWallet();
  void OnWalletAddressChanged();
  void ValidateWalletAddress();
  void ApplyWalletCheck(uint64_t generation, const std::string& address,
                        std::optional<SnWalletCheck> check, const std::string& err);
  void OnConnectManual();
  // Which Bittensor wallet signs on the browser bridge (Talisman or TAO.com
  // through its extension, WalletConnect through the bridge's pairing): `chosen`
  // gets its id; a dismissed chooser chooses nothing. The coldkey connect hands it to
  // StartWalletSignature, the payout consent to its flow.
  // `parent`: the sheet that asks, null for the page itself.
  void ChooseBittensorWallet(std::function<void(const std::string& walletId)> chosen,
                             Gtk::Window* parent = nullptr);
  // The wallet as a signer: `expectedAddress` is the typed address (the wallet
  // must sign with that account) or empty (whichever account the wallet picks).
  void StartWalletSignature(const std::string& walletId, const std::string& expectedAddress);
  // The wallet's step is in the system browser now: the snackbar says where to
  // look.
  void NotifyContinueInBrowser(const std::string& walletId);
  static Glib::ustring ContinueInBrowserText(const std::string& walletId);
  void OnWalletSigned(uint32_t generation, const SdkHost::WalletSignature& signature,
                      const std::string& expectedAddress);
  void SetSnWallet(const std::string& address, const std::string& signature,
                   const std::string& message);
  void ApplyWalletConnectResult(uint32_t generation, bool ok, const std::string& serverError,
                                const std::string& address);
  void FinishConnecting();

  // ---- disconnect the payout wallet (sdk api_sn_wallet_disconnect.go) ---------
  // Disconnect wallet on the connected card, while the wallet read says one
  // can go (SnWalletPayout::disconnectable): the confirmation sheet, then the
  // code the server emails to the account's sign-in addresses. The page makes
  // both calls (20 s each) and answers the sheet; a disconnect closes it,
  // reads the wallet again and says so.
  void OnDisconnectWallet();
  void SendWalletDisconnectCode();
  void DisconnectWallet(const std::string& code);
  // A refusal of either call: no_wallet reads the card again (nothing is left
  // to disconnect), code_expired asks for a new code, and the rest show on
  // the sheet's step in this app's words (AccountCodeText.hpp), else the
  // server's.
  void ApplyWalletDisconnectRefusal(const urnet::SnWalletDisconnectError& refusal);
  void ApplyWalletDisconnectVerdict(const wallet_disconnect::Verdict& verdict,
                                    const std::optional<urnet::SnWalletDisconnectError>& refusal);
  void HoldWalletDisconnect(int64_t ms);

  // ---- the network payout consent (NetworkConsent.hpp) -------------------------
  // The section beside the Settlement v2 tile, drawn from the flow's view only.
  void RebuildConsentSection();
  // Sign with wallet and Change wallet: the shared chooser, then the coldkey.
  void OnConsentAction();
  // The coldkey the consent names, typed and checked (ss58) before the flow
  // starts with it and `walletId`.
  void AskConsentColdkey(const std::string& walletId);
  // The flow's ports: the SDK's consent calls and the wallet. Every answer is
  // marshaled to the main loop, dropped once the page's epoch moved, and given
  // up on by consentStep_'s watchdog (one step is in flight at a time).
  consent::Flow::Ports ConsentPorts();
  // The consent's view changed: the key's flow reads the same status, then the
  // section draws again.
  void OnConsentChanged();

  // ---- the one-tap Bittensor key (BittensorKeyHost; apple BTEASY.md) ---------
  // The flow decides; the payout card, the banner, the wallet card, the payout
  // line, the claim tiles and the Key screen draw what it says.
  // A visit: the signed-in network's flow, read again.
  void VisitKeys();
  // The consent status as the flow takes it, only when it changed.
  void FeedKeyConsent();
  // The earnings as the flow takes them: the epoch and the one reminder.
  void FeedKeyEarnings();
  bool KeyGuest();
  bool Top200Registered();
  // the flow's mirror changed: everything it draws, and the Key screen
  void OnKeysChanged();

  // ---- the one-tap Top 200 spot (SnFleetClaimHost) and Convert to TAO ----------
  // The SDK's controllers decide; the tile, the Top 200 screen and the Convert
  // screen draw what they say.
  // the claim's mirror changed: the tile and the screen
  void OnSpotChanged();
  // What the tile says above its button while the button is the one tap: the
  // snapshot's own texts, read before it.
  struct SpotTile {
    bool tap = false;
    std::string label;
    std::string title;
    std::string body;
    std::string detail;
    std::string warning;
    bool operator==(const SpotTile& other) const {
      return tap == other.tap && label == other.label && title == other.title &&
             body == other.body && detail == other.detail && warning == other.warning;
    }
  };
  SpotTile SpotTileNow() const;
  // The tile's button: the one tap where the snapshot offers it, and the screen
  // either way.
  void OnTop200Claim();
  // Whether a tile that offers or shows a claim is on screen.
  void ApplySpotTileShown();
  // Set up payouts, from the screen: the payout card.
  void ShowPayoutCard();
  void ScrollPaneATo(Gtk::Widget& widget);
  void PlaceEarningsPane(bool oneColumn);
  double LedgerTop() const;
  // The approval of the spot's key by a wallet: the shared chooser, then the
  // consent's own bridge (SdkHost::SignFleetAuthorization). How it goes shows on
  // the screen.
  void OnSpotSignInWallet();
  void StartSpotSignature(const std::string& walletId, const std::string& message,
                          const std::string& address);
  void OnSpotSigned(uint32_t generation, const SdkHost::WalletSignature& signature);
  void SetSpotNote(const Glib::ustring& text, bool failed);
  void OpenConvertScreen();
  void RebuildKeyBanner();
  // The payout card leads Earnings, right under the banner, while the flow
  // says it needs action (ShowsKeyPath); otherwise it keeps its place.
  void PlaceConsentBlock();
  // The key's part of the payout card, from the flow's card and the consent.
  // True when the key's part draws the whole card (the consent's own lines
  // and buttons then hide).
  bool RebuildConsentKeyPart(const consent::View& view);
  // The key on this device in the Bittensor wallet card, while no wallet is
  // read: in place of the connect call.
  bool KeyPanelShows() const;
  // Set up payouts, Save the recovery phrase first and Finish setup: with a
  // consent in force the warning comes first (3c).
  enum class KeyAction { SetUp, SaveFirst, FinishSetup };
  void RequestKeyAction(KeyAction action);
  void RunKeyAction(KeyAction action, bool replaceConfirmed);
  void ShowReplaceWarning(KeyAction action);
  // Change wallet on an active consent, while the flow offers a key: the key
  // first, then the wallets (3b).
  void ShowChangeWalletSheet();
  // Use a wallet I already have: the wallets, with no key part.
  void OnUseWallet();
  // The Key screen follows the flow's screen: shown while it is open.
  void ApplyKeyScreen();

  // ---- claims through URnetwork's relay (ClaimRelay.hpp; flow 4) -------------
  void LoadClaimStatus();
  void ApplyClaimStatus(std::optional<urnet::SnClaimStatusResult> status);
  // the Settlement v2 tile shows for a network with no wallet here while the
  // relay reports something claimable or pending
  bool LedgerTileShowsRelayOnly() const;
  void OnRelayClaimNow();  // Claim now on the tile: the sheet
  void StartClaimNow();    // Claim now on the sheet: the relay is asked
  void ApplyClaimRelaySheet();
  // The least a claim can move, in rao of α, from what the relay said last; 0
  // without an answer or a price: then no row says it waits below the claim
  // minimum.
  int64_t TransferFloorRao() const;
  // A v1 or a v2 claim is in flight (claim_, ledgerClaim_): the gas key sends
  // one claim at a time, so Claim waits for it, on both tiles and sheets.
  bool Claiming() const { return claim_.InFlight() || ledgerClaim_.InFlight(); }

  // ---- capture the flag: the won slots' lines (GET /sn/ctf/client) ---------
  // Every win whose award is not claimed yet, read on every load and after a
  // v2 claim (snledger::WinsAfterClaim): a line each, newest first, naming
  // the role and the country (snledger::WonLinesFor). The answer of read
  // number `read` shows unless a newer read's good answer already does, or a
  // network's answer already does and this one is a client's; it is nullopt
  // for a read that failed or could not be asked, which keeps the lines
  // (snledger::WinsLines).
  void LoadCtfWins();
  void ApplyCtfWins(uint64_t read, std::optional<snledger::WinsAnswer> answer);
  // The schedule's reads go through LoadCtfWins, on the main loop's timers.
  snledger::WinsAfterClaim::Ports WinsAfterClaimPorts();

  // ---- claim -----------------------------------------------------------------
  void OnClaim();
  void OpenClaimSheet(bool allowActions);
  void StartClaim(std::vector<int64_t> epochs);
  // settlement v2: the tile's Claim opens the v2 claim sheet, whose Claim claims
  // every claimable v2 account
  void OnLedgerClaim();
  void StartLedgerClaim();

  // ---- the public-leaderboard switch ----------------------------------------
  void SetRankingToggle(bool on);  // the echo-guarded programmatic write
  void OnLeaderboardPublicToggled();
  void ApplyRankingPublicResult(uint32_t generation, bool ok, bool requested,
                                const std::string& serverError);

  // ---- sheets + links --------------------------------------------------------
  void PresentSheet(const std::shared_ptr<Gtk::Window>& sheet);
  void CloseSheet();
  void OpenLink(const std::string& url);

  // ---- gating + messaging ----------------------------------------------------
  bool CanCallApi();
  void RefuseNoSession();
  void Notify(const Glib::ustring& message, kit::Snackbar::Severity severity);
  void SetStatValue(Gtk::Label* value, const Glib::ustring& key,
                    const Glib::ustring& text, bool loaded);
  void SettleAllEmpty();
  // The provider client this device runs (the daemon's DeviceLocal); "" when no
  // device is bound, which attaches the wallet at the network level.
  std::string ProviderClientId();

  SdkHost& host_;
  std::shared_ptr<uint64_t> epoch_ = std::make_shared<uint64_t>(0);  // stale-async guard
  // the session's: a keyed call's answer (the wallet disconnect and its code,
  // Claim now) is dropped only at a sign-out, never by a load
  std::shared_ptr<uint64_t> keyedEpoch_ = std::make_shared<uint64_t>(0);
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);

  // ---- pane shell ------------------------------------------------------------
  kit::Pane paneA_;  // EARNINGS (360)
  kit::Pane paneB_;  // HISTORY (*)
  kit::Pane paneC_;  // NETWORK (380)
  Gtk::Widget* ruleB_ = nullptr;
  Gtk::Widget* ruleC_ = nullptr;
  int lanes_ = -1;

  // pane A widgets
  Gtk::Label* pointsStatus_ = nullptr;
  Gtk::Box* pointsCard_ = nullptr;
  Gtk::Box* pointsPanel_ = nullptr;
  Gtk::Box* payoutCard_ = nullptr;
  Gtk::Label* payoutText_ = nullptr;
  Gtk::Label* payoutTimes_ = nullptr;
  Gtk::Button* setColdkeyButton_ = nullptr;
  Gtk::Button* payoutClaimButton_ = nullptr;
  Gtk::Box* unclaimedCard_ = nullptr;
  Gtk::Label* unclaimedValue_ = nullptr;
  Gtk::Label* unclaimedStatus_ = nullptr;
  Gtk::Button* claimButton_ = nullptr;
  Gtk::Box* unclaimedDisclaimer_ = nullptr;  // the claim tile's disclaimer (the flow's)
  Gtk::Box* ledgerCard_ = nullptr;  // the Settlement v2 tile
  Gtk::Box* ledgerRows_ = nullptr;
  Gtk::Label* ledgerStatus_ = nullptr;
  Gtk::Box* ledgerRelay_ = nullptr;  // the relay's part (ClaimRelay.hpp)
  Gtk::Button* ledgerClaimButton_ = nullptr;
  Gtk::Box* ledgerDisclaimer_ = nullptr;
  // the backup banner that leads Earnings while the key's phrase isn't saved
  Gtk::Button* keyBanner_ = nullptr;
  // pane A's column, where the payout card moves to lead
  Gtk::Box* paneAContent_ = nullptr;
  // the payout consent section (RebuildConsentSection)
  Gtk::Widget* consentHeader_ = nullptr;
  Gtk::Box* consentCard_ = nullptr;
  Gtk::Label* consentLine_ = nullptr;
  Gtk::Label* consentBody_ = nullptr;
  Gtk::Label* consentNotice_ = nullptr;
  Gtk::Button* consentSignButton_ = nullptr;
  Gtk::Button* consentChangeButton_ = nullptr;
  Gtk::Label* consentChangeNote_ = nullptr;
  // the key's part of the card, drawn again on every change, and its disclaimer
  Gtk::Box* consentKeyBox_ = nullptr;
  Gtk::Box* consentDisclaimer_ = nullptr;
  // the key on this device in the Bittensor wallet card
  Gtk::Box* walletKeyPanel_ = nullptr;
  Gtk::Image* walletKeyIcon_ = nullptr;
  Gtk::Label* walletKeyAddress_ = nullptr;
  Gtk::Label* walletKeyNote_ = nullptr;
  Gtk::Label* walletStatus_ = nullptr;
  Gtk::Box* walletConnectedPanel_ = nullptr;
  Gtk::Label* walletAddressLabel_ = nullptr;
  Gtk::Button* changeWalletButton_ = nullptr;
  Gtk::Button* disconnectWalletButton_ = nullptr;
  Gtk::Box* walletConnectPanel_ = nullptr;
  Gtk::Label* walletConnectNote_ = nullptr;
  // no wallet attached to the network at all (SnWalletPayout::hasWallet)
  Gtk::Label* walletNoPayoutNote_ = nullptr;
  // provide mode row + gate
  Gtk::Label provideModeDot_;
  Gtk::Label* provideModeValue_ = nullptr;
  Gtk::Button* provideModeRow_ = nullptr;
  bool providingEnabled_ = true;
  std::optional<urnet::ReliabilityWindow> lastReliability_;
  Fetch lastReliabilityState_ = Fetch::Loading;
  Gtk::Button* connectBridgeButton_ = nullptr;
  Gtk::Button* manualToggleButton_ = nullptr;
  Gtk::Box* manualPanel_ = nullptr;
  Gtk::Entry* walletAddressBox_ = nullptr;
  Gtk::Label* walletSupportingText_ = nullptr;
  Gtk::Button* connectManualButton_ = nullptr;
  Gtk::Label* connectingStatus_ = nullptr;
  Gtk::Box* top200Card_ = nullptr;
  Gtk::Box* top200Panel_ = nullptr;
  kit::Snackbar walletInfo_;

  // pane B widgets
  Gtk::ToggleButton* historyTab_ = nullptr;
  Gtk::ToggleButton* leaderboardTab_ = nullptr;
  Gtk::Box* historyHost_ = nullptr;
  Gtk::Box* historyPanel_ = nullptr;
  Gtk::Label* historyStatus_ = nullptr;
  Gtk::Box* leaderboardHost_ = nullptr;
  Gtk::Box* leaderboardRows_ = nullptr;
  Gtk::Label* leaderboardStatus_ = nullptr;
  // the points board (pane B)
  Gtk::ToggleButton* protocolBoardTab_ = nullptr;
  Gtk::ToggleButton* dataBoardTab_ = nullptr;
  Gtk::ToggleButton* pointsBoardTab_ = nullptr;
  bool protocolBoardShowing_ = true;  // the Protocol board is the default
  Gtk::Box* leaderboardDataHost_ = nullptr;  // the data board's rows + status
  Gtk::Box* pointsHost_ = nullptr;
  Gtk::ToggleButton* pointsSortTabs_[3] = {nullptr, nullptr, nullptr};  // points, blocks, streak
  Gtk::Box* pointsRows_ = nullptr;
  Gtk::Box* pointsFooter_ = nullptr;
  Gtk::Spinner* pointsFooterSpinner_ = nullptr;
  Gtk::Label* pointsFooterLabel_ = nullptr;
  Gtk::Button* pointsRetryButton_ = nullptr;
  Gtk::Label* pointsBoardStatus_ = nullptr;
  sigc::connection pointsScrollConn_;

  // pane C widgets
  Gtk::Label* netProvidedValue_ = nullptr;
  Gtk::Label* rankValue_ = nullptr;  // the Current Ranking header's meta
  Gtk::Switch* publicToggle_ = nullptr;
  kit::Snackbar leaderboardInfo_;
  // the data board's own-ranking block, hidden while the Points board shows
  std::vector<Gtk::Widget*> dataRankingWidgets_;
  // the points board's block (pane C)
  Gtk::Box* pointsGroup_ = nullptr;
  Gtk::Label* pointsGroupMeta_ = nullptr;
  Gtk::Label* pointsEmojiLabel_ = nullptr;
  Gtk::Label* pointsNameLabel_ = nullptr;
  Gtk::Label* pointsRankedLabel_ = nullptr;
  Gtk::Button* editEmojiButton_ = nullptr;
  PointsStatTile pointsTiles_[3];
  Gtk::Label* pointsLongestLabel_ = nullptr;
  Gtk::Switch* pointsPublicToggle_ = nullptr;
  Gtk::Widget* pointsPrivateHintRow_ = nullptr;
  Gtk::Label* reliabilityStatus_ = nullptr;
  Gtk::Box* reliabilityCard_ = nullptr;
  Gtk::Box* reliabilityPanel_ = nullptr;
  // the extender statistics group (O4, O8): its header and chart row show only
  // with the provider statistics and a running role
  kit::PaneGroupHeader extenderStatsHeader_;
  Gtk::Box* extenderChartRow_ = nullptr;
  TransferChart* extenderChart_ = nullptr;
  // the provider statistics group (O5, O8): the header's meta says
  // providing_disabled while the chart rows are collapsed; the provide mode
  // row and the read-only extender row stay
  kit::PaneGroupHeader providerStatsHeader_;
  Gtk::Button* extenderRow_ = nullptr;
  Gtk::Label* extenderDot_ = nullptr;
  Gtk::Label* extenderState_ = nullptr;
  Gtk::Box* localChartRow_ = nullptr;
  TransferChart* localChart_ = nullptr;
  Gtk::Box* providerTransportRow_ = nullptr;
  TransportBar* providerTransportBar_ = nullptr;
  Gtk::Box* blockedChartRow_ = nullptr;
  TransferChart* blockedChart_ = nullptr;
  // the provider status (P008): the line under the provide mode row with its
  // Change, and after the plots, under their gate, the demand chart and "Why?"
  Gtk::Box* statusLineRow_ = nullptr;
  Gtk::Label* statusLineText_ = nullptr;
  Gtk::Box* demandChartRow_ = nullptr;
  DemandChart* demandChart_ = nullptr;
  // what SN25 counted (feature 14), under the demand chart: this device's line
  // with its not-paid line, and the network's unpaid data provided with its
  // figure and help line; each row hidden while there is nothing to say
  Gtk::Box* providedRow_ = nullptr;
  Gtk::Label* providedText_ = nullptr;
  Gtk::Label* providedNotPaidText_ = nullptr;
  Gtk::Box* unpaidRow_ = nullptr;
  Gtk::Label* unpaidValue_ = nullptr;
  Gtk::Label* unpaidHelpText_ = nullptr;
  Gtk::Button* whyRow_ = nullptr;
  Gtk::Image* whyChevron_ = nullptr;
  Gtk::Box* whyRows_ = nullptr;
  bool whyExpanded_ = false;  // collapsed by default
  std::unique_ptr<TransportSheet> providerTransportSheet_;
  // the reading the extender row last drew, so a push that changes nothing is
  // dropped
  extender::ProvideRow extenderRowDrawn_;
  bool extenderRowApplied_ = false;
  // the rule's inputs beside providingEnabled_, and the sections last applied
  bool extenderRunning_ = false;
  bool hasProviderStats_ = false;
  bool providerDistributionKnown_ = false;
  extender::StatsSections statsSections_;
  bool statsSectionsApplied_ = false;
  // the provider status's inputs: the control mode the row shows, the live
  // provide state, the provider bytes of the throughput window (nullopt while
  // no window has been read) and the controller's last reading, with the view
  // and the "Why?" rows last drawn
  std::string controlMode_;
  int64_t liveProvideMode_ = 0;
  bool providePaused_ = false;
  std::optional<int64_t> recentProviderBytes_;
  providerstatus::Poll providerStatus_;
  providerstatus::StatusView providerStatusView_;
  std::vector<providerstatus::NumberRow> whyRowsDrawn_;
  bool whyRowsApplied_ = false;
  // what SN25 counted as it was last drawn
  providerstatus::ProvidedView providedDrawn_;
  bool providedApplied_ = false;

  // ---- state -----------------------------------------------------------------
  // the account points (owner, 2026-12-08, through the coordinator: account
  // points join the earnings work in the sdk): the sdk's controller reads,
  // sums and keeps them, a failed reload keeping the figures shown; its
  // listener's subscription, a token its posts check (false once closed), and
  // its last snapshot
  std::optional<urnet::AccountPointsViewController> accountPointsVc_;
  std::optional<urnet::Sub> accountPointsSub_;
  std::shared_ptr<bool> accountPointsOpen_;
  urnet::AccountPointsSnapshot points_{};
  std::vector<AccountEpochRow> epochs_;
  Fetch epochsState_ = Fetch::Loading;
  std::optional<SnWalletInfo> wallet_;
  Fetch walletState_ = Fetch::Loading;
  // what the last answered wallet read says the wallets allow; none while it
  // loads, after a failure, and with no session
  std::optional<SnWalletPayout> walletPayout_;
  std::vector<SnClaimRow> claims_;
  // the v1 claims total: unknown until a claims read answers for the wallet
  // (the sdk's SnClaimsTotal), drawn "-", never 0; a failed read keeps it, and
  // its claims (ApplyClaims)
  urnet::SnClaimsTotal claimsTotal_{};
  Fetch claimsState_ = Fetch::Loading;
  Glib::ustring claimsFailure_;
  std::optional<snpayout::EpochSchedule> schedule_;
  std::vector<snledger::Account> ledgerAccounts_;
  // the pools the ledger's answer left out: each an unavailable row, never a zero
  std::vector<snledger::UnavailablePool> ledgerUnavailable_;
  snledger::Load ledgerLoad_ = snledger::Load::Loading;
  bool ledgerConfigured_ = false;  // the chain settings name the v2 vault: v2 Claim shows
  std::optional<SnGasInfo> gas_;
  // the reads of the claims, the accounts and the gas, each kind's numbered as
  // they start: only the newest read's answer counts, so one from before a
  // claim's Done never lands over the Done's (LoadWalletLayer, LoadGas)
  snledger::NewestRead claimsReads_;
  snledger::NewestRead ledgerReads_;
  snledger::NewestRead gasReads_;
  std::optional<urnet::ReliabilityWindow> reliability_;
  Fetch reliabilityState_ = Fetch::Loading;
  urnet::LeaderboardEarnersList leaderboard_;
  Fetch leaderboardState_ = Fetch::Loading;
  int leaderboardCount_ = 0;
  std::string ownNetworkId_;
  bool rankingPublic_ = false;
  // the points board's mirror of its controller
  std::optional<urnet::PointsLeaderboardViewController> pointsVc_;
  std::optional<urnet::Sub> pointsSub_;
  // the Api handle and the network the controller was opened for
  uint64_t pointsVcApi_ = 0;
  std::string pointsVcNetwork_;
  bool pointsBoardShowing_ = false;
  // a look at the points board waits for the commands (EnsurePointsBoard)
  bool pointsBoardOwed_ = false;
  std::vector<PointsRowUi> pointsRowsUi_;
  std::string pointsSort_ = urnet::PointsLeaderboardSortPoints;
  std::string pointsRenderedSort_;
  std::string pointsRenderedOwnId_;  // the own id the rows were drawn with
  size_t pointsRenderedCount_ = 0;   // rows drawn; the next page appends after them
  bool pointsLoading_ = false;
  bool pointsEnd_ = false;
  bool pointsHasLoaded_ = false;  // the first page landed (rows, an empty end, or an error)
  std::string pointsError_;
  int64_t pointsTotalRanked_ = 0;
  int64_t pointsFirstPosition_ = 1;  // the loaded window's first position
  bool pointsHasMoreBefore_ = false;  // rows exist above the window (after a seek)
  int64_t pointsFirstVisible_ = 1;    // the first row in view's position
  // the draggable position indicator: a slider over ranks 1..N floating at
  // the pane's right edge, with the rank and tier beside the thumb while dragging
  Gtk::Overlay* paneBOverlay_ = nullptr;
  Gtk::DrawingArea* pointsIndicator_ = nullptr;
  Gtk::Box* pointsIndicatorLabel_ = nullptr;
  Gtk::Label* pointsIndicatorRank_ = nullptr;
  Gtk::Label* pointsIndicatorTier_ = nullptr;
  bool pointsDragging_ = false;
  double pointsDragStartTop_ = 0;  // the thumb's top when the drag began
  double pointsDragTop_ = 0;       // the thumb's top while dragging
  int64_t pointsDragRank_ = 0;
  uint64_t pointsLabelGen_ = 0;     // cancels a fade the next show overtakes
  bool pointsSeekPending_ = false;  // a seek's window is on its way: scroll to its first row when it lands
  sigc::connection pointsAnchorConn_;
  std::optional<PointsRowUi> pointsMe_;
  // this network's opt-in and tag as the controller's `me` has them, and
  // whether it has answered yet; a change in flight (IsSettingPublic)
  bool pointsPublic_ = false;
  std::string emojiTag_;
  bool pointsMeKnown_ = false;
  bool settingPointsPublic_ = false;
  bool applyingPointsToggle_ = false;  // ECHO GUARD on the opt-in switch

  // in-flight gates
  bool connecting_ = false;      // bridge / set-wallet in flight
  // the wallet the current coldkey connect signs with (its refusal names it)
  bool changingWallet_ = false;  // "Change" opened the connect affordances
  bool manualEntryOpen_ = false;
  bool settingRankingPublic_ = false;
  bool applyingRankingToggle_ = false;  // ECHO GUARD on the public switch
  bool leaderboardRequested_ = false;

  // manual entry validation: the verdict for the address in the box
  std::string checkedAddress_;
  std::optional<SnWalletCheck> check_;
  bool checkInFlight_ = false;
  uint64_t checkGeneration_ = 0;  // bare counter: no timer, no watchdog
  sigc::connection checkDebounce_;

  Flow connectFlow_;   // 330s: the challenge's life, which signing by hand can take all of
  Flow setWalletFlow_; // 20s: POST /sn/wallet
  Flow claimFlow_;     // 6 min an epoch and a minute: the v1 claim, past the SDK's bounds
  Flow ledgerClaimFlow_;  // 3 min + 6 per account: the v2 claim, past the SDK's bounds
  Flow rankingFlow_;   // 20s
  Flow consentStep_;  // the consent's step: the wallet's minutes, 20s for a call
  // the disconnect's code, then the disconnect: keyed calls
  keyed::Flow walletDisconnectFlow_{MainLoopSchedule()};
  wallet_disconnect::Settings walletDisconnectSettings_ = wallet_disconnect::DefaultSettings();
  // the dialog's actions wait (HoldWalletDisconnect)
  bool walletDisconnectHeld_ = false;
  sigc::connection walletDisconnectHoldTimer_;

  // the payout consent (NetworkConsent.hpp); its ports reach host_ and epoch_
  consent::Flow consent_;

  // the one-tap Bittensor key: the flow's host, the consent it was last told,
  // the Key screen while it is open, and the sheet Change wallet opens
  std::unique_ptr<BittensorKeyHost> keys_;
  struct KeyConsentFed {
    consent::Phase phase = consent::Phase::Hidden;
    std::string coldkeySs58;
    int64_t fromEpoch = 0;
    bool operator==(const KeyConsentFed& other) const {
      return phase == other.phase && coldkeySs58 == other.coldkeySs58 &&
             fromEpoch == other.fromEpoch;
    }
  };
  std::optional<KeyConsentFed> keyConsentFed_;
  std::shared_ptr<BittensorKeyScreen> keyScreen_;
  bool keyLeads_ = false;  // the payout card sits at the top of pane A

  // the one-tap Top 200 spot, its screen and its wallet step, and the Convert
  // screen
  std::unique_ptr<SnFleetClaimHost> spot_;
  Flow spotSignFlow_;
  SpotTile spotTile_;            // what the tile draws of the claim
  bool spotTileOffers_ = false;  // the tile is one that offers or shows a claim
  std::weak_ptr<SnFleetClaimScreen> spotScreen_;
  std::weak_ptr<BittensorConvertScreen> convertScreen_;

  // claims through the relay: what it said last (nullopt: never asked, or no
  // device), and Claim now's answer and its sheet
  std::optional<urnet::SnClaimStatusResult> claimStatus_;
  ClaimNowOutcome claimNowOutcome_;
  bool claimingNow_ = false;
  std::weak_ptr<ClaimRelaySheet> claimRelaySheet_;

  // the capture the flag wins not claimed yet, as the newest read that
  // answered listed them, by the order the reads started: a read that failed
  // keeps them (none before the first answer after a sign-in, and none
  // without one)
  snledger::WinsLines ctfWins_;
  // their reads after a v2 claim's Done: at Done, and on the apps' schedule
  // after a claim that paid an account; stopped on sign-out
  snledger::WinsAfterClaim winsAfterClaim_;
  // the v2 claim in flight, the signed-in session's: its rows, which a sheet
  // opened during it draws, and whether an answer of it still counts. A visit
  // to Earnings (Load) leaves it be; only its Done, its watchdog and a
  // sign-out end it
  snledger::ClaimInFlight ledgerClaim_;
  // the v1 claim in flight, the session's as the v2 claim is: whether an
  // answer of it still counts (its rows are its sheet's and the page's
  // claims_), and its answers so far, which a sheet opened during it draws.
  // No load touches them; only its Done, its watchdog and a sign-out end them
  snledger::ClaimInFlight claim_;
  snledger::EpochClaimAnswers claimAnswers_;
  // its own rows, as the sheet that pressed it listed them: a sheet opened
  // during it is built from them, whatever the claims read since
  std::vector<SnClaimRow> claimRows_;

  // preview + balance relay
  bool previewMode_ = false;
  bool samplePinned_ = false;
  bool isPro_ = false;
  bool isGuest_ = false;

  std::shared_ptr<Gtk::Window> sheet_;
  std::weak_ptr<ClaimAlphaSheet> claimSheet_;
  std::weak_ptr<LedgerClaimSheet> ledgerClaimSheet_;
  std::weak_ptr<Top200SignSheet> top200SignSheet_;
  std::weak_ptr<WalletDisconnectSheet> walletDisconnectSheet_;

  // the Protocol board: its list in pane B, its own block in pane C (or on top
  // of its list), its own place behind the Top 200 tile; created before the
  // panes that hold its halves
  std::unique_ptr<ProtocolBoard> protocol_;
  Gtk::Button* top200ClaimButton_ = nullptr;  // the tile's claim button, while it shows
};

}  // namespace urnw
