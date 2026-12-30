// SPDX-License-Identifier: MPL-2.0
#include "DeveloperPage.hpp"

#include <adwaita.h>
#include <glib.h>

#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "DeveloperExitPresentation.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "SavedLog.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

// The version stamp on the intro card: meson passes -DUR_APP_VERSION into the
// binaries (see meson.build); the fallback keeps this TU self-contained, the
// same idiom SdkHost.cpp uses. Transcripts pasted from this screen carry it.
#ifndef UR_APP_VERSION
#define UR_APP_VERSION "0.0.0"
#endif

namespace urnw {
namespace {

// ---- cadence + geometry (spec §2.13, §2.2, §2.7, §2.8, §2.9) ---------------
constexpr int kPollIntervalMs = 5000;  // iOS ReliabilityStore.pollInterval parity
constexpr int kWideCapDip = 1800;
constexpr int kNarrowCapDip = 1000;
const std::vector<int> kExitColumns{2, 2, 1, 1, 2, 2};
const std::vector<int> kDestinationColumns{3, 2, 1};
constexpr int kTableRowHeight = 36;

// ---- the session log card ---------------------------------------------------
// time | source | text. ALL THREE read left as text (textColumns = 3): a log
// line is prose, and the kit's default of one text column would right-align the
// source and the message against the figure rule.
const std::vector<int> kLogColumns{2, 1, 9};
constexpr int kLogRowHeight = 20;  // a dense tail, not a table of records
// How many rows exist as widgets. The client buffer holds ctl::kLogTailClientCap
// (2000) — Copy and Save carry all of it — but 2000 live GTK rows is a cost
// nobody is looking at: the tail is what you read.
constexpr size_t kLogRenderCap = 500;
constexpr int kLogScrollerMinHeight = 200;
constexpr int kLogScrollerMaxHeight = 420;

// ---- the localization convention (spec §2, "Dev(key, english)") -----------
// Every key here is in the store: rows that say exactly what the android
// developer screen says use its key (and its translations); the rest are
// untranslatable desktop keys, English in every catalog. The English must equal
// the store's byte for byte or the lookup misses (CatalogLookupTest). A row's
// explanation is looked up as <key>_detail, so a row whose detail differs from
// android's (a unit, "machine" for "phone") keeps a desktop key of its own. A
// metric's composed value format has a key of its own (dev_*_value).
std::string DetailKey(const char* key) { return std::string(key) + "_detail"; }

// ---- the 13 measurement rows (spec §2.6) -----------------------------------
// Row order IS the apply-index order in ApplyMetrics — never reorder one side
// without the other.
struct MetricSpec {
  const char* key;
  const char* label;
  const char* detail;
};

const MetricSpec kMetricSpecs[] = {
    {"dev_flows_opened", "Flows opened",
     "Total since reset, so runs of different lengths compare"},
    {"dev_dial_failures", "Provider connect failures",
     "Times a provider reported it could not open the upstream connection"},
    {"dev_flows_reraced", "Moved to another exit",
     "How many of those failures were quietly moved instead of hanging"},
    {"dev_probes", "Probes", "Qualification probes this session"},
    {"dev_busy_probes", "Busy probes",
     "Liveness pings fired at stalled exits; acquitted ones answered and were kept, the "
     "removals the probe prevented"},
    {"dev_verdicts_held_desktop", "Verdicts held",
     "Convictions withheld because this machine's own uplink, not the provider, was silent "
     "(uplink / transport)"},
    {"dev_removals_deferred", "Removals deferred",
     "Removals the storm breaker held back after a correlated burst"},
    {"dev_suspends_caught", "Suspends caught",
     "Host suspends the detector caught, each one a batch of verdicts held instead of "
     "executed on a just-resumed machine"},
    {"dev_flows_rebound", "QUIC flows rebound",
     "Flows moved to a warm exit inside a removal; accepted means the server took the path "
     "change without a re-dial"},
    {"dev_blast_radius", "Blast radius",
     "Connections lost per provider failure. Lower is better"},
    {"dev_worst_loss", "Worst single failure",
     "The one the user actually feels"},
    {"dev_recovery", "Recovery time",
     "From an exit dying to that site answering again"},
    {"dev_recovery_missed", "Never came back", "Sites abandoned rather than recovered"},
};

constexpr size_t kMetricCount = sizeof(kMetricSpecs) / sizeof(kMetricSpecs[0]);
// The row order IS the apply-index order in ApplyMetrics's switch.
static_assert(kMetricCount == 13, "13 metric rows (spec §2.6)");

// ---- formatting (spec §2.3) -------------------------------------------------

std::string FormatOneDecimal(double value) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.1f", value);
  return buffer;
}

// < 1s -> "{n}ms"; < 1m -> seconds (one decimal unless whole);
// otherwise integer minutes.
std::string FormatDurationMillis(int64_t ms) {
  if (ms < 1000) return std::to_string(ms) + "ms";
  if (ms < 60000) {
    if (ms % 1000 == 0) return std::to_string(ms / 1000) + "s";
    return FormatOneDecimal(static_cast<double>(ms) / 1000.0) + "s";
  }
  return std::to_string(ms / 60000) + "m";
}

// Exit and destination client ids are ULIDs sharing their leading time bytes —
// render the last 8 characters (iOS parity).
std::string ShortId(const std::string& id) {
  if (id.size() <= 8) return id;
  return id.substr(id.size() - 8);
}

// ---- text species -----------------------------------------------------------
// The theme carries no 11px-faint / 13px-muted class, and the kit's cell
// classes win the cascade over .dim-label / .ur-danger-text (both sit in the
// brand sheet, which loads at a higher provider priority than the drawer
// sheet). So size and colour ride a pango span — an attribute beats a class —
// while the body face still comes from .ur-caption.
// A null colour spans the SIZE only and leaves the foreground to the theme —
// which is how the spec's #F8F8F8 body text is reached (the palette's kUrText
// is pure white, and body text is deliberately never pure white).
std::string Span(const Glib::ustring& text, int sizePx, const ThemedRgba* color) {
  std::string out = "<span size='" + std::to_string(sizePx * PANGO_SCALE) + "'";
  if (color != nullptr) out += " foreground='" + HexForMarkup(*color) + "'";
  out += ">" + Glib::Markup::escape_text(text).raw() + "</span>";
  return out;
}

Gtk::Label* MakeTextLine(const Glib::ustring& text, int sizePx, const ThemedRgba* color) {
  auto* line = Gtk::make_managed<Gtk::Label>();
  line->add_css_class("ur-caption");  // the body face; size/colour from the span
  line->set_xalign(0);
  line->set_wrap(true);
  line->set_markup(Span(text, sizePx, color));
  return line;
}

// Text AND visibility in one call (the kit's rule: a box spends its spacing on
// a child that drew nothing), then the size/colour span restored on top.
void SetLineOrCollapse(Gtk::Label* line, const Glib::ustring& text, int sizePx,
                       const ThemedRgba* color) {
  if (!line) return;
  kit::SetTextOrCollapse(*line, text);
  if (!text.empty()) line->set_markup(Span(text, sizePx, color));
}

// ---- table cells ------------------------------------------------------------
// Prepared once per rebuild: a mono cell drops the kit's body-face class (the
// brand sheet outranks the drawer's .ur-mono-*), everything else keeps it.
void PrepCell(Gtk::Label& cell, const char* monoClass) {
  if (monoClass == nullptr) return;
  cell.remove_css_class("ur-row-title");
  cell.remove_css_class("ur-value");
  cell.add_css_class(monoClass);
}

void WriteCell(Gtk::Label& cell, const Glib::ustring& text, int sizePx, const ThemedRgba* color) {
  if (text.empty()) {
    cell.set_text("");
    return;
  }
  cell.set_markup(Span(text, sizePx, color));
}

// ---- action buttons (spec §2.3 MakeActionButton) ---------------------------
// The one button role that fits a dense diagnostic surface: a flat card-row
// button wearing the accent as its foreground, for every action. There is
// deliberately no primary variant: its fill was the pale lime #EFF7BB, which
// is kept for earnings and brand accents, and this page has no earnings on
// it (windows 5d64131). The 48px URButton pills are the sign-in CTA role —
// never used here.
Gtk::Button* MakeActionButton(const Glib::ustring& text) {
  auto* button = Gtk::make_managed<Gtk::Button>();
  button->set_halign(Gtk::Align::START);
  button->set_valign(Gtk::Align::CENTER);
  button->add_css_class("flat");
  auto* label = Gtk::make_managed<Gtk::Label>();
  label->set_markup(Span(text, 13, &kUrAccent));
  button->set_child(*label);
  kit::SetAccessibleLabel(*button, text);
  return button;
}

// ---- the card-body setting row (windows MakeSettingRow) --------------------
// Title + a WRAPPING 11px faint explanation + a trailing control slot. The kit
// has no card-body row species: MakePaneTwoLineRow trims its note to one line
// (this page's explanations must wrap) and
// MakeSettingsCard brings its own card, which inside a section card would read
// as two edges 16px apart. This is the windows row, built from kit typography.
struct SettingRow {
  Gtk::Box* root = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Box* trailing = nullptr;
};

SettingRow MakeSettingRow(const Glib::ustring& label, const Glib::ustring& detail) {
  SettingRow row;
  row.root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  auto* text = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
  text->set_hexpand(true);
  text->set_margin_end(16);
  text->set_valign(Gtk::Align::CENTER);
  row.title = Gtk::make_managed<Gtk::Label>(label);
  row.title->add_css_class("ur-body");
  row.title->set_xalign(0);
  row.title->set_wrap(true);
  text->append(*row.title);
  if (!detail.empty()) text->append(*MakeTextLine(detail, 11, &kUrTextFaint));
  row.root->append(*text);
  row.trailing = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  row.trailing->set_halign(Gtk::Align::END);
  row.trailing->set_valign(Gtk::Align::CENTER);
  row.root->append(*row.trailing);
  return row;
}

struct ScopedAtomicFlag {
  explicit ScopedAtomicFlag(std::atomic<bool>& flag) : flag_(flag) {}
  ~ScopedAtomicFlag() { flag_.store(false); }
  std::atomic<bool>& flag_;
};

// One rpc, guarded: a throwing getter costs its own field, not the snapshot.
template <typename T, typename Fn>
T ReadGuarded(const char* what, Fn&& fn, T fallback) {
  try {
    return fn();
  } catch (const std::exception& e) {
    g_warning("developer: %s threw: %s", what, e.what());
  } catch (...) {
    g_warning("developer: %s threw", what);
  }
  return fallback;
}

// ---- session-log line rendering --------------------------------------------

// Wall clock, local, seconds resolution — enough to line a log line up against
// a `journalctl -f` beside it, which is the whole point of showing a time.
std::string FormatClockTime(int64_t unixMs) {
  static const char* kUnknown = "--:--:--";
  if (unixMs <= 0) return kUnknown;  // the daemon's clock failed: say so, never guess
  GDateTime* moment = g_date_time_new_from_unix_local(unixMs / 1000);
  if (moment == nullptr) return kUnknown;
  gchar* formatted = g_date_time_format(moment, "%H:%M:%S");
  std::string out = formatted != nullptr ? formatted : kUnknown;
  g_free(formatted);
  g_date_time_unref(moment);
  return out;
}

std::string FormatStampIso(int64_t unixMs) {
  if (unixMs <= 0) return "(no timestamp)";
  GDateTime* moment = g_date_time_new_from_unix_local(unixMs / 1000);
  if (moment == nullptr) return "(no timestamp)";
  gchar* formatted = g_date_time_format(moment, "%Y-%m-%d %H:%M:%S");
  std::string out = formatted != nullptr ? formatted : "(no timestamp)";
  g_free(formatted);
  g_date_time_unref(moment);
  return out;
}

// The reliability stream: `[rel] event=<name> key=value` plus the session
// banner the Windows README points at ("read the session banner in the log").
// Matching the "[rel]" tag rather than the full "[rel] event=" prefix on
// purpose — the banner and the event lines share the tag.
bool LineIsReliability(const std::string& text) {
  return text.find("[rel]") != std::string::npos;
}

// A DISPLAY HINT ONLY — never a verdict, and never used to hide anything. The
// daemon's own breadcrumbs carry no severity field, so failure-shaped lines are
// coloured by their words. A miss costs a colour, not a line.
bool LineIsFailure(const std::string& text) {
  static const char* kMarkers[] = {"failed", "error", "could not", "cannot",
                                   "rejecting", "no credentials"};
  std::string lowered;
  lowered.reserve(text.size());
  for (const char c : text) {
    lowered.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
  }
  for (const char* marker : kMarkers) {
    if (lowered.find(marker) != std::string::npos) return true;
  }
  return false;
}

}  // namespace

