// SPDX-License-Identifier: MPL-2.0
#include "ConnectCanvas.hpp"

#include <gtk/gtk.h>

#include <algorithm>
#include <cmath>

#include "ConnectorShape.hpp"
#include "Ui.hpp"
#include "UrMotion.hpp"

namespace urnw {
namespace {

// ---- 256-space constants (docs/parity/connect-canvas.md) --------------------
constexpr double kIosCanvas = 256.0;
constexpr double kMinSide = 168.0;
constexpr double kMaxSide = 288.0;
constexpr double kSidePad = 4.0;
constexpr double kBandPad = 12.0;

constexpr double kPulseD = 56.0, kCoreRingD = 52.0, kCoreGapD = 50.0, kCoreD = 48.0;
// the resting hero's static structure (windows cac798d): two orbits and a
// halo around the core, 1px hairlines; no animation
constexpr double kOrbit1D = 128.0, kOrbit2D = 192.0, kHaloD = 64.0;
constexpr double kOrbitAlpha = 0.08, kHaloAlpha = 0.35;
constexpr double kPulseScaleTo = 1.5, kPulseOpacityFrom = 0.5;
constexpr int kPulseMs = 1500, kIdlePulseBursts = 3;
constexpr int kStateFadeMs = 500;
constexpr int kBlobMs = 1000;
constexpr double kBlobD = 180.0;
constexpr int kGlyphDelayMs = 500, kGlyphFadeMs = 300;
constexpr double kGlyphSize = 32.0;
constexpr int kHoverMs = 180;
constexpr double kHoverScale = 1.03;
constexpr double kPointStep = 0.15;
constexpr size_t kMaxPoints = 1024;

// ground fixed: the hero sits on an opaque .ur-pane (the page color) by
// construction; the true even-odd clip removes the windows overlay's ground
// dependency. Every color is the scheme's in force at the draw. In light the
// globe is the connect shape's white (ThemePalette.hpp kUrConnectShape) and
// everything drawn inside it the light, dim values (the owner's revised
// light connect screen, 2026-12-07: "actually use a white connector shape,
// and use the dimmer dot colors ... only the cover colors should remain the
// undimmed brand colors"): the circle, its ring, halo and pulse the light
// connect circle #2A60FF, the added dots the dim green, the failed the dim
// red, the grid and its in-evaluation and unchosen dots light grey, and the
// wash, the orbits and the rim ink where they were white. The connected
// circles alone keep the brand colors in both schemes.
struct Rgb {
  double r, g, b;
};
// the grid's equator and meridian: the page's color cut through the dark
// globe; light grey on the light one
constexpr ThemedRgba kGridLine{RgbHex(0x101010), RgbHex(0xC9CCD1)};
// the lit globe base, resting and hovered: the palette's connect shape
constexpr ThemedRgba kGlobeFill = kUrConnectShape;
constexpr ThemedRgba kGlobeFillHover = kUrConnectShapeHover;
// the circle, its ring, halo and pulse: the electric blue in dark, the light
// connect circle on the white shape
constexpr ThemedRgba kElectric{RgbHex(0x0039DE), RgbHex(0x2A60FF)};
// the error and processing glyphs
constexpr ThemedRgba kFaint = kUrTextFaint;
// the focus ring, outside the shape: the app's one ring (ThemePalette.hpp
// kUrFocusRing), 2 px with a 2 px gap
constexpr ThemedRgba kFocusRing = kUrFocusRing;
// white on the dark globe, ink on the light one: the wash, the orbits, the rim
constexpr ThemedRgba kHairline{RgbHex(0xFFFFFF), RgbHex(0x101010)};
// An extender ring whose color the SDK did not fill in (an older SDK, a point
// built before the colors landed) still draws -- in this neutral. Dropping the
// ring would hide a live extender, which is the one thing the ring exists for.
constexpr ThemedRgba kExtenderRingFallback{RgbHex(0xF8F8F8), RgbHex(0x4A4D52)};

struct Argb {
  double a, r, g, b;
};
constexpr Argb kDotColorsDark[] = {
    {1.0, 0xEF / 255.0, 0xF7 / 255.0, 0xBB / 255.0},  // InEvaluation  kAccent
    {1.0, 0xFF / 255.0, 0x6C / 255.0, 0x58 / 255.0},  // EvaluationFailed  coral
    // NOT the same coral as EvaluationFailed, which is what it used to be.
    // NotAdded is the NORMAL outcome for most evaluated providers: the SDK
    // requests roughly double the window target (evaluationpoolmultiple=2) and
    // adds the best of them, so every surplus provider is healthy and simply
    // lost the race. Painting it identically to a failure made a WORKING full
    // window read as a wall of errors — the owner reported "they keep turning
    // red" on a session that was carrying traffic, and raising the window from
    // 2 to 6 tripled how many of these exist. Muted slate: present, evaluated,
    // not chosen.
    {1.0, 0x6B / 255.0, 0x72 / 255.0, 0x80 / 255.0},  // NotAdded  slate
    {1.0, 0x87 / 255.0, 0xFB / 255.0, 0x67 / 255.0},  // Added  green
    {0.0, 0x10 / 255.0, 0x10 / 255.0, 0x10 / 255.0},  // Removed  urBlack @ 0
};
// the same states inside the light connect shape, in the dim values: the
// grid's light grey for the providers in evaluation and the evaluated,
// unchosen ones ("use light gray grid not dark"), the map's red for a failed
// one, and the connected green (ThemePalette.hpp kUrConnectedGreen, the
// status dot's under the shape) for an added one
constexpr Argb kDotColorsLight[] = {
    {1.0, kUrGridDot.light.r, kUrGridDot.light.g, kUrGridDot.light.b},  // InEvaluation  the grid's dot grey
    {1.0, kUrFailed.light.r, kUrFailed.light.g, kUrFailed.light.b},  // EvaluationFailed  the failed role
    {1.0, kUrGridDot.light.r, kUrGridDot.light.g, kUrGridDot.light.b},  // NotAdded  the grid's dot grey
    {1.0, kUrConnectedGreen.light.r, kUrConnectedGreen.light.g, kUrConnectedGreen.light.b},  // Added
    {0.0, 0xE9 / 255.0, 0xEB / 255.0, 0xEF / 255.0},  // Removed  the shape @ 0
};
const Argb* DotColors() { return theme::LightInForce() ? kDotColorsLight : kDotColorsDark; }

// the five blob colors (index-stable; the shuffle permutes ORDER), the same in
// both schemes: the connected globe is the brand illustration
// (the light blue is the palette's connected light blue in light, ThemePalette.hpp
// kUrConnectedLightBlue: BlobColor)
constexpr Rgb kBlobColors[] = {
    {0xFF / 255.0, 0x6C / 255.0, 0x58 / 255.0},  // coral
    {0x87 / 255.0, 0xFB / 255.0, 0x67 / 255.0},  // green
    {0xDA / 255.0, 0xE2 / 255.0, 0xF9 / 255.0},  // light blue (the windows blend)
    {0xEF / 255.0, 0xF7 / 255.0, 0xBB / 255.0},  // accent
    {0xED / 255.0, 0x8F / 255.0, 0xFF / 255.0},  // pink
};
// A blob's color in the scheme in force: the brand colors in both, the light
// blue the palette's connected light blue (#D6E6F4 in light).
Rgb BlobColor(int index) {
  if (index == 2) {
    const Rgba lightBlue = kUrConnectedLightBlue;
    return Rgb{lightBlue.r, lightBlue.g, lightBlue.b};
  }
  return kBlobColors[index];
}
// offsets in canvas-widths (x side)
constexpr double kBlobEntry[][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}, {1, 0}};
constexpr double kBlobFinal[][2] = {{-1 / 3.5, -1.0 / 4}, {1.0 / 4, -1.0 / 3},
                                    {-1.0 / 3, 1.0 / 4},  {1.0 / 5, 1 / 2.5},
                                    {1.0 / 4, 0}};

double EaseOutCubic(double t) { return 1 - std::pow(1 - t, 3); }
double EaseInOutCubic(double t) {
  return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
}

}  // namespace

