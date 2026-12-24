// SPDX-License-Identifier: MPL-2.0
#include "sidecar/MoreBelow.hpp"

#include <algorithm>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Kit.hpp"

namespace urnw::sidecar {

Gtk::Button* MakeMoreBelow(std::function<void()> run) {
  const Glib::ustring words = T_("approval_more_below", "More below");
  auto* button = MakeButton(ButtonKind::Text, {words, std::move(run)});
  button->add_css_class("ur-sc-more");
  // over all of the place it is given: centred, it left a strip of the cut line above it
  button->set_valign(Gtk::Align::FILL);
  auto* label = Gtk::make_managed<Gtk::Label>(words);
  auto* down = Gtk::make_managed<Gtk::Image>();
  down->set_from_icon_name("pan-down-symbolic");
  kit::MarkDecorative(*down);
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
  line->append(*label);
  line->append(*down);
  line->set_halign(Gtk::Align::CENTER);
  // the button may be higher than its line, by a cut line of the words under it
  line->set_valign(Gtk::Align::END);
  button->set_child(*line);
  kit::SetAccessibleLabel(*button, words);
  return button;
}

double WholeLinesTo(Gtk::Widget& words, Gtk::Widget& over, double y) {
  constexpr double kPart = 1;  // less than that of a line is no part of it
  double to = y;
  for (Gtk::Widget* child = words.get_first_child(); child; child = child->get_next_sibling()) {
    if (!child->get_visible() || !child->get_child_visible()) continue;
    double left = 0, top = 0;
    if (!child->translate_coordinates(over, 0, 0, left, top)) continue;
    if (y <= top || top + child->get_height() <= y) continue;
    auto* label = dynamic_cast<Gtk::Label*>(child);
    if (!label) {
      to = std::min(to, WholeLinesTo(*child, over, y));
      continue;
    }
    int layoutLeft = 0, layoutTop = 0;
    gtk_label_get_layout_offsets(label->gobj(), &layoutLeft, &layoutTop);
    PangoLayoutIter* line = pango_layout_get_iter(gtk_label_get_layout(label->gobj()));
    do {
      int from = 0, until = 0;
      pango_layout_iter_get_line_yrange(line, &from, &until);
      const double begins = top + layoutTop + static_cast<double>(from) / PANGO_SCALE;
      const double ends = top + layoutTop + static_cast<double>(until) / PANGO_SCALE;
      if (y <= begins + kPart) break;
      if (y < ends - kPart) {
        to = std::min(to, begins);
        break;
      }
    } while (pango_layout_iter_next_line(line));
    pango_layout_iter_free(line);
  }
  return to;
}

}  // namespace urnw::sidecar
