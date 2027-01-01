// The compute balance bar on a display, by the app's own objects: how it draws each state in
// both schemes, that nothing on its page moves as the amount comes, that it stands whole
// with the largest amount and twice the text size, that it takes no room where it isn't
// shown, that it is there only while the sidecar's shell is open, and that a press on it
// opens the compute balance from each place that has one and leads back there. And the
// refund of a credit, on that page's Credits, and pay as you go, both with a fake
// controller: nothing is bought or changed. Without a display it is skipped (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "DrawnFrames.hpp"
#include "MainWindow.hpp"
#include "Onboarding.hpp"
#include "SdkHost.hpp"
#include "ThemeHost.hpp"
#include "TransportBar.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"
#include "sidecar/ComputeBar.hpp"
#include "sidecar/ComputeBarFeed.hpp"
#include "sidecar/ComputeBarSamples.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/ScreenWindow.hpp"
#include "sidecar/bot/compute/ComputePreviews.hpp"
#include "sidecar/bot/compute/ComputeScreen.hpp"
#include "sidecar/bot/compute/PaygoPage.hpp"
#include "sidecar/bot/compute/RefundSheet.hpp"

namespace {

using namespace urnw::sidecar;

int failures = 0;
void Expect(bool holds, const std::string& what) {
  std::printf("%s  %s\n", holds ? "ok  " : "FAIL", what.c_str());
  std::fflush(stdout);
  if (!holds) ++failures;
}

// Closing the shell must release the legend and footer widgets while their row still exists.
void ClosingARowReleasesItsChildren() {
  const auto fill = [](urnw::WrapRow& row) {
    auto released = std::make_shared<int>(0);
    for (int i = 0; i < 2; ++i) {
      auto* child = Gtk::make_managed<Gtk::Box>();
      child->signal_destroy().connect([released] { ++*released; });
      row.Append(*child);
    }
    return released;
  };
  Gtk::Box parent;
  auto* managed = Gtk::make_managed<urnw::WrapRow>(12, 4);
  parent.append(*managed);
  const auto children = fill(*managed);
  parent.remove(*managed);
  Expect(*children == 2, "removing the managed row releases both children");

  std::shared_ptr<int> localChildren;
  {
    urnw::WrapRow local(12, 4);
    localChildren = fill(local);
  }
  Expect(*localChildren == 2, "a locally owned row releases both children");
}

// The delay and the next four frames share the caller's monotonic deadline.
int Settle(unsigned millis = 300, gint64 end = urnw::testing::FrameDeadline()) {
  const gint64 pause = std::min(end, g_get_monotonic_time() + millis * gint64{1000});
  while (g_get_monotonic_time() < pause) urnw::testing::DispatchFrameEvent(pause);
  return urnw::testing::DrawFrames(4, end);
}

// A busy computer can open a page late. Give the condition ten seconds in all.
bool SettleUntil(const std::function<bool()>& holds) {
  const gint64 end = urnw::testing::FrameDeadline();
  int frames = 0;
  int waits = 0;
  while (!holds()) {
    if (g_get_monotonic_time() >= end) {
      const std::string last = frames < 0 ? "no mapped window" : std::to_string(frames) + "/4 frames";
      std::fprintf(stderr, "condition still false after %d waits, last draw %s\n", waits, last.c_str());
      return false;
    }
    frames = Settle(100, end);
    ++waits;
  }
  return true;
}
void ExpectSoon(const std::function<bool()>& holds, const std::string& what) {
  Expect(SettleUntil(holds), what);
}
// Settles until a widget stays where it is. A page is placed anew once its window has its
// width, and a press on it goes lost with that.
bool Stays(Gtk::Widget& widget) {
  bool isMoved = true;
  bool settled = false;
  auto moves = widget.signal_unmap().connect([&isMoved] { isMoved = true; });
  const gint64 end = urnw::testing::FrameDeadline();
  while (isMoved && g_get_monotonic_time() < end) {
    isMoved = false;
    settled = Settle(300, end) == 4;
  }
  moves.disconnect();
  return settled && !isMoved;
}

// The first widget of a kind under `from`, on the screen.
template <typename Kind>
Kind* Find(Gtk::Widget& from, const std::function<bool(Kind&)>& is = {}) {
  auto* at = dynamic_cast<Kind*>(&from);
  if (at && at->get_mapped() && (!is || is(*at))) return at;
  for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (Kind* found = Find<Kind>(*child, is)) return found;
  }
  return nullptr;
}
template <typename Kind>
Kind* OpenWindow() {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    auto* kind = dynamic_cast<Kind*>(window);
    if (kind && kind->get_mapped()) return kind;
  }
  return nullptr;
}
bool Says(Gtk::Widget& from, const std::string& words) {
  return Find<Gtk::Label>(from, [&](Gtk::Label& label) { return label.get_text().raw() == words; });
}
bool IsNamed(Gtk::Widget& widget, const std::string& name) {
  char* other = gtk_test_accessible_check_property(
      GTK_ACCESSIBLE(widget.gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, name.c_str(), -1);
  if (other) std::printf("      it is named: %s\n", other);
  const bool named = other == nullptr;
  g_free(other);
  return named;
}

// Without the marks that keep a value's own direction, and with plain spaces.
std::string Plain(const Glib::ustring& text) {
  std::string plain;
  for (const gunichar c : text) {
    if (c == 0x2068 || c == 0x2069) continue;
    plain += c == 0x00a0 ? std::string(" ") : Glib::ustring(1, c).raw();
  }
  return plain;
}

// A bar over a line that must not move, in a window as wide as a small phone's page.
struct Shown {
  explicit Shown(const std::string& state, int width = 320) {
    source.Show(ComputeBarSample(state));
    bar = Gtk::make_managed<ComputeBar>(source);
    column.append(first);
    column.append(*bar);
    column.append(last);
    column.set_margin(8);
    window.set_default_size(width, 480);
    window.set_child(column);
    window.present();
    Settle();
  }
  ~Shown() { window.unset_child(); }
  void Show(const std::string& state) {
    source.Show(ComputeBarSample(state));
    Settle();
  }
  double LastTop() {
    double x = 0, y = 0;
    last.translate_coordinates(column, 0, 0, x, y);
    return y;
  }

  ComputeBarSource source;
  Gtk::Box column{Gtk::Orientation::VERTICAL, 12};
  Gtk::Label first{"over it"};
  Gtk::Label last{"under it"};
  ComputeBar* bar = nullptr;
  Gtk::Window window;
};

// The color at `part` of the bar's width, in the middle of its height.
urnw::Rgba ColorAt(ComputeBar& bar, double part) {
  auto* area = Find<Gtk::DrawingArea>(bar);
  const int width = area->get_width(), height = area->get_height();
  GdkPaintable* paintable = gtk_widget_paintable_new(GTK_WIDGET(area->gobj()));
  GtkSnapshot* snapshot = gtk_snapshot_new();
  gdk_paintable_snapshot(paintable, snapshot, width, height);
  GskRenderNode* node = gtk_snapshot_free_to_node(snapshot);
  g_object_unref(paintable);
  if (!node) return {};
  const graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, float(width), float(height));
  GdkTexture* texture = gsk_renderer_render_texture(
      gtk_native_get_renderer(gtk_widget_get_native(GTK_WIDGET(area->gobj()))), node, &bounds);
  gsk_render_node_unref(node);
  const int wide = gdk_texture_get_width(texture), high = gdk_texture_get_height(texture);
  std::vector<guchar> pixels(static_cast<size_t>(wide) * high * 4);
  gdk_texture_download(texture, pixels.data(), static_cast<gsize>(wide) * 4);
  g_object_unref(texture);
  // cairo's ARGB32 in this machine's order
  guint32 pixel = 0;
  const size_t at = (static_cast<size_t>(high / 2) * wide + static_cast<size_t>(part * wide)) * 4;
  std::memcpy(&pixel, pixels.data() + at, sizeof pixel);
  return {((pixel >> 16) & 0xff) / 255.0, ((pixel >> 8) & 0xff) / 255.0, (pixel & 0xff) / 255.0,
          (pixel >> 24) / 255.0};
}
bool Near(const urnw::Rgba& a, const urnw::Rgba& b) {
  const double most = 3.0 / 255;
  const bool near = std::abs(a.r - b.r) < most && std::abs(a.g - b.g) < most &&
                    std::abs(a.b - b.b) < most;
  if (!near) std::printf("      %s where %s was due\n", urnw::HexOf(a).c_str(), urnw::HexOf(b).c_str());
  return near;
}

