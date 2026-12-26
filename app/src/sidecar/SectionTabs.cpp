// SPDX-License-Identifier: MPL-2.0
#include "sidecar/SectionTabs.hpp"

#include <algorithm>

#include "BrandIcons.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/SectionIcon.hpp"

namespace urnw::sidecar {
namespace {

namespace shipped = urnw::kit;

constexpr int kIcon = 20;

// A title along the window's foot, where five share its width, and a count on an
// icon grow as far as this and no further; a screen reader has both, and the
// tooltip the title.
constexpr double kFootTextScale = 1.3;

void LimitTextScale(Gtk::Label& label, double scale, bool limited) {
  PangoAttrList* attributes = pango_attr_list_new();
  if (limited && kFootTextScale < scale) {
    pango_attr_list_insert(attributes, pango_attr_scale_new(kFootTextScale / scale));
  }
  gtk_label_set_attributes(label.gobj(), attributes);
  pango_attr_list_unref(attributes);
}

// What a section's count is of, to a screen reader.
std::string SpokenBadge(Section section, int64_t count) {
  switch (section) {
    case Section::Burner:
      return Format(TN_("burner_unread", "{} unread message", "{} unread messages", count), count);
    case Section::Support:
      return Format(TN_("support_unread", "{} unread reply from support",
                        "{} unread replies from support", count),
                    count);
    case Section::Connect:
    case Section::Bot:
    case Section::Account:
      break;
  }
  return Format(T_("bot_work_needs_you", "Needs you ({})"), count);
}

}  // namespace

Gtk::Widget* MakeSectionIcon(Section section, int sizePx) {
  switch (section) {
    case Section::Connect:
      return Gtk::make_managed<NavIcon>(NavIcon::Kind::Home, sizePx);
    case Section::Burner:
      return Gtk::make_managed<SectionIcon>(SectionIcon::Kind::Burner, sizePx);
    case Section::Bot:
      return Gtk::make_managed<SectionIcon>(SectionIcon::Kind::Bot, sizePx);
    case Section::Support:
      return Gtk::make_managed<NavIcon>(NavIcon::Kind::Help, sizePx);
    case Section::Account:
      break;
  }
  return Gtk::make_managed<NavIcon>(NavIcon::Kind::Person, sizePx);
}

SectionTabs::SectionTabs(std::function<void(Section)> onSelect)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 2) {
  EnsureKitCss();
  add_css_class("ur-sc-tabs");
  g_object_set(gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_TAB_LIST, nullptr);
  for (const SectionInfo& info : kSections) {
    Tab& tab = tabs_[static_cast<size_t>(info.section)];
    const Glib::ustring title = T_(info.title.key, info.title.english);
    g_object_set(tab.button.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_TAB, nullptr);
    tab.button.add_css_class("ur-sc-tab");
    tab.accent.add_css_class("ur-nav-accent");
    tab.accent.set_size_request(3, 16);
    tab.accent.set_valign(Gtk::Align::CENTER);
    shipped::MarkDecorative(tab.accent);
    tab.title.set_text(title);
    tab.title.set_ellipsize(Pango::EllipsizeMode::END);
    tab.badge.add_css_class("ur-sc-badge");
    tab.badge.set_visible(false);
    shipped::MarkDecorative(tab.badge);
    auto* icon = MakeSectionIcon(info.section, kIcon);
    shipped::MarkDecorative(*icon);
    icon->set_halign(Gtk::Align::CENTER);
    tab.moving = dynamic_cast<SectionIcon*>(icon);
    tab.marked.set_child(*icon);
    tab.marked.set_halign(Gtk::Align::CENTER);
    // over the icon's corner in every form, where it takes no room and moves nothing
    tab.dot.add_css_class("ur-sc-tab-dot");
    tab.dot.set_halign(Gtk::Align::START);
    tab.dot.set_valign(Gtk::Align::START);
    tab.dot.set_visible(false);
    shipped::MarkDecorative(tab.dot);
    tab.marked.add_overlay(tab.dot);
    tab.marked.set_clip_overlay(tab.dot, false);
    tab.line.append(tab.accent);
    tab.line.append(tab.marked);
    tab.line.append(tab.title);
    tab.button.set_child(tab.line);
    tab.button.set_tooltip_text(title);
    shipped::SetAccessibleLabel(tab.button, title);
    tab.button.signal_clicked().connect(
        [onSelect, section = info.section] { onSelect(section); });
    append(tab.button);
  }
  SetForm(SectionBar::WideRail);
}

