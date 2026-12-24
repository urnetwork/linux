// How far along a run is, and whether anything works on it now (T26): the bar and its
// words, then the dot and its words, on a button that opens the plan. The sdk says how
// long and in what form; this only names it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "urnetwork_sdk.hpp"

namespace urnet {
struct SidecarWorkStatus;
}

namespace urnw::sidecar::bot {

// "12 of 20 · 1 failed · about 10m left", "Stopped at 9 of 20", "No runs yet".
std::string WorkProgressWords(const urnet::SidecarWorkStatus& status);
// "Working · running go test", "Offline · last seen 9 min. ago". "" where what it does
// now isn't known, which is neither idle nor offline.
std::string WorkActivityWords(const urnet::SidecarWorkStatus& status);
// The word and the dot of a SidecarWorkActivity*. "" and none for one that isn't known.
std::string WorkActivityWord(const std::string& activity);
std::optional<Dot> WorkDot(const std::string& activity);
// The bar in the form the sdk chose; none where it has none.
std::optional<ProgressBar> WorkBar(const urnet::SidecarWorkStatus& status);

class WorkLine : public Gtk::Button {
 public:
  explicit WorkLine(std::function<void()> open);
  // Hidden for null, and for a run without a goal, which has no bar.
  void Show(const urnet::SidecarWorkStatus* status);
  // In a low window one line stands under the bar: what it does now, or else how far it
  // is. A screen reader hears both.
  void SetLow(bool low);

 private:
  void Draw();

  std::optional<urnet::SidecarWorkStatus> shown_;
  bool low_ = false;
  Gtk::Box column_{Gtk::Orientation::VERTICAL, 6};
  Progress progress_;
  Gtk::Label words_;
  Gtk::Box activity_{Gtk::Orientation::VERTICAL, 0};
  std::string activityId_;
};

}  // namespace urnw::sidecar::bot