// ---- the serial FIFO bridge (spec §2.14) -----------------------------------

DeveloperPage::Bridge::Bridge() {
  thread_ = std::thread([this] { Run(); });
}

DeveloperPage::Bridge::~Bridge() { Shutdown(); }

void DeveloperPage::Bridge::Submit(std::function<void()> job) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stop_) return;  // after Shutdown nothing may enter SdkHost again
    jobs_.push_back(std::move(job));
  }
  cv_.notify_one();
}

void DeveloperPage::Bridge::Shutdown() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stop_) return;  // idempotent
    stop_ = true;
    jobs_.clear();  // queued work is dropped, not run against a dying page
  }
  cv_.notify_all();
  // The join is NOT bounded by one rpc (a job can block on SdkHost's lock held
  // across bootstrap), so a quit against a hung service can take seconds —
  // still the right trade against use-after-free. In practice the bridge is
  // idle at quit because polling stops when the page is not presenting.
  if (thread_.joinable()) thread_.join();
}

void DeveloperPage::Bridge::Run() {
  for (;;) {
    std::function<void()> job;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
      if (stop_) return;
      job = std::move(jobs_.front());
      jobs_.pop_front();
    }
    // Nothing may escape a job: an uncaught exception on this thread is
    // std::terminate.
    try {
      job();
    } catch (const std::exception& e) {
      g_warning("developer: bridge job threw: %s", e.what());
    } catch (...) {
      g_warning("developer: bridge job threw");
    }
  }
}

// ---- construction -----------------------------------------------------------

