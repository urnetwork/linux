// A sheet's button that approves (sidecar/KitControls.hpp, Sheet) on a real display: it
// works once the end of the sheet's text was on screen, and at once where all of it is.
// Without a display it is skipped (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <cstdio>
#include <string>

#include "sidecar/KitControls.hpp"

namespace {

using namespace urnw::sidecar;

int failures = 0;
void Expect(bool holds, const std::string& what) {
  std::printf("%s  %s\n", holds ? "ok  " : "FAIL", what.c_str());
  if (!holds) ++failures;
}

// Until the windows have been laid out and drawn, and what waited for that has run.
void Settle() {
  const auto context = Glib::MainContext::get_default();
  bool isOver = false;
  Glib::signal_timeout().connect_once([&isOver] { isOver = true; }, 400);
  while (!isOver) context->iteration(true);
}

template <typename Widget>
Widget* Find(Gtk::Widget& from, const std::string& cssClass) {
  if (from.has_css_class(cssClass)) {
    if (auto* is = dynamic_cast<Widget*>(&from)) return is;
  }
  for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (auto* found = Find<Widget>(*child, cssClass)) return found;
  }
  return nullptr;
}

struct Asked {
  Asked(Gtk::Window& over, int lines) : sheet(over, "Send this?") {
    std::string text;
    for (int line = 0; line < lines; ++line) text += "a line of what is sent\n";
    sheet.column().append(*MakeParagraph(text + "the end"));
    Action send{"Send anyway", [this] { ++sent; }};
    send.approves = true;
    sheet.SetFoot(send);
    sheet.present();
    Settle();
  }
  Gtk::Button& more() { return *Find<Gtk::Button>(sheet, "ur-sc-more"); }
  bool works() {
    const int before = sent;
    g_signal_emit_by_name(sheet.primary()->gobj(), "clicked");
    return sheet.primary()->get_sensitive() && sent == before + 1;
  }

  int sent = 0;
  Sheet sheet;
};

void AShortTextIsApprovedAtOnce(Gtk::Window& over) {
  Asked asked(over, 2);
  Expect(!asked.more().get_visible(), "a short text has nothing more below");
  Expect(asked.works(), "a short text is approved at once");
}

void ALongTextIsApprovedOnceItsEndWasSeen(Gtk::Window& over) {
  Asked asked(over, 80);
  Expect(asked.more().get_visible(), "a long text says that more follows");
  Expect(!asked.sheet.primary()->get_sensitive(), "its approval waits");
  g_signal_emit_by_name(asked.sheet.primary()->gobj(), "clicked");
  Expect(asked.sent == 0, "a press before the end does nothing");

  asked.more().grab_focus();
  g_signal_emit_by_name(asked.more().gobj(), "clicked");
  Settle();
  Expect(!asked.more().get_visible(), "at the end nothing more is below");
  Expect(asked.sheet.get_focus() != nullptr, "the focus stays in the sheet");
  Expect(asked.works(), "at the end the approval works");

  auto* scroller = dynamic_cast<Gtk::ScrolledWindow*>(
      asked.sheet.column().get_ancestor(GTK_TYPE_SCROLLED_WINDOW));
  scroller->get_vadjustment()->set_value(0);
  Settle();
  Expect(asked.more().get_visible(), "back at the top more is below again");
  Expect(asked.works(), "and what was read to its end stays approvable");
}

void AnApprovalThatIsOffStaysOff(Gtk::Window& over) {
  Asked asked(over, 80);
  Action off{"Send anyway", [&asked] { ++asked.sent; }};
  off.approves = true;
  off.enabled = false;
  asked.sheet.SetFoot(off);
  g_signal_emit_by_name(asked.more().gobj(), "clicked");
  Settle();
  Expect(!asked.sheet.primary()->get_sensitive(), "the end doesn't turn on what is off");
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
  EnsureKitCss();
  Gtk::Window over;
  over.set_default_size(700, 500);
  over.present();
  AShortTextIsApprovedAtOnce(over);
  ALongTextIsApprovedOnceItsEndWasSeen(over);
  AnApprovalThatIsOffStaysOff(over);
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