void EachStateSaysWhatIsKnown() {
  Shown shown("content");
  Expect(Says(*shown.bar, "$12.40") && Says(*shown.bar, "Compute balance"),
         "the line has the name and what is available");
  Expect(Says(*shown.bar, "Used") && Says(*shown.bar, "Set aside") && Says(*shown.bar, "Available"),
         "the legend names the parts");
  Expect(IsNamed(*shown.bar,
                 "Compute balance: $3.10 used, $4.32 set aside, $12.40 available"),
         "a screen reader hears the three amounts");
  Expect(shown.bar->get_tooltip_text().find("Used since") == 0, "and from when Used counts");
  Expect(shown.bar->get_height() >= 48 && shown.bar->get_width() >= 48,
         "it is large enough to press");
  Expect(shown.bar->get_accessible_role() == Gtk::Accessible::Role::BUTTON, "it is a button");

  shown.Show("loading");
  Expect(Says(*shown.bar, "Loading...") && !Says(*shown.bar, "$0.00"),
         "no amount is said before it was read");
  shown.Show("empty");
  Expect(Says(*shown.bar, "$0.00") && IsNamed(*shown.bar,
                 "Compute balance: $0.00 used, $0.00 set aside, $0.00 available"),
         "somebody who bought nothing has zero");
  shown.Show("failed");
  Expect(!Says(*shown.bar, "$0.00") && !Says(*shown.bar, "Loading...") &&
             IsNamed(*shown.bar, "Compute balance"),
         "an unread balance has its name alone");
  shown.Show("below_zero");
  auto* amount = Find<Gtk::Label>(*shown.bar, [](Gtk::Label& label) {
    return label.get_text().find("1.20") != Glib::ustring::npos;
  });
  Expect(amount && amount->get_text() != "$1.20" && amount->has_css_class("danger"),
         "a balance below zero says so");
  shown.Show("content");
  amount = Find<Gtk::Label>(*shown.bar, [](Gtk::Label& l) { return l.get_text() == "$12.40"; });
  Expect(amount && !amount->has_css_class("danger"), "and no longer once it isn't");
}

void TheIncludedStorageComesFirst() {
  Shown shown("storage");
  const auto says = [&](const std::string& part) {
    return Find<Gtk::Label>(*shown.bar, [&](Gtk::Label& label) {
      return Plain(label.get_text()).find(part) != std::string::npos;
    });
  };
  auto* storage = says("Included storage 3.2 GB of 10 GB");
  auto* used = says("Used");
  Expect(storage && used, "the legend begins with the storage, in bytes");
  if (!storage || !used) return;
  double x = 0, y = 0;
  storage->translate_coordinates(*used, 0, 0, x, y);
  Expect(y < 0 || (y == 0 && x < 0), "before what was used of the balance");
  Expect(Says(*shown.bar, "$12.40"), "and the amount stays the balance's");
  Expect(Plain(ComputeBarWords(ComputeBarSample("storage"))) ==
             "Compute balance: 3.2 GB of 10 GB of included storage used. Then $3.10 used, $4.32 "
             "set aside, $12.40 available",
         "a screen reader hears it first");
  shown.Show("storage_unused");
  Expect(says("Included storage 0 B of 10 GB"), "none of it used");
  shown.Show("storage_full");
  Expect(says("Included storage 10 GB of 10 GB"), "all of it used");
  shown.Show("storage_above");
  Expect(says("Included storage 12.4 GB of 10 GB"), "more than it is said as it is");
  shown.Show("storage_alone");
  Expect(says("Included storage 3.2 GB of 10 GB") && Says(*shown.bar, "$0.00"),
         "it is there with no money at all");
  shown.Show("content");
  Expect(!says("Included storage"), "without included storage there are the three others alone");
}

void ItStartsWhereItsLanguageDoes() {
  Shown shown("storage", 640);
  shown.bar->set_direction(Gtk::TextDirection::RTL);
  auto* area = Find<Gtk::DrawingArea>(*shown.bar);
  area->set_direction(Gtk::TextDirection::RTL);
  area->get_parent()->set_direction(Gtk::TextDirection::RTL);
  Settle();
  Expect(Near(ColorAt(*shown.bar, 0.98), urnw::kUrComputeStorageUsed) &&
             Near(ColorAt(*shown.bar, 0.10), urnw::kUrDecor),
         "from right to left the storage is at the right");
}