DeveloperPage::DeveloperPage(SdkHost& host)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), host_(host) {
  EnsureBrandCss();   // .ur-body / .ur-caption / .ur-col-header / the pane rows
  EnsureDrawerCss();  // .ur-card / .ur-mono-*
  set_hexpand(true);
  set_vexpand(true);

  scroller_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller_.set_hexpand(true);
  scroller_.set_vexpand(true);

  // The windows cap grid is * : 1000* : * with MaxWidth on the middle column;
  // AdwClamp is the GTK equivalent (never a width request on the panel itself).
  clampWidget_ = adw_clamp_new();
  adw_clamp_set_maximum_size(ADW_CLAMP(clampWidget_), kNarrowCapDip);
  adw_clamp_set_tightening_threshold(ADW_CLAMP(clampWidget_), kNarrowCapDip);
  gtk_widget_set_hexpand(clampWidget_, TRUE);
  adw_clamp_set_child(ADW_CLAMP(clampWidget_), GTK_WIDGET(column_.gobj()));
  column_.set_margin(24);  // the card-page gutter

  // The intro card, the tables and the session log, then the measurements, each
  // at the full composition width.
  column_.append(topStack_);
  tablesStack_.set_margin_top(16);
  column_.append(tablesStack_);
  mainStack_.set_valign(Gtk::Align::START);
  mainStack_.set_hexpand(true);
  mainStack_.set_margin_top(16);
  mainStack_.set_margin_bottom(24);
  column_.append(mainStack_);

  scroller_.set_child(*Glib::wrap(clampWidget_));
  append(scroller_);
}

DeveloperPage::~DeveloperPage() {
  // Order matters: orphan every marshaled completion FIRST (they check alive_
  // and the epoch before touching a widget), then stop the timer, then stop,
  // clear and JOIN the bridge — after this returns no job can be inside
  // SdkHost or inside a half-destroyed page.
  *alive_ = false;
  ++*epoch_;
  if (pollTimer_.connected()) pollTimer_.disconnect();
  bridge_.Shutdown();
}

// ---- lifecycle --------------------------------------------------------------

void DeveloperPage::Load() {
  ++*epoch_;  // drop every completion armed for the previous load
  EnsureBuilt();
  selected_ = true;
  ReconcilePoll();
  // Refresh/Load is never gated: it only re-reads, and it is how a user retries
  // after starting the service. If a poll is already in flight the coalescer
  // drops this one — its (now stale-epoch) result is discarded and the next
  // tick repaints within the interval.
  SubmitPoll();
}

void DeveloperPage::SetAdvancedMode(bool on) {
  if (advanced_ == on) return;
  advanced_ = on;
  ReconcilePoll();
}

void DeveloperPage::SetPresenting(bool presenting) {
  // Window visible AND not minimized. Focus loss deliberately does NOT stop the
  // poll — a developer watching this screen beside a terminal keeps their feed.
  if (presenting_ == presenting) return;
  presenting_ = presenting;
  ReconcilePoll();
}

void DeveloperPage::SetSelected(bool selected) {
  if (selected_ == selected) return;
  selected_ = selected;
  if (selected_) EnsureBuilt();  // a user who never opens it pays nothing
  ReconcilePoll();
}

void DeveloperPage::ApplyBreakpoint(int widthDip) {
  const bool wide = widthDip >= static_cast<int>(kit::kWideBreakpointDip);
  if (wide_ == wide) return;  // no-op unless the boolean flips
  wide_ = wide;

  adw_clamp_set_maximum_size(ADW_CLAMP(clampWidget_), wide ? kWideCapDip : kNarrowCapDip);
  adw_clamp_set_tightening_threshold(ADW_CLAMP(clampWidget_),
                                     wide ? kWideCapDip : kNarrowCapDip);
}

// ---- construction of the cards ---------------------------------------------

DeveloperPage::DevCard DeveloperPage::MakeDevCard(const Glib::ustring& heading) {
  DevCard card;
  card.root = MakeCard(12);
  if (!heading.empty()) {
    // windows UrCardLabelStyle: the display-adjacent face at 22 Bold. The theme
    // carries the face on .ur-wordmark (PP NeueBit Bold); the size is pinned
    // here rather than adding a hex or a class.
    auto* label = Gtk::make_managed<Gtk::Label>(heading);
    label->add_css_class("ur-wordmark");
    Pango::AttrList attrs;
    auto size = Pango::Attribute::create_attr_size_absolute(22 * PANGO_SCALE);
    attrs.insert(size);
    label->set_attributes(attrs);
    label->set_xalign(0);
    card.root->append(*label);
  }
  card.body = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 10);
  card.root->append(*card.body);
  return card;
}

void DeveloperPage::EnsureBuilt() {
  if (built_) return;
  built_ = true;

  BuildIntroCard();
  BuildMeasurementsCard();
  BuildExitsCard();
  BuildDestinationsCard();
  BuildSessionLogCard();

  // Render the no-session state immediately: with no jwt and no device every
  // read below degrades, and the page must open in a real state rather than an
  // empty one. The first poll replaces this.
  ApplySnapshot(Snapshot{});
}

void DeveloperPage::BuildIntroCard() {
  DevCard card = MakeDevCard(T_("dev_developer", "Developer"));

  card.body->append(*MakeTextLine(
      T_("dev_intro", "Tools for diagnosing connection freezes."), 13, &kUrTextMuted));
  card.body->append(*MakeTextLine(
      Glib::ustring(T_("dev_app_version", "App version")) + " " + UR_APP_VERSION, 11,
      &kUrTextFaint));

  // THREE distinguishable absent-states (§2.4): a diagnostic screen must not
  // collapse them. Visible iff there is no live connection to read.
  connectHint_ = MakeTextLine({}, 14, nullptr);
  connectHint_->set_visible(false);
  card.body->append(*connectHint_);

  auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);

  // Refresh — never gated: it only re-reads, and it is how a user retries
  // after starting the service. It wears the same role as its siblings.
  auto* refresh = MakeActionButton(T_("dev_refresh", "Refresh"));
  refresh->signal_clicked().connect([this] { SubmitPoll(); });
  actions->append(*refresh);

  // Check for updates — NEVER gated on windows (an unauthenticated HTTP GET
  // needs no session, device or service).
  checkUpdatesBtn_ = MakeActionButton(T_("dev_check_updates", "Check for updates"));
  checkUpdatesBtn_->signal_clicked().connect([this] {
    if (updates_) {
      // The outcome arrives through ApplyUpdateCheck (the window replays
      // every snapshot the checker publishes); the line says so meanwhile.
      updates_->CheckNow();
      SetLineOrCollapse(updateCheckText_,
                        T_("dev_update_checking", "Checking for updates…"), 12,
                        &kUrTextMuted);
      return;
    }
    // No checker bound (a preview build): report the real outcome (the check
    // did not run) instead of a fabricated "no update"; the app log carries
    // the reason.
    g_warning("developer: update check unavailable (no UpdateChecker bound)");
    SetLineOrCollapse(updateCheckText_,
                      T_("dev_update_check_failed",
                         "The update check failed — see the app log."),
                      12, &kUrTextMuted);
  });
  actions->append(*checkUpdatesBtn_);
  card.body->append(*actions);

  // The session log's report line (Copy, Save) and the update-check line:
  // collapsed until they have something to say.
  lastAction_ = MakeTextLine({}, 12, &kUrTextMuted);
  lastAction_->set_visible(false);
  card.body->append(*lastAction_);
  updateCheckText_ = MakeTextLine({}, 12, &kUrTextMuted);
  updateCheckText_->set_visible(false);
  card.body->append(*updateCheckText_);

  topStack_.append(*card.root);

  // TODO(sdk-wiring): SdkHost::SetModeNoticeObserver / SdkHost::RefreshModeNotice
  // — the window-level session-mode notice (spec §2.15) is driven from this
  // page on windows (a SEPARATE observer slot from the shell's own handler).
  // The linux SdkHost exposes no mode-notice surface, so nothing is bound here
  // and no notice is synthesized.
}

