// A section's list and its page (sidecar/ListBesidePage.hpp) as GTK lays them out:
// which stands where in a language and a width, and that what the person was doing in
// the page stays when that changes. The rule itself is SidecarNavigationTest's. Needs a
// display; a runner with none skips it (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include "DrawnFrames.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/ListBesidePage.hpp"
#include "sidecar/Measure.hpp"

using namespace urnw::sidecar;

namespace {

int checks = 0;
int failures = 0;

void Check(bool holds, const std::string& what) {
  ++checks;
  if (holds) return;
  ++failures;
  std::fprintf(stderr, "FAIL %s\n", what.c_str());
}

// Runs the main loop until its idles and the frames they ask for are through.
void Settle() {
  bool over = false;
  Glib::signal_timeout().connect_once([&over] { over = true; }, 250);
  while (!over) g_main_context_iteration(nullptr, TRUE);
  urnw::testing::DrawFrames(4);  // on a busy machine that time is over before the first
}

// Gives its child a width, as a window's edge does.
class Desk : public Gtk::Widget {
 public:
  explicit Desk(Gtk::Widget& child) : child_(child) { child_.insert_at_end(*this); }
  ~Desk() override { child_.unparent(); }
  void SetWidth(int width) {
    width_ = width;
    queue_resize();
  }

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override {
    return Gtk::SizeRequestMode::CONSTANT_SIZE;
  }
  void measure_vfunc(Gtk::Orientation, int, int& minimum, int& natural, int& minimumBaseline,
                     int& naturalBaseline) const override {
    minimum = natural = 100;
    minimumBaseline = naturalBaseline = -1;
  }
  void size_allocate_vfunc(int, int height, int) override {
    // as wide as asked, and no wider: what is in it has to give way
    Check(LeastWidth(child_) <= width_, "the window can be " + std::to_string(width_) + " wide");
    child_.size_allocate(Gtk::Allocation(0, 0, std::max(width_, LeastWidth(child_)), height), -1);
  }

 private:
  Gtk::Widget& child_;
  int width_ = 900;
};

// Today's Account page in a language: the least width measured in the app.
constexpr int kEnglish = 477;
constexpr int kGerman = 541;
constexpr int kRussian = 674;

// The shell's own part (ShellFrame::Show) over one section, without a daemon or an sdk.
class Shell {
 public:
  Shell() : split("Account", pages) {
    scroller.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    entry.set_hexpand(false);
    column.append(words);
    column.append(entry);
    for (int i = 0; i < 80; ++i) {
      column.append(*Gtk::make_managed<Gtk::Button>("Row " + std::to_string(i)));
    }
    scroller.set_child(column);
    pages.set_hhomogeneous(false);
    pages.add(rest, "rest");
    scroller.set_vexpand(true);
    page.append(back);
    page.append(scroller);
    pages.add(page, "account");
    for (Gtk::Button* row : {&other, &account}) list.append(*row);
    split.SetList(list);
    split.onRefit = [this] {
      ++refits;
      Show();
    };
    split.onBack = [this] { Open(false); };
    window.set_child(desk);
    window.set_default_size(1600, 700);
    window.present();
    Resize(900);
  }

  void Speak(int need) { words.set_size_request(need, -1); }
  void Open(bool isOpen) {
    open = isOpen;
    Show();
    Settle();
  }
  void Resize(int width) {
    wide = width;
    desk.SetWidth(width);
    Show();
    Settle();
  }

  void Show() {
    const ShellLayout layout = ShellLayoutFor(wide + kRailDip);
    using Form = ListBesidePage::Form;
    Form next = layout.twoPanes ? Form::Beside : Form::OneAtATime;
    pages.set_visible_child(open ? "account" : "rest");
    if (open) {
      const PageRooms rooms = {layout.twoPanes ? wide - split.ListWidth() : 0, wide};
      const PageForm fits = split.Fit({"account"}, page, rooms, {});
      if (layout.twoPanes && !fits.beside) next = Form::PageAlone;
    }
    if (next != form) ++changes;
    form = next;
    back.set_visible(form != Form::Beside);
    split.Show(form, open, true);
  }