void NothingMovesAsTheAmountComes() {
  Shown shown("loading");
  const double top = shown.LastTop();
  for (const char* state : {"content", "failed", "empty", "below_zero", "smallest_parts"}) {
    shown.Show(state);
    Expect(shown.LastTop() == top, std::string("what is under it stays in place: ") + state);
  }
  const auto gap = [&] {
    double x = 0, y = 0;
    shown.last.translate_coordinates(shown.first, 0, 0, x, y);
    return y - shown.first.get_height();
  };
  shown.Show("not_shown");
  Expect(!shown.bar->get_mapped() && gap() == shown.column.get_spacing(),
         "where it isn't shown it takes no room");
  shown.Show("content");
  Expect(shown.bar->get_mapped() && shown.LastTop() == top, "and it comes back in its place");
}

void ItsColorsAreItsOwnInBothSchemes() {
  Shown shown("content");
  for (const auto appearance : {urnw::theme::Appearance::Dark, urnw::theme::Appearance::Light}) {
    urnw::theme::ApplyAppearance(appearance);
    Settle();
    const std::string scheme =
        appearance == urnw::theme::Appearance::Dark ? "in the dark: " : "in the light: ";
    Expect(Near(ColorAt(*shown.bar, 0.08), urnw::kUrComputeUsed), scheme + "used");
    Expect(Near(ColorAt(*shown.bar, 0.27), urnw::kUrComputeSetAside), scheme + "set aside");
    Expect(Near(ColorAt(*shown.bar, 0.70), urnw::kUrDecor), scheme + "available is the track");
    shown.Show("storage");
    Expect(Near(ColorAt(*shown.bar, 0.02), urnw::kUrComputeStorageUsed) &&
               Near(ColorAt(*shown.bar, 0.08), urnw::kUrComputeStorageLeft) &&
               Near(ColorAt(*shown.bar, 0.20), urnw::kUrComputeUsed),
           scheme + "the storage is before what was used");
    shown.Show("content");
  }
  urnw::theme::ApplyAppearance(urnw::theme::Appearance::Dark);
  Settle();
}

int LettersHigh(Shown& shown, const char* words) {
  auto* label = Find<Gtk::Label>(
      *shown.bar, [words](Gtk::Label& at) { return at.get_text().raw() == words; });
  int wide = 0, high = 0;
  if (label) label->get_layout()->get_pixel_size(wide, high);
  return high;
}

void ItStandsWholeAtTwiceTheTextSize() {
  const auto settings = Gtk::Settings::get_default();
  int name = 0, key = 0;
  {
    Shown shown("content");
    name = LettersHigh(shown, "Compute balance");
    key = LettersHigh(shown, "Used");
  }
  settings->property_gtk_xft_dpi() = 2 * 96 * 1024;
  {
    Shown shown("content");
    Expect(name > 0 && LettersHigh(shown, "Compute balance") > name * 3 / 2 &&
               key > 0 && LettersHigh(shown, "Used") > key * 3 / 2,
           "its letters grow with the person's text size");
  }
  for (const char* state : {"largest", "loading", "content"}) {
    Shown shown(state);
    int least = 0, natural = 0, a = 0, b = 0;
    shown.bar->measure(Gtk::Orientation::HORIZONTAL, -1, least, natural, a, b);
    Expect(least <= 304 && shown.bar->get_width() <= 304,
           std::string("it fits a narrow page: ") + state + ", " + std::to_string(least));
    bool isWhole = true;
    Find<Gtk::Label>(*shown.bar, [&](Gtk::Label& label) {
      int wide = 0, high = 0;
      label.get_layout()->get_pixel_size(wide, high);
      if (label.get_layout()->is_ellipsized() || wide > label.get_width() + 1 ||
          high > label.get_height() + 1) {
        std::printf("      cut: %s\n", label.get_text().c_str());
        isWhole = false;
      }
      return false;
    });
    Expect(isWhole, std::string("each word is whole: ") + state);
  }
  settings->property_gtk_xft_dpi() = 96 * 1024;
  Settle();
}

void APressReadsWhatWasNotRead() {
  Shown shown("failed");
  int reads = 0, opens = 0;
  shown.source.retry = [&] { ++reads; };
  shown.source.open = [&](Gtk::Widget& bar) { opens += &bar == shown.bar ? 1 : 0; };
  shown.bar->activate();
  Settle();
  Expect(reads == 1 && opens == 1, "a press on an unread bar opens the page and reads again");
  shown.Show("content");
  shown.bar->activate();
  Settle();
  Expect(reads == 1 && opens == 2, "and on one that was read it only opens the page");
}

// Decision 1429: the compute balance shows only while the beta is on, which is while the
// shell is open. Nobody signed in, a guest, one who may ask, waits or is paused: to the app
// each of these is the closed shell, whatever else it says.
void ItShowsOnlyWhileTheBetaIsOn() {
  urnw::SdkHost sdk;
  Host host{sdk};
  Shown shown("not_shown");
  const double alone = shown.LastTop();
  ComputeBarFeed feed(host, shown.source);
  feed.ShowSample(ComputeBarSample("storage"));
  const auto isGone = [&] {
    Settle();
    return !shown.source.view().shown && !shown.bar->get_mapped() && shown.LastTop() == alone;
  };
  Expect(isGone(), "off: no bar, and no room for one");
  for (const char* state : {"off", "waiting", "paused", "starting", "ready"}) {
    ShellState preview;
    preview.state = state;
    host.ShowPreview(preview, /*open=*/false);
    Expect(isGone(), std::string("closed, and it says ") + state + ": no bar");
  }
  host.ShowPreview({});
  Settle();
  Expect(shown.source.view().shown && shown.bar->get_mapped() && shown.LastTop() > alone,
         "on: the bar comes at once");
  host.ShowPreview({}, /*open=*/false);
  Expect(isGone(), "off while it is drawn: it goes at once, and its room too");
  feed.ShowSample(ComputeBarSample("content"));
  feed.Refresh();
  Expect(isGone(), "and an answer that comes later brings nothing back");
}

// The page the bar opens, as its previews draw it.
struct Page {
  explicit Page(const std::string& name) {
    bot::AddComputePreviews(areas);
    const auto* preview = areas.FindPreview(name);
    Expect(preview != nullptr, "there is a preview " + name);
    if (!preview) return;
    screen = preview->detail({host, notices, {}, [this](Route route) { opened = route; }, {}, [] {}});
    window.set_default_size(700, 900);
    window.set_child(*screen);
    window.present();
    Settle(600);
  }
  bool Has(const std::string& words) {
    return Find<Gtk::Label>(window, [&](Gtk::Label& label) {
      return Plain(label.get_text()).find(words) != std::string::npos;
    });
  }
  void Press(const std::string& title) {
    auto* label = Find<Gtk::Label>(window, [&](Gtk::Label& at) { return at.get_text().raw() == title; });
    auto* row = label ? dynamic_cast<Gtk::ListBoxRow*>(label->get_ancestor(GTK_TYPE_LIST_BOX_ROW))
                      : nullptr;
    Expect(row != nullptr, "there is a row " + title);
    if (row) row->activate();
    Settle(600);
  }

