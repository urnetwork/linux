// The Convert to TAO screen: sells SN25α of the key on this device for TAO on the
// same key (sdk BittensorConvertViewController). It draws the newest snapshot and
// calls its actions; every number, limit, text and button is the SDK's.
//
// ONE CONVERSION. The button calls Confirm once per press and is off until the
// SDK's next snapshot, which says whether it may be pressed again. It is off too
// while the snapshot is not yet for the amount in the field. A conversion
// that was sent goes on when this screen closes, and the next one opened picks it
// up; nothing here sends again.
//
// THE FIELD is the user's. Its text is replaced only when the SDK sets the amount
// (amount_generation: Max, or an empty form), never while they type.
//
// The controller opens with the screen and closes with it. It arrives after the
// screen (SdkHost::OpenBittensorConvert), which draws its loading state until then.
// The key never comes near this file. Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include <urnetwork_sdk.hpp>

#include "KeySheetParts.hpp"
#include "SdkHost.hpp"

namespace urnw {

class BittensorConvertScreen : public Gtk::Window {
 public:
  explicit BittensorConvertScreen(SdkHost& host);
  ~BittensorConvertScreen() override;

  // The controller this screen draws, once it is open.
  void Adopt(std::shared_ptr<urnet::BittensorConvertViewController> controller);
  // The app came to the front.
  void CheckNow();

 private:
  // A controller and what keeps its callbacks alive.
  struct Box {
    std::shared_ptr<urnet::BittensorConvertViewController> controller;
    std::optional<urnet::Sub> sub;
  };
  // A figure of the form: its label, and its value or the bar in its place.
  struct Figure {
    Gtk::Label* value = nullptr;
  };

  Figure AddFigure(Gtk::Box& box, const Glib::ustring& label);
  static void SetFigure(const Figure& figure, const std::string& text, bool waiting);
  void Refresh();
  void Apply();
  void ApplyAction();
  // Whether the button may be pressed now.
  bool ActionReady() const;
  void OnAction();

  SdkHost& host_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::shared_ptr<Box> box_;
  urnet::BittensorConvertSnapshot snapshot_;
  std::optional<int64_t> drawnGeneration_;
  bool settingAmount_ = false;
  bool confirmed_ = false;  // Confirm was pressed since the last snapshot

  Gtk::Box* column_ = nullptr;
  Gtk::Label* title_ = nullptr;
  Gtk::Label* body_ = nullptr;
  Gtk::Box* form_ = nullptr;
  Figure balance_;
  Gtk::Entry* amount_ = nullptr;
  Gtk::Button* max_ = nullptr;
  Gtk::Label* error_ = nullptr;
  Gtk::Box* figures_ = nullptr;
  Figure receive_;
  Figure minimum_;
  Figure fee_;
  Figure price_;
  Gtk::Label* feeNote_ = nullptr;
  Gtk::Label* remainderNote_ = nullptr;
  key_sheet::WorkButton action_;
  Gtk::Box* disclaimer_ = nullptr;
};

}  // namespace urnw