  bool ListInSight() const { return list.get_mapped() && list.get_width() > 0; }
  int PageWidth() const { return page.get_width(); }
  Gtk::Widget* Focus() { return window.get_focus(); }
  bool Typing() { return Focus() && Focus()->is_ancestor(entry); }
  double ScrolledTo() const { return scroller.get_vadjustment()->get_value(); }

  bool open = false;
  int wide = 900;
  int changes = 0;
  int refits = 0;
  ListBesidePage::Form form = ListBesidePage::Form::Beside;
  Gtk::Window window;
  Gtk::Stack pages;
  Gtk::Box rest;
  Gtk::Box page{Gtk::Orientation::VERTICAL, 0};
  Gtk::Button back{"Back"};
  Gtk::ScrolledWindow scroller;
  Gtk::Box column{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box words;
  Gtk::Entry entry;
  Gtk::Box list{Gtk::Orientation::VERTICAL, 0};
  Gtk::Button other{"Other"};
  Gtk::Button account{"Account"};
  ListBesidePage split;
  Desk desk{split.widget()};
};

using Form = ListBesidePage::Form;

// 900 less the rail is 812: 532 beside the list
void EnglishStandsBesideAndRussianAlone() {
  Shell english;
  english.Resize(812);
  english.Speak(kEnglish);
  english.Open(true);
  Check(english.form == Form::Beside && english.ListInSight(), "English at 900 is beside the list");
  Check(english.PageWidth() == 812 - 280, "the page has what the list leaves");

  Shell russian;
  russian.Resize(812);
  russian.Speak(kRussian);
  Check(russian.ListInSight(), "with nothing open the list shows");
  russian.Open(true);
  Check(russian.form == Form::PageAlone && !russian.ListInSight(), "Russian at 900 is alone");
  Check(russian.PageWidth() == 812, "alone, the page has the window");
  russian.Open(false);
  Check(russian.form == Form::Beside && russian.ListInSight(), "and Back leads to the list");
  russian.Resize(980);
  russian.Open(true);
  Check(russian.form == Form::Beside, "Russian is beside it in a wider window");
}

void OtherWordsWhileItIsOpenKeepThePersonsPlace() {
  Shell shell;
  shell.Resize(812);
  shell.Speak(kEnglish);
  shell.Open(true);
  shell.entry.set_text("half a sentence");
  shell.entry.grab_focus();
  shell.entry.set_position(4);
  Settle();
  shell.scroller.get_vadjustment()->set_value(300);
  Settle();
  for (const int need : {kRussian, kEnglish, kRussian}) {
    shell.Speak(need);
    Settle();
    const std::string at = " with words " + std::to_string(need) + " wide";
    Check(shell.form == (need == kRussian ? Form::PageAlone : Form::Beside), "the page moved" + at);
    Check(shell.ListInSight() == (need != kRussian), "the list follows" + at);
    Check(shell.Typing(), "the focus stays" + at);
    Check(shell.entry.get_text() == "half a sentence" && shell.entry.get_position() == 4,
          "what was typed stays" + at);
    Check(shell.ScrolledTo() == 300, "the page is scrolled as it was" + at);
  }
  Check(shell.refits == 3, "each change is fitted once, not " + std::to_string(shell.refits));
}

void DraggingTheEdgeFlipsNothing() {
  Shell shell;
  shell.Resize(1000);
  shell.Speak(kGerman);
  shell.Open(true);
  shell.entry.grab_focus();
  Settle();
  shell.scroller.get_vadjustment()->set_value(240);
  Settle();
  const auto drag = [&shell](int from, int to) {
    shell.changes = 0;
    for (int width = from; width != to; width += from < to ? 1 : -1) {
      shell.wide = width;
      shell.desk.SetWidth(width);
      shell.Show();
      g_main_context_iteration(nullptr, FALSE);
    }
    Settle();
    return shell.changes;
  };
  Check(drag(860, 800) == 1 && shell.form == Form::PageAlone, "narrower, the list goes once");
  Check(shell.Typing() && shell.ScrolledTo() == 240, "the person's place stays as it goes");
  Check(drag(800, 844) == 0, "a little wider, nothing moves");
  Check(drag(844, 815) == 0, "nor back again");
  Check(drag(815, 860) == 1 && shell.form == Form::Beside, "with room to spare it returns once");
  Check(shell.Typing() && shell.ScrolledTo() == 240, "the person's place stays as it returns");
  shell.Resize(560);
  Check(shell.form == Form::OneAtATime && !shell.ListInSight(), "a narrow window has the page");
  Check(shell.Typing(), "the focus stays in a narrow window");
  Check(shell.ScrolledTo() == 240, "and the scroll, not " + std::to_string(shell.ScrolledTo()));
  shell.Resize(1000);
  Check(shell.form == Form::Beside && shell.Typing(), "the focus stays in a wide one again");
  Check(shell.ScrolledTo() == 240, "so does the scroll, not " + std::to_string(shell.ScrolledTo()));
}

void TheKeyboardFollowsThePage() {
  Shell shell;
  shell.Resize(812);
  shell.Speak(kRussian);
  shell.account.grab_focus();
  Settle();
  shell.Open(true);
  Check(shell.Focus() == &shell.back, "the page has the keyboard, at its Back");
  shell.Open(false);
  Check(shell.Focus() == &shell.account, "back at the list, the row that opened it has");
  shell.Speak(kEnglish);
  shell.Open(true);
  Check(shell.Focus() == &shell.account, "beside the list the keyboard stays in it");
  shell.scroller.get_vadjustment()->set_value(300);
  Settle();
  shell.Speak(kRussian);
  Settle();
  Check(shell.form == Form::PageAlone && shell.Focus() == &shell.back,
        "and moves to the page's Back as the list goes");
  Check(shell.ScrolledTo() == 300, "which scrolls nothing, not to " + std::to_string(shell.ScrolledTo()));
}

// A page's controller stops as it leaves, and a stop clears a key that shows only once.
void AnotherFormIsNoLeave() {
  Shell shell;
  int unmaps = 0;
  shell.page.signal_unmap().connect([&unmaps] { ++unmaps; });
  std::vector<bool> told;
  const InSight sight(shell.page, [&told](bool shown) { told.push_back(shown); });
  const auto leaves = [&told] { return std::count(told.begin(), told.end(), false); };
  shell.Resize(812);
  shell.Speak(kEnglish);
  shell.Open(true);
  Check(!told.empty() && told.back(), "an opened page is in sight");
  const int before = unmaps;
  for (const int need : {kRussian, kEnglish}) {
    shell.Speak(need);
    Settle();
  }
  shell.Resize(560);
  shell.Resize(1000);
  Check(unmaps > before, "the forms take the page out of its place");
  Check(leaves() == 0 && told.back(), "which is no leave");
  shell.Open(false);
  Check(leaves() == 1 && !told.back(), "going back is one");
  shell.Open(true);
  Check(told.back(), "opened again, it is in sight");
  shell.window.set_visible(false);
  Settle();
  Check(leaves() == 2 && !told.back(), "and so is closing the window");
}

}  // namespace

int main() {
  if (!gtk_init_check()) {
    std::printf("SKIP: GTK could not open a display\n");
    return 77;
  }
  Gtk::init_gtkmm_internals();
  adw_init();
  g_object_set(gtk_settings_get_default(), "gtk-enable-animations", FALSE, nullptr);
  EnglishStandsBesideAndRussianAlone();
  OtherWordsWhileItIsOpenKeepThePersonsPlace();
  DraggingTheEdgeFlipsNothing();
  TheKeyboardFollowsThePage();
  AnotherFormIsNoLeave();
  if (failures != 0) {
    std::fprintf(stderr, "FAIL after %d checks: %d failed\n", checks, failures);
    return 1;
  }
  std::printf("%d checks of a list and its page passed\n", checks);
  return 0;
}