ConnectCanvas::ConnectCanvas() {
  set_overflow(Gtk::Overflow::HIDDEN);
  // decorative: everything interactive lives on the hero button around it
  gtk_accessible_update_state(GTK_ACCESSIBLE(gobj()), GTK_ACCESSIBLE_STATE_HIDDEN, TRUE, -1);
  ShuffleBlobs();
}

// The ONE reduce-motion choke point (UrMotion.hpp): GNOME's
// enable-animations, surfaced to GTK as gtk-enable-animations, true on any
// read failure. Off means motion GONE, not slower — every gated path here
// renders an instant, fully correct final state.
bool ConnectCanvas::AnimationsEnabled() { return motion::ShouldAnimate(); }

// width is the driven dimension; the canvas writes its own height
void ConnectCanvas::measure_vfunc(Gtk::Orientation orientation, int for_size, int& minimum,
                                  int& natural, int& minimum_baseline,
                                  int& natural_baseline) const {
  minimum_baseline = natural_baseline = -1;
  if (orientation == Gtk::Orientation::HORIZONTAL) {
    minimum = static_cast<int>(kMinSide + 2 * kSidePad);
    natural = static_cast<int>(kMaxSide + 2 * kSidePad);
  } else {
    const double w = for_size > 0 ? for_size : kMaxSide + 2 * kSidePad;
    const double side = std::clamp(w - 2 * kSidePad, kMinSide, kMaxSide);
    minimum = natural = static_cast<int>(side + 2 * kBandPad);
  }
}

// ---- state machine ----------------------------------------------------------

