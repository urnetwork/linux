// A sheet's button that approves (sidecar/KitControls.hpp, Sheet) on a real display: it
// works once the end of the sheet's text was on screen, and at once where all of it is.
// Without a display it is skipped (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <cstdio>
#include <memory>
#include <string>

#include "DrawnFrames.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/bot/SwitchSheet.hpp"
#include "sidecar/bot/compute/ModelSettingsScreen.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"
#include "sidecar/burner/FixSheet.hpp"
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
  urnw::testing::DrawFrames(4);  // on a busy machine that time is over before the first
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

Gtk::Button* ButtonNamed(Gtk::Widget& from, const std::string& name) {
  if (auto* button = dynamic_cast<Gtk::Button*>(&from); button && button->get_label().raw() == name) {
    return button;
  }
  for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (auto* found = ButtonNamed(*child, name)) return found;
  }
  return nullptr;
}

void Press(Gtk::Button& button) { g_signal_emit_by_name(button.gobj(), "clicked"); }

// In a window too low for its words, as a low screen or twice the text size makes it.
void PresentLow(Gtk::Window& sheet) {
  sheet.set_default_size(420, 260);
  sheet.present();
  Settle();
}

// `yes` waits until the end of what the sheet shows now was on screen, and then works;
// `count` is how often it did.
void WaitsForItsEnd(Gtk::Window& sheet, Gtk::Button& yes, const int& count,
                    const std::string& what) {
  const int before = count;
  auto* more = Find<Gtk::Button>(sheet, "ur-sc-more");
  Expect(more->get_visible() && !yes.get_sensitive(), what + " waits while more is below");
  Press(yes);
  Expect(count == before, "and a press on it does nothing yet");
  Press(*more);
  Settle();
  Expect(yes.get_sensitive(), "at the end it can be pressed");
  Press(yes);
  Expect(count == before + 1, "and does it once");
}

// Removing a person (TM2), and every act over Account that approves.
void ARemovalWaitsForAllThatItEnds(Gtk::Window& over) {
  int removed = 0, left = 0;
  account::ActSheet act(over);
  account::ActSheet::Face face;
  face.id = 1;
  face.phase = "checking";
  face.title = "Remove dana?";
  face.act = Action{"Remove", [&] { ++removed; }, true, false};
  face.left = [&] { ++left; };
  act.Show(face);
  act.column().append(*MakeSkeletonRows(1));
  auto& sheet = *dynamic_cast<Gtk::Window*>(act.column().get_root());
  PresentLow(sheet);
  Expect(!ButtonNamed(sheet, "Remove")->get_sensitive(), "nothing is removed while it is read");

  face.phase = "confirm";
  face.act->enabled = face.act->approves = true;
  if (act.Show(face)) {
    std::string text;
    for (int line = 0; line < 40; ++line) text += "a project that gets a new key\n";
    act.column().append(*MakeParagraph(text));
  }
  Settle();
  WaitsForItsEnd(sheet, *ButtonNamed(sheet, "Remove"), removed, "Remove");

  // what came of it: the heading stood among the words, and is still there
  face.phase = "done";
  face.act.reset();
  if (act.Show(face)) act.column().append(*MakeParagraph("Removed."));
  Settle();
  auto* heading = Find<Gtk::Label>(sheet, "ur-sc-heading");
  Expect(heading && heading->get_text() == "Remove dana?", "the sheet keeps its heading");
  Expect(!Find<Gtk::Button>(sheet, "ur-sc-more")->get_visible(), "and asks for nothing more");
  Press(*ButtonNamed(sheet, "Done"));
  Expect(left == 1, "Done leaves it at once");
}

// A session that comes to this device (T10).
void ASwitchWaitsForAllThatComesWithIt(Gtk::Window& over) {
  int switched = 0;
  urnet::SidecarSessionSwitch switching;
  switching.key = "s1";
  switching.label = "limiter";
  switching.device_name = "studio";
  switching.state = urnet::SidecarSessionSwitchPlanning;
  bot::SwitchSheet sheet(over, switching, {[] {}, [&](int64_t) { ++switched; }}, [] {});
  Gtk::Button& yes = *sheet.primary();
  sheet.Show(switching);
  PresentLow(sheet);
  Expect(!yes.get_sensitive(), "nothing is switched while it is found out");

  switching.state = urnet::SidecarSessionSwitchPlanned;
  switching.can_switch = true;
  switching.model_name = "Qwen3.8 27B";
  switching.old_model_name = "Opus 5.6";
  switching.tainted = switching.private_ = switching.cut = true;
  sheet.Show(switching);
  Settle();
  WaitsForItsEnd(sheet, yes, switched, "Switch");

  switching.model_name = "Gemma 4 26B";
  ++switching.plan;
  sheet.Show(switching);
  Settle();
  Expect(yes.get_sensitive(), "another model starts nothing again");
  switching.limited_use = true;
  sheet.Show(switching);
  Settle();
  WaitsForItsEnd(sheet, yes, switched, "with something else that comes along, Switch");
}

