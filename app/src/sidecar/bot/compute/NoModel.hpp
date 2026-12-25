// A person without a model: why URnetwork offers them none, and what gives them one. A state,
// not an error. It stands in the place of the list of models (T4), and of the transcript of a
// session that isn't begun (T1), where it scrolls and the field under it keeps its room. GTK
// main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <optional>
#include <string>

#include "sidecar/Kit.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class NoModelView : public Gtk::Box {
 public:
  // What each way does here. One without its act isn't offered.
  struct Acts {
    // draws the end of the row that downloads: a list that can do it does it in place
    std::function<void(Row& row, const urnet::SidecarNoModelWay& way)> download;
    // the list of models, where the download is
    std::function<void()> models;
    std::function<void()> plans;
    std::function<void()> computers;
  };

  explicit NoModelView(Acts acts);

  // Hidden for a person who has a model.
  void Show(const std::optional<urnet::SidecarNoModel>& state);

 private:
  bool Offers(const std::string& wayId) const;
  void Draw(Row& row, const urnet::SidecarNoModelWay& way);

  const Acts acts_;
  Gtk::Label* why_ = nullptr;
  Gtk::Label* heading_ = nullptr;
  KeyedGroup ways_;
};

}  // namespace urnw::sidecar::bot