void ConnectCanvas::SetState(State state) {
  if (state_ == state) return;
  const bool leavingLive = (state_ == State::Connecting || state_ == State::Connected);
  const bool enteringLive = (state == State::Connecting || state == State::Connected);
  if (leavingLive && !enteringLive) ClearPoints();
  const bool wasConnecting = (state_ == State::Connecting);
  state_ = state;
  // ENTERING Connecting: fold in the grid that is already in hand. The page
  // pushes the grid before the state, so without this the dots wait for the
  // NEXT SDK push — and on a session whose grid has settled (the feed goes
  // quiet once the window stops changing) that push may never come, leaving a
  // bare lattice under "Connecting to providers" for the whole session.
  if (state == State::Connecting && !wasConnecting) ApplyGrid();
  // Connected FREEZES the grid (§7.1): SetGrid stops taking pushes, so settle
  // what is on the canvas — the connected state then costs nothing per tick,
  // and the last frame before the circles slide over it is a complete grid
  // rather than one caught half grown-in.
  if (state == State::Connected) SettleDots();

  // fade targets (500ms ease-in-out crossfade)
  idleFadeFrom_ = idleOpacity_;
  gridFadeFrom_ = gridOpacity_;
  idleTarget_ = (state == State::Disconnected) ? 1.0 : 0.0;
  gridTarget_ = (state == State::Connecting || state == State::Connected) ? 1.0 : 0.0;
  fadeStartUs_ = -1;  // stamped on the first anim frame

  // blobs
  RunBlobs(state == State::Connected);

  // glyph (500ms delay + 300ms fade); leaving a blocked state hides at once
  const bool glyphNow = (state == State::Error || state == State::Processing);
  if (glyphNow && !glyphShown_) {
    glyphShown_ = true;
    glyphShownAtUs_ = 0;  // stamped on the first anim frame
    glyphOpacity_ = 0.0;
  } else if (!glyphNow) {
    glyphShown_ = false;
    glyphOpacity_ = 0.0;
  }

  // pulse
  pulseBurstsLeft_ = 0;
  pulseOpacity_ = 0.0;
  pulseScale_ = 1.0;
  if (state == State::Disconnected) StartIdlePulse();

  if (!AnimationsEnabled() || !presenting_) {
    // snap: motion GONE, not reduced
    idleOpacity_ = idleTarget_;
    gridOpacity_ = gridTarget_;
    glyphOpacity_ = glyphShown_ ? 1.0 : 0.0;
    blobProgress_ = blobsIn_ ? 1.0 : 0.0;
    blobsVisible_ = blobsIn_;
    SettleDots();  // the dot layer snaps with everything else
    queue_draw();
    return;
  }
  EnsureAnimClock();
}

void ConnectCanvas::SetGrid(const std::vector<urnet::ProviderGridPoint>& points,
                            int64_t gridWidth, int64_t gridHeight) {
  // ALWAYS CACHE, EVEN OUTSIDE Connecting. The dots are the only part of this
  // canvas carrying live SDK data, and they were being dropped on the exact
  // frame that matters: ConnectPage::ApplyStats pushes the grid first and the
  // state last, so the push that arrives as the hero turns Connecting saw the
  // OLD state here and was discarded. Caching makes the order irrelevant.
  lastPoints_ = points;
  lastGridWidth_ = gridWidth;
  lastGridHeight_ = gridHeight;
  haveLastGrid_ = true;
  // ONE line, once per process, naming the three numbers that decide whether a
  // dot can be drawn at all. Without it "I see no provider dots" is not
  // falsifiable from a journal: an empty list, a zero-sized grid and a state
  // that never reaches Connecting all render the same bare lattice.
  if (!loggedFirstGrid_ && !points.empty()) {
    loggedFirstGrid_ = true;
    g_message("hero: first provider grid — points=%zu dims=%" G_GINT64_FORMAT "x%" G_GINT64_FORMAT
              " canvas_state=%d (dots draw only in state 1 = Connecting)",
              points.size(), gridWidth, gridHeight, static_cast<int>(state_));
  }
  // iOS freezes the grid the instant the connection lands
  if (state_ != State::Connecting) return;
  ApplyGrid();
}