  urnw::SdkHost sdk;
  Host host{sdk};
  Notices notices{host};
  Areas areas;
  Route opened;
  Screen* screen = nullptr;
  Gtk::Window window;
};

void TheBalancesPageBeginsWithTheSame() {
  Page page("compute-balance-account");
  Expect(Find<ComputeBarDrawing>(page.window) != nullptr, "the page begins with the bar");
  Expect(page.Has("This is used first."), "the storage says that it is used first");
  Expect(page.Has("3.2 GB of 10 GB"), "and how much of it is used");
  Expect(!page.Has("By agent") && !page.Has("By model"),
         "without a sidecar what only a device knows is left out");
  page.Press("Included storage");
  Expect(page.opened == Route{"ST3"}, "it leads to the storage");
}

void EveryCreditSaysWhatBecameOfIt() {
  {
    Page page("compute-balance-credits");
    for (const char* words :
         {"Added by your plan", "+$15.00", "$12.40 left", "Promotional credit", "$2.00 left",
          "Expires ", "Pay as you go", "Used up", "Removed: the payment was returned",
          "$15.00 refunded", "$5.00 left", "Added by support", "$4.12 expired",
          "Extended by 3 days while compute was unavailable"}) {
      Expect(page.Has(words), std::string("the credits say: ") + words);
    }
    Expect(!page.Has("$0.00"), "days that nobody could spend it have no amount");
  }
  Expect(Page("compute-balance-no-credits").Has("No credits yet."), "nothing was added yet");
  Expect(Page("compute-balance-credits-unread").Has("The credits couldn’t be read."),
         "an unread list says so");
  Page role("compute-balance-credits-role");
  Expect(role.Has("Your role can’t see this team’s credits."), "a role that can't see them");
}

// Only a credit that somebody gives back can be pressed, and it says until when.
void ACreditThatCanGoBackOpensTheWay() {
  Page page("compute-balance-credits");
  Expect(page.Has("Can be refunded until "), "a credit bought by card says until when");
  int ways = 0;
  std::function<void(Gtk::Widget&)> count = [&](Gtk::Widget& from) {
    auto* row = dynamic_cast<Row*>(&from);
    if (row && row->get_mapped() && row->get_activatable()) ++ways;
    for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
      count(*child);
    }
  };
  if (auto* credits = Find<WindowedList<urnet::SidecarComputeCreditRow>>(page.window)) {
    count(*credits);
  }
  Expect(ways == 2, "the card's and the store's credit can be pressed, and no other");
  page.Press("Bought");  // the first is the card's: the sdk answers it, and here is none
  Expect(!OpenWindow<bot::RefundSheet>() && !OpenWindow<bot::StoreRefundSheet>(),
         "the page asks the sdk, and draws no question of its own");
}

struct Asked {
  Asked() {
    window.present();
    Settle();
    sheet = std::make_unique<bot::RefundSheet>(
        window, [this](const std::string& revision) { sent.push_back(revision); },
        [this] { ++left; });
  }
  void Show(const urnet::SidecarComputeRefund& refund) {
    sheet->Show(refund);
    sheet->present();
    Settle();
  }
  bool Has(const std::string& words) {
    return Find<Gtk::Label>(*sheet, [&](Gtk::Label& label) {
      return Plain(label.get_text()).find(words) != std::string::npos;
    });
  }
  Gtk::Button* ButtonOf(const std::string& words) {
    return Find<Gtk::Button>(*sheet, [&](Gtk::Button& button) {
      return Plain(button.get_label()) == words;
    });
  }

  Gtk::Window window;
  std::vector<std::string> sent;
  int left = 0;
  std::unique_ptr<bot::RefundSheet> sheet;
};

void TheRefundIsAskedAndSaysWhatCameOfIt() {
  const char* const kGoes = "$20.66 goes back to the card";
  const char* const kFailed = "didn’t go through";
  const char* const kDone = "$20.66 refunded.";
  const char* const kUnknown = "We don’t know yet";
  Asked asked;
  asked.Show(bot::RefundSample(urnet::SidecarComputeActionNone));
  Expect(asked.Has(kGoes) && asked.Has("$4.34 stays in the balance") &&
             asked.Has("$0.00 of compute is left after that."),
         "the question says what goes back, what stays and what is left, also when it is nothing");
  auto* cancel = asked.ButtonOf("Cancel");
  Expect(cancel && asked.sheet->get_focus() == cancel, "Return alone refunds nothing");
  auto* act = asked.ButtonOf("Refund $20.66");
  Expect(act && act->get_sensitive(), "its button names the amount");
  if (act) act->activate();
  Settle();
  Expect(asked.sent == std::vector<std::string>{"r1"}, "it sends what is on the screen");

  asked.Show(bot::RefundSample(urnet::SidecarComputeActionSending));
  act = asked.ButtonOf("Refund $20.66");
  Expect(asked.Has(kGoes) && (!act || !act->get_sensitive()),
         "while it sends it takes no second press");

  asked.Show(bot::RefundSample(urnet::SidecarComputeActionUnknown));
  Expect(asked.Has(kUnknown) && !asked.Has(kFailed) && !asked.Has(kDone),
         "a lost answer is said as not known, neither failed nor done");
  Expect(asked.ButtonOf("Try again") && asked.ButtonOf("Cancel"), "it may be sent again, or left");

  auto changed = bot::RefundSample(urnet::SidecarComputeActionFailed);
  changed.revision = "r2";
  changed.amount_nano_usd = 18'000'000'000;
  asked.Show(changed);
  Expect(asked.Has("The amount changed") && !asked.Has(kUnknown), "another amount is said");
  act = asked.ButtonOf("Refund $18.00");
  if (act) act->activate();
  Settle();
  Expect(asked.sent == std::vector<std::string>{"r1", "r2"}, "and sent as it is now");

  auto refused = changed;
  refused.revision.clear();
  refused.error_id = urnet::SidecarComputeErrorMayNotRefund;
  asked.Show(refused);
  Expect(asked.Has("Only an Owner or a Billing admin can refund a credit.") &&
             !asked.Has("goes back") && asked.ButtonOf("Done") &&
             !asked.ButtonOf("Refund $18.00"),
         "with nothing to send there is only Done");

  asked.Show(bot::RefundSample(urnet::SidecarComputeActionDone));
  Expect(asked.Has(kDone) && !asked.Has("goes back") && !asked.ButtonOf("Cancel"),
         "once it is made it says that alone");
  if (auto* done = asked.ButtonOf("Done")) done->activate();
  Settle();
  Expect(asked.left == 1 && !asked.sheet->get_visible() && asked.sent.size() == 2,
         "Done closes the question");

  Asked other;
  other.Show(bot::RefundSample(urnet::SidecarComputeActionSending));
  other.sheet->close();
  Settle();
  Expect(other.left == 1 && other.sent.empty() && !other.sheet->get_visible(),
         "it can be closed while it sends, which sends nothing");
}

