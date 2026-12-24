// The sheet of Account's acts (sidecar/account/AccountParts.hpp) on a display. An
// invitation, a key and a token are given once: the sheet keeps them while the person is
// on the page, whatever becomes of the window, and lets them go when the page is left.
// The app's own objects draw it; a runner with no display skips it (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <cstdio>
#include <string>

#include "sidecar/Kit.hpp"
#include "sidecar/account/AccountParts.hpp"

using namespace urnw::sidecar;

namespace {

int failures = 0;

void Expect(bool holds, const std::string& what) {
  std::printf("%s %s\n", holds ? "ok  " : "FAIL", what.c_str());
  if (!holds) ++failures;
}

void Settle() {
  bool over = false;
  Glib::signal_timeout().connect_once([&over] { over = true; }, 200);
  while (!over) g_main_context_iteration(nullptr, TRUE);
}

bool Says(Gtk::Widget& widget, const Glib::ustring& text) {
  if (auto* label = dynamic_cast<Gtk::Label*>(&widget); label && label->get_text() == text)
    return label->get_mapped();
  for (Gtk::Widget* child = widget.get_first_child(); child; child = child->get_next_sibling()) {
    if (Says(*child, text)) return true;
  }
  return false;
}

// Whether a window of the app says it.
bool Shown(const Glib::ustring& text) {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (Says(*window, text)) return true;
  }
  return false;
}

const Glib::ustring kKey = "synthetic-key-shown-once";

struct Page {
  Page() {
    window.set_default_size(700, 500);
    window.set_child(places);
    places.append(narrow);
    places.append(wide);
    narrow.append(page);
    window.present();
    Settle();
  }

  // A key was made, as a controller's snapshot tells it.
  bool ShowKey(bool busy = false) {
    account::ActSheet::Face face;
    face.id = 1;
    face.phase = "made";
    face.title = "Key";
    face.act = Action{"Done", [this] { ++done; }};
    face.busy = busy;
    face.left = [this] { ++left; };
    const bool made = sheet.Show(face);
    if (made) sheet.column().append(*MakeParagraph(kKey));
    Settle();
    return made;
  }

  Gtk::Window window;
  Gtk::Box places{Gtk::Orientation::VERTICAL};
  Gtk::Box narrow{Gtk::Orientation::VERTICAL};
  Gtk::Box wide{Gtk::Orientation::VERTICAL};
  Gtk::Box page{Gtk::Orientation::VERTICAL};
  account::ActSheet sheet{page};
  int done = 0;
  int left = 0;
};

void AKeyStaysWhileThePageIsOpen() {
  Page page;
  Expect(page.ShowKey() && Shown(kKey), "a key that was made is shown");
  Expect(!page.ShowKey(true) && Shown(kKey), "another snapshot of it makes nothing again");
  page.window.minimize();
  Settle();
  Expect(Shown(kKey), "it stays when the window is minimised");
  page.window.unminimize();
  Gtk::Window other;
  other.present();
  Settle();
  Expect(Shown(kKey), "it stays when another window has the focus");
  other.close();

  // the window became wide: its page stands in another place
  page.narrow.remove(page.page);
  page.wide.append(page.page);
  Settle();
  Expect(Shown(kKey), "it stays when the page takes another place");
  Expect(page.left == 0, "nobody was told that the person closed it");
}

void AKeyGoesWithThePage() {
  {
    Page page;
    page.ShowKey();
    page.page.set_visible(false);
    Settle();
    Expect(!Shown(kKey), "it goes when the person leaves the page");
    page.page.set_visible(true);
    Settle();
    Expect(!Shown(kKey), "coming back doesn't show it");
  }
  Page page;
  page.ShowKey();
  page.sheet.Show(std::nullopt);
  Settle();
  Expect(!Shown(kKey) && page.left == 0, "it goes when the controller has it no more");
}

void AFieldSaysWhatIsWrong() {
  Gtk::Window window;
  account::LineField field("Uses", account::LineField::Kind::Number);
  window.set_child(field);
  window.present();
  std::string typed;
  field.onEdit = [&typed](const std::string& text) { typed = text; };
  field.Fill("12");
  Expect(field.text() == "12" && typed.empty(), "what the app fills in is no edit");
  field.SetWrong(true, "This list is full.");
  Settle();
  Expect(Shown("This list is full."), "a wrong field says why");
  field.SetWrong(false);
  Settle();
  Expect(!Shown("This list is full."), "and no more once it is right");
}

}  // namespace

// The program's own main: the app's is linked too, and never called (meson.build).
extern "C" int __wrap_main(int, char**) {
  gtk_disable_setlocale();
  if (!gtk_init_check()) {
    std::printf("no display: skipped\n");
    return 77;
  }
  adw_init();
  Gtk::init_gtkmm_internals();
  EnsureKitCss();
  AKeyStaysWhileThePageIsOpen();
  AKeyGoesWithThePage();
  AFieldSaysWhatIsWrong();
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