void ConnectCanvas::ApplyGrid() {
  if (!haveLastGrid_) return;
  const std::vector<urnet::ProviderGridPoint>& points = lastPoints_;
  gridWidth_ = lastGridWidth_;
  gridHeight_ = lastGridHeight_;
  // A ZERO-SIZED GRID MUST NOT SILENTLY ERASE A POPULATED ONE. The draw path
  // sizes cells by max(gridWidth_, gridHeight_) and skips the whole dot loop
  // when that is 0, so a feed that reports points but no dimensions (the
  // DeviceRemote path has no obligation to fill them, and a 0 is what an
  // unset int64 marshals as) renders a fully populated grid as the BARE
  // LATTICE — indistinguishable from "no providers". Derive the extent from
  // the points themselves, which is the one source that cannot be missing
  // when there is anything to draw.
  if (gridWidth_ <= 0 && gridHeight_ <= 0) {
    int64_t maxX = 0, maxY = 0;
    for (const auto& p : points) {
      maxX = std::max<int64_t>(maxX, p.X);
      maxY = std::max<int64_t>(maxY, p.Y);
    }
    gridWidth_ = maxX + 1;
    gridHeight_ = maxY + 1;
  }

  // The reduce-motion / not-presenting rule (§5's fade-helper semantics) as it
  // applies to the dot layer. A dot is born at scale 0 and grown in by Tick()
  // — and Tick() is the page's shared ~10 fps clock, which runs under EXACTLY
  // the condition below (ConnectPage::UpdateClock drives Tick() and
  // SetPresentationActive from one boolean). So off that condition the
  // grow-in has nothing to advance it, and a fully populated grid draws as the
  // BARE LATTICE, indefinitely — the reported "no provider dots at all".
  // Snapping is also what motion-off means: an instant, fully correct state.
  const bool animate = presenting_ && AnimationsEnabled();

  // the diff: key by ClientId else "x,y"
  std::map<std::string, const urnet::ProviderGridPoint*> incoming;
  for (const auto& p : points) {
    if (incoming.size() >= kMaxPoints) break;  // malformed-push guard
    std::string key = (p.ClientId && !p.ClientId->empty())
                          ? *p.ClientId
                          : std::to_string(p.X) + "," + std::to_string(p.Y);
    incoming[std::move(key)] = &p;
  }
  auto parseState = [](const std::string& s) {
    if (s == "InEvaluation") return PointState::InEvaluation;
    if (s == "EvaluationFailed") return PointState::EvaluationFailed;
    if (s == "NotAdded") return PointState::NotAdded;
    if (s == "Added") return PointState::Added;
    if (s == "Removed") return PointState::Removed;
    return PointState::InEvaluation;  // unknown must not render as accepted
  };
  for (const auto& [key, p] : incoming) {
    auto it = dots_.find(key);
    if (it == dots_.end()) {
      Dot dot;
      dot.x = p->X;
      dot.y = p->Y;
      dot.state = dot.previous = parseState(p->State);
      dot.colorProgress = 1.0;
      dot.sizeProgress = animate ? 0.0 : 1.0;  // grow-in, or born settled
      dot.extenderColors = extender::PairColors(p->ExtenderIps, p->ExtenderColorHexes);
      dots_.emplace(key, std::move(dot));
    } else {
      it->second.x = p->X;
      it->second.y = p->Y;
      // The extender set turns over on transport migration (K1: briefly two),
      // so it is re-read on every push rather than only at birth.
      it->second.extenderColors = extender::PairColors(p->ExtenderIps, p->ExtenderColorHexes);
      const PointState next = parseState(p->State);
      if (next != it->second.state) {
        // unanimated, the blend has no frames to run through: land on the new
        // colour outright rather than leaving a stranded previous state
        it->second.previous = animate ? it->second.state : next;
        it->second.state = next;
        it->second.colorProgress = animate ? 0.0 : 1.0;
      }
    }
  }
  // missing keys fade out through Removed rather than vanishing between frames
  for (auto it = dots_.begin(); it != dots_.end();) {
    Dot& dot = it->second;
    if (incoming.find(it->first) != incoming.end()) {
      ++it;
      continue;
    }
    if (!animate) {
      // no frames to fade through, and nothing would ever delete it
      it = dots_.erase(it);
      continue;
    }
    if (dot.state != PointState::Removed) {
      dot.previous = dot.state;
      dot.state = PointState::Removed;
      dot.colorProgress = 0.0;
    }
    ++it;
  }
  if (!animate) {
    // the whole layer is already at its pose (and any transition left over
    // from a presenting spell earlier is not going to be advanced either)
    SettleDots();
    queue_draw();
    return;
  }
  dotsAnimating_ = false;
  for (const auto& [key, dot] : dots_) {
    if (dot.colorProgress < 1.0 || dot.sizeProgress < 1.0) {
      dotsAnimating_ = true;
      break;
    }
  }
  queue_draw();
}

void ConnectCanvas::Tick() {
  if (!dotsAnimating_ || !presenting_) return;
  bool still = false;
  for (auto it = dots_.begin(); it != dots_.end();) {
    Dot& dot = it->second;
    dot.colorProgress = std::min(1.0, dot.colorProgress + kPointStep);
    dot.sizeProgress = std::min(1.0, dot.sizeProgress + kPointStep);
    if (dot.state == PointState::Removed && dot.colorProgress >= 1.0 &&
        dot.sizeProgress >= 1.0) {
      it = dots_.erase(it);
      continue;
    }
    if (dot.colorProgress < 1.0 || dot.sizeProgress < 1.0) still = true;
    ++it;
  }
  dotsAnimating_ = still;
  queue_draw();
}

void ConnectCanvas::ClearPoints() {
  dots_.clear();
  dotsAnimating_ = false;
  // and the cache with them: §5 wants the next connect to grow the grid in
  // FROM NOTHING, so a replay must never resurrect the previous session's
  // providers on the next Connecting.
  lastPoints_.clear();
  lastGridWidth_ = lastGridHeight_ = 0;
  haveLastGrid_ = false;
}