void DeveloperPage::SetUpdateChecker(UpdateChecker* checker) { updates_ = checker; }

// The update-check line, in the words of the last completed check. NeverRan
// and InFlight leave the line as the click wrote it (collapsed, or
// "Checking…"): a periodic check's in-flight state is nothing to announce.
void DeveloperPage::ApplyUpdateCheck(const UpdateChecker::Snapshot& snap) {
  if (!updateCheckText_) return;
  Glib::ustring text;
  switch (snap.lastCheck) {
    case UpdateChecker::CheckOutcome::NeverRan:
    case UpdateChecker::CheckOutcome::InFlight:
      return;
    case UpdateChecker::CheckOutcome::NoUpdate:
      text = snap.newestVersion.empty()
                 ? Glib::ustring(T_("dev_update_no_releases",
                                    "No stable release has been published yet."))
                 : Glib::ustring(Format(T_("dev_update_up_to_date",
                                           "Up to date. Newest release: v{}"),
                                        snap.newestVersion));
      break;
    case UpdateChecker::CheckOutcome::UpdateFound:
      text = Format(T_("dev_update_found", "Update available: v{} — see Settings."),
                    snap.version);
      break;
    case UpdateChecker::CheckOutcome::DevBuild:
      text = Format(T_("dev_update_dev_build",
                       "Development build: the newest release is v{}, and a development "
                       "build is never updated automatically."),
                    snap.newestVersion);
      break;
    case UpdateChecker::CheckOutcome::Failed:
      text = T_("dev_update_check_failed", "The update check failed — see the app log.");
      break;
  }
  // Settings' warning, here too: no check has reached GitHub for 72 hours.
  if (snap.checkStale) {
    text += "\n";
    text += Format(T_("upd_check_stale_title", "Couldn't check for updates since {}"),
                   UpdateChecker::LocalDate(snap.lastSuccessUnix));
  }
  SetLineOrCollapse(updateCheckText_, text, 12, &kUrTextMuted);
}

void DeveloperPage::BuildMeasurementsCard() {
  DevCard card = MakeDevCard(T_("dev_measurements", "Measurements"));
  card.body->append(*MakeTextLine(
      T_("dev_measurements_detail",
         "What a provider failure costs. Reset, run a test, read back."),
      11, &kUrTextFaint));

  for (size_t index = 0; index < kMetricCount; ++index) {
    const MetricSpec& spec = kMetricSpecs[index];
    SettingRow row = MakeSettingRow(T_(spec.key, spec.label),
                                    T_(DetailKey(spec.key).c_str(), spec.detail));
    auto* value = Gtk::make_managed<Gtk::Label>("0");
    value->add_css_class("ur-mono-13");  // figures line up or they cannot be read
    value->set_xalign(1);
    row.trailing->append(*value);
    card.body->append(*row.root);
    metricRows_.push_back(MetricRowUi{row.root, value});

    // The "no failures yet" line sits between rows 8 and 9 (it explains why the
    // four failure rows below are absent).
    if (index == 8) {
      noFailuresLine_ =
          MakeTextLine(T_("dev_no_provider_failures", "No provider failures yet."), 13,
                       &kUrTextMuted);
      card.body->append(*noFailuresLine_);
    }
  }

  auto* reset = MakeActionButton(T_("dev_reset_measurements", "Reset measurements"));
  reset->signal_clicked().connect([this] { ResetMeasurements(); });
  card.body->append(*reset);

  mainStack_.append(*card.root);
  deviceCards_.push_back(card.root);  // needs a SESSION and nothing more
}

void DeveloperPage::BuildExitsCard() {
  DevCard card = MakeDevCard(T_("dev_exits", "Exits"));

  // Header and rows share the SAME width array (a per-row Auto would size per
  // row and misalign the columns).
  auto* header = kit::MakePaneTableHeader(
      kExitColumns,
      {T_("dev_col_exit", "Exit"), T_("dev_col_window", "Window"),
       T_("dev_col_tier", "Tier"), T_("dev_col_flows", "Flows"),
       T_("dev_col_failed_dials", "Failed dials"), T_("dev_col_state", "State")},
      1);
  card.body->append(*header);

  exitsBody_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  card.body->append(*exitsBody_);

  tablesStack_.append(*card.root);
  deviceCards_.push_back(card.root);
}

void DeveloperPage::BuildDestinationsCard() {
  DevCard card = MakeDevCard(T_("dev_destinations", "Destinations"));
  card.body->append(*MakeTextLine(
      T_("dev_destinations_detail",
         "Which exit each destination's flows are landing on. A site spread over several "
         "rows is a site that lost its single egress IP."),
      11, &kUrTextFaint));

  card.body->append(*kit::MakePaneTableHeader(
      kDestinationColumns,
      {T_("dev_col_destination", "Destination"), T_("dev_col_exit", "Exit"),
       T_("dev_col_flows", "Flows")},
      1));

  destinationsBody_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  card.body->append(*destinationsBody_);

  tablesStack_.append(*card.root);
  deviceCards_.push_back(card.root);
}

