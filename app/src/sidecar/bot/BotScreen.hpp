// What the Bot's pages beside T1 have in common: the harness that some of their reads
// need, their one button, and sheets that a snapshot opens and closes. GTK main loop
// only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <gtkmm.h>

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// A sheet that a snapshot, or the person, opens: made when it is asked for, set by what
// is known now, and let go when it is not asked for any more.
template <typename S, typename Make, typename Set>
void Keep(std::unique_ptr<S>& sheet, bool shows, Make make, Set set) {
  if (!shows) {
    sheet.reset();
    return;
  }
  const bool opens = !sheet;
  if (opens) sheet = make();
  set(*sheet);
  if (opens) sheet->present();
}

template <typename Controller, typename Snapshot>
class BotScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  ~BotScreen() override {
    sizes_.disconnect();
    looking_.disconnect();
  }

 protected:
  BotScreen(const ScreenContext& context, const Glib::ustring& title, BotLinkPtr link)
      : ControllerScreen<Controller, Snapshot>(context, title), link_(std::move(link)) {
    EnsureBotCss();
    this->signal_map().connect([this] {
      Look();
      auto* native = this->get_native();
      const auto surface = native ? native->get_surface() : Glib::RefPtr<Gdk::Surface>();
      if (!surface) return;
      sizes_.disconnect();
      sizes_ = surface->signal_layout().connect([this](int, int) { Look(); });
    });
    this->signal_unmap().connect([this] { sizes_.disconnect(); });
  }

  // Before Open, for a controller that reads the bot's own harness: T1 holds it open,
  // and without a T1 there is nobody else to.
  void HoldHarness() {
    if (link_->run) return;
    this->template Hold<urnet::SidecarBotRunViewController, urnet::SidecarBotRunSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openBotRunViewController(api, "", false);
        },
        [](const urnet::SidecarBotRunSnapshot*) {});
  }

  // The page's one button: at the foot, and in a window under 480 high (by the text's size), where it would
  // take a row's place, as words in the bar.
  void ShowButton(const std::optional<Action>& button) {
    button_ = button;
    const std::string shown = !button ? "" : (low_ ? "bar " : "foot ") + button->label.raw();
    if (shown == shown_) return;
    shown_ = shown;
    this->SetFoot(nullptr);
    this->SetBarAction(nullptr);
    if (!button) return;
    const Action act{button->label, [this] {
                       if (button_) button_->run();
                     }};
    auto* made = MakeButton(low_ ? ButtonKind::Text : ButtonKind::Primary, act);
    if (low_) {
      this->SetBarAction(made);
    } else {
      made->set_hexpand(true);
      this->SetFoot(made);
    }
  }

  const BotLinkPtr link_;

 private:
  static constexpr int kLowHeight = 480;

  // Once the page has been laid out.
  void Look() {
    if (looking_.connected()) return;
    looking_ = Glib::signal_idle().connect([this] {
      const int height = this->get_height();
      const bool low = height > 0 && height < kLowHeight * TextScale();
      if (low != low_) {
        low_ = low;
        ShowButton(button_);
      }
      return false;
    });
  }

  std::optional<Action> button_;
  std::string shown_;
  bool low_ = false;
  sigc::connection sizes_;
  sigc::connection looking_;
};

}  // namespace urnw::sidecar::bot