// Every dot at its settled pose, nothing left to animate. Used wherever a dot
// transition would otherwise be stranded mid-flight with no clock to finish
// it: motion off, the canvas not presenting, the window coming back from the
// tray (settle, never replay — §8's rule for the circles, same doctrine), and
// the Connected freeze, which §7.1 wants settling to zero per-tick work.
void ConnectCanvas::SettleDots() {
  for (auto it = dots_.begin(); it != dots_.end();) {
    Dot& dot = it->second;
    if (dot.state == PointState::Removed) {
      it = dots_.erase(it);  // its entire transition WAS the fade-out
      continue;
    }
    dot.previous = dot.state;
    dot.colorProgress = 1.0;
    dot.sizeProgress = 1.0;
    ++it;
  }
  dotsAnimating_ = false;
}

void ConnectCanvas::SetHovered(bool hovered) {
  if (hovered_ == hovered) return;
  hovered_ = hovered;
  hoverFrom_ = hoverScale_;
  hoverTo_ = hovered ? kHoverScale : 1.0;
  hoverStartUs_ = -1;
  // pointer ARRIVAL re-arms the bounded pulse burst (Disconnected only)
  if (hovered && state_ == State::Disconnected) {
    StartIdlePulse();
  } else if (!hovered) {
    pulseBurstsLeft_ = 0;
    pulseOpacity_ = 0.0;
  }
  if (!AnimationsEnabled() || !presenting_) {
    hoverScale_ = hoverTo_;
    queue_draw();
    return;
  }
  EnsureAnimClock();
}

void ConnectCanvas::SetFocusRingVisible(bool visible) {
  if (focusRing_ == visible) return;
  focusRing_ = visible;
  queue_draw();
}

void ConnectCanvas::SetPresentationActive(bool active) {
  if (presenting_ == active) return;
  presenting_ = active;
  if (!active) {
    pulseBurstsLeft_ = 0;
    pulseOpacity_ = 0.0;
    // The page's clock stops with the presentation, so a dot left mid-flight
    // here would still be mid-flight on the next frame anyone renders (a tray
    // thumbnail, the frame before the re-show settle). Land it now: dots
    // animate only while this canvas is presenting.
    SettleDots();
    return;
  }
  // re-shown: settle (never replay the blob entrance), then re-arm the pulse
  idleOpacity_ = idleTarget_;
  gridOpacity_ = gridTarget_;
  blobProgress_ = blobsIn_ ? 1.0 : 0.0;
  blobsVisible_ = blobsIn_;
  glyphOpacity_ = glyphShown_ ? 1.0 : 0.0;
  SettleDots();  // a grid pushed while hidden is complete on return, not growing
  if (state_ == State::Disconnected) StartIdlePulse();
  EnsureAnimClock();
  queue_draw();
}

void ConnectCanvas::StartIdlePulse() {
  if (!presenting_ || !AnimationsEnabled() || state_ != State::Disconnected) {
    pulseOpacity_ = 0.0;
    return;
  }
  pulseBurstsLeft_ = kIdlePulseBursts;
  pulseStartUs_ = -1;
  EnsureAnimClock();
}

void ConnectCanvas::ShuffleBlobs() {
  std::shuffle(blobColorOrder_.begin(), blobColorOrder_.end(), blobRng_);
  std::shuffle(blobOffsetOrder_.begin(), blobOffsetOrder_.end(), blobRng_);
}

void ConnectCanvas::RunBlobs(bool in) {
  if (blobsIn_ == in) return;
  blobsIn_ = in;
  if (!AnimationsEnabled() || !presenting_) {
    blobProgress_ = in ? 1.0 : 0.0;
    blobsVisible_ = in;
    queue_draw();
    return;
  }
  if (in) ShuffleBlobs();  // reshuffle on every out->in
  blobsVisible_ = true;
  blobFrom_ = blobProgress_;
  blobTo_ = in ? 1.0 : 0.0;
  blobStartUs_ = -1;
  EnsureAnimClock();
}

// ---- the animation clock ----------------------------------------------------

void ConnectCanvas::EnsureAnimClock() {
  // INVALIDATE FIRST, ALWAYS. Every animated path (SetState, RunBlobs,
  // StartIdlePulse, SetHovered) ends here and paints NOTHING itself: the new
  // pose reaches the screen only through the tick callback below. GTK4 caches
  // this widget's render node, so a state change that never gets a frame keeps
  // the PREVIOUS pose on screen while the rest of the page repaints — measured
  // on the owner's first auto-connect: the headline read "Connected" over a
  // hero still drawing the Connecting lattice, with the blobs parked at
  // progress 0 (outside the globe clip, i.e. invisible).
  //
  // It is also the only thing that can rescue an arming that latched:
  // animClockActive_ goes true the moment a callback is ADDED and is cleared
  // only from inside a callback that has RUN, so between those two points
  // every EnsureAnimClock() is a no-op that installs nothing and — without
  // this line — schedules nothing either. queue_draw() requests the frame
  // whose UPDATE phase runs the pending callback, so a stranded animation
  // resumes on the next frame instead of never.
  queue_draw();
  if (animClockActive_) return;
  animClockActive_ = true;
  add_tick_callback([this](const Glib::RefPtr<Gdk::FrameClock>& clock) -> bool {
    const bool active = AnimStep(clock->get_frame_time());
    queue_draw();
    if (!active) animClockActive_ = false;
    return active;
  });
}

