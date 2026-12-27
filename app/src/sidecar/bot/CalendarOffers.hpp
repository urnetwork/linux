// The events that an agent proposed and no linked calendar took, under the step that wanted
// to add them: a card for each with Add and No. ur writes into no calendar. Add hands the
// event as a file to the person's own calendar app, where they save it.
//
// Titles, places, notes and names are the agent's words: plain text, never markup.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Following.hpp"
#include "urnetwork_sdk.hpp"

namespace urnet {
class SidecarCalendarOfferViewController;
struct SidecarCalendarOfferEvent;
struct SidecarCalendarOfferFile;
struct SidecarCalendarOfferSnapshot;
}  // namespace urnet

namespace urnw::sidecar::bot {

class CalendarOffers : public Gtk::Box {
 public:
  // `offer` is what the step carries for its card.
  CalendarOffers(Host& host, const std::string& offer);
  ~CalendarOffers() override;

 private:
  class Card;
  using Controller = urnet::SidecarCalendarOfferViewController;
  using Snapshot = urnet::SidecarCalendarOfferSnapshot;

  void Draw(const Snapshot* snapshot);
  void Open(const urnet::SidecarCalendarOfferFile& file);

  std::vector<Card*> cards_;
  int64_t opened_ = 0;  // the number of the file that was handed over last
  Following<Controller, Snapshot> offers_;
};

}  // namespace urnw::sidecar::bot