// ---- the session log card ---------------------------------------------------
// The DeviceLocal that writes the reliability lines lives in urnetworkd, whose
// log directory is 0700 root-owned, so this card is the only way this process
// can show them.
//
// DELIBERATELY NOT IN deviceCards_. Every other card on this page folds when
// there is no session; this one must not. The moment you most need the log is
// the moment start_tunnel refused and there is no device to read.
void DeveloperPage::BuildSessionLogCard() {
  DevCard card = MakeDevCard(T_("dev_session_log", "Session log"));

  card.body->append(*MakeTextLine(
      T_("dev_session_log_detail",
         "What the daemon has written since it started. The reliability lines are marked "
         "[rel]."),
      11, &kUrTextFaint));

  auto* controls = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);

  // Follow: auto-scroll, on by default, and it turns ITSELF off the moment the
  // user scrolls up — a tail that yanks you back to the bottom while you are
  // reading is worse than no tail.
  logFollow_ = Gtk::make_managed<Gtk::CheckButton>(T_("dev_session_log_follow", "Follow"));
  logFollow_->set_active(true);
  logFollow_->set_valign(Gtk::Align::CENTER);
  logFollow_->signal_toggled().connect([this] {
    if (applyingFollow_) return;  // echo guard: the scroll handler flips this control
    logFollowing_ = logFollow_->get_active();
    if (logFollowing_) ScrollSessionLogToBottom();
  });
  controls->append(*logFollow_);

  auto* copyButton = MakeActionButton(T_("copy", "Copy"));
  copyButton->signal_clicked().connect([this] { CopySessionLog(); });
  controls->append(*copyButton);

  auto* saveButton = MakeActionButton(T_("save_logs", "Save logs"));
  saveButton->signal_clicked().connect([this] { SaveSessionLog(); });
  controls->append(*saveButton);
  card.body->append(*controls);

  // The gap/restart meta line: a ring that wrapped and a daemon that restarted
  // are both STATED here rather than silently changing what the tail contains.
  logGapLine_ = MakeTextLine({}, 11, &kUrAmber);
  logGapLine_->set_visible(false);
  card.body->append(*logGapLine_);

  // The one line that carries Loading / Empty / Failed / Refused. Kept as a
  // single reusable label instead of building and destroying an empty-state
  // widget per state: one writer per surface, and it can never be the case that
  // the card shows nothing at all.
  logStatusLine_ = kit::MakePaneEmptyLine(T_("loading", "Loading..."));
  // The kit sets vexpand on this species (it is normally the only thing in a
  // pane that fills). GTK4 propagates a child's expand flag up through its
  // ancestors, which would stretch the whole card column — clear it.
  logStatusLine_->set_vexpand(false);
  card.body->append(*logStatusLine_);

  logScroller_ = Gtk::make_managed<Gtk::ScrolledWindow>();
  // Its OWN overflow on both axes. propagate_natural_width(false) is the
  // load-bearing half: a 300-character [rel] line must scroll inside this box,
  // never widen the destination (the page body must not scroll horizontally).
  logScroller_->set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
  logScroller_->set_propagate_natural_width(false);
  logScroller_->set_propagate_natural_height(true);
  logScroller_->set_min_content_height(kLogScrollerMinHeight);
  logScroller_->set_max_content_height(kLogScrollerMaxHeight);
  logScroller_->set_hexpand(true);
  logScroller_->set_vexpand(false);  // same GTK4 propagation rule as above
  logScroller_->set_visible(false);  // nothing read yet: the status line speaks
  logBody_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  logBody_->set_valign(Gtk::Align::START);
  logScroller_->set_child(*logBody_);
  card.body->append(*logScroller_);

  // Bottom-anchoring rides the adjustment rather than a post-append call: the
  // upper bound is only correct after GTK has allocated the new rows, and
  // `changed` is exactly the signal that fires then.
  if (auto adjustment = logScroller_->get_vadjustment()) {
    adjustment->signal_changed().connect([this] {
      if (logFollowing_) ScrollSessionLogToBottom();
    });
    adjustment->signal_value_changed().connect([this] {
      if (scrollingToBottom_ || !logFollowing_) return;  // our own write, or already off
      auto current = logScroller_->get_vadjustment();
      if (!current) return;
      const double bottom = current->get_upper() - current->get_page_size();
      // 2px of slack: a wheel tick landing a subpixel short of the bottom is
      // not a request to stop following.
      if (current->get_value() >= bottom - 2.0) return;
      logFollowing_ = false;
      applyingFollow_ = true;
      if (logFollow_ != nullptr) logFollow_->set_active(false);
      applyingFollow_ = false;
    });
  }

  tablesStack_.append(*card.root);
  // NOT pushed into deviceCards_ — see the note above.
}

// ---- polling (spec §2.13) ---------------------------------------------------

void DeveloperPage::ReconcilePoll() {
  // All four gates ANDed, reconciled on every change. What Advanced Mode buys
  // here is that the poll (synchronous rpcs into the service on every tick)
  // stops when the destination is unreachable.
  const bool on = advanced_ && selected_ && presenting_ && built_;
  if (on == pollTimer_.connected()) return;
  if (on) {
    g_message("developer: poll started (%d ms)", kPollIntervalMs);
    pollTimer_ = Glib::signal_timeout().connect(
        [this] {
          SubmitPoll();
          return true;
        },
        kPollIntervalMs);
    SubmitPoll();  // on gate-on: start the timer AND read once
  } else {
    pollTimer_.disconnect();
    g_message("developer: poll stopped");
  }
}

void DeveloperPage::SubmitPoll() {
  if (!built_) return;
  bool expected = false;
  // One poll queued-or-running at a time: a read slower than the interval must
  // not stack more behind SdkHost's lock.
  if (!pollPending_.compare_exchange_strong(expected, true)) return;

  auto alive = alive_;
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  bridge_.Submit([this, alive, epoch, seen] {
    // Cleared on EVERY path: a stuck flag wedges both the timer and Refresh for
    // the process lifetime, and the screen then looks merely stale, not broken.
    ScopedAtomicFlag clear(pollPending_);
    const Snapshot snap = ReadSnapshot();
    PostToMain([this, alive, epoch, seen, snap] {
      if (!*alive || *epoch != seen) return;  // a newer Load() owns the page
      ApplySnapshot(snap);
    });
  });
}

DeveloperPage::Snapshot DeveloperPage::ReadSnapshot() {
  // ONE consistent read: the parts must not disagree about which session they
  // describe. Every getter is guarded on its own — a throwing getter costs its
  // field, not the whole snapshot — and the list getters are null-guarded.
  Snapshot snap;

  // The session log comes from the CONTROL SOCKET, not from a DeviceRemote, so
  // it is read BEFORE the no-device fold below. That order is the whole point:
  // the case where the log is the only thing that can explain what happened is
  // exactly the case where start_tunnel refused and there is no device at all.
  if (!logSdkVersionSet_) {
    // Asked for lazily, here on the bridge, because the page can be constructed
    // before the SDK is initialized. Unset fails CLOSED as a version mismatch,
    // which is the right direction — an unversioned pair must never be told the
    // log is simply empty.
    logSdkVersionSet_ = true;
    try {
      logTail_.SetLocalSdkVersion(urnet::version());
    } catch (const std::exception& e) {
      g_warning("developer: urnet::version threw: %s", e.what());
    }
  }
  LogTailClient::FetchResult fetched = logTail_.Fetch(ctl::kLogTailDefaultMaxLines);
  snap.logRead = true;
  snap.logOk = fetched.ok;
  snap.logLines = std::move(fetched.lines);
  snap.logCursor = fetched.cursor;
  snap.logDropped = fetched.dropped;
  snap.logRestarted = fetched.restarted;
  snap.logState = fetched.state;
  snap.logError = std::move(fetched.error);
  snap.logCode = std::move(fetched.code);

  // Under SdkHost's lock (LockedDevice): the device's teardown runs on the
  // command queue's worker now, and must not close it under these reads.
  std::unique_lock<std::mutex> deviceLock;
  urnet::DeviceRemote* const lockedDevice = host_.LockedDevice(deviceLock);
  if (!lockedDevice) return snap;  // no session: haveDevice false, all cards fold
  snap.haveDevice = true;
  urnet::DeviceRemote& device = *lockedDevice;
  snap.remoteConnected =
      ReadGuarded<bool>("getRemoteConnected", [&] { return device.getRemoteConnected(); },
                        false);
  // null while there is no multi client behind the device, which is while it is
  // not connected
  snap.connected = ReadGuarded<bool>(
      "getReliabilitySettings",
      [&] { return device.getReliabilitySettings().has_value(); }, false);
  snap.metrics = ReadGuarded<std::optional<urnet::ReliabilityMetrics>>(
      "getReliabilityMetrics", [&] { return device.getReliabilityMetrics(); }, std::nullopt);
  const auto exits = ReadGuarded<std::optional<urnet::ExitList>>(
      "getExits", [&] { return device.getExits(); }, std::nullopt);
  if (exits) snap.exits = *exits;
  const auto destinations = ReadGuarded<std::optional<urnet::DestinationExitList>>(
      "getDestinationExits", [&] { return device.getDestinationExits(); }, std::nullopt);
  if (destinations) snap.destinationExits = *destinations;
  return snap;
}

