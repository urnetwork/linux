// The sentences and buttons of a storage's move and of a plan's end, as the sdk lists them
// (sidecar_storage_home.go): which, in which order and with which numbers is its to say.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

using SaidLine = urnet::SidecarStorageLine;
using StorageButton = urnet::SidecarStorageButton;

// Where a storage goes to. The device the app runs on has words of its own in a sentence.
struct SaidPlace {
  std::string name;
  bool here = false;
};

// The text of a line or a button; "" for one that this version has no words for. `place` is
// where the storage goes to, and `from` where it comes from.
std::string LineText(const SaidLine& line, const SaidPlace& place = {},
                     const std::string& from = {});
std::string ButtonText(const std::string& wordId);

// The lines, each drawn by its tone. A page that has the first title as its own leaves it out.
class LinesView : public Gtk::Box {
 public:
  LinesView();
  void Show(const std::vector<SaidLine>& lines, const SaidPlace& place = {},
            const std::string& from = {});

 private:
  std::string shown_;
  std::string news_;  // what it waits for or has reached, which is said aloud once
};

// What the buttons say and do. `press` gets the action, after the question where it has one.
struct StorageButtonsHost {
  Gtk::Widget& over;
  SaidPlace place;
  std::string busyId;  // the action that is under way
  bool idle = true;
  std::function<void(const StorageButton&)> press;
};
Action ActionOf(const StorageButton& button, const StorageButtonsHost& host);

// The card of a plan that ended: over Storage and over the balance of Compute. Its buttons
// open pages alone.
class PlanEndCard : public Group {
 public:
  explicit PlanEndCard(std::function<void(const Route&)> open);
  void Show(const std::optional<urnet::SidecarStoragePlanEnd>& end);

 private:
  const std::function<void(const Route&)> open_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 8};
  LinesView lines_;
  WrapBox buttons_;
  std::string shown_;
};

// The page that an action opens; none for one that the sdk does, or that this version doesn't
// know.
std::optional<Route> RouteOfAction(const std::string& actionId);
void OpenAction(const ScreenContext& context, const Route& route);
// Whether this version knows what the action does. It has no button for another.
bool IsKnownAction(const std::string& actionId);

}  // namespace urnw::sidecar::storage
