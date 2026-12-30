// SPDX-License-Identifier: MPL-2.0
#include "sidecar/support/MessageRow.hpp"

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/support/SupportWords.hpp"

namespace urnw::sidecar::support {
namespace {

constexpr int kBubbleChars = 64;
constexpr int kFarSide = 32;  // left free beside a message, so its side shows

void Fill(Gtk::Box& slot, Gtk::Widget* part) {
  while (auto* child = slot.get_first_child()) slot.remove(*child);
  if (part) slot.append(*part);
  slot.set_visible(part != nullptr);
}

void SetClass(Gtk::Widget& widget, const char* name, bool on) {
  if (on) {
    widget.add_css_class(name);
  } else {
    widget.remove_css_class(name);
  }
}

}  // namespace

MessageRow::MessageRow() : Gtk::Box(Gtk::Orientation::VERTICAL, 4) {
  set_margin_start(16);
  set_margin_end(16);
  set_margin_top(4);
  set_margin_bottom(4);
  sender_.add_css_class("ur-sc-detail");
  sender_.set_wrap(true);
  text_.add_css_class("ur-sc-body");
  text_.set_selectable(true);
  sent_.add_css_class("ur-sc-detail");
  for (Gtk::Label* label : {&text_, &sent_}) {
    label->set_wrap(true);
    label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
    label->set_max_width_chars(kBubbleChars);
    label->set_xalign(0);
    bubble_.append(*label);
  }
  bubble_.add_css_class("ur-sc-bubble");
  number_.add_css_class("ur-sc-detail");
  foot_.append(number_);
  foot_.append(chipSlot_);
  busy_.set_halign(Gtk::Align::CENTER);
  busy_.set_valign(Gtk::Align::CENTER);
  foot_.append(busy_);
  foot_.append(menuSlot_);
  kit::SetAccessibleLabel(busy_, T_("support_status_sending", "Sending"));
  append(sender_);
  append(bubble_);
  append(foot_);
}

void MessageRow::Show(const urnet::SidecarSupportRow& message, const std::vector<std::string>& sent,
                      const Foot& foot) {
  const bool fromSupport = message.sender_id == urnet::SidecarSupportSenderSupport;
  const bool mine = message.sender_id == urnet::SidecarSupportSenderYou;
  const auto side = fromSupport ? Gtk::Align::START : Gtk::Align::END;
  sender_.set_halign(side);
  bubble_.set_halign(side);
  foot_.set_halign(side);
  bubble_.set_margin_start(fromSupport ? 0 : kFarSide);
  bubble_.set_margin_end(fromSupport ? kFarSide : 0);
  SetClass(bubble_, "mine", mine);
  SetClass(bubble_, "agent", !mine && !fromSupport);

  const std::string who = message.shows_sender
                              ? JoinFacts({SanitizeExternalDisplayText(message.agent_name),
                                           SenderWords(message.sender_id)})
                              : std::string();
  sender_.set_text(who);
  sender_.set_visible(!who.empty());
  const Glib::ustring text = SanitizeExternalDisplayText(message.text);
  if (text_.get_text() != text) text_.set_text(text);  // set again, a selection is lost
  text_.set_visible(!text.empty());
  std::string lines;
  for (const std::string& line : sent) lines += (lines.empty() ? "" : "\n") + line;
  sent_.set_text(lines);
  sent_.set_visible(!lines.empty());
  bubble_.set_visible(!text.empty() || !lines.empty());
  bubble_.set_tooltip_text(message.at_millis ? InOwnDigits(LocalDateTime(message.at_millis / 1000))
                                             : std::string());
  ShowFoot(foot);
}

void MessageRow::ShowFoot(const Foot& foot) {
  number_.set_text(foot.number);
  number_.set_visible(!foot.number.empty());
  Fill(chipSlot_, foot.status.empty() ? nullptr : MakeChip(foot.status, foot.tone));
  busy_.set_visible(foot.busy);
  busy_.set_spinning(foot.busy);
  Gtk::MenuButton* menu = nullptr;
  if (!foot.busy && !foot.menu.empty()) {
    menu = MakeMenuButton(foot.menu);
    menu->set_tooltip_text(foot.menuName);
    kit::SetAccessibleLabel(*menu, foot.menuName);
  }
  Fill(menuSlot_, menu);
  foot_.set_visible(!foot.number.empty() || !foot.status.empty() || foot.busy || menu);
}

}  // namespace urnw::sidecar::support
