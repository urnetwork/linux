// What the press tests of the main things (sidecar/EVERY-APP.md) are made of: the sdk's
// controllers stood in for by this program's own C functions, so a case hears what a press
// asked for and says what the controller answers, on the app's own screens and a display.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "DrawnFrames.hpp"
#include "SdkHost.hpp"
#include "sidecar/Area.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/Screen.hpp"
#include "urnetwork_sdk.hpp"

namespace press {

// ---- the sdk's side ----

struct Core {
  std::mutex lock;
  std::vector<std::string> asked;
  // by controller: the snapshot it gives, and who listens for another
  std::map<std::string, std::string> snapshots;
  std::map<std::string, std::pair<void (*)(void*), void*>> heard;
};
inline Core& core() {
  static Core it;
  return it;
}

inline void Asked(const std::string& what) {
  std::scoped_lock held(core().lock);
  core().asked.push_back(what);
}
inline char* SnapshotText(const char* controller) {
  std::scoped_lock held(core().lock);
  const auto found = core().snapshots.find(controller);
  return found == core().snapshots.end() ? nullptr : ::strdup(found->second.c_str());
}
inline void Listen(const char* controller, void (*told)(void*), void* data) {
  std::scoped_lock held(core().lock);
  core().heard[controller] = {told, data};
}
inline uint64_t Handle() {
  static uint64_t next = uint64_t{1} << 40;
  return ++next;
}

}  // namespace press

// The reading half of the controller `name`, urnet_sidecar_<name>_view_controller_*.
#define PRESS_READS(name)                                                                        \
  uint64_t urnet_sidecar_##name##_view_controller_add_listener(                                  \
      uint64_t, void (*told)(void*), void* data) {                                               \
    press::Listen(#name, told, data);                                                            \
    return press::Handle();                                                                      \
  }                                                                                              \
  char* urnet_sidecar_##name##_view_controller_get_snapshot_since(uint64_t, int64_t) {           \
    return press::SnapshotText(#name);                                                           \
  }                                                                                              \
  char* urnet_sidecar_##name##_view_controller_get_snapshot(uint64_t) {                          \
    return press::SnapshotText(#name);                                                           \
  }                                                                                              \
  void urnet_sidecar_##name##_view_controller_start(uint64_t) {}                                 \
  void urnet_sidecar_##name##_view_controller_stop(uint64_t) {}                                  \
  void urnet_sidecar_##name##_view_controller_close(uint64_t) {}
// The same with the opening, urnet_sidecar_open_<name>_view_controller.
#define PRESS_CONTROLLER(name)                                                                   \
  uint64_t urnet_sidecar_open_##name##_view_controller(uint64_t, uint64_t) {                     \
    return press::Handle();                                                                      \
  }                                                                                              \
  PRESS_READS(name)

// An act of the controller `name` with no argument, or with one of each kind.
#define PRESS_ACT(name, act)                                                                     \
  void urnet_sidecar_##name##_view_controller_##act(uint64_t) { press::Asked(#name " " #act); }