void AStoreGivesBackWhatItSold() {
  Gtk::Window window;
  window.present();
  Settle();
  for (const auto& [store, words, button, address] :
       {std::tuple{urnet::SidecarComputeRefundByAppStore, "bought in the App Store", "Ask Apple",
                   urnet::SidecarComputeRefundAppStoreUrl},
        std::tuple{urnet::SidecarComputeRefundByGooglePlay, "bought in Google Play", "Ask Google",
                   urnet::SidecarComputeRefundGooglePlayUrl}}) {
    std::vector<std::string> opened;
    bot::StoreRefundSheet sheet(window, store,
                                [&](const std::string& page) { opened.push_back(page); });
    sheet.present();
    Settle();
    Expect(Find<Gtk::Label>(sheet, [words = std::string(words)](Gtk::Label& label) {
             return label.get_text().raw().find(words) != std::string::npos;
           }) != nullptr,
           std::string("it says who decides: ") + words);
    auto* ask = Find<Gtk::Button>(sheet, [name = std::string(button)](Gtk::Button& at) {
      return at.get_label().raw() == name;
    });
    Expect(ask != nullptr, std::string("there is ") + button);
    if (ask) ask->activate();
    Settle();
    Expect(opened == std::vector<std::string>{address} && !sheet.get_visible(),
           std::string("it opens ") + address);
  }
}

// Presses the bar in `place`, looks at the page, goes back, and finds the bar again.
// ---- pay as you go

void TheRowSaysWhetherItIsOn() {
  struct Case {
    const char* state;
    bool showsOff;
    const char* words;  // null for no row
    bool failed;
  };
  for (const Case& at :
       {Case{urnet::SidecarComputePaygoOn, false,
             "Adding $10.00 as you use it · $20.00 of $100.00 this month", false},
        Case{urnet::SidecarComputePaygoSuspended, false,
             "An unpaid invoice has paused automatic credit.", true},
        Case{urnet::SidecarComputePaygoOff, true, "Off", false},
        Case{urnet::SidecarComputePaygoOff, false, nullptr, false},
        Case{"", true, nullptr, false}}) {
    Page page("compute-balance");
    auto* screen = dynamic_cast<bot::ComputeScreen*>(page.screen);
    if (!screen) return;
    // the row alone, with its page closed
    auto paygo = bot::PaygoSample(at.state);
    paygo.open = false;
    paygo.shows_off = at.showsOff;
    urnet::SidecarComputeViewSnapshot balance;
    balance.paygo_state = at.state;
    balance.paygo_block_nano_usd = paygo.block_nano_usd;
    balance.paygo_added_nano_usd = paygo.added_nano_usd;
    balance.paygo_cap_nano_usd = paygo.cap_nano_usd;
    screen->ShowPaygo(paygo, balance);
    Settle();
    auto* title = Find<Gtk::Label>(page.window, [](Gtk::Label& label) {
      return label.get_text().raw() == "Pay as you go";
    });
    const std::string state = std::string("\"") + at.state + "\"";
    Expect((title != nullptr) == (at.words != nullptr), "whether there is a row for " + state);
    if (!title || !at.words) continue;
    auto* row = title->get_ancestor(GTK_TYPE_LIST_BOX_ROW);
    Expect(row && Find<Gtk::Label>(*row,
                                   [&](Gtk::Label& label) {
                                     return Plain(label.get_text()) == at.words;
                                   }),
           "its second line for " + state);
    Expect(row && row->has_css_class("ur-bot-failed") == at.failed,
           "in the danger text's color only for an unpaid invoice: " + state);
  }
}

// The page by itself, over a controller that only writes down what it is asked.
struct Paygo {
  Paygo() {
    bot::PaygoWays ways;
    // apart: a window that becomes active again reads too
    ways.refresh = [this] { ++refreshed; };
    ways.closePaygo = [this] { asked.push_back("close"); };
    ways.askPaygo = [this](const std::string& kind) { asked.push_back("ask " + kind); };
    ways.setPaygoLimit = [this](const std::string& limitId, const std::string& text) {
      asked.push_back("limit " + limitId + " " + text);
    };
    ways.sendPaygo = [this](const std::string& revision) { asked.push_back("send " + revision); };
    ways.openPaygoWeb = [this] { asked.push_back("web"); };
    ways.openBilling = [this] { asked.push_back("billing"); };
    page = Gtk::make_managed<bot::PaygoPage>(std::move(ways));
    window.set_default_size(420, 800);
    window.set_child(*page);
    window.present();
    Settle();
  }
  ~Paygo() {
    page->Show(nullptr);
    window.unset_child();
  }
  void Show(const urnet::SidecarComputePaygo& paygo) {
    page->Show(&paygo);
    Settle();
  }
  void Show(urnet::SidecarComputePaygo paygo, const urnet::SidecarComputePaygoAsk& ask) {
    paygo.ask = ask;
    Show(paygo);
  }
  static bool Has(Gtk::Widget& from, const std::string& words) {
    return Find<Gtk::Label>(from, [&](Gtk::Label& label) {
      return Plain(label.get_text()).find(words) != std::string::npos;
    });
  }
  static Gtk::Button* ButtonOf(Gtk::Widget& from, const std::string& words) {
    return Find<Gtk::Button>(
        from, [&](Gtk::Button& button) { return Plain(button.get_label()) == words; });
  }
  // What came of a person's press on the button or the row of that name: activate() alone
  // presses one that is off, too.
  std::vector<std::string> Press(Gtk::Widget& from, const std::string& words) {
    asked.clear();
    if (auto* button = ButtonOf(from, words)) {
      if (button->is_sensitive()) button->activate();
    } else if (auto* label = Find<Gtk::Label>(
                   from, [&](Gtk::Label& at) { return Plain(at.get_text()) == words; })) {
      auto* row = dynamic_cast<Gtk::ListBoxRow*>(label->get_ancestor(GTK_TYPE_LIST_BOX_ROW));
      if (row && row->is_sensitive() && row->get_activatable()) row->activate();
    }
    Settle();
    return asked;
  }