// ---- apply ------------------------------------------------------------------

void DeveloperPage::ApplySnapshot(const Snapshot& snap) {
  for (Gtk::Widget* card : deviceCards_) card->set_visible(snap.haveDevice);

  ApplyConnection(snap);
  // An absent metrics object renders zeros with the no-failures line: the "not
  // loaded at all" story is carried by the hint and the device-card gate, never
  // by dashes.
  ApplyMetrics(snap.metrics.value_or(urnet::ReliabilityMetrics{}));
  ApplyExits(snap.exits);
  ApplyDestinations(snap.destinationExits);
  // Last, and OUTSIDE the visibility group: the log card renders in every state
  // this page can be in, including the no-session one the loop above just
  // folded everything else for.
  ApplySessionLog(snap);
}

void DeveloperPage::ApplyConnection(const Snapshot& snap) {
  // The three absent-states, in the order a session reaches them.
  Glib::ustring hint;
  if (!snap.haveDevice) {
    hint = T_("dev_no_device", "No session. Sign in and connect to use these tools.");
  } else if (!snap.remoteConnected) {
    hint = T_("dev_service_detached",
              "The URnetwork service is not attached, so the live connection cannot be "
              "read.");
  } else if (!snap.connected) {
    hint = T_("developer_disconnected", "Connect to use these tools.");
  }
  SetLineOrCollapse(connectHint_, hint, 14, nullptr);
}

void DeveloperPage::ApplyMetrics(const urnet::ReliabilityMetrics& metrics) {
  if (metricRows_.size() < kMetricCount) return;

  const bool anyLoss = metrics.ExitLossEvents > 0;
  for (size_t index = 0; index < kMetricCount; ++index) {
    Glib::ustring value;
    bool visible = true;
    switch (index) {
      case 0:
        value = std::to_string(metrics.FlowsOpened);
        break;
      case 1:
        value = std::to_string(metrics.DialFailuresIntercepted);
        break;
      case 2:
        value = std::to_string(metrics.FlowsReraced);
        break;
      case 3:
        value = Format(T_("dev_probes_value", "{0} sent / {1} answered"), metrics.ProbesSent,
                       metrics.ProbesAnswered);
        break;
      case 4:
        value = Format(T_("dev_busy_probes_value", "{0} sent / {1} acquitted"),
                       metrics.BusyProbesSent, metrics.BusyProbesAcquitted);
        break;
      case 5:
        value = Format(T_("dev_verdicts_held_value", "{0} / {1}"),
                       metrics.VerdictsHeldUplinkStale, metrics.VerdictsHeldTransportDown);
        break;
      case 6:  // zero is noise: the row hides rather than reading 0
        value = std::to_string(metrics.RemovalsDeferred);
        visible = metrics.RemovalsDeferred > 0;
        break;
      case 7:
        value = std::to_string(metrics.SchedulerPausesDetected);
        visible = metrics.SchedulerPausesDetected > 0;
        break;
      case 8:
        value = Format(T_("dev_quic_flows_rebound_value",
                          "{0} ({1} accepted / {2} re-dialed)"),
                       metrics.FlowsRebound, metrics.RebindsAccepted,
                       metrics.RebindsRedialed);
        visible = metrics.FlowsRebound > 0;
        break;
      case 9:
        value = Format(T_("dev_blast_radius_value", "{} per failure"),
                       FormatOneDecimal(metrics.MeanFlowsLostPerExitLoss));
        visible = anyLoss;
        break;
      case 10:
        value = Format(T_("dev_worst_single_failure_value", "{} connections"),
                       metrics.MaxFlowsLostInOneEvent);
        visible = anyLoss;
        break;
      case 11:
        value = Format(T_("dev_recovery_time_value", "avg {0}, worst {1}"),
                       FormatDurationMillis(metrics.RecoveryMeanMillis),
                       FormatDurationMillis(metrics.RecoveryMaxMillis));
        visible = anyLoss;
        break;
      case 12:
        value = Format(T_("dev_never_came_back_value", "{0} of {1}"), metrics.RecoveryMissed,
                       metrics.FlowsLostToExit);
        visible = anyLoss;
        break;
      default:
        break;
    }
    metricRows_[index].value->set_text(value);
    metricRows_[index].root->set_visible(visible);
  }
  // Visible iff nothing has been lost yet — it explains the four absent rows.
  if (noFailuresLine_) noFailuresLine_->set_visible(!anyLoss);
}

void DeveloperPage::ApplyExits(const std::vector<urnet::Exit>& exits) {
  if (exitsBody_ == nullptr) return;

  // Exits with no client id are DROPPED entirely: no stable identity means
  // nothing to name the row with — never mint a label.
  std::vector<const urnet::Exit*> rows;
  std::string identity;
  for (const urnet::Exit& exit : exits) {
    if (!exit.ClientId || exit.ClientId->empty()) continue;
    rows.push_back(&exit);
    identity += *exit.ClientId + ";";
  }

  // Identity-keyed rebuild: the row SET is rebuilt only when the identity
  // string changes; cell TEXT is written on every poll. The identity is an
  // optional so the FIRST apply of an empty list still rebuilds (a bare string
  // would compare equal to its initial value and the empty-state row would
  // never be created — and that state is reachable: connected, in force, no
  // exits yet).
  if (!exitsIdentity_ || *exitsIdentity_ != identity) {
    exitsIdentity_ = identity;
    exitRows_.clear();
    RemoveAllChildren(*exitsBody_);
    if (rows.empty()) {
      exitsBody_->append(*kit::MakeEmptyState("network-offline-symbolic",
                                              T_("dev_no_exits", "No exits. Connect first.")));
    }
    for (const urnet::Exit* exit : rows) {
      kit::PaneTableRow row = kit::MakePaneTableRow(kExitColumns, kTableRowHeight, 1);
      PrepCell(*row.cells[0], "ur-mono-13");
      exitsBody_->append(*row.root);
      exitRows_.push_back(ExitRowUi{*exit->ClientId, row.cells});
    }
  }

  if (exitRows_.size() != rows.size()) return;  // rebuild raced a shorter list
  for (size_t index = 0; index < rows.size(); ++index) {
    const urnet::Exit& exit = *rows[index];
    const std::vector<Gtk::Label*>& cells = exitRows_[index].cells;
    WriteCell(*cells[0], ShortId(exitRows_[index].clientId), 13, nullptr);
    // "auto" is the SDK's own word for an unset window type, not a label.
    WriteCell(*cells[1], exit.WindowType.empty() ? std::string("auto") : exit.WindowType, 12,
              &kUrTextMuted);
    Glib::ustring tier = std::to_string(exit.Tier);
    if (exit.Tier < exit.EffectiveTier) {
      tier += "→" + std::to_string(exit.EffectiveTier);  // live demotion
    }
    WriteCell(*cells[2], tier, 12, &kUrTextMuted);
    WriteCell(*cells[3], std::to_string(exit.FlowCount), 12, &kUrTextMuted);
    WriteCell(*cells[4], std::to_string(exit.DialFailureCount), 12,
              exit.DialFailureCount > 0 ? &kUrDanger : &kUrTextMuted);

    Glib::ustring state;
    auto addPart = [&state](const Glib::ustring& part) {
      if (!state.empty()) state += " · ";
      state += part;
    };
    if (exit.Quarantined) {
      addPart(T_("dev_state_benched", "benched"));
    } else if (exit.Warning) {
      // the cause VERBATIM: a new go-side cause renders without an app update
      addPart(exit.WarningCause.empty() ? Glib::ustring(T_("dev_state_warned", "warned"))
                                        : Glib::ustring(exit.WarningCause));
    }
    if (exit.Done) addPart(T_("dev_state_done", "done"));
    if (exit.P2pOnly) addPart(T_("dev_state_p2p", "p2p"));
    // absence of `proven` means "not yet proven", never "bad"
    if (exit.Proven) addPart(T_("dev_state_proven", "proven"));
    // the provider's security rules generation, once its first diagnostics
    // arrive. An exit with a lower number than the others runs older rules
    if (const auto policy = developerexit::PolicyGenerationOf(exit)) {
      addPart(policy->generation
                  ? Glib::ustring(Format(T_("dev_exit_policy_generation", "policy generation {}"),
                                         *policy->generation))
                  : Glib::ustring(T_("dev_exit_policy_generation_unknown",
                                     "policy generation unknown")));
    }
    // The state cell TRIMS rather than wraps: the kit pins one height per list
    // (windows' auto-height grid rows can wrap; a fixed-height row would clip
    // the second line instead), and the full state rides the row's tooltip.
    cells[5]->set_tooltip_text(state);
    WriteCell(*cells[5], state, 12,
              (exit.Quarantined || exit.Warning) ? &kUrDanger : &kUrTextMuted);
  }
}

