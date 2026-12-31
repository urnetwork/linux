// The loading bars' real switch (PaneKit.cpp SetSkeleton) over fake widgets; see
// SkeletonShimmerRegression.py, which puts the methods in below.
//
// The fake keeps the one rule of GTK this is about: a style animation runs for
// as long as its widget has the class, on screen or not, and the window draws a
// frame for it each time.
// SPDX-License-Identifier: MPL-2.0
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

// ---- the GTK the methods use ----------------------------------------------------

using gpointer = void*;
struct GObject {
  std::map<std::string, gpointer> data;
};
#define G_OBJECT(object) (object)
#define GINT_TO_POINTER(value) (reinterpret_cast<gpointer>(static_cast<long>(value)))
gpointer g_object_get_data(GObject* object, const char* key) {
  const auto found = object->data.find(key);
  return found == object->data.end() ? nullptr : found->second;
}
void g_object_set_data(GObject* object, const char* key, gpointer value) {
  object->data[key] = value;
}

namespace Gtk {

class Widget {
 public:
  struct Signal {
    std::vector<std::function<void()>> slots;
    void connect(std::function<void()> slot) { slots.push_back(std::move(slot)); }
    void emit() const {
      for (const auto& slot : slots) slot();
    }
  };

  void add_css_class(const std::string& name) { classes_.insert(name); }
  void remove_css_class(const std::string& name) { classes_.erase(name); }
  bool has_css_class(const std::string& name) const { return classes_.count(name) != 0; }
  bool get_mapped() const { return mapped_; }
  Signal& signal_map() { return map_; }
  Signal& signal_unmap() { return unmap_; }
  GObject* gobj() { return &object_; }

  // the page comes on screen, or goes; the handlers run after the change
  void SetMapped(bool mapped) {
    if (mapped_ == mapped) return;
    mapped_ = mapped;
    (mapped ? map_ : unmap_).emit();
  }

 private:
  std::set<std::string> classes_;
  bool mapped_ = false;
  Signal map_;
  Signal unmap_;
  GObject object_;
};

}  // namespace Gtk

namespace sigc {
template <typename Slot, typename Tracked>
Slot track_obj(Slot slot, Tracked&) {
  return slot;
}
}  // namespace sigc

bool animationsOn = true;
namespace motion {
bool ShouldAnimate() { return animationsOn; }
}  // namespace motion

// @ACTUAL_METHODS@

// ---- the test -------------------------------------------------------------------

namespace {

int failures = 0;

void Expect(bool holds, const char* what) {
  if (holds) return;
  std::fprintf(stderr, "FAIL: %s\n", what);
  ++failures;
}

// The bars of a page that waits for its first answer.
struct Page {
  std::vector<Gtk::Widget> bars = std::vector<Gtk::Widget>(5);

  void SetSkeletons(bool on) {
    for (Gtk::Widget& bar : bars) SetSkeleton(bar, on);
  }
  void SetMapped(bool mapped) {
    for (Gtk::Widget& bar : bars) bar.SetMapped(mapped);
  }
  size_t Moving() const {
    size_t moving = 0;
    for (const Gtk::Widget& bar : bars) moving += bar.has_css_class("ur-skeleton-shimmer") ? 1 : 0;
    return moving;
  }
  size_t Drawn() const {
    size_t drawn = 0;
    for (const Gtk::Widget& bar : bars) drawn += bar.has_css_class("ur-skeleton") ? 1 : 0;
    return drawn;
  }
};

void APageThatIsNeverShownDrawsNoFrame() {
  Page page;
  page.SetSkeletons(true);
  Expect(page.Drawn() == 5, "the bars stand in for the values");
  Expect(page.Moving() == 0, "no bar moves on a page that isn't shown");
}

void TheBarsMoveOnlyWhileTheyAreOnScreen() {
  Page page;
  page.SetSkeletons(true);
  page.SetMapped(true);
  Expect(page.Moving() == 5, "the bars move while the page is shown");
  page.SetMapped(false);
  Expect(page.Moving() == 0, "no bar moves once the window is hidden");
  Expect(page.Drawn() == 5, "they are still there for the next showing");
  page.SetMapped(true);
  Expect(page.Moving() == 5, "they move again when it is shown again");
}

void ABarOfAShownPageMovesAtOnce() {
  Page page;
  page.SetMapped(true);
  page.SetSkeletons(true);
  Expect(page.Moving() == 5, "a bar set on a shown page moves");
}

void TheValueEndsTheBar() {
  Page page;
  page.SetMapped(true);
  page.SetSkeletons(true);
  page.SetSkeletons(false);
  Expect(page.Drawn() == 0 && page.Moving() == 0, "the value takes the bar's place");
  page.SetMapped(false);
  page.SetMapped(true);
  Expect(page.Drawn() == 0 && page.Moving() == 0, "a value never moves");
}

void EachReadingSetsTheBarAgain() {
  Gtk::Widget bar;
  for (int i = 0; i < 100; ++i) SetSkeleton(bar, true);
  Expect(bar.signal_map().slots.size() <= 1 && bar.signal_unmap().slots.size() <= 1,
         "a widget is connected once, however often its bar is set");
}

void ReducedMotionLeavesAStillBar() {
  animationsOn = false;
  Page page;
  page.SetSkeletons(true);
  page.SetMapped(true);
  Expect(page.Drawn() == 5 && page.Moving() == 0, "with animations off the bars stand still");
  animationsOn = true;
}

}  // namespace

int main() {
  APageThatIsNeverShownDrawsNoFrame();
  TheBarsMoveOnlyWhileTheyAreOnScreen();
  ABarOfAShownPageMovesAtOnce();
  TheValueEndsTheBar();
  EachReadingSetsTheBarAgain();
  ReducedMotionLeavesAStillBar();
  return failures == 0 ? 0 : 1;
}