bool ConnectCanvas::AnimStep(gint64 nowUs) {
  bool active = false;
  auto progress = [nowUs](gint64& startUs, int durationMs) {
    if (startUs < 0) startUs = nowUs;
    return std::min(1.0, static_cast<double>(nowUs - startUs) / (durationMs * 1000.0));
  };

  // state crossfade
  if (idleOpacity_ != idleTarget_ || gridOpacity_ != gridTarget_) {
    const double t = EaseInOutCubic(progress(fadeStartUs_, kStateFadeMs));
    idleOpacity_ = idleFadeFrom_ + (idleTarget_ - idleFadeFrom_) * t;
    gridOpacity_ = gridFadeFrom_ + (gridTarget_ - gridFadeFrom_) * t;
    if (t < 1.0) active = true;
  }

  // pulse: repeated bounded bursts, opacity = 1.5 - scale throughout
  if (pulseBurstsLeft_ > 0) {
    const double t = EaseOutCubic(progress(pulseStartUs_, kPulseMs));
    pulseScale_ = 1.0 + (kPulseScaleTo - 1.0) * t;
    pulseOpacity_ = kPulseOpacityFrom * (1.0 - t);
    if (t >= 1.0) {
      --pulseBurstsLeft_;
      pulseStartUs_ = -1;
      if (pulseBurstsLeft_ == 0) {
        pulseScale_ = 1.0;
        pulseOpacity_ = 0.0;
      }
    }
    if (pulseBurstsLeft_ > 0) active = true;
  }

  // blob slide
  if (blobProgress_ != blobTo_) {
    const double t = EaseInOutCubic(progress(blobStartUs_, kBlobMs));
    blobProgress_ = blobFrom_ + (blobTo_ - blobFrom_) * t;
    if (t < 1.0) {
      active = true;
    } else if (!blobsIn_) {
      blobsVisible_ = false;  // hide when parked (guarded: state may have flipped)
    }
  }

  // hover lift
  if (hoverScale_ != hoverTo_) {
    const double t = EaseOutCubic(progress(hoverStartUs_, kHoverMs));
    hoverScale_ = hoverFrom_ + (hoverTo_ - hoverFrom_) * t;
    if (t < 1.0) active = true;
  }

  // glyph entrance: 500ms delay then 300ms fade
  if (glyphShown_ && glyphOpacity_ < 1.0) {
    if (glyphShownAtUs_ == 0) glyphShownAtUs_ = nowUs;
    const gint64 sinceMs = (nowUs - glyphShownAtUs_) / 1000;
    if (sinceMs >= kGlyphDelayMs) {
      glyphOpacity_ = EaseInOutCubic(
          std::min(1.0, static_cast<double>(sinceMs - kGlyphDelayMs) / kGlyphFadeMs));
    }
    if (glyphOpacity_ < 1.0) active = true;
  }

  return active;
}

// ---- drawing ----------------------------------------------------------------

// The ur-globe silhouette in its 32x32 box: ONE definition, in
// ConnectorShape.hpp, shared with the login carousel's mask and the extender
// share code's centre glyph. This stays as the canvas's own entry point
// because the focus ring and the clip both call it.
void ConnectCanvas::AddGlobePath(const Cairo::RefPtr<Cairo::Context>& cr, double originX,
                                 double originY, double side) const {
  AddConnectorPath(cr, originX, originY, side);
}

void ConnectCanvas::snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) {
  const double w = get_width();
  const double h = get_height();
  if (w <= 0 || h <= 0) return;
  const graphene_rect_t bounds{{0, 0}, {static_cast<float>(w), static_cast<float>(h)}};
  // gtk_snapshot_append_cairo hands back a borrowed cairo_t; wrap WITHOUT
  // taking ownership (the snapshot destroys it when the node is finished).
  cairo_t* raw = gtk_snapshot_append_cairo(snapshot->gobj(), &bounds);
  auto cr = Cairo::RefPtr<Cairo::Context>(new Cairo::Context(raw, /*has_reference=*/false));
  DrawCanvas(cr, w, h);
  cairo_destroy(raw);
}