  std::vector<std::string> asked;
  int refreshed = 0;
  Gtk::Window window;
  bot::PaygoPage* page = nullptr;
};
using Asks = std::vector<std::string>;

constexpr const char* kSetUp = "Set up in Stripe";
constexpr const char* kStop = "Turn off automatic credit";
constexpr const char* kOnWeb = "Change this on ur.io";
constexpr const char* kBilling = "Invoices, card and plans";
constexpr const char* kPay = "Pay the invoice";

void EachPartOfItsPageHasItsField() {
  Paygo at;
  const auto on = bot::PaygoSample(urnet::SidecarComputePaygoOn);
  at.Show(on);
  for (const char* words :
       {"Adding $10.00 as you use it", "we add $10.00 in compute credit", "Add credit below (USD)",
        "$5.00", "Billing threshold (USD)", "$50.00", "Monthly cap (USD)", "$100.00"}) {
    Expect(at.Has(at.window, words), std::string("the page says: ") + words);
  }
  Expect(at.Press(at.window, kSetUp) == Asks{"ask on"}, "the button asks to change the limits");
  Expect(at.Press(at.window, kStop) == Asks{"ask off"}, "the row asks to turn it off");
  Expect(at.Press(at.window, kBilling) == Asks{"billing"}, "the row opens the invoices");
  Expect(!at.Has(at.window, kOnWeb) && !at.ButtonOf(at.window, kPay),
         "nothing leads to ur.io, and no invoice waits");

  auto web = on;
  web.can_turn_on = web.can_turn_off = web.can_open_billing = false;
  web.web_id = urnet::SidecarComputeWebCompute;
  at.Show(web);
  Expect(at.Press(at.window, kOnWeb) == Asks{"web"}, "set on ur.io alone, the page leads there");
  Expect(!at.ButtonOf(at.window, kSetUp) && !at.Has(at.window, kStop) &&
             !at.Has(at.window, kBilling),
         "and to nothing else");

  // a store's: the state, the rule and the limits
  auto store = web;
  store.web_id.clear();
  store.shows_off = false;
  for (const char* state : {urnet::SidecarComputePaygoOn, urnet::SidecarComputePaygoSuspended,
                            urnet::SidecarComputePaygoOff}) {
    store.state = state;
    at.Show(store);
    Expect(at.Has(at.window, "Monthly cap (USD)") && !at.Has(at.window, kOnWeb) &&
               !at.Has(at.window, kStop) && !at.Has(at.window, kBilling) &&
               !Find<Gtk::Button>(at.window, [&](Gtk::Button& button) {
                 return button.is_ancestor(*at.page);
               }),
           std::string("a store's build has no button and no link: ") + state);
  }

  auto unpaid = bot::PaygoSample(urnet::SidecarComputePaygoSuspended);
  at.Show(unpaid);
  Expect(at.Press(at.window, kPay) == Asks{"billing"}, "an unpaid invoice is paid there");
  unpaid.page_state = urnet::SidecarComputeActionSending;
  at.Show(unpaid);
  Expect(at.Press(at.window, kPay).empty() && at.Press(at.window, kBilling).empty(),
         "while that page opens nothing takes a second press");
  unpaid.page_state = urnet::SidecarComputeActionFailed;
  unpaid.page_error_id = urnet::SidecarComputeErrorNoCustomer;
  at.Show(unpaid);
  Expect(at.Has(at.window, "No card has paid for anything yet"), "with no card it says so");
  unpaid.page_error_id = urnet::SidecarComputeErrorOffline;
  at.Show(unpaid);
  Expect(at.Has(at.window, "That page didn’t open. Try again."), "or that it didn't open");

  auto role = store;
  role.reason_id = urnet::SidecarComputeErrorMayNotBuy;
  at.Show(role);
  Expect(at.Has(at.window, "Only the owner or a billing admin can change"), "who may change it");
  role.reason_id = urnet::SidecarComputeErrorSalesClosed;
  at.Show(role);
  Expect(at.Has(at.window, "New automatic credits are unavailable."), "or that nothing is sold");

  urnet::SidecarComputePaygo unread;
  unread.open = true;
  unread.read.emplace().state = "failed";
  unread.read->can_retry = true;
  at.Show(unread);
  Expect(at.Has(at.window, "The balance couldn’t be read.") &&
             !at.Has(at.window, "Monthly cap (USD)"),
         "what wasn't read isn't shown as nothing");
  const int before = at.refreshed;
  at.Press(at.window, "Retry");
  Expect(at.refreshed == before + 1, "and is read again");
}

