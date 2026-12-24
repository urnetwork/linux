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
#include "sidecar/bot/programs/ReviewPanel.hpp"
#include "urnetwork_sdk.hpp"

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

// A sheet whose act is reviewed first: the trust in a program (T14).
void OnlyTheActWaitsAndNotItsReview(Gtk::Window& over) {
  int reviewed = 0, acted = 0;
  Sheet sheet(over, "Trust");
  bot::ReviewFoot foot({[&] { ++reviewed; }, [&](int64_t version) {
                          if (sheet.isRead()) acted += static_cast<int>(version);
                        }});
  std::string text;
  for (int line = 0; line < 80; ++line) text += "a line of its instructions\n";
  sheet.column().append(*MakeParagraph(text));
  sheet.SetFoot(foot);
  urnet::SidecarReview review;
  const auto show = [&] {
    foot.Show(&review, "Trust");
    foot.HoldIn(sheet, &review, text);
    Settle();
  };
  const auto press = [&] { g_signal_emit_by_name(foot.primary()->gobj(), "clicked"); };
  sheet.present();

  review.version = 7;
  review.stage = urnet::SidecarReviewStageForm;
  review.can_review = true;
  show();
  Expect(foot.primary()->get_sensitive(), "the review waits for nothing");
  press();
  Expect(reviewed == 1, "and is asked for at once");

  review.stage = urnet::SidecarReviewStageReview;
  review.can_review = false;
  review.can_act = true;
  show();
  Expect(!foot.primary()->get_sensitive(), "the act waits for the end of what is reviewed");
  press();
  Expect(acted == 0, "and does nothing before");
  g_signal_emit_by_name(Find<Gtk::Button>(sheet, "ur-sc-more")->gobj(), "clicked");
  Settle();
  Expect(foot.primary()->get_sensitive(), "at the end the act works");
  press();
  Expect(acted == 7, "with the version that was shown");

  review.acting = true;
  show();
  Expect(!foot.primary()->get_sensitive(), "and is off again while it is made");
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
  OnlyTheActWaitsAndNotItsReview(over);
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