// A domain's records (B22): each step by its own.
void AFixWaitsForTheRecordsOfItsStep(Gtk::Window& over) {
  int applied = 0, replaced = 0, skipped = 0;
  burner::FixSheet sheet(over, {[] {}, [&](const std::string&) { ++applied; },
                                [&](const std::string&, const std::string&) { ++replaced; },
                                [&](const std::string&, const std::string&) { ++skipped; }});
  Gtk::Button& yes = *sheet.primary();
  urnet::SidecarMailRecordsSnapshot records;
  urnet::SidecarMailFix fix;
  fix.id = "f1";
  fix.read.emplace();
  fix.read->state = urnet::SidecarReadLoading;
  sheet.Show(fix, records);
  PresentLow(sheet);

  urnet::SidecarMailDnsRecord record;
  record.key = "k1";
  record.type = "TXT";
  record.owner = "ur1._domainkey.mail.example";
  for (int line = 0; line < 30; ++line) record.want += "a part of the key\n";
  fix.read->state = urnet::SidecarReadContent;
  fix.step = urnet::SidecarMailFixStepKey;
  fix.key = record;
  fix.can_replace = true;
  sheet.Show(fix, records);
  Settle();
  Press(*ButtonNamed(sheet, "Not now"));
  Expect(skipped == 1, "a key is left as it is at once");
  WaitsForItsEnd(sheet, yes, replaced, "Replace key");

  fix.step = urnet::SidecarMailFixStepChanges;
  fix.key.reset();
  fix.changes.emplace();
  for (int each = 0; each < 6; ++each) {
    record.key = "c" + std::to_string(each);
    record.want = "v=spf1 include:mail.example ~all";
    fix.changes->push_back(record);
  }
  fix.can_apply = true;
  sheet.Show(fix, records);
  Settle();
  WaitsForItsEnd(sheet, yes, applied, "Fix");
  Expect(replaced == 1, "and replaces no other key");
}

// The models' Reset, by each model with its price and who would see the work.
void AResetWaitsForEachModel(Gtk::Window& over) {
  int reset = 0;
  bot::ModelResetSheet sheet(
      over,
      [&](std::function<void(const urnet::SidecarModelSettingsViewController&)>) { ++reset; },
      [] {});
  auto* yes = ButtonNamed(sheet, "Reset to recommended");
  urnet::SidecarModelResetReview review;
  review.read.emplace();
  review.read->state = urnet::SidecarReadLoading;
  sheet.Show(review);
  PresentLow(sheet);
  Expect(!yes->get_sensitive(), "nothing is reset while the models are read");

  review.read->state = urnet::SidecarReadContent;
  review.revision = "r1";
  review.rows.emplace();
  for (int each = 0; each < 12; ++each) {
    urnet::SidecarModelResetRow row;
    row.task = "task" + std::to_string(each);
    row.name = "Opus 5.6";
    row.price = "$1.20 a task";
    row.privacy = "Anthropic sees the work";
    review.rows->push_back(row);
  }
  sheet.Show(review);
  Settle();
  WaitsForItsEnd(sheet, *yes, reset, "Reset");
  review.rows->back().price = "$2.40 a task";
  review.revision = "r2";
  sheet.Show(review);
  Settle();
  WaitsForItsEnd(sheet, *yes, reset, "with another price, Reset");
}

GtkWidget* OpenQuestion() {
  GListModel* windows = gtk_window_get_toplevels();
  for (guint i = 0; i < g_list_model_get_n_items(windows); ++i) {
    auto* window = static_cast<GtkWidget*>(g_list_model_get_item(windows, i));
    g_object_unref(window);  // GTK keeps it for as long as it is open
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    if (ADW_IS_MESSAGE_DIALOG(window)) return window;
    G_GNUC_END_IGNORE_DEPRECATIONS
  }
  return nullptr;
}

void AQuestionGoesWithItsPage(Gtk::Window& over) {
  int done = 0;
  auto page = std::make_unique<Gtk::Box>();
  over.set_child(*page);
  const auto ask = [&] { Confirm(*page, {"Discard?", "", "Discard", true}, [&done] { ++done; }); };
  ask();
  Settle();
  GtkWidget* question = OpenQuestion();
  Expect(question != nullptr, "a question is asked over its page");
  if (!question) return;
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  adw_message_dialog_response(ADW_MESSAGE_DIALOG(question), "act");
  G_GNUC_END_IGNORE_DEPRECATIONS
  Expect(done == 1, "its answer is done while the page is there");
  if (OpenQuestion()) gtk_window_destroy(GTK_WINDOW(OpenQuestion()));

  ask();
  Settle();
  over.unset_child();
  page.reset();
  Settle();
  Expect(!OpenQuestion(), "a question goes with its page");
  Expect(done == 1, "and nothing more is done");
}

// A switch that turns only once something was read is set back by its own act, which then
// goes on with what it holds.
void ASwitchMaySetItselfAgain() {
  Row row("Rule");
  std::string asked;
  std::function<void()> draw = [&] {
    row.SetSwitch(false, [&draw, &asked, id = std::string(200, 'r')](bool on) {
      draw();
      if (on) asked = id;
    });
  };
  draw();
  row.Press();
  Expect(asked == std::string(200, 'r'), "a switch that sets itself again goes on with its act");
  asked.clear();
  row.Press();
  Expect(asked == std::string(200, 'r'), "and is off, to be turned on again");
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
  ARemovalWaitsForAllThatItEnds(over);
  ASwitchWaitsForAllThatComesWithIt(over);
  AFixWaitsForTheRecordsOfItsStep(over);
  AResetWaitsForEachModel(over);
  AQuestionGoesWithItsPage(over);
  ASwitchMaySetItselfAgain();
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
