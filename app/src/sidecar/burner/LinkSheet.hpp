// Where a link leads, before it is opened: one in a message, and a list's own page.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"

namespace urnw::sidecar::burner {

class LinkSheet : public Sheet {
 public:
  // `otherHost`: the place that the link's own words name, where it opens another.
  LinkSheet(Gtk::Widget& over, const std::string& url, const std::string& host,
            const std::string& otherHost = {})
      : Sheet(over, T_("burner_link_title", "Open this link?")) {
    if (!host.empty()) {
      auto* whose = Gtk::make_managed<Gtk::Label>(AddressText(host));
      whose->add_css_class("ur-sc-body");
      whose->add_css_class("ur-bn-strong");
      whose->set_xalign(0);
      WrapWhole(*whose);
      column().append(*whose);
    }
    if (!otherHost.empty()) {
      auto* other = Gtk::make_managed<Gtk::Label>(
          Format(T_("burner_link_other", "The text says {0}, but this opens {1}."),
                 AddressText(otherHost), AddressText(host)));
      other->add_css_class("ur-sc-body");
      other->set_xalign(0);
      WrapWhole(*other);
      SetTone(*other, Tone::Danger);
      column().append(*other);
    }
    column().append(*MakeCode(SanitizeExternalDisplayText(url)));
    auto* line = MakeNote(
        T_("burner_link_line", "It opens in your browser. Check that you know who it belongs to."));
    line->set_margin(0);
    column().append(*line);
    auto* copy = MakeButton(ButtonKind::Text,
                            {T_("copy", "Copy"), [this, url] { CopyText(*this, url, false); }});
    Flush(*copy);
    column().append(*copy);
    SetFoot({T_("burner_link_open", "Open link"), [this, url] {
               ext_launch::OpenUri(url);
               close();
             }});
  }
};

}  // namespace urnw::sidecar::burner