#define PRESS_ACT_TEXT(name, act)                                                                \
  void urnet_sidecar_##name##_view_controller_##act(uint64_t, const char* a) {                   \
    press::Asked(std::string(#name " " #act " ") + a);                                           \
  }
#define PRESS_ACT_TWO(name, act)                                                                 \
  void urnet_sidecar_##name##_view_controller_##act(uint64_t, const char* a, const char* b) {    \
    press::Asked(std::string(#name " " #act " ") + a + " " + b);                                 \
  }
#define PRESS_ACT_FLAG(name, act)                                                                \
  void urnet_sidecar_##name##_view_controller_##act(uint64_t, bool a) {                          \
    press::Asked(std::string(#name " " #act " ") + (a ? "on" : "off"));                          \
  }
#define PRESS_ACT_NUMBER(name, act)                                                              \
  void urnet_sidecar_##name##_view_controller_##act(uint64_t, int64_t a) {                       \
    press::Asked(std::string(#name " " #act " ") + std::to_string(a));                           \
  }

namespace press {

using namespace urnw::sidecar;

// ---- the display's side ----

inline int& failures() {
  static int count = 0;
  return count;
}
inline void Expect(bool holds, const std::string& what) {
  std::printf("%s  %s\n", holds ? "ok  " : "FAIL", what.c_str());
  if (!holds) ++failures();
}

// Runs the main loop until `holds`, for ten seconds at most.
inline bool Until(const std::function<bool()>& holds) {
  const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
  while (!holds()) {
    if (g_get_monotonic_time() > end) return false;
    if (!g_main_context_iteration(nullptr, FALSE)) urnw::testing::DrawFrames(1);
  }
  return true;
}

// The version of the last snapshot that a case gave.
inline int64_t& Version() {
  static int64_t version = 0;
  return version;
}
// A snapshot of `controller`: what it gives from now on, told to the one who listens.
inline void Says_(const std::string& controller, const std::string& json) {
  int64_t& version = Version();
  std::pair<void (*)(void*), void*> told{};
  {
    std::scoped_lock held(core().lock);
    core().snapshots[controller] = "{\"version\":" + std::to_string(++version) + "," + json + "}";
    const auto found = core().heard.find(controller);
    if (found != core().heard.end()) told = found->second;
  }
  if (told.first) told.first(told.second);
}

inline bool WasAsked(const std::string& what) {
  return Until([&] {
    std::scoped_lock held(core().lock);
    for (const std::string& each : core().asked)
      if (each == what) return true;
    return false;
  });
}
// The press asked for `what`.
inline void ExpectAsked(const std::string& what) {
  const bool asked = WasAsked(what);
  Expect(asked, "asked: " + what);
  std::scoped_lock held(core().lock);
  if (!asked)
    for (const std::string& each : core().asked) std::printf("      was asked: %s\n", each.c_str());
  core().asked.clear();
}

inline bool Walk(Gtk::Widget& from, const std::function<bool(Gtk::Widget&)>& is) {
  if (is(from)) return true;
  for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    if (Walk(*child, is)) return true;
  }
  return false;
}
// A text without the marks that keep a value in its own direction.
inline std::string Plain(std::string text) {
  for (const char* mark : {"\u2068", "\u2069"}) {
    for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark))
      text.erase(at, 3);
  }
  // an apostrophe is one, whichever way it is typed
  for (size_t at = text.find("\u2019"); at != std::string::npos; at = text.find("\u2019"))
    text.replace(at, 3, "'");
  // a number and its unit are held together by a space that does not break
  for (const char* space : {"\u00a0", "\u202f"}) {
    for (size_t at = text.find(space); at != std::string::npos; at = text.find(space))
      text.replace(at, std::strlen(space), " ");
  }
  return text;
}
// The first widget of kind T that is on the screen and that `is`, in any window.
template <typename T>
T* Find(const std::function<bool(T&)>& is) {
  T* found = nullptr;
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (!window->get_mapped()) continue;
    Walk(*window, [&](Gtk::Widget& at) {
      auto* it = dynamic_cast<T*>(&at);
      if (it && at.get_mapped() && is(*it)) found = it;
      return found != nullptr;
    });
    if (found) break;
  }
  return found;
}
inline Gtk::Label* LabelOf(const std::string& words) {
  return Find<Gtk::Label>([&](Gtk::Label& label) {
    return Plain(label.get_text()).find(Plain(words)) != std::string::npos;
  });
}
// Some window shows a text with `words` in it.
inline void ExpectShown(const std::string& words) {
  const bool shown = Until([&] { return LabelOf(words) != nullptr; });
  Expect(shown, "shown: " + words);
  if (shown) return;
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    Walk(*window, [](Gtk::Widget& at) {
      auto* label = dynamic_cast<Gtk::Label*>(&at);
      if (label && label->get_mapped() && !label->get_text().empty())
        std::printf("      shows: %s\n", label->get_text().c_str());
      return false;
    });
  }
}

inline bool Holds(Gtk::Widget& from, const std::string& words) {
  return Walk(from, [&](Gtk::Widget& at) {
    auto* label = dynamic_cast<Gtk::Label*>(&at);
    return label && Plain(label->get_text()).find(Plain(words)) != std::string::npos;
  });
}