void ConnectCanvas::DrawCanvas(const Cairo::RefPtr<Cairo::Context>& cr, double width,
                               double height) {
  const double side = std::clamp(width - 2 * kSidePad, kMinSide, kMaxSide);
  const double s = side / kIosCanvas;
  const double ox = (width - side) / 2.0;
  const double oy = (height - side) / 2.0;
  const double cx = ox + side / 2.0, cy = oy + side / 2.0;

  const Rgba gridLine = kGridLine;
  const Rgba base = hovered_ ? kGlobeFillHover : kGlobeFill;
  const Rgba restingBase = kGlobeFill;  // coreGap keeps the resting base
  const Rgba electric = kElectric;
  const Rgba faint = kFaint;
  const Rgba focusRing = kFocusRing;
  const Rgba hairline = kHairline;
  const Argb* dotColors = DotColors();

  // keyboard focus ring: OUTSIDE the clip, the silhouette at side+8
  if (focusRing_) {
    cr->save();
    // 2 px wide, 2 px out from the silhouette: its middle 3 px out
    const double ringSide = side + 6;
    AddGlobePath(cr, cx - ringSide / 2.0, cy - ringSide / 2.0, ringSide);
    cr->set_source_rgb(focusRing.r, focusRing.g, focusRing.b);
    cr->set_line_width(2.0);  // unscaled
    cr->stroke();
    cr->restore();
  }

  cr->save();
  // hover lift: whole-globe center scale
  if (hoverScale_ != 1.0) {
    cr->translate(cx, cy);
    cr->scale(hoverScale_, hoverScale_);
    cr->translate(-cx, -cy);
  }
  // the true even-odd clip to the globe (visually identical to the windows
  // square-minus-globe overlay, minus the ground-color dependency)
  AddGlobePath(cr, ox, oy, side);
  cr->clip();

  // 1) globeFill — the lit globe base
  cr->set_source_rgb(base.r, base.g, base.b);
  cr->paint();

  // 2) gridLayer (connector lattice + live dots)
  if (gridOpacity_ > 0.01) {
    cr->push_group();
    // 2a wash: globe path filled white (ink in light) @4% — under the clip a
    // plain paint is identical
    cr->set_source_rgba(hairline.r, hairline.g, hairline.b, 0.04);
    cr->paint();
    // 2b equator: band top 126·s, height 2·s, the grid's line (the page color
    // in dark, light grey in light)
    cr->set_source_rgb(gridLine.r, gridLine.g, gridLine.b);
    cr->rectangle(ox, oy + 126 * s, side, 2 * s);
    cr->fill();
    // 2c meridian: centered ellipse rx 51.5·s ry 127·s, stroke 2·s
    cr->save();
    cr->translate(cx, cy);
    cr->scale(51.5 * s, 127 * s);
    cr->arc(0, 0, 1.0, 0, 2 * G_PI);
    cr->restore();
    cr->set_line_width(2 * s);
    cr->stroke();
    // 2d the live provider dots
    const int64_t cols = std::max<int64_t>(std::max(gridWidth_, gridHeight_), 0);
    if (cols > 0 && !dots_.empty()) {
      const double cell = side / static_cast<double>(cols);
      for (const auto& [key, dot] : dots_) {
        const Argb from = dotColors[static_cast<int>(dot.previous)];
        const Argb to = dotColors[static_cast<int>(dot.state)];
        const double t = dot.colorProgress;
        const double a = from.a + (to.a - from.a) * t;
        if (a <= 0.001 && dot.colorProgress >= 1.0) continue;
        const double scale = EaseInOutCubic(dot.sizeProgress);
        if (scale <= 0.001) continue;
        // EXTENDER.md K2: one ring per extender ip in its own color, the
        // outermost pinned to the cell edge, the FILL shrinking to make room.
        // Radii come out of the pure geometry at full size and are multiplied
        // by the dot's own grow-in scale here, so rings arrive and leave with
        // the dot instead of popping in around it.
        const extender::Rings rings = extender::RingsFor(cell, dot.extenderColors);
        const double dotCx = ox + dot.x * cell + cell / 2.0;
        const double dotCy = oy + dot.y * cell + cell / 2.0;
        cr->set_source_rgba(from.r + (to.r - from.r) * t, from.g + (to.g - from.g) * t,
                            from.b + (to.b - from.b) * t, a);
        cr->arc(dotCx, dotCy, rings.dotRadius * scale, 0, 2 * G_PI);
        cr->fill();
        for (const auto& ring : rings.rings) {
          const Rgba color = ParseHexColor(ring.colorHex, kExtenderRingFallback);
          // the ring fades with the dot (a Removed dot takes its rings with it)
          cr->set_source_rgba(color.r, color.g, color.b, color.a * a);
          cr->set_line_width(ring.lineWidth * scale);
          if (ring.dashed) {
            cr->set_dash(std::vector<double>{extender::kCollapsedDashOn * scale,
                                             extender::kCollapsedDashOff * scale},
                         0.0);
          } else {
            cr->unset_dash();
          }
          cr->arc(dotCx, dotCy, ring.radius * scale, 0, 2 * G_PI);
          cr->stroke();
        }
        cr->unset_dash();
      }
    }
    cr->pop_group_to_source();
    cr->paint_with_alpha(gridOpacity_);
  }

  // 3) blobLayer — five opaque 180pt circles above the grid
  if (blobsVisible_) {
    for (int i = 0; i < 5; ++i) {
      const double* entry = kBlobEntry[blobOffsetOrder_[i]];
      const double* fin = kBlobFinal[blobOffsetOrder_[i]];
      const double t = blobProgress_;
      const double bx = cx + (entry[0] + (fin[0] - entry[0]) * t) * side;
      const double by = cy + (entry[1] + (fin[1] - entry[1]) * t) * side;
      const Rgb color = BlobColor(blobColorOrder_[i]);
      cr->set_source_rgb(color.r, color.g, color.b);
      cr->arc(bx, by, (kBlobD * s) / 2.0, 0, 2 * G_PI);
      cr->fill_preserve();
      // in light, a 1 px ring of ink at 24% so the pale circles keep an edge on
      // the white shape (ThemePalette.hpp kUrConnectedRing); none in dark
      const Rgba ring = kUrConnectedRing;
      if (ring.a > 0) {
        cr->set_source_rgba(ring.r, ring.g, ring.b, ring.a);
        cr->set_line_width(1.0);  // unscaled hairline
        cr->stroke();
      } else {
        cr->begin_new_path();
      }
    }
  }

  // 4) idleLayer — orbits, halo, pulse, coreRing, coreGap, core
  if (idleOpacity_ > 0.01) {
    cr->push_group();
    // the two orbits (white, ink in light, @ 8%) and the core's halo (electric
    // blue @ 35%):
    // static hairlines that fade with the layer, so only Disconnected shows
    // them. They speak the pulse's sonar language while it rests.
    cr->set_line_width(1.0);  // unscaled hairline
    cr->set_source_rgba(hairline.r, hairline.g, hairline.b, kOrbitAlpha);
    cr->arc(cx, cy, kOrbit1D * s / 2.0, 0, 2 * G_PI);
    cr->stroke();
    cr->arc(cx, cy, kOrbit2D * s / 2.0, 0, 2 * G_PI);
    cr->stroke();
    cr->set_source_rgba(electric.r, electric.g, electric.b, kHaloAlpha);
    cr->arc(cx, cy, kHaloD * s / 2.0, 0, 2 * G_PI);
    cr->stroke();
    if (pulseOpacity_ > 0.001) {
      cr->set_source_rgba(electric.r, electric.g, electric.b, pulseOpacity_);
      cr->arc(cx, cy, (kPulseD * s / 2.0) * pulseScale_, 0, 2 * G_PI);
      cr->fill();
    }
    cr->set_source_rgb(electric.r, electric.g, electric.b);
    cr->set_line_width(4 * s);
    cr->arc(cx, cy, kCoreRingD * s / 2.0, 0, 2 * G_PI);
    cr->stroke();
    cr->set_source_rgb(restingBase.r, restingBase.g, restingBase.b);
    cr->set_line_width(2 * s);
    cr->arc(cx, cy, kCoreGapD * s / 2.0, 0, 2 * G_PI);
    cr->stroke();
    cr->set_source_rgb(electric.r, electric.g, electric.b);
    cr->arc(cx, cy, kCoreD * s / 2.0, 0, 2 * G_PI);
    cr->fill();
    cr->pop_group_to_source();
    cr->paint_with_alpha(idleOpacity_);
  }

  // 5) glyph — error/processing icon, faint, centered, 32·s
  if (glyphOpacity_ > 0.01) {
    cr->set_source_rgba(faint.r, faint.g, faint.b, glyphOpacity_);
    const double g = kGlyphSize * s;
    cr->set_line_width(2.5 * s);
    if (state_ == State::Error) {
      // warning triangle + bang
      cr->move_to(cx, cy - g / 2.0);
      cr->line_to(cx + g / 2.0, cy + g / 2.0);
      cr->line_to(cx - g / 2.0, cy + g / 2.0);
      cr->close_path();
      cr->stroke();
      cr->move_to(cx, cy - g / 8.0);
      cr->line_to(cx, cy + g / 6.0);
      cr->stroke();
      cr->arc(cx, cy + g / 3.2, 1.4 * s, 0, 2 * G_PI);
      cr->fill();
    } else if (state_ == State::Processing) {
      // clock: circle + hands
      cr->arc(cx, cy, g / 2.0, 0, 2 * G_PI);
      cr->stroke();
      cr->move_to(cx, cy);
      cr->line_to(cx, cy - g / 3.2);
      cr->stroke();
      cr->move_to(cx, cy);
      cr->line_to(cx + g / 4.0, cy + g / 8.0);
      cr->stroke();
    }
  }

  cr->restore();

  // 6) rim — the shape's outer edge, the silhouette as a hairline in every
  // state (ThemePalette.hpp kUrConnectShapeEdge: white @ 12% in dark, ink @
  // 16% in light and 24% under the pointer), so the connected circles end on
  // a clean edge and the white shape keeps one on the page. Drawn after
  // the clip, which would cut its outer half; the hover lift still applies.
  cr->save();
  if (hoverScale_ != 1.0) {
    cr->translate(cx, cy);
    cr->scale(hoverScale_, hoverScale_);
    cr->translate(-cx, -cy);
  }
  AddGlobePath(cr, ox, oy, side);
  const Rgba edge = hovered_ ? kUrConnectShapeEdgeHover : kUrConnectShapeEdge;
  cr->set_source_rgba(edge.r, edge.g, edge.b, edge.a);
  cr->set_line_width(1.0);  // unscaled hairline
  cr->stroke();
  cr->restore();
}

}  // namespace urnw