void TheLimitsAreTheSdksToRead() {
  Paygo at;
  const auto on = bot::PaygoSample(urnet::SidecarComputePaygoOn);
  auto ask = bot::PaygoAskSample(urnet::SidecarComputePaygoOn, urnet::SidecarComputeActionNone);
  at.Show(on, ask);
  auto* sheet = OpenWindow<bot::PaygoLimitsSheet>();
  Expect(sheet != nullptr, "the form opens over the page");
  if (!sheet) return;
  std::vector<Gtk::Entry*> fields;
  std::function<void(Gtk::Widget&)> gather = [&](Gtk::Widget& from) {
    if (auto* entry = dynamic_cast<Gtk::Entry*>(&from)) fields.push_back(entry);
    for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
      gather(*child);
    }
  };
  gather(*sheet);
  Expect(fields.size() == 3, "it has three limits");
  if (fields.size() != 3) return;
  const auto texts = [&] {
    std::string all;
    for (auto* field : fields) all += field->get_text().raw() + "|";
    return all;
  };
  Expect(texts() == "5|50|100|", "each begins with the limit as it is");
  Expect(at.Has(*sheet, "in multiples of $10.00"), "it says the steps");
  at.asked.clear();
  fields[0]->set_text("2,5x");
  fields[2]->set_text("15");
  Settle();
  // GTK empties a field before it puts the new text in, and that is a change of its own
  const auto last = [&](const std::string& limit) {
    std::string said;
    for (const auto& one : at.asked) {
      if (one.rfind(limit, 0) == 0) said = one.substr(limit.size());
    }
    return said;
  };
  Expect(last("limit threshold ") == "2,5x" && last("limit cap ") == "15" &&
             at.asked.back() == "limit cap 15",
         "each change goes on as it was typed");
  Expect(std::none_of(at.asked.begin(), at.asked.end(),
                      [](const std::string& one) {
                        return one.rfind("limit threshold ", 0) != 0 &&
                               one.rfind("limit cap ", 0) != 0;
                      }),
         "and no other limit is touched");

  ask.revision.clear();
  // what the sdk had read by then
  ask.threshold_text = "2,5";
  ask.limit_id = urnet::SidecarComputePaygoCap;
  ask.limit_reason_id = urnet::SidecarComputePaygoLimitAdded;
  ask.limit_nano_usd = 20'000'000'000;
  at.Show(on, ask);
  Expect(texts() == "2,5x|50|15|", "a snapshot leaves what the person types");
  Expect(at.Has(*sheet, "$20.00 was already added this month"),
         "the limit says why it isn't taken");
  Expect(at.Press(*sheet, kSetUp).empty(), "with nothing to send the button is off");
  for (const auto& [reason, words] :
       {std::pair{urnet::SidecarComputePaygoLimitAmount, "Enter an amount above $0"},
        std::pair{urnet::SidecarComputePaygoLimitMax, "This can be at most $20.00."},
        std::pair{urnet::SidecarComputePaygoLimitStep, "in multiples of $20.00"},
        std::pair{urnet::SidecarComputePaygoLimitFirst, "threshold cannot exceed $20.00."}}) {
    ask.limit_reason_id = reason;
    at.Show(on, ask);
    Expect(at.Has(*sheet, words), std::string("it says why: ") + words);
  }

  ask = bot::PaygoAskSample(urnet::SidecarComputePaygoOn, urnet::SidecarComputeActionNone);
  ask.revision = "p2";
  ask.threshold_text = "2,5x";
  ask.cap_text = "15";
  at.Show(on, ask);
  Expect(!at.Has(*sheet, "cannot exceed"), "a limit that is taken says nothing");
  Expect(at.Press(*sheet, kSetUp) == Asks{"send p2"}, "it sends what is on the screen");

  // typed after the button was pressed: the sdk takes nothing more
  fields[2]->set_text("150");
  Settle();
  at.asked.clear();
  ask.state = urnet::SidecarComputeActionSending;
  at.Show(on, ask);
  Expect(texts() == "2,5x|50|15|" && at.asked.empty(), "sent, it has what was sent");
  Expect(at.Press(*sheet, kSetUp).empty() && !fields[0]->is_sensitive(),
         "while it sends nothing can be pressed or typed");
  sheet->close();
  Settle();
  Expect(sheet->get_visible() && at.asked.empty(), "nor can the form be left");
  Expect(!sheet->get_modal(), "but the page under it can");

  ask.state = urnet::SidecarComputeActionOpened;
  at.Show(on, ask);
  Expect(at.Has(*sheet, "Finish on Stripe’s page.") && !at.Has(*sheet, "Nothing was changed") &&
             !at.Has(*sheet, "set up"),
         "a page that opened is no success and no failure");
  Expect(at.Press(*sheet, kSetUp) == Asks{"send p2"}, "the button opens it again");

  ask.state = urnet::SidecarComputeActionFailed;
  ask.error_id = urnet::SidecarComputeErrorOfferChanged;
  at.Show(on, ask);
  Expect(at.Has(*sheet, "This changed since you opened it.") && !at.Has(*sheet, "Finish on"),
         "why it failed stands first");
  Expect(texts() == "2,5x|50|15|", "and the limits are as they were typed");

  at.asked.clear();
  sheet->close();
  Settle();
  Expect(at.asked == Asks{"ask "} && !sheet->get_visible(), "closed, it is taken back");
  // the sdk had begun to send just before
  ask.state = urnet::SidecarComputeActionSending;
  at.Show(on, ask);
  Expect(sheet->get_visible() && texts() == "2,5x|50|15|",
         "sent before it was closed, it comes again as it was");
  ask = bot::PaygoAskSample(urnet::SidecarComputePaygoOn, urnet::SidecarComputeActionDone);
  at.asked.clear();
  at.Show(on, ask);
  Expect(!OpenWindow<bot::PaygoLimitsSheet>() && at.asked == Asks{"ask "},
         "once it is on the form goes, and the page says it");
}

void TurningItOffIsAskedFirst() {
  Paygo at;
  const auto on = bot::PaygoSample(urnet::SidecarComputePaygoOn);
  const auto in = [](const char* state) {
    return bot::PaygoAskSample(urnet::SidecarComputePaygoOff, state);
  };
  at.Show(on, in(urnet::SidecarComputeActionNone));
  auto* sheet = OpenWindow<bot::PaygoOffSheet>();
  Expect(sheet != nullptr, "the question opens over the page");
  if (!sheet) return;
  Expect(at.Has(*sheet, "You still pay for credits already added."), "it says what is still owed");
  Expect(sheet->get_focus() == at.ButtonOf(*sheet, "Cancel"), "Return alone changes nothing");
  Expect(at.Press(*sheet, "Turn off") == Asks{"send p1"}, "it sends what is on the screen");

  at.Show(on, in(urnet::SidecarComputeActionSending));
  at.asked.clear();
  sheet->close();
  Settle();
  Expect(at.Press(*sheet, "Turn off").empty() && at.Press(*sheet, "Cancel").empty() &&
             sheet->get_visible(),
         "while it sends nothing is pressed or left");

  at.Show(on, in(urnet::SidecarComputeActionUnknown));
  Expect(at.Has(*sheet, "We don’t know yet if it was turned off.") &&
             !at.Has(*sheet, "It wasn’t turned off"),
         "a lost answer is no failure, and not off");
  Expect(!at.ButtonOf(*sheet, "Turn off") && at.Press(*sheet, "Try again") == Asks{"send p1"},
         "it may be sent again");

  auto failed = in(urnet::SidecarComputeActionFailed);
  failed.error_id = "another";
  at.Show(on, failed);
  Expect(at.Has(*sheet, "It wasn’t turned off. Try again."), "a failure says that it is still on");
  Expect(at.Press(*sheet, "Cancel") == Asks{"ask "} && !sheet->get_visible(), "it can be left");

  at.asked.clear();
  at.Show(bot::PaygoSample(urnet::SidecarComputePaygoOff), in(urnet::SidecarComputeActionDone));
  Expect(!OpenWindow<bot::PaygoOffSheet>() && at.asked == Asks{"ask "} && at.Has(at.window, "Off"),
         "once it is off the page says so");
}