// What is on the screen, for a case that did not find what it looked for.
inline void Dump() {
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (!window->get_mapped()) continue;
    Walk(*window, [](Gtk::Widget& at) {
      if (!at.get_mapped()) return false;
      if (auto* label = dynamic_cast<Gtk::Label*>(&at))
        std::printf("      sees: %s%s\n", label->get_text().c_str(), at.is_sensitive() ? "" : " (off)");
      else if (GTK_IS_EDITABLE(at.gobj()))
        std::printf("      sees: <%s> '%s'%s\n", G_OBJECT_TYPE_NAME(at.gobj()),
                    gtk_editable_get_text(GTK_EDITABLE(at.gobj())), at.is_sensitive() ? "" : " (off)");
      return false;
    });
  }
}

// The person's press of the button that says `words`, once it is there and works.
inline void Press(const std::string& words) {
  // a menu's item is no Gtk::Button; both click
  const std::string said = Plain(words);
  const auto find = [&] {
    return Find<Gtk::Widget>([&](Gtk::Widget& at) {
      auto* button = dynamic_cast<Gtk::Button*>(&at);
      if (!button && std::strcmp(G_OBJECT_TYPE_NAME(at.gobj()), "GtkModelButton") != 0) return false;
      return at.is_sensitive() &&
             ((button && Plain(button->get_label()) == said) || Holds(at, said) ||
              Plain(at.get_tooltip_text()) == said);
    });
  };
  Gtk::Widget* found = nullptr;
  Until([&] { return (found = find()) != nullptr; });
  // an approval counts only once what it approves was laid out
  urnw::testing::DrawFrames(5);
  found = find();
  Expect(found != nullptr, "press: " + words);
  if (!found) Dump();
  if (found) g_signal_emit_by_name(found->gobj(), "clicked");
}
// The same of a row of a list.
inline void PressRow(const std::string& words) {
  Row* row = nullptr;
  Gtk::Button* button = nullptr;  // a row of mail is a button
  Until([&] {
    row = Find<Row>([&](Row& at) { return at.is_sensitive() && Holds(at, words); });
    button = Find<Gtk::Button>([&](Gtk::Button& at) { return at.is_sensitive() && Holds(at, words); });
    return row != nullptr || button != nullptr;
  });
  Expect(row != nullptr || button != nullptr, "press the row: " + words);
  if (!row && !button) Dump();
  if (row) g_signal_emit_by_name(row->gobj(), "activate");
  else if (button) g_signal_emit_by_name(button->gobj(), "clicked");
}
// The same of the switch in the row that says `words`.
inline void Flip(const std::string& words) {
  Row* row = nullptr;
  Gtk::Switch* toggle = nullptr;
  Until([&] {
    row = Find<Row>([&](Row& at) { return at.is_sensitive() && Holds(at, words); });
    return row != nullptr;
  });
  if (row)
    Walk(*row, [&](Gtk::Widget& at) { return (toggle = dynamic_cast<Gtk::Switch*>(&at)) != nullptr; });
  Expect(row != nullptr, "switch: " + words);
  // a row that is its switch takes the press itself
  if (toggle && toggle->get_can_target()) {
    toggle->set_active(!toggle->get_active());
  } else if (row) {
    g_signal_emit_by_name(row->gobj(), "activate");
  }
}
// The person types into the field that is shown with this placeholder, or is named so.
inline Gtk::Editable* FieldOf(const std::string& placeholder) {
  // asked of GTK's own types: a wrapper's C++ type does not say which entry it is
  Gtk::Widget* found = nullptr;
  Until([&] {
    found = Find<Gtk::Widget>([&](Gtk::Widget& at) {
      GtkWidget* it = at.gobj();
      if (GTK_IS_PASSWORD_ENTRY(it)) return placeholder.empty();
      if (!GTK_IS_ENTRY(it) && !GTK_IS_SEARCH_ENTRY(it)) return false;
      if (placeholder.empty()) return true;
      gchar* said = nullptr;
      g_object_get(it, "placeholder-text", &said, nullptr);
      const bool is = said && Plain(said) == placeholder;
      g_free(said);
      return is;
    });
    return found != nullptr;
  });
  Expect(found != nullptr, "field: " + placeholder);
  if (!found) Dump();
  return dynamic_cast<Gtk::Editable*>(found);
}
inline void Type(const std::string& placeholder, const std::string& text) {
  if (auto* field = FieldOf(placeholder)) field->set_text(text);
}
// The person picks `path` in the dialog for a file or a folder that is open.
inline void Pick(const std::string& path) {
  Gtk::Window* asks = nullptr;
  Until([&] {
    for (Gtk::Window* window : Gtk::Window::list_toplevels())
      if (window->get_mapped() && GTK_IS_FILE_CHOOSER(window->gobj())) asks = window;
    return asks != nullptr;
  });
  Expect(asks != nullptr, "there is a dialog to choose " + path);
  if (!asks) return;
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GFile* file = g_file_new_for_path(path.c_str());
  gtk_file_chooser_set_file(GTK_FILE_CHOOSER(asks->gobj()), file, nullptr);
  g_object_unref(file);
  urnw::testing::DrawFrames(4);
  gtk_dialog_response(GTK_DIALOG(asks->gobj()), GTK_RESPONSE_ACCEPT);
  G_GNUC_END_IGNORE_DEPRECATIONS
}
// The yes of the question that is open.
inline void Confirm() {
  Gtk::Window* asks = nullptr;
  Until([&] {
    for (Gtk::Window* window : Gtk::Window::list_toplevels())
      if (window->get_mapped() && ADW_IS_MESSAGE_DIALOG(window->gobj())) asks = window;
    return asks != nullptr;
  });
  Expect(asks != nullptr, "there is a question");
  if (!asks) return;
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  adw_message_dialog_response(ADW_MESSAGE_DIALOG(asks->gobj()), "act");
  G_GNUC_END_IGNORE_DEPRECATIONS
}