void DeveloperPage::ApplyDestinations(
    const std::vector<urnet::DestinationExit>& destinations) {
  if (destinationsBody_ == nullptr) return;

  std::string identity;
  for (const urnet::DestinationExit& destination : destinations) {
    identity += destination.DestinationIp + ";";
  }
  if (!destinationsIdentity_ || *destinationsIdentity_ != identity) {
    destinationsIdentity_ = identity;
    destinationRows_.clear();
    RemoveAllChildren(*destinationsBody_);
    if (destinations.empty()) {
      destinationsBody_->append(*kit::MakeEmptyState(
          "view-list-symbolic", T_("dev_no_destinations", "No destinations yet.")));
    }
    for (size_t index = 0; index < destinations.size(); ++index) {
      kit::PaneTableRow row = kit::MakePaneTableRow(kDestinationColumns, kTableRowHeight, 1);
      PrepCell(*row.cells[0], "ur-mono-13");
      PrepCell(*row.cells[1], "ur-mono-12");
      destinationsBody_->append(*row.root);
      destinationRows_.push_back(LabelRowUi{row.cells});
    }
  }

  // Cells are rewritten every poll: this table churns faster than exits, and
  // rebuilding it per poll would make it unreadable.
  if (destinationRows_.size() != destinations.size()) return;
  for (size_t index = 0; index < destinations.size(); ++index) {
    const urnet::DestinationExit& destination = destinations[index];
    const std::vector<Gtk::Label*>& cells = destinationRows_[index].cells;
    WriteCell(*cells[0], destination.DestinationIp, 13, nullptr);
    const bool haveExit = destination.ClientId && !destination.ClientId->empty();
    // an em-dash, not a zero-length cell: no exit is a fact, not a blank
    WriteCell(*cells[1], haveExit ? ShortId(*destination.ClientId) : std::string("—"),
              12, &kUrTextMuted);
    WriteCell(*cells[2], std::to_string(destination.FlowCount), 12, &kUrTextMuted);
  }
}

void DeveloperPage::SetLastAction(const Glib::ustring& text) {
  SetLineOrCollapse(lastAction_, text, 12, &kUrTextMuted);
}

// ---- the session log (spec: the four distinguishable states) ---------------

void DeveloperPage::ClearSessionLogRows() {
  if (logBody_ == nullptr) return;
  RemoveAllChildren(*logBody_);
  logRows_.clear();
}

void DeveloperPage::ScrollSessionLogToBottom() {
  if (logScroller_ == nullptr) return;
  auto adjustment = logScroller_->get_vadjustment();
  if (!adjustment) return;
  // Guarded so the value_changed handler does not read our own write as the
  // user scrolling away and turn Follow off on every append.
  scrollingToBottom_ = true;
  adjustment->set_value(adjustment->get_upper() - adjustment->get_page_size());
  scrollingToBottom_ = false;
}

void DeveloperPage::AppendSessionLogRow(const ctl::LogLine& line) {
  if (logBody_ == nullptr) return;
  // textColumns = 3: all three cells read LEFT. The kit's default of one text
  // column right-aligns the rest against the figure rule, which for a log turns
  // the message column into a ragged right edge.
  kit::PaneTableRow row = kit::MakePaneTableRow(kLogColumns, kLogRowHeight, 3);
  if (row.cells.size() < 3) return;
  for (Gtk::Label* cell : row.cells) PrepCell(*cell, "ur-mono-12");

  // The message is NOT trimmed. An ellipsized log line reads as the whole line,
  // and the one that got cut is always the one you needed; it scrolls
  // horizontally inside the card instead. Selectable so a single line can be
  // pasted into a bug report without exporting the file.
  row.cells[2]->set_ellipsize(Pango::EllipsizeMode::NONE);
  row.cells[2]->set_selectable(true);

  const ThemedRgba* messageColor = &kUrTextMuted;
  if (LineIsReliability(line.text)) {
    messageColor = &kUrAccent;
  } else if (LineIsFailure(line.text)) {
    messageColor = &kUrDanger;
  }
  WriteCell(*row.cells[0], FormatClockTime(line.unix_ms), 11, &kUrTextFaint);
  WriteCell(*row.cells[1], line.source, 11, &kUrTextFaint);
  WriteCell(*row.cells[2], line.text, 12, messageColor);

  logBody_->append(*row.root);
  logRows_.push_back(row.root);
  while (logRows_.size() > kLogRenderCap) {
    Gtk::Widget* oldest = logRows_.front();
    logRows_.pop_front();
    logBody_->remove(*oldest);
  }
}

Glib::ustring DeveloperPage::SessionLogStatusText(const Snapshot& snap) const {
  // 1. LOADING — the first poll has not answered yet. Distinct from empty: we
  //    have not looked, so we cannot say there is nothing.
  if (!snap.logRead) return T_("loading", "Loading...");

  // 2. REFUSED — reachable only if the owner picks the gated policy. It exists
  //    in this state machine from the first version deliberately: a refusal
  //    bolted on later becomes a blank.
  if (snap.logCode == ctl::kCodeLogAccessDenied) {
    return T_("dev_session_log_denied",
              "This account may drive the daemon but may not read its log.");
  }

  // 3. FAILED — each daemon-session state in the words it ALREADY ships in
  //    (MainWindow's daemon copy), because they are four different problems
  //    with four different fixes and none may collapse into a blank.
  switch (snap.logState) {
    case DaemonSessionState::Unreachable:
      return T_("daemon_unreachable",
                "The URnetwork system service is not running. Install or start it, then "
                "try again.");
    case DaemonSessionState::DaemonTooOld:
      return T_("daemon_too_old",
                "The URnetwork system service is out of date. Update it to connect.");
    case DaemonSessionState::ClientTooOld:
      return T_("app_too_old_for_daemon",
                "This app is older than the installed URnetwork system service. Update the "
                "app to connect.");
    case DaemonSessionState::SdkMismatch:
      return T_("daemon_sdk_mismatch",
                "The app and the URnetwork system service are different builds. Update both "
                "to the same version.");
    case DaemonSessionState::Error:
      // The daemon's own message VERBATIM when it has one — including the
      // "unknown verb" a daemon predating log_tail answers with, which is a
      // real and actionable fact about the pair.
      return snap.logError.empty()
                 ? Glib::ustring(T_("something_went_wrong", "Something went wrong."))
                 : Glib::ustring(snap.logError);
    case DaemonSessionState::Ok:
      break;
  }

  // 4. EMPTY — reachable, answered, and it has genuinely written nothing.
  //    Deliberately NOT the shipped no_log_files_found ("No log file found"),
  //    which is a different fact and belongs to the Settings row.
  if (!logBuffer_.empty()) return {};  // rows are on screen; they speak for themselves
  return T_("dev_session_log_empty", "The daemon has not written anything yet.");
}