void ThePageCanBeLeftAndReadsAgainOnComingBack() {
  Paygo at;
  const auto on = bot::PaygoSample(urnet::SidecarComputePaygoOn);
  at.Show(on,
          bot::PaygoAskSample(urnet::SidecarComputePaygoOn, urnet::SidecarComputeActionSending));
  at.asked.clear();
  at.page->Leave();
  Settle();
  Expect(at.asked == Asks{"close"} && !OpenWindow<bot::PaygoLimitsSheet>(),
         "left while it sends, it is closed and nothing else is asked");

  at.Show(on);
  Gtk::Window other;
  other.present();
  Settle();
  const int before = at.refreshed;
  at.window.present();
  Settle();
  // a display without a window manager activates nothing
  if (at.window.property_is_active()) {
    Expect(at.refreshed == before + 1, "coming back to the window reads it again");
  } else {
    std::printf("skip  no window is made active on this display\n");
  }
}

void OpensAndComesBack(Gtk::Window& place, const std::string& where) {
  ExpectSoon([&place] { return Find<ComputeBar>(place) != nullptr; }, where + ": the bar is there");
  auto* bar = Find<ComputeBar>(place);
  if (!bar) return;
  Expect(Stays(*bar), where + ": and stays there");
  bar->activate();
  Settle(600);
  const auto opened = [&place]() -> Gtk::Widget& {
    auto* window = OpenWindow<ScreenWindow>();
    return window ? static_cast<Gtk::Widget&>(*window) : place;
  };
  const bool isOpen =
      SettleUntil([&opened] { return Find<bot::ComputeScreen>(opened()) != nullptr; });
  Expect(isOpen, where + ": a press opens the compute balance");
  if (!isOpen) return;
  auto* window = OpenWindow<ScreenWindow>();
  Gtk::Widget& page = opened();
  Expect(!window || window->get_transient_for() == &place, where + ": over where it was pressed");
  if (window) {
    window->GoBack();
  } else if (auto* back = Find<Gtk::Button>(*Find<bot::ComputeScreen>(page))) {
    back->activate();
  }
  Settle(900);
  Expect(SettleUntil([&place] {
           return !OpenWindow<ScreenWindow>() && place.get_mapped() &&
                  !Find<bot::ComputeScreen>(place);
         }),
         where + ": Back closes it");
  Expect(Find<ComputeBar>(place) == bar, where + ": and the person is where they were");
}

struct App {
  App(const char* page, const char* onboarding) {
    g_setenv("URNETWORK_PREVIEW_COMPUTE_BAR", "content", TRUE);
    g_setenv("URNETWORK_PREVIEW_UI", page, TRUE);
    if (onboarding) {
      g_setenv("URNW_ONBOARDING_PREVIEW", onboarding, TRUE);
    } else {
      g_unsetenv("URNW_ONBOARDING_PREVIEW");
    }
    // as the app starts: the introduction counts its steps in what this opens
    std::string at = "/tmp/compute-bar-XXXXXX";
    Expect(::mkdtemp(at.data()) && host.Initialize(at, at), "the app starts with an empty folder");
    window = std::make_unique<urnw::MainWindow>(host);
    window->present();
    Settle(2500);
  }
  urnw::SdkHost host;
  std::unique_ptr<urnw::MainWindow> window;
};

// The beta ends, and begins again, over a bar that is drawn and its open page.
void TheBetaEndsWhileItIsDrawn(App& app, urnw::OnboardingWindow& introduction) {
  if (auto* bar = Find<ComputeBar>(introduction)) bar->activate();
  Settle(600);
  ExpectSoon([] { return OpenWindow<ScreenWindow>() != nullptr; },
             "the page is open as the beta ends");
  app.window->ShowShellPreview(false);
  Settle(900);
  ExpectSoon([] { return !OpenWindow<ScreenWindow>(); }, "the page goes with it");
  ExpectSoon(
      [&] { return !Find<ComputeBar>(introduction) && !Find<ComputeBar>(*app.window); },
      "and so does each bar");
  Expect(introduction.get_mapped(), "the introduction stays");
  app.window->ShowShellPreview(true);
  Settle(900);
  ExpectSoon([&introduction] { return Find<ComputeBar>(introduction) != nullptr; },
             "it is on again: the bar is back");
}

void EveryPlaceOpensTheComputeBalanceAndComesBack() {
  {
    App app("account", "2");
    OpensAndComesBack(*app.window, "Account");
    ExpectSoon([] { return OpenWindow<urnw::OnboardingWindow>() != nullptr; },
               "the first introduction shows");
    auto* introduction = OpenWindow<urnw::OnboardingWindow>();
    if (introduction) {
      OpensAndComesBack(*introduction, "The first introduction");
      TheBetaEndsWhileItIsDrawn(app, *introduction);
    }
  }
  {
    App app("sidecar.account", nullptr);
    const auto rowOf = [&app] {
      return Find<Gtk::Label>(*app.window, [](Gtk::Label& label) {
        return label.get_text() == "Account" && label.get_ancestor(GTK_TYPE_LIST_BOX_ROW);
      });
    };
    SettleUntil([&rowOf] { return rowOf() != nullptr; });
    auto* row = rowOf();
    auto* line = row ? dynamic_cast<Gtk::ListBoxRow*>(row->get_ancestor(GTK_TYPE_LIST_BOX_ROW))
                     : nullptr;
    Expect(line != nullptr, "the shell's list leads to the account");
    if (!line) return;
    line->activate();
    Settle(900);
    OpensAndComesBack(*app.window, "Account in the shell");
  }
}

}  // namespace

extern "C" int __wrap_main(int, char**) {
  gtk_disable_setlocale();
  if (!gtk_init_check()) {
    std::printf("no display: skipped\n");
    return 77;
  }
  adw_init();
  Gtk::init_gtkmm_internals();
  urnw::theme::Start(urnw::theme::Appearance::Dark);
  urnw::EnsureBrandCss();
  EnsureKitCss();
  EachStateSaysWhatIsKnown();
  TheIncludedStorageComesFirst();
  ItStartsWhereItsLanguageDoes();
  NothingMovesAsTheAmountComes();
  ItsColorsAreItsOwnInBothSchemes();
  ItStandsWholeAtTwiceTheTextSize();
  APressReadsWhatWasNotRead();
  ItShowsOnlyWhileTheBetaIsOn();
  TheBalancesPageBeginsWithTheSame();
  EveryCreditSaysWhatBecameOfIt();
  ACreditThatCanGoBackOpensTheWay();
  TheRefundIsAskedAndSaysWhatCameOfIt();
  AStoreGivesBackWhatItSold();
  TheRowSaysWhetherItIsOn();
  EachPartOfItsPageHasItsField();
  TheLimitsAreTheSdksToRead();
  TurningItOffIsAskedFirst();
  ThePageCanBeLeftAndReadsAgainOnComingBack();
  ClosingARowReleasesItsChildren();
  EveryPlaceOpensTheComputeBalanceAndComesBack();
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
