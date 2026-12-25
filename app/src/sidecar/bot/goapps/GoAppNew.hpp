// New Go app, from the Programs page's menu (T13, owner decision 1208): it asks for a name
// and opens the Go app once that is made. One that is made after the person closed the sheet
// only joins the list. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class GoAppNewSheet : public LiveSheet {
 public:
  using Make = std::optional<urnet::SidecarGoAppMake>;
  GoAppNewSheet(Gtk::Widget& over, const std::string& name,
                std::function<void(const std::string& name)> make, std::function<void()> left);
  void Show(const Make& make);
#ifdef UR_DEVELOPER_SHELL
  // As the person types it.
  void Type(const std::string& name) {
    name_->Set(name);
    Draw();
  }
#endif

 private:
  void Draw();

  const std::function<void(const std::string&)> ask_;
  Make make_;
  FormField* name_ = nullptr;
  Gtk::Box footBox_{Gtk::Orientation::VERTICAL, 8};
  FailedLine problem_;
  Foot foot_;
};

class GoAppNew {
 public:
  struct Acts {
    std::function<void(const std::string& name)> make;
    std::function<void()> dismiss;
    std::function<void(const std::string& key)> open;
  };
  GoAppNew(Gtk::Widget& over, Acts acts) : over_(over), acts_(std::move(acts)) {}

  void Open();
  // What the list's snapshot says of the one that is being made.
  void Show(const std::optional<urnet::SidecarGoAppMake>& make);
  GoAppNewSheet* sheet() const { return isOpen_ ? sheet_.get() : nullptr; }

 private:
  Gtk::Widget& over_;
  const Acts acts_;
  std::optional<urnet::SidecarGoAppMake> make_;
  std::unique_ptr<GoAppNewSheet> sheet_;
  bool isOpen_ = false;
};

}  // namespace urnw::sidecar::bot