// Opens the menu that holds `words`, so that they can be pressed.
inline void OpenMenu(const std::string& words) {
  bool open = false;
  Until([&] {
    std::vector<Gtk::MenuButton*> menus;
    for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
      if (!window->get_mapped()) continue;
      Walk(*window, [&](Gtk::Widget& at) {
        if (auto* menu = dynamic_cast<Gtk::MenuButton*>(&at))
          if (menu->get_mapped() && menu->is_sensitive()) menus.push_back(menu);
        return false;
      });
    }
    for (Gtk::MenuButton* menu : menus) {
      menu->popup();
      urnw::testing::DrawFrames(3);
      auto* popover = menu->get_popover();
      if (popover && Holds(*popover, words)) return open = true;
      menu->popdown();
    }
    return false;
  });
  Expect(open, "there is a menu with " + words);
}

// Before a refusal is given: what says it is not on the page yet, or seeing it proves nothing.
inline void ExpectNotShown(const std::string& words) {
  urnw::testing::DrawFrames(5);
  Expect(!LabelOf(words), "not shown before: " + words);
}

// ---- the app's side ----

struct Shell {
  Shell() {
    host.ShowPreview(ShellState{});
    host.AttachForTests({std::make_shared<const urnet::Sidecar>(Handle()),
                         std::make_shared<const urnet::Api>(Handle())});
    host.DaemonForTests(
        [](const Host::UseDaemon& use) { use(urnet::SidecarDaemon(Handle())); },
        [] { return urnet::SidecarSignOutViewController(Handle()); });
  }
  urnw::SdkHost sdk;
  Host host{sdk};
  Notices notices{host};
  Areas areas = MakeAreas();
  std::vector<std::string> opened;
};

// A screen of the app's, as a press on its way opens it, in a window of its own.
struct Shown {
  Shown(Shell& shell, const std::string& id, const std::string& argument = {}) {
    {
      std::scoped_lock held(core().lock);
      core().asked.clear();
    }
    const auto* make = shell.areas.Find(id);
    Expect(make != nullptr, "there is a screen " + id);
    if (!make) return;
    Screen* screen = (*make)({shell.host, shell.notices, Route{id, argument},
                              [&shell](Route to) { shell.opened.push_back(to.screen); },
                              [&shell](Section, std::vector<Route> to) {
                                for (const Route& each : to) shell.opened.push_back(each.screen);
                              },
                              [] {}});
    window.set_default_size(900, 900);
    window.set_child(*screen);
    window.present();
  }
  ~Shown() {
    window.unset_child();
    // its sheets go with it, and its controllers close
    for (Gtk::Window* each : Gtk::Window::list_toplevels())
      if (each != &window) each->set_visible(false);
    urnw::testing::DrawFrames(2);
    std::scoped_lock held(core().lock);
    core().snapshots.clear();
    core().heard.clear();
  }
  Gtk::Window window;
};

}  // namespace press
