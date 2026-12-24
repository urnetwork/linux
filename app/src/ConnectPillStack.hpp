// The Connect page's pill stack (owner, 2026-12-21; the design is mmm
// design/pro-quality-speed-pill.html): every status pill of the page in one
// stack under the slow-internet pill, in the top right column of the rightmost
// pane's header (ConnectPage::topRight_). Square corners, aligned right on one
// shared right edge, 6 px apart. The page asks the sdk which pills show
// (ConnectPage::ApplyPillStack, urnet::connectPillStackFor), and the stack draws
// them as pill_stack::RowsFor reads them (ConnectPillStackPresentation.hpp):
//   - the mode pill (Tone control): a button on the card fill in a hairline,
//     44 tall with it: the mode's icon (the gem in the pink, the bolt in the
//     connected green), the words, the Auto tag after a hairline in the muted
//     colour, and the two arrows. One accessible element named by the sdk's
//     label; a press asks the page to switch the mode
//     (ConnectPage::OnModePillPressed).
//   - the post-quantum readout (Tone status): the card fill in a hairline, the
//     lock and the words in the muted colour, 12 px, 32 tall.
//   - the kill switch and system stop notices (Tone notice): the notice pill
//     (KillSwitchNotice.hpp), amber words in its square amber outline.
// A change that keeps the pills' styles in order draws them again in place, so
// the mode button keeps the keyboard focus across a switch; any other builds
// them anew. It hides while no pill shows.
//
// ConnectPillToast is the mode switch's toast, which the page places over the
// foot of the connect shape, above the location row.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "ConnectPillStackPresentation.hpp"

namespace urnw {

class ConnectPillStack : public Gtk::Box {
 public:
  // `modePressed` runs for a press on a tappable mode pill.
  explicit ConnectPillStack(std::function<void()> modePressed);

  // The pills to show, top to bottom; a stack with none hides.
  void Apply(const std::vector<pill_stack::Row>& rows);

 private:
  struct Slot {
    pill_stack::Style style = pill_stack::Style::Status;
    Gtk::Widget* widget = nullptr;
  };
  Gtk::Widget* Make(pill_stack::Style style);
  void Draw(const Slot& slot, const pill_stack::Row& row);

  std::function<void()> modePressed_;
  std::vector<Slot> slots_;
  std::vector<pill_stack::Row> rows_;
  bool drawn_ = false;
};

// The toast after a press on the mode pill (the design's): its words in a
// rounded box, the light card with ink in dark and the dark card with white in
// light, for urnet::ConnectPillToastMillis. A status to assistive tech, and
// announced as it shows. A later toast replaces it and starts the time again,
// the same words too. The pointer passes through it.
class ConnectPillToast : public Gtk::Widget {
 public:
  ConnectPillToast();
  ~ConnectPillToast() override;
  // Shows the words of `toastKey` (urnet::connectPillToastKeyFor); a key this
  // build does not know shows nothing.
  void Show(const std::string& toastKey);

 private:
  Gtk::Label* label_ = nullptr;
  sigc::connection hide_;
};

}  // namespace urnw