void DeveloperPage::ApplySessionLog(const Snapshot& snap) {
  if (logBody_ == nullptr) return;

  // A daemon restart rewinds the seq space. Interleaving two processes' lines
  // would produce a plausible WRONG order, so the previous run is dropped and
  // the fact is said in words on the meta line rather than fabricated into a
  // log row (nothing this app invents may end up in an exported log).
  if (snap.logRestarted) {
    logBuffer_.clear();
    ClearSessionLogRows();
    logDroppedTotal_ = 0;  // the previous run's gaps are not this run's
    logRestartNoted_ = true;
  }

  // ACCUMULATED, because a reply only reports the gap IT crossed: after the
  // first fetch past a wrap the cursor is beyond the hole and every later reply
  // reports 0. Without the running total the marker would blink once and vanish.
  logDroppedTotal_ += snap.logDropped;

  for (const ctl::LogLine& line : snap.logLines) {
    logBuffer_.push_back(line);
    AppendSessionLogRow(line);
  }
  while (logBuffer_.size() > ctl::kLogTailClientCap) logBuffer_.pop_front();

  Glib::ustring meta;
  if (logRestartNoted_) {
    meta = T_("dev_session_log_restarted",
              "The daemon restarted. This is a new log; the previous run's lines are gone.");
  }
  if (logDroppedTotal_ > 0) {
    const Glib::ustring dropped =
        Format(T_("dev_session_log_dropped", "{} lines were dropped before this point"),
               logDroppedTotal_);
    meta = meta.empty() ? dropped : meta + " " + dropped;
  }
  SetLineOrCollapse(logGapLine_, meta, 11, &kUrAmber);

  const bool failed = snap.logRead && snap.logState != DaemonSessionState::Ok;
  SetLineOrCollapse(logStatusLine_, SessionLogStatusText(snap), 13,
                    failed ? &kUrDanger : &kUrTextMuted);

  // A failure does NOT blank what was already read: lines already delivered are
  // still true, and they are usually what explains the failure.
  if (logScroller_ != nullptr) logScroller_->set_visible(!logRows_.empty());
}

std::string DeveloperPage::ComposeSessionLogText() const {
  std::string out = "== urnetwork daemon session log (urnetworkd) ==\n";
  out += "# This is the DAEMON half. The app's own log is exported from "
         "Settings > Save logs.\n";
  out += "# lines: " + std::to_string(logBuffer_.size());
  if (logDroppedTotal_ > 0) {
    out += ", dropped before this point: " + std::to_string(logDroppedTotal_);
  }
  if (logRestartNoted_) out += ", daemon restarted during this session";
  out += "\n\n";
  for (const ctl::LogLine& line : logBuffer_) {
    out += FormatStampIso(line.unix_ms) + "  " + line.source + "  " + line.text + "\n";
  }
  return out;
}

void DeveloperPage::CopySessionLog() {
  // The FULL buffer, not the rendered tail — the same rule the kit's CopyField
  // follows (what is copied is the value, never the display of it).
  const std::optional<std::string> text = LogToSave(ComposeSessionLogText());
  if (!text) {
    SetLastAction(T_("something_went_wrong", "Something went wrong."));
    return;
  }
  get_clipboard()->set_text(*text);
  SetLastAction(T_("copy", "Copy"));
}

void DeveloperPage::SaveSessionLog() {
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr) {
    g_warning("developer: save session log dropped (page has no window yet)");
    return;
  }
  // Composed NOW, on the UI thread, so the file is what was on screen when the
  // button was pressed rather than whatever the poll had reached by the time
  // the user picked a filename.
  const std::optional<std::string> text = LogToSave(ComposeSessionLogText());
  if (!text) {
    SetLastAction(T_("something_went_wrong", "Something went wrong."));
    return;
  }

  GtkFileDialog* dialog = gtk_file_dialog_new();
  gtk_file_dialog_set_title(dialog, T_("export_logs", "Export Logs"));
  gtk_file_dialog_set_initial_name(dialog, "urnetworkd-session.log");
  struct SavePayload {
    DeveloperPage* page;
    std::shared_ptr<bool> alive;
    std::shared_ptr<uint64_t> epoch;
    uint64_t seen;
    std::string text;
  };
  auto* payload = new SavePayload{this, alive_, epoch_, *epoch_, *text};
  gtk_file_dialog_save(
      dialog, GTK_WINDOW(root->gobj()), nullptr,
      +[](GObject* source, GAsyncResult* result, gpointer data) {
        std::unique_ptr<SavePayload> owned(static_cast<SavePayload*>(data));
        GFile* target =
            gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), result, nullptr);
        if (target == nullptr) return;  // dismissed: a cancel is never a failure
        GError* error = nullptr;
        const bool ok =
            g_file_replace_contents(target, owned->text.data(), owned->text.size(), nullptr,
                                    FALSE, G_FILE_CREATE_NONE, nullptr, nullptr,
                                    &error) != FALSE;
        if (!ok) {
          g_warning("developer: save session log failed: %s",
                    error != nullptr ? error->message : "(no error text)");
        }
        g_clear_error(&error);
        g_object_unref(target);
        // BOTH guards, and only after the file work: the completion can land
        // after the page was destroyed or a newer Load() took ownership.
        if (!*owned->alive || *owned->epoch != owned->seen) return;
        owned->page->SetLastAction(ok ? T_("save_logs", "Save logs")
                                      : T_("something_went_wrong", "Something went wrong."));
      },
      payload);
  g_object_unref(dialog);
}

// ---- the counters' reset ----------------------------------------------------

void DeveloperPage::ResetMeasurements() {
  auto alive = alive_;
  auto epoch = epoch_;
  const uint64_t seen = *epoch_;
  bridge_.Submit([this, alive, epoch, seen] {
    // the lock ends with this block, before ReadSnapshot takes it again
    if (std::unique_lock<std::mutex> deviceLock;
        urnet::DeviceRemote* const lockedDevice = host_.LockedDevice(deviceLock)) {
      try {
        lockedDevice->resetReliabilityMetrics();
      } catch (const std::exception& e) {
        g_warning("developer: resetReliabilityMetrics threw: %s", e.what());
      } catch (...) {
        g_warning("developer: resetReliabilityMetrics threw");
      }
    }
    const Snapshot snap = ReadSnapshot();
    PostToMain([this, alive, epoch, seen, snap] {
      if (!*alive || *epoch != seen) return;
      ApplySnapshot(snap);
    });
  });
}

}  // namespace urnw
