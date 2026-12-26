// The five sections as tabs, an icon and a title each (DESIGN-UI.md Tabs): beside
// the title down a wide window's side, over it on a medium one's, and along a
// narrow one's foot. A section with something unread or waiting carries its count, Bot's a
// dot without one while an agent waits for the person, and Bot's and Burner's icon moves
// while there is work.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Navigation.hpp"
#include "sidecar/ShellState.hpp"

namespace urnw::sidecar {

class SectionIcon;

// A section's icon: today's, for one that today's rail has too.
Gtk::Widget* MakeSectionIcon(Section section, int sizePx);

class SectionTabs : public Gtk::Box {
 public:
  explicit SectionTabs(std::function<void(Section)> onSelect);

  void SetForm(SectionBar form);
  void Select(Section section);
  // `working` has the ids of the sections at work, `needing` those that get the dot.
  void Show(const std::vector<Badge>& badges, const std::vector<std::string>& working,
            const std::vector<std::string>& needing);

 private:
  struct Tab {
    Gtk::Button button;
    Gtk::Box line{Gtk::Orientation::HORIZONTAL, 10};
    Gtk::Box accent;
    Gtk::Label title;
    Gtk::Label badge;
    Gtk::Box dot;
    Gtk::Overlay marked;  // the icon, with the dot or the badge over its corner
    SectionIcon* moving = nullptr;  // that icon, where it can move
  };
  std::array<Tab, kSections.size()> tabs_;
  std::optional<SectionBar> form_;
  double textScale_ = 0;
};

}  // namespace urnw::sidecar