void SectionTabs::SetForm(SectionBar form) {
  const double scale = TextScale();
  if (form_ == form && textScale_ == scale) return;  // asked at every step of a resize
  form_ = form;
  textScale_ = scale;
  const bool beside = form == SectionBar::WideRail;
  const bool foot = form == SectionBar::Bottom;
  set_orientation(foot ? Gtk::Orientation::HORIZONTAL : Gtk::Orientation::VERTICAL);
  set_homogeneous(foot);
  set_size_request(foot ? -1 : ScaledDip(SectionBarDip(form), scale), -1);
  set_hexpand(foot);  // of its own, so a title that fills its line widens no rail
  for (const char* form_class : {"side", "foot", "beside"}) remove_css_class(form_class);
  add_css_class(foot ? "foot" : "side");
  if (beside) add_css_class("beside");
  for (Tab& tab : tabs_) {
    tab.line.set_orientation(beside ? Gtk::Orientation::HORIZONTAL : Gtk::Orientation::VERTICAL);
    tab.line.set_spacing(beside ? 10 : 2);
    tab.line.set_halign(beside ? Gtk::Align::FILL : Gtk::Align::CENTER);
    tab.accent.set_visible(beside);
    tab.title.set_xalign(beside ? 0 : 0.5F);
    tab.title.set_hexpand(beside);
    tab.button.set_has_tooltip(!beside);
    LimitTextScale(tab.title, scale, foot);
    LimitTextScale(tab.badge, scale, !beside);
    // at the end of the line, or over the icon's corner, growing away from the icon:
    // it moves no title
    if (tab.badge.get_parent()) tab.badge.unparent();
    tab.badge.set_halign(beside ? Gtk::Align::END : Gtk::Align::START);
    tab.badge.set_valign(beside ? Gtk::Align::CENTER : Gtk::Align::START);
    if (beside) {
      tab.line.append(tab.badge);
    } else {
      tab.marked.add_overlay(tab.badge);
      tab.marked.set_clip_overlay(tab.badge, false);
    }
  }
}

void SectionTabs::Select(Section section) {
  for (const SectionInfo& info : kSections) {
    Tab& tab = tabs_[static_cast<size_t>(info.section)];
    const bool selected = info.section == section;
    if (selected) {
      tab.button.add_css_class("selected");
    } else {
      tab.button.remove_css_class("selected");
    }
    tab.accent.set_opacity(selected ? 1 : 0);
    gtk_accessible_update_state(GTK_ACCESSIBLE(tab.button.gobj()), GTK_ACCESSIBLE_STATE_SELECTED,
                                selected ? TRUE : FALSE, -1);
  }
}

void SectionTabs::Show(const std::vector<Badge>& badges, const std::vector<std::string>& working,
                       const std::vector<std::string>& needing) {
  for (const SectionInfo& info : kSections) {
    Tab& tab = tabs_[static_cast<size_t>(info.section)];
    const auto badge = std::find_if(badges.begin(), badges.end(),
                                    [&info](const Badge& each) { return each.section == info.id; });
    const std::string text = badge == badges.end() ? "" : BadgeText(*badge);
    tab.badge.set_visible(!text.empty());
    tab.badge.set_text(text);
    Glib::ustring name = T_(info.title.key, info.title.english);
    const bool works =
        tab.moving && std::find(working.begin(), working.end(), info.id) != working.end();
    if (tab.moving) tab.moving->SetWorking(works);
    if (works) name += ", " + Glib::ustring(T_("bot_agent_status_working", "Working"));
    const bool needs = std::find(needing.begin(), needing.end(), info.id) != needing.end();
    tab.dot.set_visible(needs);
    if (needs) name += ", " + Glib::ustring(T_("programs_group_needs_you", "Needs you"));
    if (!text.empty()) name += ", " + SpokenBadge(info.section, badge->count);
    shipped::SetAccessibleLabel(tab.button, name);
  }
}

}  // namespace urnw::sidecar
