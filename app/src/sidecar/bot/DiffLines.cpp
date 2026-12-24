// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/DiffLines.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {

Gtk::Widget* MakeDiff(const std::vector<urnet::SidecarDiffLine>& lines, const std::string& added,
                      const std::string& removed) {
  const std::string in = added.empty() ? std::string(T_("programs_diff_added", "Added")) : added;
  const std::string out =
      removed.empty() ? std::string(T_("programs_diff_removed", "Removed")) : removed;
  auto* all = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  // lines of code read from the left in every language
  all->set_direction(Gtk::TextDirection::LTR);
  for (const auto& line : lines) {
    const bool isIn = line.kind == urnet::SidecarDiffAdded;
    const bool isOut = line.kind == urnet::SidecarDiffRemoved;
    if (line.kind == urnet::SidecarDiffFold) {
      auto* same = MakeWords(Format(TN_("programs_diff_same", "{} line the same",
                                        "{} lines the same", static_cast<unsigned long>(line.count)),
                                    CountText(line.count)),
                             "ur-sc-code");
      same->add_css_class("ur-bot-muted");
      all->append(*same);
      continue;
    }
    auto* shown = MakeOutside((isIn ? "+ " : isOut ? "\u2212 " : "  ") + line.text, "ur-sc-code");
    SetCodeTabs(*shown, line.text);
    if (isIn || isOut) {
      shown->add_css_class(isIn ? "ur-bot-added" : "ur-bot-removed");
      kit::SetAccessibleLabel(*shown, (isIn ? in : out) + ": " +
                                          SanitizeExternalDisplayText(line.text));
    }
    all->append(*shown);
  }
  return all;
}

}  // namespace urnw::sidecar::bot
